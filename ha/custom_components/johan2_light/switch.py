"""Optional, bounded brightness mirror for Johan2's three-byte LED stream."""
import asyncio
import logging
import time

import voluptuous as vol
from homeassistant.components.switch import PLATFORM_SCHEMA, SwitchEntity
from homeassistant.const import EVENT_HOMEASSISTANT_STOP
from homeassistant.helpers import config_validation as cv

_LOGGER = logging.getLogger(__name__)
PULSE_HELPER = "input_number.johan2_light_pulse_ms"
PLATFORM_SCHEMA = PLATFORM_SCHEMA.extend({
    vol.Required("lights"): cv.entity_ids,
    vol.Optional("port", default=8769): cv.port,
    vol.Optional("source_host"): cv.string,
})


class BeatOnset:
    """Detect rising accents in the LED envelope, never a free-running beat clock."""

    def __init__(self):
        self.previous = 0
        self.average = 0.0
        self.updated = None
        self.last_beat = -10.0

    def update(self, level, now):
        if self.updated is None or now - self.updated > 1:
            self.previous = self.average = level
            self.updated = now
            return False
        elapsed = max(0, now - self.updated)
        onset = (now - self.last_beat >= 0.22 and level >= 30
                 and level > self.average + max(8, self.average * 0.1)
                 and level > self.previous + max(8, self.previous * 0.1))
        self.average += (level - self.average) * min(1, elapsed / 0.25)
        self.previous = level
        self.updated = now
        if onset:
            self.last_beat = now
        return onset


async def async_setup_platform(hass, config, async_add_entities, discovery_info=None):
    allowed = None
    if config.get("source_host"):
        infos = await asyncio.get_running_loop().getaddrinfo(
            config["source_host"], None, family=2, type=2)
        allowed = {info[4][0] for info in infos}
    entity = Johan2Light(config["lights"], allowed)
    transport, _ = await asyncio.get_running_loop().create_datagram_endpoint(
        lambda: entity, local_addr=("0.0.0.0", config["port"]))
    entity.transport = transport
    async_add_entities([entity])


class Johan2Light(SwitchEntity, asyncio.DatagramProtocol):
    _attr_name = "Johan2 lichteffect"
    _attr_unique_id = "johan2_light_effect"
    _attr_icon = "mdi:lightbulb-on-outline"
    _attr_should_poll = False
    _attr_is_on = False

    def __init__(self, lights, allowed):
        self.lights = lights
        self.allowed = allowed
        self.transport = None
        self.latest = None
        self.received = 0.0
        self.last_sent = None
        self.lock = asyncio.Lock()
        self.worker = None
        self.unsubscribe = None
        self.settings_unsubscribe = None
        self.changed = asyncio.Event()
        self.beats = BeatOnset()
        self.pulse_started = None
        self.pulse_level = 0

    def datagram_received(self, data, addr):
        if len(data) != 3 or (self.allowed is not None and addr[0] not in self.allowed):
            return
        level = max(data)
        self.latest = level
        self.received = time.monotonic()
        if self.beats.update(level, self.received) and self._attr_is_on:
            self.pulse_started = self.received
            self.pulse_level = min(255, 96 + level)
        self.changed.set()

    async def async_added_to_hass(self):
        self.unsubscribe = self.hass.bus.async_listen_once(
            EVENT_HOMEASSISTANT_STOP, self._shutdown)
        self.settings_unsubscribe = self.hass.bus.async_listen(
            "state_changed", self._setting_changed)

    async def _setting_changed(self, event):
        if event.data.get("entity_id") == PULSE_HELPER:
            self.changed.set()

    def pulse_seconds(self):
        state = self.hass.states.get(PULSE_HELPER)
        try:
            milliseconds = float(state.state) if state else 160
        except (ValueError, TypeError):
            milliseconds = 160
        return max(80, min(500, milliseconds)) / 1000

    async def _shutdown(self, event=None):
        if self.worker:
            self.worker.cancel()
        try:
            await self.async_turn_off()
        finally:
            self.transport.close()

    async def async_will_remove_from_hass(self):
        if self.unsubscribe:
            self.unsubscribe()
        if self.settings_unsubscribe:
            self.settings_unsubscribe()
        await self._shutdown()

    async def async_turn_on(self, **kwargs):
        async with self.lock:
            if self._attr_is_on:
                return
            if self.latest is None or time.monotonic() - self.received > 5:
                raise ValueError("Geen recente Johan2-ledontvangst")
            # Snapshot individual members, preserving separate brightness and
            # colour temperatures even when a light group is configured.
            members = []
            for entity_id in self.lights:
                state = self.hass.states.get(entity_id)
                if state is None or state.state in ("unknown", "unavailable"):
                    raise ValueError("Keukenlicht is niet beschikbaar")
                members.extend(state.attributes.get("entity_id", [entity_id]))
            await self.hass.services.async_call("scene", "create", {
                "scene_id": "johan2_light_previous",
                "snapshot_entities": list(dict.fromkeys(members)),
            }, blocking=True)
            self._attr_is_on = True
            self.last_sent = None
            self.pulse_started = None
            self.async_write_ha_state()
            self.worker = asyncio.create_task(self._run())

    async def async_turn_off(self, **kwargs):
        async with self.lock:
            if not self._attr_is_on:
                return
            worker = self.worker
            self.worker = None
            if worker and worker is not asyncio.current_task():
                worker.cancel()
                try:
                    await worker
                except asyncio.CancelledError:
                    pass
            self._attr_is_on = False
            try:
                await self.hass.services.async_call("scene", "turn_on", {
                    "entity_id": "scene.johan2_light_previous", "transition": 0,
                }, blocking=True)
            except Exception:
                self._attr_is_on = True  # permit another restoration attempt
                raise
            finally:
                self.async_write_ha_state()

    async def _run(self):
        try:
            while self._attr_is_on:
                self.changed.clear()
                if time.monotonic() - self.received > 5:
                    break
                async with self.lock:
                    if not self._attr_is_on:
                        return
                    now = time.monotonic()
                    pulse_end = (self.pulse_started + self.pulse_seconds()
                                 if self.pulse_started is not None else now)
                    level = self.pulse_level if now < pulse_end else 0
                    if level != self.last_sent:
                        await self.hass.services.async_call("light", "turn_on" if level else "turn_off", {
                            "entity_id": self.lights, "transition": 0,
                            **({"brightness": level} if level else {}),
                        }, blocking=True)
                        self.last_sent = level
                # Only onset and pulse-end edges cause light commands. New
                # packets/settings wake this wait; sustained sound never blinks
                # on a timer. Slow calls retain only the latest pulse.
                now = time.monotonic()
                timeout = max(0.001, self.received + 5 - now)
                if level:
                    timeout = min(timeout, max(0.001, pulse_end - now))
                try:
                    await asyncio.wait_for(self.changed.wait(), timeout=timeout)
                except asyncio.TimeoutError:
                    pass
        except asyncio.CancelledError:
            raise
        except Exception:
            _LOGGER.exception("Johan2 lichteffect gestopt")
        try:
            await self.async_turn_off()
        except Exception:
            _LOGGER.exception("Johan2 lichtscène kon niet worden hersteld")
