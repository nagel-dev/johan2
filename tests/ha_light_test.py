"""Host checks for LED onset pulses and HA switch lifecycle."""
import asyncio
import importlib.util
import sys
import types
import unittest
from pathlib import Path


class Schema:
    def extend(self, value):
        return self


class Base:
    def async_write_ha_state(self):
        pass


for name in ['voluptuous', 'homeassistant', 'homeassistant.components',
             'homeassistant.components.switch', 'homeassistant.const',
             'homeassistant.helpers', 'homeassistant.helpers.config_validation']:
    sys.modules[name] = types.ModuleType(name)
vol = sys.modules['voluptuous']
vol.Required = lambda value: value
vol.Optional = lambda value, **kw: value
switch = sys.modules['homeassistant.components.switch']
switch.PLATFORM_SCHEMA = Schema()
switch.SwitchEntity = Base
sys.modules['homeassistant.const'].EVENT_HOMEASSISTANT_STOP = 'stop'
cv = sys.modules['homeassistant.helpers.config_validation']
cv.entity_ids, cv.port, cv.string = list, int, str
spec = importlib.util.spec_from_file_location(
    'light', Path(__file__).resolve().parents[1] / 'ha/custom_components/johan2_light/switch.py')
light = importlib.util.module_from_spec(spec)
spec.loader.exec_module(light)


class Services:
    def __init__(self):
        self.calls = []

    async def async_call(self, *args, **kwargs):
        self.calls.append(args)
        await asyncio.sleep(0)


class BeatTests(unittest.TestCase):
    def test_constant_sound_and_silence_never_become_a_clock(self):
        detector = light.BeatOnset()
        for level in (0, 100, 255):
            results = [detector.update(level, i * .025) for i in range(400)]
            self.assertLessEqual(sum(results), 1)

    def test_tempo_changes_follow_actual_onsets(self):
        detector = light.BeatOnset()
        accents = {.5, 1.0, 1.5, 1.85, 2.2, 2.55}
        detected = []
        for i in range(120):
            now = round(i * .025, 3)
            if detector.update(150 if now in accents else 20, now):
                detected.append(now)
        self.assertEqual(detected, sorted(accents))

    def test_noise_and_burst_refractory(self):
        detector = light.BeatOnset()
        self.assertFalse(any(detector.update(15 + i % 5, i * .025) for i in range(100)))
        self.assertTrue(detector.update(150, 2.5))
        detector.update(20, 2.525)
        self.assertFalse(detector.update(180, 2.55))


class SwitchTests(unittest.IsolatedAsyncioTestCase):
    def make(self, duration=160):
        effect = light.Johan2Light(['light.kitchen'], {'1.2.3.4'})
        helper = types.SimpleNamespace(state=str(duration))
        group = types.SimpleNamespace(state='on', attributes={'entity_id': ['light.a', 'light.b']})
        effect.hass = types.SimpleNamespace(
            services=Services(), states=types.SimpleNamespace(
                get=lambda entity: helper if entity == light.PULSE_HELPER else group))
        return effect, helper

    def feed(self, effect, level):
        effect.datagram_received(bytes([level, 0, 0]), ('1.2.3.4', 1234))

    def commands(self, effect):
        return [call for call in effect.hass.services.calls if call[0] == 'light']

    async def test_source_filter_and_missing_stream(self):
        effect, _ = self.make()
        effect.datagram_received(b'123', ('9.9.9.9', 1234))
        effect.datagram_received(b'1234', ('1.2.3.4', 1234))
        self.assertIsNone(effect.latest)
        with self.assertRaisesRegex(ValueError, 'Geen recente'):
            await effect.async_turn_on()
        self.assertFalse(effect.hass.services.calls)

    async def test_onset_pulse_sustained_audio_and_restore(self):
        effect, _ = self.make()
        self.feed(effect, 20)
        await effect.async_turn_on()
        await asyncio.sleep(.01)
        self.assertEqual(effect.hass.services.calls[0][2]['snapshot_entities'], ['light.a', 'light.b'])
        self.assertEqual(self.commands(effect)[-1][1], 'turn_off')
        self.feed(effect, 120)
        await asyncio.sleep(.03)
        self.assertEqual(self.commands(effect)[-1][2]['brightness'], 216)
        await asyncio.sleep(.18)
        self.assertEqual(self.commands(effect)[-1][1], 'turn_off')
        for _ in range(10):
            self.feed(effect, 120)
            await asyncio.sleep(.03)
        self.assertEqual(sum(call[1] == 'turn_on' for call in self.commands(effect)), 1)
        await effect.async_turn_off()
        self.assertEqual(effect.hass.services.calls[-1][:2], ('scene', 'turn_on'))
        count = len(effect.hass.services.calls)
        await asyncio.sleep(.05)
        self.assertEqual(len(effect.hass.services.calls), count)

    async def test_pulse_duration_changes_live(self):
        effect, helper = self.make(400)
        self.feed(effect, 20)
        await effect.async_turn_on()
        await asyncio.sleep(.01)
        self.feed(effect, 140)
        await asyncio.sleep(.12)
        self.assertEqual(self.commands(effect)[-1][1], 'turn_on')
        worker = effect.worker
        helper.state = '80'
        await effect._setting_changed(types.SimpleNamespace(data={'entity_id': light.PULSE_HELPER}))
        await asyncio.sleep(.02)
        self.assertEqual(self.commands(effect)[-1][1], 'turn_off')
        self.assertIs(worker, effect.worker)
        await effect.async_turn_off()

    async def test_stale_stream_restores_and_reenable_cancels_worker(self):
        effect, _ = self.make()
        self.feed(effect, 20)
        await effect.async_turn_on()
        await asyncio.sleep(.01)
        effect.received -= 6
        effect.changed.set()
        await asyncio.sleep(.02)
        self.assertFalse(effect._attr_is_on)
        self.assertEqual(effect.hass.services.calls[-1][:2], ('scene', 'turn_on'))
        self.feed(effect, 20)
        await effect.async_turn_on()
        old = effect.worker
        await effect.async_turn_off()
        self.assertTrue(old.done())

    async def test_slow_services_remain_serialized(self):
        effect, _ = self.make(80)
        normal = effect.hass.services.async_call
        active = maximum = 0
        async def slow(domain, *args, **kwargs):
            nonlocal active, maximum
            if domain == 'light':
                active += 1
                maximum = max(maximum, active)
                try:
                    await asyncio.sleep(.12)
                finally:
                    active -= 1
            await normal(domain, *args, **kwargs)
        effect.hass.services.async_call = slow
        self.feed(effect, 20)
        await effect.async_turn_on()
        await asyncio.sleep(.14)
        self.feed(effect, 150)
        await asyncio.sleep(.3)
        await effect.async_turn_off()
        self.assertEqual(maximum, 1)
        self.assertLessEqual(len(self.commands(effect)), 3)

    async def test_failed_light_command_restores(self):
        effect, _ = self.make()
        normal = effect.hass.services.async_call
        async def fail(domain, *args, **kwargs):
            if domain == 'light':
                raise RuntimeError('lamp unavailable')
            await normal(domain, *args, **kwargs)
        effect.hass.services.async_call = fail
        self.feed(effect, 20)
        with self.assertLogs(light._LOGGER, level='ERROR'):
            await effect.async_turn_on()
            await asyncio.sleep(.02)
        self.assertFalse(effect._attr_is_on)
        self.assertEqual(effect.hass.services.calls[-1][:2], ('scene', 'turn_on'))

    async def test_failed_automatic_restore_can_be_retried(self):
        effect, _ = self.make()
        normal = effect.hass.services.async_call

        async def fail_restore(domain, service, *args, **kwargs):
            if (domain, service) == ('scene', 'turn_on'):
                raise RuntimeError('scene unavailable')
            await normal(domain, service, *args, **kwargs)

        effect.hass.services.async_call = fail_restore
        self.feed(effect, 20)
        await effect.async_turn_on()
        worker = effect.worker
        effect.received -= 6
        with self.assertLogs(light._LOGGER, level='ERROR'):
            await worker
        self.assertTrue(effect._attr_is_on)
        self.assertIsNone(effect.worker)
        effect.hass.services.async_call = normal
        await effect.async_turn_off()
        self.assertFalse(effect._attr_is_on)
        self.assertEqual(effect.hass.services.calls[-1][:2], ('scene', 'turn_on'))


if __name__ == '__main__':
    unittest.main()
