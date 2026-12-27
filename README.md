# Johan2 AUX player

ESP32-S3 N16R8 firmware that receives Sendspin audio from Music Assistant and
outputs stereo line-level audio through a PCM5102A DAC. Spotify stays configured
in Music Assistant; this device needs only Wi-Fi. No separate server or Home
Assistant access token is needed for music playback. An HA token is required
for the optional Assist and Home Assistant integrations.

For previous changes and validation results, see [CHANGES.md](CHANGES.md).

## Hardware

| ESP32-S3 | PCM5102A |
| --- | --- |
| GPIO7 | DIN |
| GPIO6 | BCK / BCLK |
| GPIO5 | LCK / LRCK / WS |
| GND | GND |

The existing three-pin signal plugs can be moved intact to header J1. With
the component side facing you, antenna at the top and USB sockets at the bottom,
J1 is the left header. Read each plug from bottom to top (toward the antenna):

| Plug | First pin | Second pin | Third pin |
| --- | --- | --- | --- |
| AUX DAC | DIN → GPIO7 | BCK → GPIO6 | LRCK → GPIO5 |
| INMP441 microphone | WS → GPIO8 | SCK → GPIO18 | SD → GPIO17 |

GPIO15 and GPIO16 are between the two plugs and remain unused. Move only the signal plugs;
power, ground and microphone L/R wiring stay as before. GPIO35–37 are reserved
for octal PSRAM on the N16R8; GPIO48 remains assigned to the RGB LED. Existing
local configurations must set `JOHAN2_I2S_BCLK=6`, `JOHAN2_I2S_LRCK=5` and
`JOHAN2_I2S_DOUT=7`; changing defaults does not replace saved menuconfig values.

Keep the DAC power wiring and any module solder bridges from your working
Arduino setup. Module supply requirements vary; do not change them based on
bare-chip voltage ratings. Plug the DAC's 3.5 mm output into an amplifier or
powered speaker AUX input. This is a line output, not a passive-speaker driver.

Target: ESP32-S3, 16 MB flash, 8 MB octal PSRAM. No display or buttons required.

## Build and flash

Use ESP-IDF **6.0.1** with the ESP32-S3 toolchain installed. The helper uses
`$IDF_PATH`, or `~/esp/v6.0.1/esp-idf` by default, and fixes the missing Xtensa
PATH entry in installations previously used only for HomeDash's ESP32-C6.

```bash
./scripts/idf.sh menuconfig
# Johan2 Player Configuration: Wi-Fi SSID/password, name, optional server URL
./scripts/idf.sh build
./scripts/idf.sh -p /dev/cu.usbmodemXXXX flash monitor
```

Choose the actual serial port. Exit the monitor with Ctrl+]. For boards with
separate USB/UART sockets, use the UART socket for the default serial console.
If download mode is needed, hold BOOT, tap RESET, then release BOOT.
Flashing replaces the existing Arduino sketch.

The generated `sdkconfig`, `sdkconfig.local`, build output, and downloaded
components are ignored by Git. Wi-Fi credentials are compiled into your local
firmware and stored in NVS at boot; keep that firmware and local build
configuration private. Nonempty menuconfig Wi-Fi settings replace stored
credentials; empty settings reuse credentials already in NVS.

### Optional HomeDash Wi-Fi import

To import existing HomeDash Wi-Fi credentials before the first configuration run:

```bash
python3 scripts/import_homedash_wifi.py ../homedash/sdkconfig
```

This copies **only** Wi-Fi settings into ignored `sdkconfig.local`; values are
not printed. Defaults seed a new sdkconfig only. If already configured, update
Wi-Fi with menuconfig instead. HomeDash files are never modified.

## Music Assistant

The firmware uses [sendspin-cpp v0.9.5](https://github.com/Sendspin/sendspin-cpp/releases/tag/v0.9.5)
with the encrypted Sendspin 1.0 release-candidate transport. Music Assistant
2.10.14 includes a compatible protocol implementation and the source provider.
The device advertises `_sendspin._tcp` on TCP 8928. On separate networks, enter
its IP in Music Assistant’s Sendspin provider under manual discovery. The
optional outbound client URL uses `ws://MUSIC_ASSISTANT_IP:8927/sendspin`.

For automatic connection across subnets, set `JOHAN2_SERVER_URL` in ignored
local configuration to that Music Assistant URL. The existing client retries
after disconnection; no mDNS repeater is needed for this path. Permit only the
required device-to-server TCP/8927 connection and replies in your network
policy. Keep existing players and manual discovery until reconnect and actual
playback are verified.

In music-only builds, Johan2 offers the player role with unpaired access. For
the intercom, enable the source role in the build and set a randomly chosen
eight-digit `JOHAN2_SENDSPIN_PAIRING_CODE` in the private local sdkconfig.
Connect from Music Assistant using the code in **Start setup** within three
minutes of rebooting. This build requires pairing for playback and input.
The encrypted transport derives the player ID from a key stored in NVS. If
migrating from the legacy MAC-derived identity, check automations and restore
their player entity ID if Home Assistant registers a new one. Erasing flash
would discard the stored key and pairing records.

### RODRET wake-word toggle

Install `ha/packages/johan2_wake_word.yaml` from this repository and enable
`input_boolean.johan2_wake_word` once on first installation. Home Assistant
restores the last setting on subsequent restarts. Double-press the IKEA
RODRET bottom button (within 500 ms) to toggle background wake-word listening;
Johan2 confirms with “Spraakbediening. Aan/uit.” The same switch appears on the
HomeDash Lovelace dashboard's Johan2 tab.

Single presses still start/cancel Assist; manual commands and their follow-ups
work while the wake word is off. Holds still change volume. Turning the wake
word off cancels the passive wake pipeline; it does not cancel a command
already in progress or disable the microphone for manual commands. The
firmware waits for HA's restored control snapshot before passive listening
after a reboot/reconnect. A missing helper in older HA packages preserves
their previous behavior; an unavailable or removed configured helper pauses
passive listening. When passive listening is off and no manual command, follow-up,
stop listener or armed intercom stream needs input, firmware stops the microphone
I2S clocks and skips capture, filtering and echo cancellation. Manual Assist and
armed intercom resume capture automatically, with fresh DSP buffers. Music and
the HA connection stay active. This is microphone suspension, not deep sleep or
Wi-Fi power saving. This is separate from intercom and voice-device failover.

### RODRET volume control and retained intercom

Install `ha/packages/johan2_volume.yaml` alongside the updated
`ha/packages/johan2_intercom.yaml`. Holding the IKEA RODRET up/down buttons
raises/lowers the selected player according to `input_select.voice_device`:
Johan2 (`media_player.johan2_aux_2`) changes by two percentage points, while
HomeDash (`input_number.homedash_media_volume`) changes by five, every 300 ms.
Changing the selection or releasing either button stops the ramp; a missed
release is bounded to 50 steps (15 seconds). Volume is clamped to 0–100%.
Short-press Assist actions remain separate.

The intercom firmware and package are retained. Its RODRET automation is
disabled at startup and guarded by a false condition, so holds cannot arm the
microphone or start Mac playback. Before reloading automations on an existing
installation, turn off `input_boolean.johan2_intercom` and disable the old
intercom automation with its running actions stopped. Physical volume-button
operation still needs verification after deployment.

Sendspin receives the mono, 16 kHz PCM blocks already processed for Assist.
The firmware forwards them only while the paired server requests capture and
Home Assistant has signalled a fresh hold. An initial helper snapshot can
never start capture. Keep the pairing code in local configuration.

## Implementation and limits

- Wi-Fi reconnects automatically; access points are selected by signal strength
  when connecting, but the device does not roam while connected.
- The DAC uses stereo 48 kHz / 16-bit I2S with digital volume and mute.
  The player volume is restored from NVS; without a valid saved volume it starts
  muted. Music Assistant can change it. Digital attenuation does not guarantee
  a safe acoustic loudness.
- Music drives the RGB lighting; microphone activity adds white. HomeDash can
  receive the same effect through its RGB mirror connection.
- Only FLAC and PCM at 48 kHz, stereo, 16-bit are advertised. Music Assistant
  handles source conversion. No direct Spotify login or Spotify Connect.
- The partition table reserves a 6 MB factory app. USB flashing only; OTA is
  not implemented.

Build verification and hardware verification are separate. Playback,
Wi-Fi recovery, and synchronization must still be checked on the physical board
with your Music Assistant version. For multi-room playback, compare with another
player and adjust output delay if the connected amplifier adds latency.

## Home Assistant-aankondigingen

Johan2-specifieke HA-pakketten staan in deze repository. De gedeelde
Assist-, Wi-Fi-, aankondigings- en HomeDash-koppelingen staan in
[HomeDash's `ha/`](https://github.com/nagel-dev/homedash/tree/main/ha). Zie de
[HomeDash HA-handleiding](https://github.com/nagel-dev/homedash/blob/main/ha/README.md)
voor die gedeelde pakketten, de douchetimer, handmatige tests en de
deurmelding-blueprint.

### INMP441 microphone

Wire VDD to 3V3 (never 5V), GND and L/R to GND, SCK to GPIO18,
WS to GPIO8, and SD to GPIO17. The microphone uses a separate I2S controller
at 16 kHz with 32-bit left-channel slots. The RGB LED reacts only to music;
microphone audio does not affect its brightness or colours. Without music the
LED is off. Music brightness is capped at 35% per colour.
Without an HA token the microphone stays paused unless armed intercom needs it. Enabling Assist
streams microphone PCM over the LAN to Home Assistant for wake-word detection;
command audio is processed by the services configured in the HA pipeline.
The optional recording diagnostics below temporarily hold audio in memory.

### Hey Jarvis via Home Assistant Assist

1. Install/start the openWakeWord app on HA OS and add its discovered Wyoming
   integration. Edit the preferred voice assistant, use the three-dot menu to add
   a streaming wake word, and choose **openWakeWord → hey jarvis**. Keep your
   working HA Cloud speech-to-text and conversation agent settings. The firmware
   uses the preferred pipeline; `JOHAN2_HA_PIPELINE` can select another pipeline ID.
2. Create a long-lived access token in your HA profile under Security. Run
   `./scripts/idf.sh menuconfig`, open **Johan2 Player Configuration**, and set
   **Home Assistant long-lived access token**. Leave the WebSocket URL at
   `ws://haos.home:8123/api/websocket`. Save to the default `sdkconfig` file,
   which is ignored by Git. Do not paste the token into chat or tracked files.
   The optional pipeline ID stays blank when using your preferred assistant.
   To hear replies, select a text-to-speech provider (such as Piper) in your HA
   assistant and enable `JOHAN2_TTS_DIRECT`. For fallback playback, set **HA
   media_player entity for spoken replies** to this player's Music Assistant
   entity ID (`media_player.…`).
3. Run `./scripts/idf.sh build`, then flash using your actual serial port.
4. Say **“Hey Jarvis, volgend nummer op Johan2 AUX”**. The explicit player name
   matters: this custom WebSocket client has no HA device/area registration.

The default endpoint is `ws://haos.home:8123/api/websocket`
(`JOHAN2_HA_WS_URL`). This is plain LAN WebSocket traffic, including the token.
Use `wss://` for a TLS endpoint. The HA WebSocket, TTS downloads (including HTTPS
redirects) and HomeDash HTTP posts attach ESP-IDF's full certificate bundle and
retain hostname verification. The server must present a matching, trusted chain;
private/self-signed CAs require a custom certificate bundle in the build.
Existing plain `ws://` and `http://` endpoints remain supported.
Microphone audio is 16 kHz / mono / signed 16-bit little-endian PCM. The mic task
never waits for networking: a separate bounded queue and task handle authentication,
streaming, reconnects, pipeline errors, and automatic rearming. The capture stream
does not drive the LED. `JOHAN2_MIC_GAIN` defaults to 16 and can be
adjusted if speech clips or is too quiet.

Music retains the coloured LED effect, without a microphone activity overlay.
After wake-word detection or remote command activation, music is digitally muted
while the command is being captured, until HA reports the end of speech. Music
returns during processing without changing the player volume setting. During
direct spoken replies and local announcements, music remains at half volume,
including player volumes below 5%. Acoustic echo cancellation is optional and
disabled by default; without it, loud speaker audio can still impair wake-word
detection. See the AEC test below. `JOHAN2_TTS_DIRECT` plays HA-generated MP3/WAV
replies through the local mixer. When it is disabled or a reply cannot be decoded,
`JOHAN2_HA_REPLY_PLAYER` forwards the generated audio to that HA
media player using `media_player.play_media` with `announce: true`; Music Assistant
handles playback and restoration of the music queue through Sendspin. Such
fallback replies are attenuated like Sendspin music, unlike direct replies. This
fallback is also permitted after decoder-buffer or HTTP-client allocation fails.
Capture stays stopped while the announcement service request is pending, with a
90-second watchdog and no automatic retry. Without direct playback or a configured
reply player, commands still work but there are no spoken answers.

Automatic notifications from the shared HA `script.announce` (for example the rice
cooker and shower timer) can use the same local mixer instead of interrupting the
Music Assistant queue. Install the updated HomeDash HA announcement component and
`ha/packages/announce.yaml` from the sibling HomeDash repository, and enable
`JOHAN2_TTS_DIRECT`. The shared script targets `media_player.johan2_announcements`,
not the music player `media_player.johan2_aux`; it retains the selected TTS engine,
quiet hours and owner/HomeDash routing. The authenticated Assist connection follows
`input_text.johan2_announcement_url` and reports `queued:<token>`,
`playing:<token>`, `done:<token>` or `error:<token>` through
`input_text.johan2_announcement_status`.

Notifications wait behind active voice capture, processing, replies and cues, with
an 85-second total queue/playback deadline. Reconnect snapshots are not replayed;
empty/unavailable URL helpers and remote start/cancel interrupt pending playback.
The bridge reports failures rather than retrying through Music Assistant, which
could duplicate speech or stop music again. Playback drains queued audio and
waits for an estimated DMA duration; this does not prove the last sample was
audible. Direct `tts.speak` calls to the MA music entity still use MA's
stop-and-restore behavior; use the shared script or local announcement entity.
Direct playback supports MP3/WAV and up to three HTTP redirects.

The selected HA conversation agent must be allowed to see relevant entities. For
“is de achterdeur open?”, expose the door sensor to Assist and give it a clear
name/alias. Audio routing cannot supply entity state the agent cannot access.

For family calendar searches, `ha/packages/johan2_family_calendar.yaml` provides
a read-only Assist script for `calendar.family`; change that entity ID before
installing if necessary. Install the package in HA and expose the **Familiekalender
zoeken** script to Assist. The LLM assistant needs home-control permission.
Searches default to the next 12 months and may specify an inclusive date range
and a case-insensitive title substring. Results include titles and start/end
times, not descriptions or locations. Calendar errors are reported as errors,
not empty search results. A cloud conversation agent receives matching results;
do not expose the script unless that sharing is acceptable.

Logs include recognized speech text; handle serial output accordingly. A rejected
token disables Assist until reboot. Missing token leaves the player and microphone
LED test functional.
Firmware compilation and host protocol tests do not verify physical wake-word
recognition, LAN connectivity or playback quality.

Wake monitoring streams continuously by default (about 32 kB/s of PCM), without
an extra local speech threshold before the server's wake-word detector. The
optional `JOHAN2_WAKE_VAD` bandwidth-saving gate retains its 500 ms pre-roll and
one-second tail, but can reject quiet speech and is disabled by default. Existing
local configurations must disable it explicitly to use this baseline.

The optional `JOHAN2_COMMAND_ENDPOINT` trial finishes command audio after two
continuous seconds below half the maximum 100 ms RMS window measured for that
command. The maximum includes post-cue audio before HA's potentially delayed
speech-start notification, but the two-second interval starts only after
`stt-vad-start`. Wake-tail and cue audio are excluded; wake monitoring and the
separate stop listener are unchanged. Normal audio EOF keeps the HA command
subscribed for its transcript, intent and reply; it does not cancel the run.
The existing HA detector can still finish earlier.

This is **endpoint detection, not television-speech filtering**. A loud
background peak or a long pause can cut off quieter words; background speech
above the threshold can keep recording. The trial is disabled by default.
Enable it explicitly in ignored local configuration to reproduce the device
trial. Socket defaults allow 16 concurrent connections; saved configurations
must also set `CONFIG_LWIP_MAX_SOCKETS=16` explicitly. For reply fallback, select
the actual active HA player entity, not a disabled historical player.

Command listening always requests a short local start beep (80 ms, 1200 Hz).
A lower 600 Hz end beep is controlled by `JOHAN2_LISTENING_CUE` and plays when
command capture ends, including cancellation and follow-up silence timeout.
The start beep is not configurable and plays once after Hey Jarvis, a remote start or each follow-up,
through the existing DAC at the direct reply volume. It waits for
the wake-word tail to be discarded first; speak after the beep. The microphone
stream is held during playback and for 80 ms afterward to exclude cue/echo audio.
Background wake-word monitoring and the optional spoken-stop listener do not beep.
If HA recognizes no text, the end cue plays and Johan2 waits for the wake word
again instead of starting another listening attempt. A recognized but unclear
command can still receive one retry.
An end cue may be skipped if playback remains busy. The menuconfig option controls
only the end beep.
With `JOHAN2_HOMEDASH_SYNC`, the end beep can also be switched at runtime with
`input_boolean.johan2_listening_cue` (from HomeDash's `ha/packages/johan2_assist.yaml`; shown on
HomeDash's Home screen). Only `off` mutes the end beep; a missing helper leaves
the build default. Neither setting disables the start beep. Physical playback can
still fail, including when the mixer cannot drain a cue during synchronization;
firmware build and host checks do not establish audibility on the device.

Once after startup, after the first successful HA connection, Johan2 requests
“Johan is gestart.” from the configured
Assist pipeline and plays it through the same local speech output and gain as
direct replies and local announcements. It waits for ongoing speech and is
skipped on generation or playback failure; HA and its TTS service must be available.

Host protocol check (requires the managed ArduinoJson component):

On macOS 26, older selected Xcode toolchains can crash AddressSanitizer before
the test starts. If Command Line Tools 26.6 are installed, select them for this
shell with `export DEVELOPER_DIR=/Library/Developer/CommandLineTools` before
running the checks below. This does not change the system-wide Xcode selection;
use `unset DEVELOPER_DIR` afterwards to return to it.

```sh
c++ -std=c++17 -Wall -Wextra -Werror -I main \
  -I managed_components/bblanchon__arduinojson/src \
  tests/assist_protocol_test.cpp -o /tmp/johan2-assist-protocol-test
/tmp/johan2-assist-protocol-test
python3 tests/assist_handoff_test.py
python3 tests/mic_capture_test.py
python3 tests/assist_playback_test.py
c++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -I main \
  tests/command_endpoint_test.cpp -o /tmp/johan2-command-endpoint-test
/tmp/johan2-command-endpoint-test
python3 tests/command_endpoint_test.py
c++ -std=c++17 -Wall -Wextra -Werror -I main \
  -I managed_components/bblanchon__arduinojson/src \
  tests/announcement_protocol_test.cpp -o /tmp/johan2-announcement-protocol-test
/tmp/johan2-announcement-protocol-test
c++ -std=c++17 -Wall -Wextra -Werror -I main \
  tests/audio_mix_test.cpp -o /tmp/johan2-audio-mix-test
/tmp/johan2-audio-mix-test
c++ -std=c++17 -Wall -Wextra -Werror -I tests/tts_stubs -I main \
  tests/tts_http_test.cpp -o /tmp/johan2-tts-http-test
/tmp/johan2-tts-http-test
python3 tests/audio_output_test.py
python3 tests/network_retry_test.py
python3 tests/tts_cancel_test.py
python3 tests/tts_player_test.py
python3 tests/tls_config_test.py
```

Protocol reference: <https://developers.home-assistant.io/docs/voice/pipelines/>.

### Wi-Fi signal sensor in Home Assistant

Install or update HomeDash's
[`ha/packages/johan2_assist.yaml`](https://github.com/nagel-dev/homedash/blob/main/ha/packages/johan2_assist.yaml)
in HA's `/config/packages/` (packages enabled), check HA's configuration and restart HA.
Enable **Report Wi-Fi RSSI to
Home Assistant every 10 seconds** (`JOHAN2_WIFI_SENSOR`, default off) in
`./scripts/idf.sh menuconfig`, then build and flash. It reuses the HA URL/token
and authenticated Assist connection; no MQTT broker, admin account or HomeDash
voice ownership is required. The HA user must be allowed to call
`script.johan2_wifi_report`.

`sensor.johan2_wifi_rssi` reports signal strength in **dBm** immediately after
authentication and every **10 seconds** while connected. Values closer to zero
are stronger: roughly -50 dBm is strong, -67 dBm is generally usable, and -75 dBm
or worse is weak. Its `last_seen` attribute advances even if RSSI is unchanged.
After 30 seconds without a report it becomes unavailable on HA's next ten-second
expiry check; after an HA restart it waits for a fresh report. Reporting continues
when HomeDash owns voice, but requires Johan2's HA connection to be authenticated.
The existing serial Wi-Fi link logs still include channel and partial BSSID for
roaming diagnosis. RSSI alone does not measure interference, packet loss or audio
playback quality.

Host template check, from the HomeDash repository:
`python3 tests/test_johan2_wifi_sensor.py` (PyYAML and Jinja2).

### Runtime diagnostics in Home Assistant

Install `ha/packages/johan2_diagnostics.yaml` from the HomeDash repository, check
HA configuration and restart HA. Enable `JOHAN2_DIAGNOSTICS` (default off), build
and flash Johan2. Its HA user needs access to `script.johan2_diagnostics_report`.
It sends a typed snapshot immediately after authentication and every ten seconds
over the existing Assist connection, independently of HomeDash, its proxy and
voice ownership. No extra firmware task, ISR reporting or flash writes are added.

HA exposes runtime status, uptime, current/minimum free internal heap, main-loop
age, PCM age, cumulative PCM gaps, I2S errors, Assist restarts, microphone queue
drops/workload overruns and Wi-Fi disconnects, plus Sendspin-connected and
stream-active binary sensors. Every entity has `last_seen` and `boot_id`; values
expire after thirty seconds without a report on HA's next ten-second check.
HA startup requires a fresh report. Counters reset on device reboot.

`main_loop_stalled` means no completed loop sample for at least two seconds;
`pcm_stalled` means an active stream has had no accepted music PCM write for at
least one second. A stream with no first PCM write is `awaiting_pcm`; PCM gaps
count resumed writes separated by at least 500 ms, excluding initial PCM and
stream changes. `-1` ages mean no sample yet. These do **not** measure Sendspin's
internal ring-buffer level or prove an underrun. Cached Sendspin connectivity can
be stale when the main loop is blocked. Continued PCM callbacks can also contain
silence, so `streaming` does not prove audible sound. Internal-heap readings
exclude PSRAM; I2S errors include timeouts, and microphone overruns measure
wall time including preemption.

Host checks:

```sh
c++ -std=c++17 -Wall -Wextra -Werror -I main \
  -I managed_components/bblanchon__arduinojson/src \
  tests/runtime_metrics_test.cpp -o /tmp/johan2-runtime-metrics-test
/tmp/johan2-runtime-metrics-test
# From the HomeDash repository (PyYAML and Jinja2):
python3 tests/test_johan2_diagnostics.py
```

### Temporary microphone recording diagnostics

Enable `JOHAN2_MIC_DIAGNOSTICS` in `./scripts/idf.sh menuconfig`, build and flash.
It is disabled by default. While enabled, the device exposes an unauthenticated
HTTP endpoint on port 8081;
use it temporarily on a trusted LAN and disable it after testing.
Enable wake-word listening and grant Johan2 voice ownership before recording;
diagnostics do not wake a paused microphone and a paused capture will time out.

Start a fresh 15-second recording (replace DEVICE_IP with the device address):

```sh
curl --fail --max-time 30 -D mic-headers.txt -o mic.wav http://DEVICE_IP:8081/mic.wav
```

The request starts capture immediately. Keep music off, leave about three seconds
of silence, speak a sentence nearby, pause, and repeat from your usual position.
Do not say the wake word during this baseline test: Assist remains active and
could otherwise change music volume or play a reply during capture.
The WAV contains the same post-DC-removal, post-gain, clipped 16 kHz mono PCM
submitted to Assist, including periods when Assist is not accepting audio. It is
before Home Assistant processing and independent of the LED noise threshold.
1,920,000 bytes are reserved in PSRAM on first use and reused. No audio is written
to flash; completed recordings are erased after the download attempt.

The `X-Mic-Metrics` response header reports whole-recording RMS and peak in dBFS,
the number of samples at either clipping rail, I2S read errors/timeouts, elapsed
capture time, maximum interval between captured blocks, and configured gain.
Clipped samples indicate saturated output, not necessarily microphone hardware
clipping. RMS includes both silence and speech; inspect these sections separately
when assessing background noise. Block intervals and read errors are clues to
interruptions, not proof that the I2S DMA stream lost no samples. This diagnostic
does not measure downstream Assist queue/network losses. A stalled capture returns
an HTTP error rather than presenting incomplete audio as a complete recording.

### Playback-reference AEC and music-on testing

#### Browser comparison and capture

Enable `JOHAN2_MIC_AEC` and `JOHAN2_MIC_DIAGNOSTICS` in menuconfig, then build
and flash via `./scripts/idf.sh`. AEC is experimental and off by default; it
requires no new microphone wiring. A recording alone does not establish music-on
wake-word accuracy.

The playback reference comes from I2S after volume, mute, music and direct-TTS
mixing. AEC runs before high-pass, optional profile denoising, and gain/clipping.
Missing or stale references bypass cancellation for that frame; queue losses are
counted in diagnostics.

The Bose/AUX speaker's own volume is outside this digital reference. Its setting
and the player's percentage together determine room loudness; the player percentage
alone is not a sound-level measurement. Normal volume changes retain the AEC
instance and its learned state. A fixed Bose volume is not a requirement: validate
both player-volume and speaker-volume changes, including the first wake attempt
immediately after a change and later attempts after several seconds. Also compare
similar room loudness with a quieter Bose/higher player volume and the reverse.
Keep the music and speaking position comparable, count missed wakes separately
from command failures, and observe music-only periods for false activations.
The configured reference delay is a timing alignment, not a speaker-volume
calibration. These tests cannot establish operation at arbitrarily loud levels;
speaker distortion or microphone clipping still limits echo cancellation.

Start music at the troublesome volume and let it play for a few seconds. Capture:

```sh
python3 scripts/capture_aec.py DEVICE_IP /tmp/johan2-aec-music
```

This makes one 15-second request and saves the comparison WAV, four separate mono
WAVs, and `metrics.txt`. Leave the first three seconds to music alone, then speak
nearby and from your normal position. Avoid the wake word during recording so
Assist does not mute music or play a reply halfway through. Repeat with music off
using a new output directory. Then test real wake-word attempts separately at the
same volume and position; a WAV comparison alone cannot establish detection rates.

The direct endpoint is also available:

```sh
curl --fail --max-time 30 -D aec-headers.txt -o mic-aec.wav http://DEVICE_IP:8081/mic-aec.wav
```

`/mic-aec.wav` now defaults to mono final Assist input, rather than mixing a
playback reference and unprocessed audio into a normal listening test. Use
`?channel=before`, `?channel=reference`, `?channel=clean`, or `?channel=assist` for
one mono track. `?channel=all` returns the simultaneous 16 kHz, four-channel,
signed 16-bit analysis WAV (15 seconds, 1,920,000 audio bytes). The capture utility
requests `channel=all`, splits it into mono WAVs, and on macOS also exports individual
44.1 kHz AAC/M4A tracks for the Music app (a temporary resampled copy feeds
the macOS AAC encoder; the analysis WAV remains at 16 kHz). Do not audition the analysis WAV as a combined
mix to judge cancellation: it intentionally includes the original mic and music.
Channels in the analysis WAV are:

| Channel | Contents | Purpose |
| --- | --- | --- |
| 1 | Microphone before AEC, before gain | Original speaker bleed and voice |
| 2 | Time-aligned, downsampled playback reference | Check the music reference exists |
| 3 | AEC output, before gain and filtering | Compare with channel 1 at equal playback volume |
| 4 | Final Assist input | Hear the signal actually sent to HA |

Channel 4 can be louder because of gain and can have additional profile-denoiser
latency. Compare channels 1 and 3 for echo suppression and preservation of your
voice. The reference is a stereo average; strongly different/opposite-phase stereo
channels, external speaker delay, amplifier distortion and microphone overload
can limit cancellation. `JOHAN2_MIC_AEC_DELAY_MS` adds 0–150 ms reference delay. The diagnostic query
`delay_ms=N` changes it until another change or reboot; the capture task recreates
the learned filter once on change, and the endpoint waits two seconds before
recording. For example, `scripts/capture_aec.py DEVICE_IP /tmp/aec-25 --delay-ms 25`
compares a delayed speaker path without repeatedly flashing. Use measurements,
not speaker proximity alone, to choose a delay; Bluetooth/DSP speaker AUX paths
may still have processing latency. Metrics report the active delay.

`X-Mic-Metrics` adds `aec` (initialization succeeded), `aec_frames` (frames actually
processed by AEC), `aec_missing_samples`, `aec_reference_gaps`, `aec_reference_drops`, and
`aec_mic_drops`. Counters report changes during this capture. During continuous
music, expect many processed frames and zero drops; an initialized AEC with zero
processed frames means it was bypassed. Missing-reference counts can rise around
playback start/stop. Processing time includes reference resampling and AEC across
the complete frame; block intervals are normally about 32 ms with AEC enabled.
The endpoint returns 503 if AEC is disabled or failed initialization. Existing
`/mic.wav` and `/mic-compare.wav` remain available. The same temporary diagnostics
access and in-memory recording behavior described above applies.

Host checks (the AEC adapter test uses a DSP stub, not the vendor algorithm):

```sh
c++ -O2 -std=c++17 -Wall -Wextra -Werror -I main tests/playback_reference_test.cpp -o /tmp/johan2-playback-reference-test
/tmp/johan2-playback-reference-test
c++ -O2 -std=c++17 -Wall -Wextra -Werror -I main -I tests/aec_stubs tests/mic_aec_test.cpp main/mic_aec.cpp -o /tmp/johan2-mic-aec-test
/tmp/johan2-mic-aec-test
python3 tests/capture_aec_test.py
```

### Simultaneous raw/processed microphone comparison

`http://DEVICE_IP:8081/mic-compare.wav` starts a 15-second, 16 kHz stereo,
32-bit signed PCM recording. The left channel preserves each signed 32-bit I2S
word exactly as delivered by the driver (24-bit microphone payload left-aligned;
the low eight bits are not treated as microphone precision). The right channel
contains the exact Assist int16 samples multiplied by 65536, preserving their
level in 32-bit PCM. The two channels are captured in the same microphone task
iteration. The original `/mic.wav` endpoint remains mono 16-bit PCM.

The left channel has no firmware DC removal or gain and will normally sound
quieter. Account for the fixed gain, DC filter and configurable high-pass filter
when comparing the channels. Both are downstream of the microphone and I2S
receiver, so the comparison cannot on its own distinguish acoustic, microphone,
power or I2S faults. Level and clipping metrics refer to the processed channel.

Host check for PCM conversion:

```sh
c++ -std=c++17 -Wall -Wextra -Werror -I main tests/mic_pcm_test.cpp -o /tmp/johan2-mic-pcm-test
/tmp/johan2-mic-pcm-test
```

### Microphone rumble filter

`JOHAN2_MIC_HIGHPASS_HZ` defaults to 100 Hz (range 0–300 Hz). A second-order
Butterworth high-pass runs in the microphone task after DC removal and before
gain/saturation. It can reduce voice bass and does not repair microphone, contact
or I2S faults.
Setting it to 0 restores the original DC-removal-only path for comparison.

Assist, `/mic.wav`, and the right channel of `/mic-compare.wav` all receive the
filtered PCM. The comparison WAV's left channel remains untouched I2S data.
`X-Mic-Metrics` includes `highpass_hz` alongside gain and clipping counts.
Verify audible quality and speech recognition on hardware after flashing.

### Experimental measured-profile noise suppression

`JOHAN2_MIC_PROFILE_DENOISE` enables an experimental spectral suppressor based
on a measured noise profile; it is disabled by default. It runs after HP/DC removal
and before gain and clipping. Its 512-sample (32 ms) delay applies to Assist,
`/mic.wav`, and the processed comparison channel. The raw comparison channel is
untouched and leads by 512 samples when enabled.

Diagnostic metadata includes `profile_denoise`, `delay_samples` and
`max_processing_us` (maximum measured DSP wall time per capture block during the
recording). Read-error counts and intervals do not establish DMA continuity.
The filter can attenuate weak speech or color voices; it cannot repair lost or
clipped audio. Verify playback coexistence and recognition on hardware.

Host tests and the audition utility use the same C++ implementation as firmware:

```sh
c++ -O2 -std=c++17 -Wall -Wextra -Werror -I main tests/mic_denoise_test.cpp -o /tmp/johan2-mic-denoise-test
/tmp/johan2-mic-denoise-test
c++ -O2 -std=c++17 -Wall -Wextra -Werror -I main tools/filter_mic_pcm.cpp -o /tmp/johan2-filter-pcm
```

The utility accepts already HP/DC-filtered signed 16-bit mono PCM on stdin;
arguments are high-pass cutoff and recording gain. Output contains 512 trailing
flush samples. Remove its first 512 samples to align it to the input for audition
and level comparison. `tools/make_mic_noise_profile.py` (requires numpy) regenerates
the numeric header from the original WAVs without copying source audio into the
project.

### Fixed microphone gain

Microphone PCM uses the fixed `JOHAN2_MIC_GAIN` multiplier after noise
suppression. HA automatic gain is disabled. `X-Mic-Metrics` reports
`agc=0` and the fixed effective gain during capture.

### Keukenlicht laten meeknipperen

De optionele HA-integratie `ha/custom_components/johan2_light` levert de
schakelaar **Johan2 lichteffect**. Kopieer deze map naar
`/config/custom_components/johan2_light` en installeer
`ha/packages/johan2_light.yaml` in `/config/packages/`. De HomeDash-proxy moet
de bestaande RGB-datagrammen op UDP/8768 doorsturen naar HA op UDP/8769:
stel daarvoor `LIGHT_FORWARD_HOST=haos.home` in bij de proxy. De integratie
accepteert alleen berichten van de geconfigureerde `source_host`.

Na een HA-herstart staat het effect uit. Bij aanzetten bewaart het de afzonderlijke
standen van de keukenlampen en geeft het korte lichtpulsen bij stijgende pieken
in Johan2's ledhelderheid. Er is geen vaste knipperfrequentie: constante klank
of stilte blijft donker. Dit is ritmedetectie uit de ledstream, geen directe
analyse van de muziek-PCM; de Zigbee-lampen voegen hun eigen vertraging toe.
Met **Johan2 lichtpuls** stel je de pulsduur tussen 80 en 500 ms in. Korter
geeft scherpere pulsen, langer een rustiger effect. De instelling werkt direct,
zonder herstart, en blijft bewaard. De huidige IKEA-spots
ondersteunen wittemperatuur, geen RGB-kleuren. Microfoongeluid stuurt de
ledstream niet aan en veroorzaakt dus geen lichtpulsen. Uitzetten of vijf seconden zonder ontvangen
ledbericht herstelt de eerdere lichtstanden. Een normale HA-stop herstelt ze
ook; bij abrupte stroomuitval gaat de tijdelijke snapshot verloren.
De firmware en zijn bestaande UDP-uitzending hoeven niet gewijzigd te worden.

### HomeDash listening state and remote wake

Install HomeDash's `ha/packages/johan2_assist.yaml` as `/config/packages/johan2_assist.yaml` on HA
(packages enabled), validate the configuration and load its helpers/scripts.
Enable `JOHAN2_HOMEDASH_SYNC` in Johan2 and `HOMEDASH_JOHAN2_ASSIST` in HomeDash;
both default off. Rebuild and flash both devices.

Johan2 publishes `input_select.johan2_assist_state`: `idle` means wake-word armed,
not command capture; `starting`, `listening`, `processing`, `speaking`, `error`
and `offline` describe the command lifecycle. Wake-word detection/STT start sets
listening, VAD/STT end sets processing, reply handling sets speaking, and completion
rearms idle. HomeDash renders listening only for the reported listening state,
clears an old transcript when a new capture begins, and uses its existing busy UI
for starting/processing/speaking. Proxy reconnects receive the current entity state.
HA and local UI watchdogs clear stale busy state after connection/device failures.
Johan2 also reasserts its current state every 15 seconds, so a helper that loads
after authentication or is reloaded later converges without a device reboot.

Both `script.johan2_assist_start` and the existing HomeDash `assist` remote command
start Johan2 STT directly, without a spoken wake word or a second HomeDash audio
pipeline. The package scripts press `input_button.johan2_assist_start/cancel`;
Johan2 uses a filtered `subscribe_entities` subscription to just these two helpers.
Wait for listening on HomeDash before speaking; `starting` does not indicate
active capture.

`script.johan2_assist_cancel` / `assist cancel` cancels a pending/listening command
and rearms wake detection. The UI button toggles cancel while active; repeated
non-UI start commands are ignored while busy. Cancellation also stops local
speech playback where possible; completed HA actions are not undone, nor can
already delegated playback necessarily be stopped. Optional duration arguments from the
legacy HomeDash capture path do not set Johan2's capture duration; HA VAD/timeout
controls it. HomeDash local mic-level/echo diagnostics remain local, and disabling
its remote mode restores the original HomeDash microphone Assist path.

### Shared voice ownership and HomeDash takeover

For a physical remote, bind On to `script.voice_assist_start` and Off to
`script.voice_assist_cancel` from HomeDash's `ha/packages/johan2_assist.yaml`. These scripts route
directly to Johan2 while `input_select.voice_device` selects it, so HomeDash can
be powered off. When HA selects HomeDash after Johan2 goes offline, the same
buttons use HomeDash instead. Requests during the two-second microphone handover
wait up to ten seconds for a selected device; they stop if no device is selected.

RODRET volume holds follow the same `input_select.voice_device`: Johan2 controls
`media_player.johan2_aux_2` in two-point steps, while HomeDash controls
`input_number.homedash_media_volume` in five-point steps. The ramp stops on
release or when the selected device changes.

With `JOHAN2_HOMEDASH_SYNC` enabled, install both `ha/packages/johan2_assist.yaml`
and `ha/packages/voice_failover.yaml` from HomeDash before flashing this version.
The latter owns `input_select.voice_device`, the five-second heartbeat helpers,
and the persisted `input_text.johan2_voice_pipeline` value. Missing ownership
helpers leave Johan2's automatic wake listener stopped; synchronization-disabled
standalone builds continue to listen normally.

HA marks Johan2 offline after 20 seconds without an authenticated Assist heartbeat
(checked every five seconds), then selects HomeDash after a two-second quiet
handover that first revokes the old listener. Recovery requires ten
seconds of stable online state and no active HomeDash conversation; an expired
HomeDash conversation heartbeat prevents a crashed display from blocking handback.
HomeDash uses Johan2's last reported pipeline, or HA's preferred pipeline if its
configuration is blank. This shares the assistant configuration, not conversation
history between devices. Sendspin remains independent of voice availability.

Deploy the HA package and updated HomeDash proxy first, then flash both firmware
builds. Verify power loss, recovery during a HomeDash reply, HA/proxy reconnects,
and wake recognition on hardware. Compilation and host tests do not establish
physical microphone quality or end-to-end failover.
