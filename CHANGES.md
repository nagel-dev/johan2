# Changes

## 2026-12-13 (microphone diagnostics build default)

- Explicitly disable the temporary microphone recording server in the shared
  build defaults. Existing local configurations must have
  `JOHAN2_MIC_DIAGNOSTICS` disabled separately.

## 2026-12-13 (capture and recovery fixes)

- Reset timed-out microphone recordings and clear partial audio before the
  next request. Recording still requires an active listener.
- Cancel the Assist command when its start cue cannot play. An end-cue
  failure still allows the spoken reply to play.
- Allow Home Assistant to retry restoring the light scene after an automatic
  restore fails. Return a validation error for calendar date ranges that
  overflow the exclusive end date.
- Preserve unrelated `sdkconfig.local` settings when importing HomeDash Wi-Fi.
  Repair the host audio-output test fixture and cover the failure paths.
- Validation: 27 host test files passed. The ESP-IDF 6.0.1 firmware built via
  `./scripts/idf.sh build`. No firmware was flashed or verified on hardware.

## 2026-12-02 (wake-word confirmation pause)

- Split the toggle confirmation into “Spraakbediening. Aan.” /
  “Spraakbediening. Uit.” so TTS inserts a sentence pause before the status.
  Prepared in the HA package only; no live reload or HA restart performed.
  Exact pause and pronunciation remain to be checked with the configured TTS.

## 2026-12-02 (pause unused microphone capture)

- Stop microphone I2S clocks and capture/DSP when passive wake listening is off
  and neither manual Assist/follow-up/stop listening nor an armed, unexpired
  intercom stream needs input. Keep music and HA connectivity active. Respect
  restored HA controls and voice ownership for passive listening.
- Resume automatically on demand, discard queued microphone/reference audio,
  reset partial AEC frames and playback history, and clear filter/denoiser
  history. Skip TX reference ISR copies while capture is paused. This does not
  add deep sleep or Wi-Fi power saving. Diagnostics require an active listener.
- Validation: ESP-IDF 6.0.1 build through `./scripts/idf.sh build` passes. Host
  tests cover capture transitions with AEC/denoising on and off, intercom hold
  expiry, Assist demand/ownership, AEC history reset, denoiser reset and existing
  Assist handoffs.
- Deployment: flashed via `./scripts/idf.sh` over USB; image hashes verified and
  HA reauthenticated. Serial logs confirm capture pauses with wake word off,
  resumes when enabled, and resumes into STT for a manual start while off;
  cancelling the manual session pauses capture again. Restored the original
  wake-word setting (on). Initial test ran during startup; repeated after startup
  and passed. Audible recognition/playback and power draw remain unverified.
  No HA restart or automation reload; the revised spoken pause is still pending.

## 2026-12-02 (music-only LEDs)

- Remove microphone-driven idle colours and the white microphone overlay during
  music, including the capture task's LED-only RMS, noise calibration and band
  analysis. Keep the existing music effect and UDP colour mirror; turn the LED
  off when music is inactive. Microphone capture, Assist and intercom remain
  active as before; this change does not implement standby.
- Validation: ESP-IDF 6.0.1 build through `./scripts/idf.sh build`, music-light
  host tests and whitespace checks pass. The additional audio-output host test
  fails because its fixture lacks existing intercom declarations; its extracted
  production methods are identical to HEAD.
- Deployment: flashed over USB with `./scripts/idf.sh`; flash hashes verified
  and the device reset. Physical LED behavior and playback remain unverified.

## 2026-12-01 (active-player volume control)

- Route the RODRET volume ramp through `input_select.voice_device`, controlling
  Johan2's media player or HomeDash's music-volume helper with their respective
  two- and five-point steps; cancel a ramp when the selected owner changes.
  Update the setup instructions to document the active-player behavior.

## 2026-12-01 (kitchen light LED mirror)

- At the user's refinement, supersede the 8 Hz brightness sampler with
  event-driven accent pulses from rising LED-envelope peaks. Track a recent
  adaptive average and require a positive onset plus 220 ms separation; steady
  sound/silence cannot produce a free-running blink. Detect from the existing
  RGB stream, so exact PCM beat alignment is not guaranteed. Add persistent
  `input_number.johan2_light_pulse_ms` (80–500 ms), applied immediately through
  state-change events, including to a pulse already in progress. Component
  0.2.0 serializes pulse-edge calls and retains timeout/scene restoration.
  Nine host checks cover tempo changes, constant sound/noise, source filtering,
  pulse edges, live duration changes without a new worker, slow calls and
  failure/stale restoration. A five-second live LED sample contains detected
  variable-spaced accents; physical rhythm remains to be judged by the user.
- **Deployment:** Installed 0.2.0 and its persistent pulse-duration helper,
  restarted Core once to load the new code, restored the previously active
  effect, and verified live 160→80→160 ms changes with the switch staying on.
  Added the slider to the actual storage-mode dashboard through the admin UI,
  preserving other controls. Observed the user change the slider afterwards;
  leave that selected value intact. Subsequent pulse-duration adjustments
  require no restart. Precise perceived beat alignment remains unverified.

- Increase the kitchen effect from at most 4 to at most 8 updates/second at
  the user's request. Include service-call duration in the 125 ms period,
  retaining serialized calls and only the latest brightness so slow Zigbee
  operations cannot build a queue. Bump the HA component to 0.1.1. Six host
  checks pass, including simulated 60/180 ms lamp calls, rate bounds and no
  overlap; Python syntax and whitespace checks pass. No firmware changes.

- **Live verification:** User applied the seven targeted router rules and one
  HomeDash reservation. Before/after exports contain exactly those eight added
  commands and no removals. Johan2 UDP/8768 counters increase; a two-second
  real-stream switch test changed both kitchen bulbs from brightness 254 to 80,
  then restored both to 254 and 2702 K, with the switch left off. This verifies
  reported lamp state and restoration, not perceptual timing or beat accuracy.
  HomeDash selected Thuis-IoT, received .40.117 and reconnected/authenticated
  through the NAS proxy. Existing Wi-Fi networks remain stored; strongest-known
  selection still applies. Router Safe Mode commitment remains a user step.

- Add an optional HA switch, `Johan2 lichteffect`, consuming forwarded Johan2
  RGB datagrams and mirroring their peak-channel brightness onto the kitchen
  light group. Snapshot individual bulbs before enabling, restore on disable,
  graceful shutdown or five seconds without packets, and start disabled.
  Accept only the configured proxy source; keep only the latest colour and
  serialize light calls at no more than 4 Hz for Zigbee. The installed IKEA
  white-spectrum spots cannot mirror RGB colours. No firmware changes or flash.
- Four asynchronous host checks pass for source/length filtering, missing or
  stale packets, latest-only rate limiting, individual-bulb snapshot/restore,
  rapid disable/re-enable and service-failure restoration. Proxy forwarding
  syntax, default-off and valid-packet checks pass. Installed integration and
  dashboard switch; HA's configuration check passed. A first load exposed
  missing short-hostname DNS inside HA; use the verified NAS reservation as
  the receiver's source allowlist. After the corrected configuration check and
  Core restart, confirmed `switch.johan2_lichteffect` loaded and off, and the
  existing HomeDash proxy authenticated/subscribed to HA again. The router currently blocks Johan2's
  NAS UDP/8768 and TCP/8767 traffic; prepared and RouterOS-parsed minimal
  exceptions with rollback in MikroTik's `changes/homedash-iot/`. Physical
  response speed and live LED following await that administrator-applied change.
- Confirmed the USB-connected device is HomeDash, MAC 58:E6:C5:D4:75:B8, and
  added Thuis-IoT to its existing known networks from ignored local credentials
  without printing them or erasing old networks. No firmware/flash needed.
  HomeDash still chooses the strongest known SSID on boot. Prepared a .40.117
  reservation and restricted HA/NAS access; router read-only guards pass,
  snapshot saved, router configuration not changed.

## 2026-11-30 (wake-word toggle)

- Change the spoken toggle confirmations to “Spraakbediening aan/uit” at the
  user's request. Checked both rendered templates, deployed the package and
  confirmed the automation loaded after HA Core restart. This only changes
  Home Assistant text; firmware is unchanged.
- Add a persistent `input_boolean.johan2_wake_word` switch and a RODRET
  bottom-button double press (within 500 ms), with spoken Dutch on/off
  confirmation through the existing direct announcement path. Keep immediate
  single-press start/cancel and long-press volume actions.
- Firmware cancels only the passive wake pipeline when disabled and waits for
  HA's restored control snapshot after startup/reconnect. Explicit commands,
  follow-ups, replies and their stop listener remain available. Older packages
  without the helper retain prior behavior; an unavailable/removed configured
  helper pauses passive listening. Intercom remains retained and disabled.
- Add the matching switch to HomeDash's Lovelace Johan2 tab, preserving its
  deployed label customization. Firmware protocol and actual Assist scheduler
  tests pass with address/undefined sanitizers, including paused manual starts,
  passive cancellation/resume and reconnect gating; playback regressions and
  HA package/dashboard YAML checks pass. `./scripts/idf.sh build` passes with
  ESP-IDF 6.0.1. App-only flash completed with the written image hash verified;
  NVS, bootloader and partition table were preserved. HA's full configuration
  check passed before restarting Core to load the package. Confirmed both
  wake-word automations loaded/enabled, initialized the persistent switch to
  on, and verified the volume automation remained on and intercom remained
  off. The final build also preserves standalone behavior by applying voice
  ownership cancellation only when HomeDash synchronization is configured.
  After the final app-only flash/hash verification, confirmed Sendspin and the
  voice heartbeat reconnected. Observed the RODRET double-press automation fire
  at 09:44 local time, change the helper to off, and trigger confirmation with
  Assist moving from speaking to idle. Preserved that selected off state.
  Audible confirmation and wake-word/manual-command recognition still need
  user verification.

## 2026-11-29 (RODRET volume control)

- Replace the IKEA RODRET intercom hold mapping with up/down music-volume
  control for `media_player.johan2_aux_2`: two percentage points every 300 ms,
  stopping on release, at 0/100%, or after 50 steps if release is missed.
  Preserve the separate short-press Assist actions.
- Retain the intercom firmware, helper and automation implementation, with
  the old automation disabled at startup and guarded by a false condition.
  Disarm the deployed intercom helper and stop its old automation actions.
- Local YAML/template checks cover both directions, volume limits, bounded
  ramps and release cancellation structure. Home Assistant's full configuration
  check passed. Deployed both packages using the existing HomeDash SSH settings
  (port 31), with the previous intercom package backed up on HA. Restarted HA
  Core and confirmed the volume automation is on, the intercom automation is
  off, and its helper is off. No firmware changes or flash were needed.
  Physical button and audible volume behavior remain unverified.

## 2026-11-29 (automatic connection and command endpoint)

- Document the existing outbound Sendspin connection for networks without mDNS
  discovery. Keep the server URL, Wi-Fi, pairing and HA credentials in ignored
  local configuration. The installed device connects to Music Assistant on
  TCP/8927; its inbound discovery path and existing players were preserved.
- Allow 16 lwIP sockets by default for concurrent Assist, Sendspin and reply
  downloads. Existing saved configurations must set this explicitly. Corrected
  the installed device's local reply-player setting separately; no installation-
  specific entity ID is committed as a default.
- Add the default-off `JOHAN2_COMMAND_ENDPOINT` trial: after HA reports speech
  start, finish command audio after 20 consecutive 100 ms RMS windows strictly
  below half the highest command-window RMS. Preserve the HA subscription for
  transcript, intent and TTS. Exclude wake-tail/cue audio and separate stop
  capture; reset the detector per run and use existing transport recovery.
- Sanitized host endpoint, protocol, handoff, cue and playback tests and the
  ESP-IDF 6.0.1 build passed. With separate permission, flashed only the app on
  the device and verified its hash without erasing NVS. HA and Music Assistant
  reconnected. The user reports the soft-TV trial works; the bounded passive
  log did not capture the spoken command or a local endpoint event, so the
  precise live two-second trigger remains unconfirmed. This is endpoint
  detection, not television-speech removal.
- At the user's request, enabled `JOHAN2_COMMAND_ENDPOINT` in the ignored local
  `sdkconfig`. The firmware build and focused command-endpoint test pass; this
  version ends command audio after two seconds below half the peak 100 ms RMS
  window. Physical behavior still needs a listening test.

## 2026-11-29 (Johan2 intercom)

- Upgrade the pinned Sendspin library to v0.9.5 and persist the encrypted device
  identity and pairing in NVS. Add an optional paired Sendspin microphone
  source using the existing Assist PCM, gated by a fresh Home Assistant hold,
  the server’s capture state and a local time limit.
- Home Assistant package deployment and RODRET push-to-talk on the Mac player
  remain pending. The unfinished local package is not included in this commit.
  Keep existing Assist button automations separate.
- Host protocol regression tests and the ESP-IDF build passed. Flashed only
  the application partition on Johan2, verified the image hash and confirmed
  the device rejoined Thuis-IoT. Home Assistant sees the paired player as
  `media_player.johan2_aux_2` with the Sendspin Source listed. Installing the
  HA package and testing RODRET and playback on the Mac are pending.
- Restored `ha/packages/johan2_intercom.yaml` from the deployed HA package and
  delayed `media_stop` by 3 s after release, so the AirPlay buffer drains and
  the end of a message is played. Music Assistant's AirPlay stream to the Mac
  failed with `RTSP/1.0 403` until the Mac's AirPlay password was turned off;
  it now connects. Audible Johan2 microphone audio on the Mac is still
  unverified.
- The user heard the intercom on the Mac but found it quiet. Added
  `JOHAN2_INTERCOM_GAIN` (default 3×, clipped), applied only to the Sendspin
  intercom copy so Assist and wake-word levels stay unchanged. Host audio-mix
  test and ESP-IDF build passed. Flashed only the application partition (hash
  verified); Johan2 rejoined Music Assistant over encrypted Sendspin and HA
  authenticated. Louder playback on the Mac awaits the user's listening test.
- That flash broke the intercom. This checkout's ignored `sdkconfig` lacked the
  Sendspin pairing code and the Thuis-IoT Wi-Fi settings used by the earlier
  build, so the firmware omitted the source role and Music Assistant could not
  resolve the source (`audio_source is not a supported media_type`). Copied
  those settings into the ignored local config, rebuilt and app-flashed again
  (hash verified). Johan2 reconnects with its long-term pairing and Music
  Assistant resolves `Sendspin Source (Johan2 AUX)` again. The user confirmed
  RODRET push-to-talk works on the Mac at an acceptable volume (gain 3×).

## 2026-11-27 (Wi-Fi configuration deployment)

- Rebuilt with the updated Wi-Fi settings from ignored local `sdkconfig` and flashed the connected ESP32-S3 over USB. All three written image hashes verified; no credentials were recorded in tracked files.
- A filtered 40-second serial observation confirmed a Wi-Fi connection, with no disconnect or panic observed. Physical playback has not been verified.

## 2026-11-01 (quieter microphone LED)

- Bound idle microphone band levels by the overall activity above the ambient-noise threshold, so isolated frequency peaks cannot light the LED when the overall sound is below that threshold. Microphone and Assist audio are unchanged; physical LED behaviour still needs verification.
- Built and flashed to the ESP32-S3 over USB; the written image hashes were verified. Physical LED behaviour has not yet been confirmed.

## 2026-11-01 (README cleanup)

- Shorten historical implementation and measurement details in the README, retain current setup and diagnostic guidance, and correct volume, cancellation and speech-logging descriptions. Historical results remain in this log.

## 2026-11-01 (shared HA service requests)

- Share the common HA service-call envelope and serialization for state, announcement status, heartbeat, Wi-Fi, diagnostics, pipeline and media playback. Preserve per-request IDs, payloads and error handling.
- Seven representative service messages match the previous version byte for byte; sanitized protocol, announcement, metrics and Assist tests and the ESP-IDF build pass. Not flashed; physical behavior is unverified.

## 2026-11-01 (shared background speech gate)

- Share the readiness check for queued local announcements and startup speech, retaining their separate authentication, priority and deadline rules.
- The ESP-IDF build and sanitized Assist handoff/playback tests passed, including combinations of the shared gates and startup-specific conditions. Not flashed; physical playback remains unverified for this change.

## 2026-11-01 (existing audio output assessment)

- Use the existing `AudioOutput` as the design baseline; consider a renderer only if integration and hardware tests show that the required timing or completion contract cannot be achieved otherwise. The existing DMA counter can include hardware silence, and the previous source-frame-only attempt prevented music startup.
- Built and flashed the typed-playback firmware over USB with verified hashes. A filtered serial capture observed HA authentication and the startup speech playback result; USB opening may reset this board. The user confirmed that the start cue, spoken reply, announcement and cancellation during playback all work. This is a qualitative check, not a timing or reliability measurement.

## 2026-11-01 (host sanitizer toolchain)

- Install Apple Command Line Tools 26.6 locally and document selecting them per shell, without changing the system-wide Xcode selection. Their AddressSanitizer starts successfully on this macOS 26 host and detects a test heap overflow; the selected older Xcode runtime crashes before `main`. Enable address/undefined sanitizers for the playback-job harness as well.
- All seven Python host harnesses passed with both sanitizers under the new toolchain.

## 2026-11-01 (typed playback job)

- Use one typed Assist playback job for replies, announcements, startup speech and cues, with a shared start and completion path. Preserve cue scheduling, cancellation, fallback and pending-request deadlines.
- ESP-IDF build and host playback, handoff, protocol, cue and TTS checks passed. The handoff and TTS harnesses ran without sanitizers because the local sanitizer runtime terminates with SIGILL. Physical playback has not been verified.

## 2026-11-01 (signal-processing design alignment)

- Align the design with the removed Bose measurement, current music attenuation and startup speech. Documentation only.

## 2026-11-01 (shorter startup speech)

- Shorten the spoken startup example to “Johan is gestart.”

## 2026-11-01 (quieter music)

- Reduce Sendspin music to one quarter of its previous digital amplitude at every player volume, including while ducked. Direct speech and cues keep their existing gain.
- Build and audio mixing/output tests passed; flashed via USB with verified hashes. Actual listening level remains to be checked.

## 2026-11-01 (startup speech and Bose cleanup)

- Request a short spoken volume example once after startup, using the configured HA Assist pipeline and the same local playback and gain as direct replies and local announcements. Wait for other speech to finish; skip the example if generation or playback fails. Playback depends on HA availability.
- Remove the Bose test tones, measurement endpoint, browser comparison, HA package and related tests. Discard the unfinished automatic output compensation. The normal command-start cue remains unchanged.
- In live HA, the package was renamed to `johan2_bose.yaml.bak`, the configuration checked, and input texts, scripts and templates reloaded. Some Bose entity states remained as unavailable restored entries; REST command reload reported an error.
- **Validation** ESP-IDF build and host Assist protocol, handoff, announcement, audio output and TTS tests pass. Host fixture tests ran without sanitizers because the local sanitizer runtime terminates with SIGILL. Flashed via USB with verified hashes after one connection retry; physical playback has not yet been confirmed.


## 2026-11-01 (mandatory command-start cue)

- **Firmware** Always request one start cue after wake detection, remote start and each follow-up. Initialize local cue playback even when direct TTS and the end cue are disabled. The existing `JOHAN2_LISTENING_CUE` option and HA helper now control only the end cue. If playback remains busy beyond the start-cue deadline, cancel the command instead of continuing silently.
- **Design** Describe the start cue as a fixed, non-configurable part of command startup throughout `ONTWERP_SIGNAALVERWERKING.md`, including readiness, failure handling and acceptance checks.
- **Validation** Assist handoff checks pass with the end cue compiled on/off and the HA helper on/off, covering wake/remote/follow-up starts, deduplication and busy-playback cancellation. Assist protocol, announcement protocol and listening-cue host checks pass; the handoff harness ran without sanitizers because this host's sanitizer runtime also crashes on an empty program. `./scripts/idf.sh build` passes with ESP-IDF 6.0.1. No flash or physical playback verification performed.

## 2026-11-01 (signal-processing design)

- **Design** Add and condense `ONTWERP_SIGNAALVERWERKING.md` around the voice controller, capture and output contracts, AEC limits, implementation order and acceptance checks.
- **Implementation gates** Require a prototype against Sendspin's actual progress accounting, an internal-RAM/CPU budget check, and physical wake/VAD tests before replacing existing paths. Documentation only; firmware, local configuration and managed components are unchanged. No new build, flash or physical validation is claimed.

## 2026-10-31 (no retry after silence)

- Treat HA's `stt-no-text-recognized` as the end of listening rather than an unclear command, so silence does not immediately trigger another listening cue. Keep one retry for recognized but unclear commands and preserve the listening-end cue.
- **Deployment** Built and flashed the firmware with verified write hashes; Johan2 is reachable after restart. The silence and normal-command paths still need a physical listening check.

## 2026-10-31 (wake-word transport investigation)

- Live diagnostics showed repeated Assist transport failures and rising microphone queue-drop counters while music was playing. In a short comparison after a USB-monitor reset, a 40-second music-off window had no additional Assist restarts or queue drops; a 40-second music-on window had five additional restarts and four additional queue drops. The filtered serial output included a microphone WebSocket write returning 0 of 513 bytes. This establishes a music-associated transport problem, not its underlying cause; no firmware fix has been applied.
- A further four-minute music-on USB observation after another monitor-induced reset had no Assist restarts or Assist queue drops, though some microphone blocks exceeded their 32 ms processing budget. At a separate point, 60 pings had no packet loss, but that does not rule out intermittent TCP stalls. The failure is intermittent; neither microphone workload, Wi-Fi nor HA can yet be identified as the underlying cause.
- With user permission, built and flashed a temporary AEC-off comparison, then rebuilt and flashed the original AEC-on configuration with its 25 ms delay restored. In four music-on minutes with AEC off, Assist restarts and queue drops did not increase; a previous four-minute AEC-on observation also had no such increases. Internal free heap during the AEC-off observation was roughly 59–113 KB versus roughly 19 KB in the earlier AEC-on observation, but this comparison does not establish that heap pressure causes the intermittent transport stalls. The restored device responds on its Bose page; wake-word recognition was not physically checked in either variant.

## 2026-10-31 (family calendar search)

- Add a read-only Assist script for `calendar.family`, with case-insensitive title search, an inclusive date range and a default of 12 months. Return only titles and start/end times; surface invalid dates and calendar errors. A cloud conversation agent receives matching results when the script is exposed.
- **Deployment** Installed the package, checked the HA configuration, reloaded scripts and verified the search and error responses without disclosing real events. The user enabled Assist access. An actual voice query and the AI agent's use of the tool remain to be checked.

## 2026-10-31 (quieter music)

- Halve Sendspin audio again relative to the existing DAC attenuation, leaving direct Assist speech, local cues, and the Bose test tone unchanged. Music remains ducked during direct speech; fallback Assist replies sent through Music Assistant are also quieter because they share the Sendspin audio stream.
- **Deployment** Built and flashed the firmware with verified write hashes; Johan2 is reachable after restart. The resulting audible levels still need a listening check.

## 2026-10-31 (half-level DAC output)

- At the user's request, halve the complete Johan2 DAC signal: Sendspin music, direct replies, cues and Bose test tones, including music/speech mixes. Keep the final mixed peak within half digital full scale. The existing player and reply-volume controls remain in effect before this attenuation; the acoustic loudness is not guaranteed to be safe.
- The Bose test now peaks at 128/32768 at the DAC. Its measurement still normalizes using the actual DAC reference, but physical reliability and repeatability at the lower probe level remain to be checked.
- **Deployment** Built and flashed the firmware with verified write hashes; Johan2 is reachable after restart. The user has not yet confirmed the resulting audible levels.

## 2026-10-31 (Bose target at 50%)

- Change the Home Assistant Bose comparison target to 50% of the measured maximum, with 45–55% reported as `goed`. Previously saved measurements are reclassified using their numeric value; the maximum reference is retained. This is only an indication, not a volume limit.
- **Deployment** Installed the HA package and reloaded its script without restarting HA. The current saved result is already classified correctly under the new thresholds. HA refused template reload with the configured account, so the template that automatically reclassifies an older saved result will load at the next HA restart; new measurements already use the new thresholds.

## 2026-10-31 (quieter local replies and cues)

- At the user's request, lower the local ignored `CONFIG_JOHAN2_TTS_VOLUME` from 70% to 20% for direct Assist replies and listening cues with the Bose at its chosen level. The repository default is unchanged. The fixed Bose test signal bypasses this setting.
- **Deployment** Built and flashed the local configuration with verified write hashes; Johan2 is reachable after restart. The resulting audible reply and cue levels still need the user's listening check.

## 2026-10-31 (Sendspin-independent Bose probe)

- Use a fixed test signal peaking at 256/32768 of digital full scale, bypassing player volume/mute and the direct-reply gain. The local probe can run without an active Sendspin stream, including when its player is muted or at zero; it still mutes music during the test and rejects busy voice playback. The Bose's own volume controls the audible loudness.
- Existing HA and browser references are normalized against the actual DAC signal; their storage is unchanged. Repeatability at the narrow 75–85% threshold still requires physical verification.
- **Deployment** Built and flashed the firmware with verified write hashes; the updated Bose page is reachable after restart. Host checks covered muted, zero and full player volume, the fixed output level, playback cancellation and busy handling. No new physical playback or measurement was initiated as part of this deployment.

## 2026-10-31 (manual Bose check in Home Assistant)

- Add an optional HA package with manual maximum calibration and measurement buttons, a persistent numeric reference, and last-measured percentage/status entities. Compare matching valid bass bands against maximum, with 75–85% classified as `goed`; failed measurements hide the numeric value. No schedule is enabled, but the measurement script can be called by an HA automation later.
- The percentage is relative acoustic amplitude, not the physical knob position. The result is a timestamped snapshot, and the previous physical repeatability observation still needs follow-up before the narrow thresholds can be trusted. HA installation/configuration and physical verification are separate from source changes.
- **Deployment** At the user's request, flashed the working-tree firmware to Johan2 with write hashes verified and confirmed its Bose page is reachable. Installed only the new HA package and its local URL, checked the HA configuration and restarted HA. The two buttons and sensors loaded; a no-reference check returned `geen referentie` without playing tones. Maximum calibration, actual measurement, acoustic repeatability and physical playback remain unverified.

## 2026-10-31 (microphone-based Bose level measurement)

- **Feature** Add the on-demand `/bose` measurement page and `POST /bose/measure` numeric endpoint to the existing optional microphone diagnostics server. A bounded, click-smoothed three-tone bass probe (93.75/156.25/218.75 Hz) shares the existing TTS task/output buffer. The Assist owner cancels wake monitoring, mutes music for the approximately eight-second measurement, rejects busy/muted/zero-volume requests, handles cancellation/transport loss and bounds playback, then rearms normally. No new task, ISR work, persistent device calibration or continuous microphone DSP; reuse and erase the existing capture buffer.
- **Measurement** Analyze raw microphone versus actual DAC reference using averaged cross spectra, reference purity/strength and coherence. Require at least two reliable bass bands, reject ADC clipping and queue losses, and retain per-band gains for comparison. The page stores a numeric reference in browser storage and compares matching bands to compensate digital source-level changes. This is relative low-frequency acoustic gain, not Bose-knob percent or calibrated SPL; speaker/microphone placement and room modes still matter. The requested low-frequency method does not make placement irrelevant. Custom-header POST blocks simple cross-origin requests; the existing diagnostics remain LAN-only and unauthenticated.
- **Hardware-driven correction** The first flashed version and Chrome page completed real measurements and stored a reference, but an unchanged-setting repeat differed by 2.1 dB, confirmed by the user. Two numeric repeats differed by approximately 1.4 dB. This is not accepted as evidence of a Bose-knob change. Replace repeated phase reversals with steady tones, exclude 320 ms onset/decay intervals and subtract stationary complex background estimated during silent intervals. Version browser references so older calibration is not mixed with the revised procedure. Added synthetic tests for interfering tones exactly at the measurement frequencies and differing capture offsets; all pass. Improved physical repeatability remains to be checked.
- **Validation** Sanitized synthetic signal checks passed across source amplitudes, acoustic gain changes and delays, including unrelated hum/noise, silence and clipping rejection. Host checks using actual scheduler/playback branches passed busy/mute/zero-volume rejection, failed start/write/drain, cancellation, timeout and completion. Existing wake handoff, Assist protocol, listening-cue, TTS cleanup and TLS checks passed. Embedded page JavaScript parses successfully. `./scripts/idf.sh build` passed with ESP-IDF 6.0.1 (application 0x1f29d0 bytes); analysis yields periodically to protect microphone scheduling. Hardware verification pending.

## 2026-10-31 (music-on tests with changing Bose/player volume)

- **Requirement / design check** The Bose/AUX volume and digital player volume can both vary during normal use. Source inspection confirms that the AEC reference is taken from actual DAC DMA output after digital volume/mute/mixing, and that normal volume changes retain the AEC instance. The external Bose gain is not directly measured by firmware. Document separate speaker/player changes, immediate and settled wake attempts, and different gain distributions at similar room loudness; the 25 ms reference setting aligns time rather than prescribing a fixed speaker volume. No firmware/settings change, build, flash or USB reset in this investigation.
- **User trials** With music at the initial digital 6% setting, the user reported 2/3 wake attempts and confirmed that the missed attempt had no start cue. After increasing only the Bose volume, the user reported "werkt". After reducing Bose volume and increasing the digital player to approximately the same perceived loudness, the user reported "jawel"; the HA monitor recorded digital 30% during this latter test. Exact Bose levels, attempt counts for the latter responses, first-attempt adaptation time and long-run recognition/false-positive rates were not independently established. These are qualitative physical checks, not a controlled comparison using identical music segments.
- **Music-only measurement** At the initial setting, a user-requested quiet 15-second four-channel capture completed in 14.987 s with zero clipped Assist samples, read errors, reference/microphone queue drops or reference gaps; AEC processed 467 frames with three missing reference samples (two of 468 complete WAV frames were unchanged bypass). Input/output analysis through the same 180 Hz microphone high-pass and four-sample averaging measured approximately 11–16 dB attenuation across consecutive three-second windows. No spontaneous listening transition was observed in this quiet capture. An earlier capture overlapped ongoing replies and playback/volume transitions and is not treated as a music-only comparison. Captures and numeric analysis remain ignored under `build/aec-music-only-20261031/` and `build/aec-music-normal-20261031/`.
- **Remaining reliability evidence** The music-only capture reported maximum processing time 83.113 ms and block interval 83.9 ms despite zero measured queue drops. Across the read-only HA observation, microphone workload overruns increased from 218 to 1234, Assist restarts from five to seven, Wi-Fi disconnects remained two and Assist microphone queue drops remained zero. The reply fallback also temporarily selected digital 20% before restoring the prior music setting (including 6% and 30%). Later listening/retry transitions cannot be classified as user attempts or false wakes from state data alone. No claim of fully reliable recognition across volumes; the initial missed wake, processing overruns and transport restarts remain unresolved observations. State/volume-only trace, excluding credentials, transcripts and audio: ignored `build/music-on-voice-validation.jsonl`.

## 2026-10-31 (wake/listening reliability, music-off baseline)

- **Finding** With the user's music-off test, HA state history showed a first capture lasting 1.884 seconds, an immediate automatic retry, then a successful question/reply. The user heard "start–stop–start" and could speak after the second start. The fresh-boot I2S, microphone queue/overrun, Wi-Fi disconnect and Assist restart counters were zero. This identifies the automatic retry sequence, not the exact acoustic/VAD cause. HA currently selects Cloud STT and Hey Jarvis. Initially HomeDash owned voice while Johan2 was powered off; ownership returned to Johan2 after the user powered it on. No HA settings or permissions changed.
- **Change** `main/assist_client.cpp/.h`, `main/listening_cue.h` — retire the wake subscription immediately after detection and start a fresh STT subscription in the same conversation while the existing wake-tail/cue microphone gate is closed. Preserve one start cue across the handoff, keep music muted during startup, preserve wake-to-reply timing, ignore retired-run events, and clear handoff state on cancellation/disconnect/failure. This isolates command capture from the wake run's buffered audio and warmed server VAD; it is a targeted correction, not yet a verified acoustic fix.
- **Baseline** `main/Kconfig.projbuild`, `README.md` — default the optional local wake VAD gate off, and disable it in ignored local `sdkconfig`, so quiet wake words reach the server without an additional local rejection threshold. Continuous 16 kHz mono PCM uses about 32 kB/s before transport overhead. Fixed microphone gain, high-pass/profile suppression and AEC settings are unchanged; music-on recognition and false-positive rates remain unmeasured.
- **Validation** Sanitized Assist protocol, listening-cue and announcement protocol host checks passed, including stale wake-run VAD/STT/error/end events and single-cue rebinding to a fresh command run. `tests/assist_handoff_test.py` also compiles and exercises the actual client branches with cues on/off, cancellation before/after subscription rotation, duplicate STT starts, preserved wake timing and queued announcements; all pass with address/undefined-behaviour sanitizers. `./scripts/idf.sh build` passed with ESP-IDF 6.0.1; generated settings retain the specified GPIOs and microphone calibration and disable wake VAD. Physical validation pending. Previous image retained in ignored `build/listening-reliability-baseline-20261031/`.
- **Deployment** Flashed through `./scripts/idf.sh -p /dev/cu.usbmodem14301 flash`; write hashes verified and the board reset successfully. USB boot reports ELF hash prefix `6968639ad`. Physical command listening/reply verification pending; filtered event output is retained in ignored `build/listening-reliability-validation.log`, without transcript text or recordings.
- **Hardware observation / limitation** The three-minute filtered USB window confirmed HA authentication, voice ownership and wake monitoring, but captured no spoken wake/command attempt. At 92.8 seconds it recorded a transport-failure restart and automatic reconnection/authentication by 96.9 seconds. At 175 seconds HA reported one Assist restart, two Wi-Fi disconnects, six microphone workload overruns, zero I2S errors and zero Assist microphone queue drops (RSSI -47 dBm). These cumulative startup observations do not establish sustained reliability or the cause of the transport interruption. Improved music-off recognition, removal of the audible start/end/start sequence and false-positive rates remain for the user to verify.
- **Music-off retry** On a subsequent USB capture of the same firmware (`6968639ad`), the user reported "gaat nu goed". At device uptime 27.861 s, wake detection was followed by fresh STT at 27.941 s, exactly one start cue at 28.471 s, VAD speech at 30.221 s, one end cue at 31.791 s and recognized-command/intent/TTS events. No automatic unclear-command retry occurred during that attempt. This physically verifies one successful wake/command capture without the prior start/end/start sequence; it does not establish recognition or false-positive rates. Direct reply playback logged failure 42 ms after audio readiness, but the user subsequently confirmed hearing the spoken time. This verifies the audible end-to-end reply for this attempt; fallback through the configured Music Assistant player is consistent with the log, but the exact playback route was not traced and the direct-route failure remains unexplained. The capture also recorded startup Wi-Fi failures 202/205 before connecting at about ten seconds; no credentials, transcripts or audio were retained. Filtered trace: ignored `build/listening-reliability-retry.log`.

## 2026-10-29 (Spotify Soloist playback stops near track end)

- **Finding** `Music Assistant` (upstream) — Spotify Soloist on Music Assistant 2.10.8 can incorrectly stop the player queue a few seconds before the end of a track, leaving the next track unplayed, including over Sendspin. The cause is the pause handling introduced by [#7117](https://github.com/music-assistant/server/pull/7117): Soloist's transient end-of-track `paused` event was treated as an external pause. The upstream fix, [PR #7244](https://github.com/music-assistant/server/pull/7244) (related [support issue #6860](https://github.com/music-assistant/support/issues/6860)), was merged on 2026-10-27 and included in 2.11.0.dev2026102804; inclusion in stable 2.10.9 is not yet confirmed. Johan2 is working on MA 2.10.6 and should remain there until a stable release with the fix is verified. This is a Music Assistant regression, not an established Johan2/Sendspin firmware fault. Documentation only; no firmware, HA configuration, build, deployment or playback test performed.

## 2026-10-27 (three-pin plug relocation)

- **Deployment** Flashed the revised mapping through `./scripts/idf.sh -p /dev/cu.usbmodem5C4C2137161 flash`. Bootloader, partition table and application write hashes verified; the flasher reset the board successfully. Physical microphone capture and AUX playback remain unverified.
- **Hardware / firmware** Preserve the existing signal order in both three-pin plugs while moving them to consecutive pins on header J1: AUX DIN/BCK/LRCK → GPIO7/6/5 and microphone WS/SCK/SD → GPIO8/18/17. Update the DAC data default, microphone clock assignments and ignored local `sdkconfig`, and document plug orientation from USB toward the antenna. GPIO15/16 separate the plugs; GPIO48 remains available for the RGB LED and GPIO35–37 remain reserved for octal PSRAM. `./scripts/idf.sh build` passed with ESP-IDF 6.0.1; generated configuration confirms DAC BCLK6/LRCK5/DOUT7 and LED48. Physical microphone capture and AUX playback remain unverified.

## 2026-10-25 (review: TLS certificate trust)

- **Fix** `main/assist_client.cpp`, `main/tts_player.cpp`, `sdkconfig.defaults`, `tests/tls_config_test.py`, `tests/tts_player_test.py`, `README.md` — attach ESP-IDF's full certificate bundle to the HA WebSocket, direct TTS HTTP client and HomeDash HTTP posts, so that trusted WSS/HTTPS endpoints and HTTPS audio redirects can establish TLS without disabling certificate or hostname checks. Make bundle defaults explicit and document private-CA requirements; preserve plaintext endpoint support and existing certificate-date configuration. Sanitized host checks verify all three actual client configuration blocks and request cleanup; the ESP-IDF build passes. Live TLS connections and physical playback remain unverified.

## 2026-10-25 (review: TCP cancellation regression)

- **Test** `tests/tts_cancel_test.py` — use loopback TCP instead of Unix-domain sockets to match the device's HTTP transport and avoid an intermittent macOS Unix-socket shutdown/read failure. Retain blocked-read interruption, late connection, descriptor-lifetime and idle-cancellation coverage. Five consecutive sanitized runs passed across 500 connection lifecycles; no firmware change.

## 2026-10-25 (review: TTS initialization cleanup)

- **Fix** `main/tts_player.cpp`, `tests/tts_player_test.py`, `README.md` — free and clear the decoder output buffer when HTTP-client initialization fails, and explicitly log allocation failures while permitting the configured reply-player fallback before any audio plays, so that repeated failed requests cannot leak 8 KB each or unnecessarily suppress replies. Sanitized host checks alternate 1,000 failed initializations with successful requests and verify zero outstanding output allocations, plus allocation failure, fetch failure, unsupported audio and cancellation cleanup; the ESP-IDF build passes. Physical playback remains unverified.

## 2026-10-25 (review: TTS fetch cancellation)

- **Fix** `main/tts_player.cpp/.h`, `tests/tts_cancel_test.py`, `README.md` — interrupt established TTS header/body reads with socket shutdown when voice playback is cancelled, so that a stalled response does not hold the shared playback task and next voice command until the thirty-second read timeout. Publish and withdraw the socket under a task-context mutex using ESP-IDF's pre-close disconnect event to prevent descriptor-reuse races, including cancellation just before connection. Bound each transport connection to two seconds while retaining thirty seconds for connected synthesis reads; DNS remains network-stack controlled. Sanitized host checks cover blocked sockets, late publication, idle cancellation and descriptor reuse across 100 lifecycles; the ESP-IDF build passes. No flashing or physical barge-in validation.

## 2026-10-25 (review: partial announcement writes)

- **Fix** `main/audio_output.cpp/.h`, `tests/audio_output_test.py`, `README.md` — retain speech in the existing shared scratch buffer until I2S accepts it, top up retained tails without inserting gaps, and include them in direct fallback, drain deadlines and cancellation/reset cleanup, so that partial or zero-byte music writes cannot silently truncate announcements or acknowledge missing speech. Account for partial direct writes before propagating errors to avoid replaying their accepted prefix. Sanitized host checks exercise actual output methods across partial/zero writes, stream end, direct fallback, drain timeout, resets and music ducking; the ESP-IDF build passes. Physical listening remains unverified.

## 2026-10-25 (review: Wi-Fi reconnect race)

- **Fix** `main/network.cpp`, `tests/network_retry_test.py`, `README.md` — consume reconnect requests atomically only when a connection attempt is due, and never clear a disconnect request from a stale connected-state branch, so that an asynchronous disconnect cannot permanently stop Wi-Fi recovery. Preserve connection backoff and in-flight association attempts. The deterministic regression fails on the previous implementation; host interleaving/backoff checks and the ESP-IDF build pass. Physical Wi-Fi recovery remains unverified.

## 2026-10-25 (HA runtime diagnostics)

- **Feature** `main/runtime_metrics.h`, `main/assist_client.cpp/.h`, `main/assist_protocol.h`, `main/audio_output.cpp/.h`, `main/network.cpp`, `main/main.cpp`, `main/Kconfig.projbuild`, `tests/runtime_metrics_test.cpp`, `README.md` — optional `JOHAN2_DIAGNOSTICS` publishes typed snapshots over the existing authenticated HA connection immediately after authentication and every ten seconds, independently of HomeDash and voice ownership. Expose uptime/boot ID, internal heap headroom, main-loop/PCM age, stream/connectivity state and cumulative PCM gaps, I2S errors, Assist restarts, microphone queue drops/workload overruns and Wi-Fi disconnects. The canonical HA package validates payloads, exposes individual sensors and expires stale reports after thirty seconds. No new task, ISR work, NVS writes or managed-component edits. PCM gaps are observations, not internal Sendspin underrun/fill counters; deployment and physical validation remain pending.
- **Validation** Runtime metric boundary/classification and wire-protocol tests passed with address/undefined-behaviour sanitizers, along with the existing Assist and announcement protocol tests. All 13 focused canonical HA Wi-Fi/diagnostic template tests and two mocked deployment/YAML checks pass, covering typed payload rejection, missing/false/sentinel values, unchanged samples, startup, expiry, reboot and clock rollback. `./scripts/idf.sh build` passed with ESP-IDF 6.0.1 and diagnostics enabled in ignored local `sdkconfig`; both repositories pass whitespace checks. No live HA deployment, restart or firmware flash performed.

## 2026-10-25 (HomeDash unresponsive Music screen)

- **Finding** `HOMEDASH_FREEZE_INVESTIGATION.md` — HomeDash stopped receiving LED updates, showed stale "No master" and became touch-unresponsive while HA still selected the online Johan2 player. Passive USB diagnostics confirm watchdog starvation with `tcpip` repeatedly inside FreeRTOS `vListInsert`, called by `vTaskPlaceOnEventList`; the source of list corruption/misuse remains unknown. Retain filtered registers and distinguish this confirmed firmware hang from a normal ownership or proxy outage.
- **Recovery / limitation** The USB debugger unexpectedly ran its default memory-protection reset on attach, after initially halting in the same list loop. Reported this side effect, explicitly resumed the CPU and shut down the debugger. HomeDash reconnected, and the user confirmed touch works again. No HomeDash firmware/source or HA configuration change; this is recovery, not a verified root-cause fix. Post-reset backtraces are not evidence of the original hang.

## 2026-10-25 (HomeDash post memory cleanup)

- **Fix** `main/assist_client.cpp` — run HomeDash HTTP posting in a normally returning helper before the task deletes itself, so C++ destructors release the owned post, payload and URL on success, HTTP/client failures and malformed-URL exits. Keep the existing asynchronous posting and timeout behavior. Update the dependency audit to record the correction; physical heap stability and the cause of earlier slowdowns remain unverified.
- **Validation** A temporary host harness compiling the actual posting functions passed 40,000 lifecycles across success, HTTP failure, initialization failure and malformed URL, asserting that allocations return to baseline before simulated task deletion; address/undefined-behaviour sanitizers passed. A negative control restoring the previous lifetime ordering fails that assertion. `./scripts/idf.sh build` passed with ESP-IDF 6.0.1 and whitespace checks passed. Not flashed; no physical heap soak or playback verification performed.
- **Deployment** At the user's request, flashed the built firmware through `./scripts/idf.sh -p /dev/cu.usbmodem5C4C2137161 flash` to the connected ESP32-S3. Bootloader, partition table and application write hashes verified; the flasher reset the board successfully. No physical heap soak or playback verification performed.

## 2026-10-25 (HomeDash dependency investigation)

- **Finding** `HOMEDASH_DEPENDENCY_AUDIT.md` — document enabled HomeDash integration, HA voice ownership gating and recovery delays, shared remote/announcement routing, the HA-hosted announcement bridge, and independent Sendspin music transport. Read-only live HA checks showed Johan2 owning voice with a fresh heartbeat while HomeDash's heartbeat was hours old; this does not establish the cause of an earlier slowdown.
- **Finding** `main/assist_client.cpp` — HomeDash posting tasks self-delete while C++ owning objects remain in scope, skipping destruction and leaking the post/string allocations; per-post tasks also have no global concurrency bound. HTTP/LED work runs separately from Assist/audio, but still shares heap/network resources. Record remediation without changing firmware or deployed configuration; accumulated hardware impact remains unmeasured. Existing Assist and announcement protocol tests passed with address/undefined-behaviour sanitizers.

## 2026-10-25 (announcement scheduling reliability)

- **Wake transport** `main/assist_client.cpp`, `README.md` — live diagnostics reproduced repeated `transport_poll_write(0)` failures immediately after wake monitoring starts, with Wi-Fi at -54 to -56 dBm and microphone DSP within budget. Increase the audio-write deadline from 100 to 250 ms and the bounded microphone queue from 256 to 512 ms so transient TCP backpressure has room without disconnecting immediately; retain failure/reset behavior for longer stalls and log failed byte counts without audio. Physical wake-word recovery remains to be verified. (announcement scheduling reliability)
- **Wake transport follow-up** Built and flashed the bounded transport adjustment. The user confirmed listening sound and an answer, and the filtered trace contains two complete wake/STT/intent/TTS cycles. However, repeated write failures continued during the first roughly 70 seconds of wake monitoring before those successes; this is not a verified reliability fix. Later microphone workload overruns also remain diagnostic evidence, not a proven cause. HA was not restarted. (announcement scheduling reliability)
- **User-directed change** `main/audio_mix.h`, `tests/audio_mix_test.cpp`, `README.md` — retain 50% rather than 20% of the current music gain during direct speech. At the user's 5% player setting the previous duck reduced music to 1%, which they could not hear; the selected half-level now preserves 2.5% exactly in PCM without changing master volume or speech gain. Keep explicit mute, command-capture mute, unducked gain and saturated mixing unchanged. Update the canonical HomeDash HA documentation to match.
- **Ducking deployment** The half-level variant passed the exact fractional-gain regression, announcement protocol/HTTP checks and `./scripts/idf.sh build`, and was flashed with verified write hashes. The user confirmed fast speech start/stop before this gain adjustment but could not hear the previous 1% music bed; audibility at the new 2.5% level and remaining announcement crackles are not yet confirmed. All 32 focused consolidated HA tests also pass without a live deployment.
- **Finding / Fix** `main/audio_output.cpp/.h`, `main/tts_player.cpp/.h` — repeated real rice-cooker requests reproduced a 40-second playback followed by a 90-second HA completion timeout. A stream-start flag did not guarantee that Sendspin was consuming the speech buffer. Track actual recent PCM writes, drain older speech in order and write it directly to I2S if the mixer stalls; serialize only shared output access, keeping normal speech-buffer production independent of the music writer's blocking I2S lock. Bound direct writes, honor cancellation while filling the buffer and propagate output failures through decoding rather than hanging the shared TTS task.
- **Corrective rollback** An attempted queued-frame-only DMA accounting change prevented music startup on the connected device and was reverted. The existing Sendspin DMA playback clock and ISR behavior remain unchanged; the scheduling fix is independent of it. Initial lock-protected speech scheduling then completed three real rice-cooker requests in 11.5, 10.8 and 10.7 seconds with done acknowledgments, cleared URLs and the MA player remaining playing. The user reported improved speech with residual announcement-only crackles; the subsequent lock-free normal producer path still needs listening confirmation.
- **Deployment / Verification** Built through `./scripts/idf.sh` with ESP-IDF 6.0.1 and flashed the final producer-contention fix with verified write hashes. Two further requests through the actual `automation.rijstkoker_2` completed in 8.6 seconds each, including the spoken message, with matching done acknowledgments, cleared URLs and the MA player remaining playing. The existing automation still routes through `script.announce` to the active owner; a request during Johan2's restart went to HomeDash through the configured failover, not a changed target. No HA restart or configuration deployment for this firmware correction. Final listening confirmation was skipped, so absence of residual crackles is not established.

## 2026-10-25 (central HA configuration source)
- **Change** Move the complete working-tree HA packages, door blueprint and HA-only tests to the HomeDash repository: `ha/packages/johan2_assist.yaml`, `ha/packages/shower_timer.yaml`, `ha/blueprints/automation/johan2/door_announcement.yaml`, `ha/README.md`, `tests/test_johan2_wifi_sensor.py` and `tests/test_shower_timer.py`. Preserve pending Wi-Fi and ten-minute timer changes, remove duplicate source copies here and update firmware setup/help links to the canonical repository. HomeDash's deployment helper now includes all shared packages and the blueprint. No HA configuration was deployed or HA restarted for this source move; historical changelog paths below describe their original locations.
- **Validation** All 30 focused HA lifecycle/template/grammar checks pass at their canonical HomeDash paths, as do two new YAML/deployment checks that run the actual deployment script with mocked SSH/SCP/Docker. The moved packages and blueprint parse, deployment includes every shared package and blueprint, shell syntax checks pass and both repositories pass whitespace checks.

## 2026-10-25 (Wi-Fi access-point selection)
- **Change** `main/network.cpp`, `README.md` — use `WIFI_ALL_CHANNEL_SCAN` with `WIFI_CONNECT_AP_BY_SIGNAL` when connecting/reconnecting, so matching access points are prioritized by RSSI after a full scan instead of stopping at the first match. Keep the existing credentials, channel/BSSID freedom, power-save setting and reconnect policy unchanged. Does not add active roaming; connection establishment can take longer.
- **Validation** `./scripts/idf.sh build` passed with ESP-IDF 6.0.1. With permission, flashed the current working-tree firmware to `/dev/cu.usbmodem5C4C2137161` through `./scripts/idf.sh`; write hashes verified and the board reset. Four fresh HA RSSI reports were -62, -61, -62 and -62 dBm at 10.036, 10.062 and 9.925-second intervals. The image includes the other pending firmware changes; no HA package was redeployed. Strongest-AP selection relative to other available APs and physical playback remain unverified.

## 2026-10-25 (automatic announcements over music)
- **Fix** `main/assist_protocol.h`, `main/assist_client.cpp/.h` — receive automatic announcements from the HA local announcement bridge through the existing authenticated, non-admin entity subscription. Unique proxy URL tokens are acknowledged as queued/playing/done/error; notifications wait behind voice commands/replies/cues, never replay reconnect snapshots, cancel on helper removal/unavailability or remote start/cancel, and have an 85-second total deadline. Music Assistant's queue is not paused/reloaded and automatic playback errors never fall back to its interrupting announcement path. Requires the coordinated HomeDash HA bridge/shared-script update.
- **Fix** `main/audio_output.cpp`, `main/audio_mix.h`, `main/tts_player.cpp` — retain exactly one fifth of music gain during direct speech, including player volumes below 5% which previously rounded to silence; drain the speech-buffer/DMA tail before completion instead of discarding it. Keep ownership of timed-out direct playback until its task actually finishes, preventing overlap with the next reply/cue.
- **Fix** `main/tts_http.h`, `main/tts_player.cpp`, `tests/tts_http_test.cpp`, `tests/tts_stubs/esp_http_client.h` — explicitly follow at most three HTTP redirects in the streaming fetch path and clear ESP-IDF's cached response body after closing each redirect response. Same-origin HA proxy redirects previously left `302: Found` ahead of the audio and failed decoding; cross-host silent probes did not reveal this because changing hosts clears the cache automatically. Add bounded redirect/error/cancellation regression coverage and decoder/fetch diagnostics without logging URLs or credentials.
- **Deployment** Source changes are coordinated with the sibling HomeDash repository. Deployed the HA component/package after checking configuration, and built/flashed the corrected ESP-IDF 6.0.1 firmware with verified write hashes. Live HA backups are in `/root/announcement-mix-backup-20261025-aCbpMC`. After the user's Core update to 2026.10.4, two repeated same-origin WAV and two tagged 24 kHz mono MP3 requests completed with matching done acknowledgments and cleared URLs while the MA player stayed playing. A real selected-engine TTS announcement through `script.announce` also completed without changing that music state. Physical audibility, ducking quality and the perceived resume gap remain unverified. One short MP3 request immediately after stream startup still failed the bounded mixer-drain wait; startup playback reliability is not established by the later successes.

## 2026-10-25 (ten-minute shower timer limit)
- **Change** `ha/shower_timer.yaml`, `ha/README.md`, `tests/shower_timer_test.py` — cap shower timer starts at ten whole minutes across Dutch voice commands, the Assist script tool and dashboard/script calls. Keep ten minutes as the default and allow shorter timers from one minute. Reject longer requests explicitly before changing the timer or starting music; update the selector, tool descriptions and regression coverage. No firmware change; the updated HA package still needs deployment.
- **Validation** All twelve local template/grammar tests passed, including numeric and Dutch-word boundaries, script validation, the selector maximum and the default 600-second duration. Live HA configuration and physical playback have not been checked for this change.

## 2026-10-25 (Home Assistant Wi-Fi signal sensor)
- **Feature** `main/assist_client.cpp/.h`, `main/assist_protocol.h`, `main/Kconfig.projbuild`, `ha/johan2_assist.yaml`, `README.md` — optional `JOHAN2_WIFI_SENSOR` reports RSSI in dBm immediately after HA authentication and every ten seconds through the existing Assist WebSocket. A normal HA script call feeds `sensor.johan2_wifi_rssi` without admin event-bus permissions, another task or a new credential. Reporting is independent of voice ownership; read/send/service failures are logged without cancelling Assist. HA expires readings after thirty seconds on its ten-second check and waits for a new sample after startup.
- **Validation** Seven host HA-template tests and the Assist protocol test with address/undefined-behaviour sanitizers passed; `./scripts/idf.sh build` passed with RSSI reporting enabled in ignored local `sdkconfig`. With permission, deployed the package using the HomeDash deployment script's SSH connection (port 31), checked the matching SHA-256 and full HA configuration before/after restarting HA, and flashed Johan2 with verified write hashes. The previous HA package is in `/root/johan2-wifi-backup-20261025-angNPK`. Four live HA reports showed -52, -52, -52 and -51 dBm at 10.036, 10.035 and 10.000-second intervals, including refreshes with unchanged RSSI. Filtered results are in the session artifacts. Physical playback/wake-word behaviour and live disconnect expiry were not tested.

## 2026-10-25 (unexpected playback stops investigation)
- **Finding** Music Assistant 2.10.8 repeatedly logs `Spotify paused ... stopping queue up8417c430`, immediately followed by clearing Johan2's active output protocol; examples are 17:39:34, 17:40:43, 17:52:23 and 17:58:01 (server local time). The version-matched Spotify/Soloist backend handles a playing-to-paused engine event by stopping the whole queue. These stops are server-side, not merely the firmware's Assist mute. The logs do not identify an external Spotify controller or prove whether a normal track ending is being misclassified as a pause.
- **Reproduction** With permission, resumed the existing queue once at 17:57:55. "I Ain't Worried" resumed at 140 of 148 seconds and stopped again at 145 seconds, with the matching Spotify pause/queue-stop log at 17:58:01. The queue remained at index zero with 50 items and "Nothing To Lose" next. This strongly points to Spotify/Soloist pause or track-completion handling, rather than an exhausted queue; the engine's reason for reporting paused remains unverified.
- **Hardware observation** A separately authorized 150-second USB capture restarted the board once at 17:48:49. After two startup Wi-Fi failures, the link stayed connected at -55 to -58 dBm on the same access point, with no further Wi-Fi disconnects or task watchdog reports during that capture. Startup underflows/sync corrections and Assist transport restarts were also present; this does not establish universally glitch-free playback. Filtered server/USB/HA logs and resume-test samples are retained in the investigation session's artifacts. No firmware changes, flashing or HA/MA configuration changes were made.
- **User validation** After the user's backup rollback, the user reports playback works again; a read-only server-info request confirms Music Assistant 2.10.6 is running. Listening duration was not specified. This supports the suspected 2.10.8 regression reported in [music-assistant/support#6860](https://github.com/music-assistant/support/issues/6860), whose comments describe the same log sequence and stops near track completion. Restoring a backup also restores configuration/state, so this does not isolate the exact code defect.

## 2026-10-25 (listening beeps toggle from HA/HomeDash)
- **Fix** `ha/shower_timer.yaml`, `ha/README.md` — "Ik ga douchen" is a conversation trigger that HA answers before the AI agent, so the prompt's instruction to also start the playlist never ran. `script.shower_timer_start` now also calls `music_assistant.play_media` for the playlist "Simon douchen" (`enqueue: replace`, on `media_player.johan2_aux`, `continue_on_error` so the timer always starts); the voice trigger, the AI tool and dashboards all use it, and the script description tells the AI not to start the playlist separately. Deployed to HA (config check passed) and verified via `conversation/process` "ik ga douchen": timer active and `johan2_aux` playing; hosts-side `tests/shower_timer_test.py` could not run (hassil not installed); physical voice test not done.
- **Change** `main/assist_protocol.h`, `main/assist_client.cpp`, `tests/assist_protocol_test.cpp` — a reply-less agent turn (`intent-end` "Unable to get response", e.g. after a music command) now raises `Event::Silent`: the run is cancelled and `idle` is published at once instead of waiting ~14 s for `run-end`, so HomeDash leaves "Thinking" right after the action. Host test and build pass; physical behaviour is unverified.
- **Change** `main/assist_protocol.h`, `main/assist_client.cpp`, `tests/assist_protocol_test.cpp` — music is now muted only while the command is being spoken (wake word / STT start until HA's end-of-speech `stt-vad-end`), not through the whole processing phase, so music keeps playing while STT/LLM/TTS run. The run stays cancellable during processing (`command_active` is unchanged); a new `music_muted` flag drives the mute. The spoken reply still mixes over ducked music. Host protocol test (with sanitizers) and `./scripts/idf.sh build` pass; physical behaviour is unverified, and with music audible during processing the (default-off) stop listener would hear it too.
- **Feature** `main/assist_protocol.h`, `main/assist_client.cpp`, `ha/johan2_assist.yaml`, `tests/assist_protocol_test.cpp`, `README.md` — with `JOHAN2_HOMEDASH_SYNC`, Johan2 follows `input_boolean.johan2_listening_cue` through the existing filtered `subscribe_entities` subscription, so the listening beeps can be switched on/off at runtime (HomeDash Home screen, HA dashboard). Only an explicit `off` mutes; `unavailable` keeps the last choice and a missing helper restores the build default. The new helper has no `initial:` so HA keeps the choice across restarts, but a freshly created helper starts off: switch it on once. No NVS write, new task or ISR work.
- **Change** `main/network.cpp`, `main/network.h` — log the Wi-Fi link (RSSI, channel, last two BSSID bytes) every 10 s while connected, to see whether slow Music Assistant starts (buffer underflows, "Slow send_bytes" stalls) correlate with a weak or roaming link. Logged from the existing main-loop poll; no new task. Build passes; not yet correlated on hardware.
- **Validation** Assist protocol host test passed with address/undefined-behaviour sanitizers. `./scripts/idf.sh build` passed; physical beep behaviour not verified yet.

## 2026-10-25 (silent music replies)
- **Fix** `main/assist_protocol.h`, `tests/assist_protocol_test.cpp` — when the assistant prompt says not to reply after playing a song, HA's OpenAI agent returns no message and reports an error response with the speech "Unable to get response", which Johan2 then spoke. The protocol now treats that exact response as an intentionally silent turn: no reply audio, no HomeDash reply text, no follow-up listening, and a normal idle state. The action itself (playing music) is unaffected. Host protocol test and `./scripts/idf.sh build` passed; flashed to the connected ESP32-S3 via `./scripts/idf.sh -p /dev/cu.usbmodem14401 flash` (write hashes verified, board reset). Physical behaviour is unverified. A genuine OpenAI failure with a different message is still reported as before.

## 2026-10-25 (command listening cue)
- **Feature** `main/assist_client.cpp/.h`, `main/listening_cue.h`, `main/tts_player.cpp/.h`, `main/audio_output.cpp/.h`, `main/Kconfig.projbuild`, `README.md` — add default-on local 80 ms listening cues through the existing DAC/reply playback task: high (1200 Hz) when command listening starts after a wake word, remote start or each follow-up, and lower (600 Hz) when capture ends, is cancelled or a follow-up times out. Deduplicate wake/STT-start and VAD-end/transcript events per run, preserve the wake-word-tail guard, discard microphone audio during cues and their short echo tail, and drain the music-mix/DMA tail before ending playback. Queue a fast spoken reply behind the end cue and preserve it across HA run-end. Pending cues wait at most 300 ms for an interrupted direct reply; listening continues without a cue if playback stays busy. No network synthesis, new task, managed-component changes or ISR work. Cues use the direct reply volume and can be disabled with `JOHAN2_LISTENING_CUE`.
- **Validation** The initial high-cue host PCM/gate tests passed with address/undefined-behaviour sanitizers, as did existing Assist protocol tests. An initial hardware remote-start capture during music startup hit the bounded 250 ms mix timeout; a later capture after stream stabilization logged exactly one start cue and cancellation returned to idle without a cue timeout. Startup Sendspin accounting underflows were present; filtered logs are in ignored `build/listening-cue-validation.log`. The later lower end cue, end-event deduplication and reply-defer changes have corresponding host test cases but were not rerun at the user's request; final physical listening/follow-up/end-cue checks are left to the user. Final `./scripts/idf.sh build` passed with ESP-IDF 6.0.1 (binary 0x1dfad0 bytes; 69% app-partition space free). Final firmware flashed to the connected ESP32-S3 via `./scripts/idf.sh -p /dev/cu.usbmodem14401 flash`; write hashes verified and the board reset. No further listening/control tests were performed after the user requested to do those personally. Prior firmware artifacts retained in ignored `build/listening-cue-baseline/`; no credentials or microphone recordings were logged.

## 2026-10-25 (shower timer)
- **Fix** `ha/shower_timer.yaml`, `ha/README.md`, `tests/shower_timer_test.py` — a free-form request sent directly to `conversation.openai_conversation_2` reproduced "Ik kan de douchetimer hier niet starten" with the helper remaining idle. The helper was exposed to Assist, but the start/cancel scripts were explicitly unexposed; the earlier text tests only proved sentence-trigger handling. Clarify the persistent helper's capability in script descriptions, expose the two bounded timer scripts to Assist, add a read-only described status intent using the same live-state template, and reject invalid script durations with an explicit error, so the AI can act when sentence triggers do not handle the utterance. All ten local tests and HA's full configuration check passed. With Core stopped, backed up `core.entity_registry` and enabled only the two timer scripts' conversation exposure flags; package/register backups are in `/root/shower-timer-llm-fix-20261025-GIJMiB` on HA. Started Core and verified actual AI calls through the selected pipeline: `script__shower_timer_start` started eight minutes, `intent_script__Johan2ShowerTimerStatus` returned the live countdown, and `script__shower_timer_cancel` stopped it within the same conversation. Sending the user's exact "start de douchetimer" directly to the AI via `conversation.process` then started a real ten-minute timer, which was cancelled afterward. Timer left idle. Exact STT output from the user's failed physical attempt was not available; a continuing conversation bypassing sentence triggers or different transcription remains possible. Physical spoken-command retest remains pending; no firmware change/build/flash.
- **Feature** `ha/shower_timer.yaml`, `ha/README.md` — reuse the existing restored `timer.douchetimer` with a ten-minute default, Dutch Assist start/custom-duration/cancel/status commands, and five-minute/one-minute/completion announcements through the shared `script.announce` voice-owner route, so Johan2 or the existing HomeDash fallback can guide a shower. Explicitly requested timers bypass announcement quiet hours. Persistent reminder checkpoints follow actual timer deadlines, distinguish cancellation from completion (including expiry during HA downtime), suppress duplicate/obsolete reminders and support pause/resume or duration changes. The timer helper is not duplicated; an optional YAML definition is documented for new installations. No firmware changes.
- **Validation** Ten local template/grammar tests in `tests/shower_timer_test.py` pass, including the initially unknown checkpoint, full/short timers, cancellation, pause/resume, duration changes, restart recovery, duplicate suppression, unavailability, delayed polls, Dutch numbers, sentence matching and remaining-time reporting. HA 2026.9.3 full configuration checks passed before and after the first-install checkpoint fix; deployed `/config/packages/shower_timer.yaml`, verified matching SHA-256 and restarted HA. Through the selected OpenAI Assist pipeline, start/custom duration/status/cancel/default-after-custom/invalid-duration commands all returned the expected local sentence responses. Accelerated 305/65/3-second timers dispatched five-minute/one-minute/completion messages through `script.announce` with Johan2 as voice owner, without completion on cancellation or duplicate completion. A tracked twelve-second timer expired during an HA restart and dispatched its completion once after startup; the corrected live package also initialized an unknown checkpoint and completed a three-second timer. Timer left idle. Backup location: `/root/shower-timer-backup-20261025-OlnjbK` on HA (no pre-existing shower package). Physical wake-word/STT recognition, audible playback quality, music restoration and HomeDash failover playback remain unverified; no firmware build or flash was needed.

## 2026-10-24 (richer music lighting)
- **Feature** Preserve the flowing music colours while adding short bass-onset pulses, a slower midrange envelope, faster treble highlights and a warm/cool colour bias from the band balance. Microphone activity now adds a subtle white tint instead of replacing the music colour. HomeDash receives the richer effect through the existing RGB UDP mirror; no HomeDash change or protocol extension is needed.
- **Implementation** `main/music_light.h`, `main/audio_output.cpp/.h` — collect overall/bass/mid/treble peaks in one stereo PCM pass using integer filters, including right-only and opposite-phase material. Analyze only bytes accepted by I2S so retries do not advance the filters twice. Animation/envelopes/onset detection run at the existing LED update rate, outside the ISR. No FFT, new allocation, network traffic rate, audio queue or microphone DSP changes.
- **Validation** New host tests passed with address/undefined-behaviour sanitizers: stereo and anti-phase response, bass/mid/treble separation, unaligned PCM and split writes, transient/steady envelopes, silence decay and colour balance. `./scripts/idf.sh build` and whitespace checks passed; flashed with verified write hashes. A 180-second USB capture included 172.1 seconds of FLAC playback: zero watchdog alerts, no sync loss after the first ten seconds of the stream, and five small playback-accounting underflows (0.292–2.104 ms). One startup sync correction of 672 ms recovered; the earlier baseline also showed a large startup correction. Microphone processing wall-time peaks remain present (up to 63.266 ms, including preemption), so logs do not prove entirely glitch-free audio or CPU headroom. Results are in ignored `build/music-light-validation.log/.json`, with the previous firmware retained in `build/music-light-baseline/`. LED/HomeDash appearance and listening quality await user feedback.

## 2026-10-24 (music stutter investigation)
- **Finding** Live USB logs during music showed repeated CPU-1 idle watchdog starvation (usually `mic_level` running), immediately followed by Sendspin losing sync by 82.7–86.1 ms and recovering. A separate startup capture showed a 768 ms sync correction. These establish timing failures on the board; they do not prove every reported audible glitch has the same cause. Opening this board's USB serial port triggers `USB_UART_CHIP_RESET` even with DTR/RTS disabled, so these captures include a restart and startup underflows.
- **Fix / Diagnostic** `main/audio_output.cpp` — use hardware single-precision arithmetic for the microphone LED meter, calculate RMS after centering to avoid DC cancellation error, and skip its unused bass/treble analysis while music supplies the LED colours. AEC, microphone filtering and the white activity meter remain active. Add a ten-second workload summary covering the full microphone processing iteration, including LED work and both AEC half-frames; existing WAV metrics measured only DSP before LED work. Playback buffer, RTOS tick and managed dependencies are unchanged.
- **Validation** `./scripts/idf.sh build`, existing microphone PCM/denoiser/playback-reference host tests and whitespace checks passed. Flashed the connected ESP32-S3 with verified write hashes. A 180.1-second filtered USB capture contained 164.5 seconds of continuous FLAC playback with zero watchdog alerts, sync-loss messages or post-startup Wi-Fi disconnects. One steady-playback accounting underflow remained (`played 2640 but only 2538 buffered`, 102 frames / 2.125 ms); startup had 103 underflow messages. Whole microphone-block wall times still peaked at 62.302 ms against 32 ms of audio, including scheduling/preemption, so this is an improvement rather than proof of ample CPU headroom or entirely glitch-free sound. Filtered logs/summary are in ignored `build/playback-validation.log/.json`; the previous local image/ELF are retained in ignored `build/playback-baseline/`. Wake-word and LED behaviour remain unverified separately from music playback.

- **User validation** User reports that music playback sounds good after the optimization and flash. Listening duration was not specified.

## 2026-10-21
- **User validation** User confirms the updated remote routing works. The precise power-off scenarios and playback checks were not specified.
- **Fix** `ha/johan2_assist.yaml`, `README.md` — add `script.voice_assist_start/cancel` to route the physical remote through HA's active voice selection, calling Johan2 directly when selected and HomeDash after failover, so that HomeDash can be powered off while Johan2 is used and remains the fallback when Johan2 is off. Requests during microphone handover wait up to ten seconds for a selected device. Updated only the actions of the deployed `Assist button` and `Assist cancel button` automations, with backups in `/root/assist-remote-backup-20261021-0pb_u09v` on HA. HA's full configuration check passed; restarted HA and verified both loaded scripts, triggered both remote automations, observed Johan2's start/cancel helper timestamps advance, and confirmed return to idle. Physical remote radio input, powered-off HomeDash operation, and powered-off Johan2 fallback/playback remain unverified; no firmware change or flash was needed.

## 2026-10-20 (volume persistence)
- **Fix** `main/audio_output.cpp/.h`, `main/main.cpp`, `main/Kconfig.projbuild` — restore the last Sendspin music volume from NVS instead of resetting it to 35% on every boot; when no saved volume exists, start muted. Save changes after one second of inactivity to avoid flash writes for every slider step.

## 2026-10-20 (wake-word speech gate)
- **Feature** `main/wake_audio_gate.h`, `main/assist_client.cpp/.h`, `main/assist_protocol.h`, `main/Kconfig.projbuild` — while idle and waiting for the wake word, microphone audio is gated by the local WebRTC VAD (`CONFIG_JOHAN2_WAKE_VAD`, default on): 500 ms pre-roll is sent when speech starts and audio keeps flowing for 1 s after it. Commands, follow-ups and the stop listener stay continuous. The gate lives in the Assist task, not the ISR. Validation: `tests/wake_audio_gate_test.c` and the Assist protocol host tests pass; `./scripts/idf.sh build` passes. Flashed (hash verified); wake word confirmed working by hand, bandwidth savings not measured.

## 2026-10-20 (LED band split)
- **Fix** `main/audio_output.cpp` — advance the LED hue only when a fresh audio peak is present, so that silence holds the last colour while HomeDash can continue animating its mirror.
- **Change** `main/audio_output.cpp/.h` — when nothing is playing, the LED is steered by the microphone with the same band split (bass = brightness, treble = colour glide, gated by the noise threshold) instead of the white flash. While playing, the music path and white mic flash are unchanged. Built and flashed; tuning by ear pending.
- **Change** `main/audio_output.cpp/.h` — the music LED now splits the played audio with two one-pole filters: bass drives brightness (fast attack, 25 % decay per 25 ms), treble speeds up the continuous hue glide. The old 1/3-wheel hue jump on each beat is gone; overall level adds a half-brightness floor. Built and flashed; tuning by eye/ear pending.

## 2026-10-19 (reply fallback state)

- **Feature** `main/audio_output.cpp/.h`, `main/Kconfig.projbuild` — a low-priority task sends the LED colour (scaled to full brightness) as a 3-byte UDP datagram to the HomeDash proxy host, port `CONFIG_JOHAN2_HOMEDASH_LIGHT_PORT` (8768, 0 disables), at up to 40 Hz (20 ms poll, so every 25 ms LED step is seen) with a 2 s repeat, so that HomeDash can mirror the LED. Built and flashed; not yet checked on the display.
- **Fix** `main/assist_client.cpp` — drop `intent-progress` websocket messages in the callback and enlarge the message queue from 12 to 32, and log why a websocket message is dropped. Serial logs showed a full queue ("WS message queue full") during LLM streaming, which forced an Assist restart and the HomeDash "Failed - try again". Flashed; not yet confirmed on hardware over several questions.
- **Feature** `main/assist_client.cpp`, `main/assist_protocol.h` — Johan2 posts the spoken reply text to the HomeDash proxy (`/response`, derived from `CONFIG_JOHAN2_HOMEDASH_TRANSCRIPT_URL`) when the reply audio is ready, so HomeDash can show it. Built and flashed; not yet verified on the display.
- **Fix** `main/assist_client.cpp` — when the direct reply fetch fails and the reply player takes over, Johan2 reports `speaking` instead of `error`, so HomeDash no longer shows "Failed - try again" while the reply is still coming. Flashed; not physically retested.
- **Finding** the 30 s stall is HA not answering the TTS fetch (the Music Assistant fallback then waits on the same URL). Desktop fetches of the same OpenAI TTS pipeline answered in 1-2 s, so it is intermittent on the HA/OpenAI side.

## 2026-10-19

- **Fix** `main/assist_client.cpp`, `main/tts_player.cpp` — ignore STT artifacts ("Context:" and the leaked STT prompt) by cancelling the run; drop 600 ms of microphone audio after the wake event so the wake-word tail does not start/end HA's VAD before the command; log voice ownership changes; heartbeat, pipeline and state sends no longer force a reconnect when delayed; direct reply fetch timeout raised from 8 s to 30 s so slow on-demand TTS is not sent to the slower player fallback. Built and flashed with verified hashes; listening verified by hand, other fixes awaiting physical testing.
- **Feature** Assist synchronization now reports a five-second voice heartbeat and the configured pipeline to HA, subscribes to shared voice ownership, and keeps passive wake listening stopped until HA selects Johan2. This supports HomeDash takeover after an expired heartbeat without changing standalone behavior when HomeDash synchronization is disabled. Validation: `./scripts/idf.sh build`, host Assist protocol tests (including ownership snapshots, stale events, removal, heartbeat and pipeline reporting), and diff checks passed. Not deployed/flashed; physical takeover remains unverified.
- **Fix / Diagnostic** Automatic gain was disabled in the firmware but Assist requests still enabled HA-side `auto_gain_dbfs=31`. Normal, follow-up/remote, and stop-listener requests now explicitly send zero, leaving fixed firmware gain in control. This was found while investigating reported "Context:" transcriptions; live logs showed other incorrect STT output before the conversation stage. The selected HA pipeline is Dutch (`nl-NL`) with `stt.openai_stt_2`; provider prompt/debug configuration could not be inspected with the device's non-admin credentials. The gain change is not a confirmed fix for the reported hallucination. The obsolete firmware automatic-gain controller, its configuration options, and its dedicated tests were removed; PCM now applies the fixed multiplier directly. Validation: protocol host tests passed; `./scripts/idf.sh build` passed; the earlier HA-gain-only change was flashed and its image hash verified. The full controller removal has not yet been flashed or physically tested. Live speech recognition validation is pending.
- **Fix / Calibration** A four-channel diagnostic WAV includes raw microphone and music-reference channels, so ordinary playback mixes those into the supposed cleaned test. `/mic-aec.wav` now defaults to mono Assist input; `channel=before|reference|clean|assist|all` selects an explicit track or the full analysis recording. The capture utility requests `all`, exports mono WAV and 44.1 kHz AAC/M4A tracks for Music, and warns when AEC processed zero frames. Added diagnostic `delay_ms=0..150` adjustment with capture-task filter reset and two-second settling; changes last until reboot. A failed music capture exposed mic-task CPU-0 idle starvation: moved AEC DSP to core 1, optimized its hot sources, and removed per-tap FIR modulo operations. After this fix, three music-only captures completed with zero queue drops; before/after attenuation was approximately 6.6 dB at 0 ms, 11.5 dB at 25 ms, and 11.8 dB at 30 ms across different music segments. The Bose Mini path correlated at about 30 ms; local startup calibration is 25 ms to retain a small causal margin. Host tests and the final calibrated build passed; flash hashes verified. Boot confirmed the 25 ms startup setting and HA authentication. The default endpoint returned a valid 15-second mono WAV with 469 AEC frames, zero read errors/missing reference samples/queue drops, and AGC off at fixed gain 4. M4A format/duration were verified with Core Audio. A transient HA WebSocket disconnect was observed; automatic reauthentication and pipeline restart followed about seven seconds later. End-to-end music-on wake-word accuracy is still unverified.
- **Fix / Installation** The first AEC flash exposed an `ESP_ERR_NO_MEM` boot loop at reply-buffer allocation. Moved the TTS payload and capture-only AEC frame/history storage into PSRAM, kept ISR/queue/DMA storage internal, and reserved playback DMA resources before starting AEC. Rebuilt with fixed mic gain 4 and automatic gain disabled in ignored local sdkconfig; flashed the connected ESP32-S3 with verified hashes. Boot check confirmed AEC initialization, diagnostics startup, and HA authentication. A 15-second four-channel endpoint capture passed with gain fixed at 4, zero clipped samples/read errors/reference or mic drops, and maximum processing time 10.145 ms per 32 ms frame. No playback reference was active (`aec_frames=0`), so acoustic echo suppression and music-on wake-word performance remain unverified.
- **Feature** Added experimental, default-off `JOHAN2_MIC_AEC` using managed ESP-SR 2.4.2. Timestamped bounded DMA copies provide the actual post-mix DAC reference, low-pass/downsampled to 16 kHz and aligned to microphone frames before filtering/gain. Uses 32 ms AEC frames plus 16 ms reference lookahead; missing reference bypasses cancellation and queue losses are counted. Added `/mic-aec.wav` with simultaneous microphone/reference/AEC/Assist channels, AEC metrics, and `scripts/capture_aec.py` to download/split recordings for music-on testing. Local ignored sdkconfig enables AEC for test compilation. Playback-reference, DSP-stub adapter, and WAV capture-utility host tests passed, as did `./scripts/idf.sh build` with AEC disabled and enabled. Final local build has AEC/diagnostics enabled; see the installation entry for subsequent hardware checks. Acoustic echo/wake-word verification remains pending.
- **Fix** Bound follow-up silence to 3 seconds and recognition after VAD to 15 seconds, so noise cannot disable the timeout. Automatic follow-ups are capped at three turns to bound hallucinated speech loops. Repeated agent questions require a recognized transcript; new runs clear old transcripts. Remote starts clear follow-up state, and reconnects discard pending turns. Pipeline startup now has a 10-second watchdog, with separate listening/processing limits, rather than leaving "starting mic" for up to five minutes. HomeDash-offline symptom remains unconfirmed; transcript posting already runs independently with a timeout. Protocol host tests, diff whitespace check, and `./scripts/idf.sh build` passed. Not flashed; physical verification pending.

## 2026-10-18
- **Improvement** A spoken reply that ends in a question mark now also triggers the wake-word-free follow-up, in addition to HA's `continue_conversation` flag, so agent prompts can mark \"I need an answer\" by ending with a question. Host tests and build; physical verification pending.
- **Change** The spoken-stop listener during processing/replies is now optional (`JOHAN2_STOP_LISTENER`, default off): the log showed OpenAI STT hallucinating prompt text on noise, costing extra STT calls, and a reply that never arrived (cause not established; the listener is not proven to be responsible). Button cancel and spoken stop while listening are unaffected. Build/flash only.
- **Fix** The previous follow-up only covered STT/intent errors; the log of "Ik wil wat muziek." showed an LLM clarifying question that is neither. Johan2 now also honours the intent output's `continue_conversation` flag: after the spoken question finishes, it listens again without the wake word (3 s to start speaking, repeated for each follow-up question). Listening waits for reply playback to end so it does not hear itself. Host tests and build; physical verification pending.
- **Feature** Unclear commands (`stt-no-text-recognized`, or conversation `no_intent_match`/`no_valid_targets`) now reopen listening once without the wake word, after any spoken apology finishes; the retry is abandoned after 3 s without detected speech (`stt-vad-start`) and then rearms the wake word. A second unclear result stays quiet; a new wake word or a clear command re-enables the single retry. Host protocol tests and build pending result below; not flashed or physically verified.
- **Fix** Pressing start while Johan2 was processing or speaking was silently ignored, leaving HomeDash on "starting mic"; it now interrupts the work (cancels the run, stop listener and direct reply) and starts listening. Cancel while nothing is active re-publishes idle. Cause inferred from the HomeDash log (repeated cancel presses after a start with no response); Johan2 serial log was not available. Build only; not flashed or verified.
- **Feature** The HomeDash cancel button now also stops a spoken direct reply (`TtsPlayer::cancel`), not just a pending/listening command. A spoken "stop", "stil", "cancel", "annuleer(en)" or "laat maar" as the whole command cancels the run without being sent to the conversation agent. Follow-up: while an answer is processed or spoken directly, a short STT-only Assist run (`begin_stop`, restarted every ~10 s) keeps listening so a spoken \"stop\" cancels the main run and the reply; it ends when processing/reply ends. TTS echo may produce non-matching transcripts, which are ignored. Compilation/host tests only; physical verification pending.
- **Fix** `main/audio_output.cpp` now sets music gain to zero during an active Assist command (wake word or remote), instead of reducing it to one fifth, so command recording has no music output. The existing command lifecycle keeps it muted through processing and restores it before replies/on cancellation or completion; direct TTS still ducks music to one fifth and player volume/stream timing remain unchanged. Build and hardware installation verification pending.
- **Feature** Added optional HomeDash Assist synchronization via a HA package: Johan2 reports command listening/processing/reply/idle state and accepts filtered input-button start/cancel updates; HomeDash remote mode uses the Johan2 microphone/pipeline instead of creating another local session. Remote wake retires the passive wake run and starts STT with the same conversation and reply path. Initial button snapshots, duplicate timestamps and stale run IDs are ignored; status and UI watchdogs prevent stale listening indicators and status is reasserted every 15 s. Protocol host tests and both ESP-IDF firmware builds passed; flashed both devices with verified hashes, tested direct and HomeDash start/listen/cancel and measured status recovery at 14.9 s. The initial test cancelled on listening and missed a user-reported short failure; follow-up removes reconnect latency by cancelling the passive pipeline through `unsubscribe_events`, adds error-code diagnostics, and makes remote startup/listening/failure visibly distinct on HomeDash. Full capture/reply cycles were observed in device logs; the user confirmed that the revised flow works well. Device accounts need no new admin/event-bus permissions.
- **User validation / automatic-gain baseline** User reports the dynamic microphone gain works reasonably well and approves committing this setup. Current local/flashed configuration enables automatic gain with baseline 4 and maximum 16, HP180, stronger profile suppression and skipped duplicate LED frames. This supersedes fixed gain 4 as the working setup; the earlier fixed-gain results remain reference history. Listening feedback is not a controlled recognition/playback validation.
- **Feature** Added optional `MicGainControl` after microphone noise suppression and before PCM clipping: immediate block peak headroom protection, fractional gains below unity, 10 ms level reduction, 1.5 s recovery, 400 ms peak-envelope decay, 300 ms activity hold across word gaps, and baseline-only recovery below the activity threshold. Fixed-gain bypass remains available; local trial uses baseline 4/max 16. Uses bounded processing and fixed scratch storage without extra block delay. Diagnostics report AGC state and block-end gain range. Host tests cover exact bypass, quiet/noise baseline, bounded recovery, first-sample signed peak protection, sustained loud input, partial reads, short word gaps and empty blocks. Host gain-control and PCM regression tests passed; `./scripts/idf.sh build` passed and the final firmware was flashed with write hashes verified. A physical 15-second capture confirmed AGC enabled, effective block-end gain 4.0–13.389, no output clipping and no reported read errors. Same-volume music/quiet-speech quality and recognition remain user checks.
- **User validation / current music baseline** User confirms that lowering microphone gain to 4 improves the music-on recording. Current flashed/local configuration is gain 4, HP180, stronger profile suppression enabled, and unchanged-color LED frames skipped. Preserve the earlier gain-16 quiet test below as history. Same-volume clipping measurements and end-to-end recognition/playback are not established by this listening feedback. Local credentials and sdkconfig remain ignored; the non-secret reproduction settings are documented in README.
- **Music-level trial** User recording mic-34 with music playing had 45,494 rail-clipped samples out of 240,000 (18.96%). Lowered only local microphone gain from 16 to 4 (−12.04 dB) for a controlled headroom trial; HP180, profile suppression and LED behavior remain unchanged. The previously accepted gain-16 setup below remains the quiet-listening reference, not the current music trial. Source gain default is unchanged. `./scripts/idf.sh build` passed; flashed with verified write hashes. A 15-second WAV confirmed gain 4, HP180 and profile suppression active, zero clipped samples and zero reported read errors. Music level during this uncontrolled check was not established, so music clipping, speech pickup and recognition must still be reassessed at the same speaker volume. Maximum measured DSP wall time was 18.273 ms (includes scheduling/preemption); this check does not establish continuous processing headroom under music load.
- **User validation / accepted baseline** User confirms the current microphone audio is satisfactory, with only a very small amount of residual noise. Keep the flashed setup as the accepted baseline: gain 16, 180 Hz high-pass in local sdkconfig, stronger measured-profile suppression enabled (up to 20 dB per targeted bin, 32 ms delay), and identical LED frames skipped. The extra notch filters were rejected and are not active. Whether the LED change contributed to the improvement is unknown; do not attribute the result to it. This is a physical listening confirmation of the microphone recording, not an end-to-end recognition or speaker-playback validation. Hardware connector improvements/perfboard assembly remain future work; no further filtering was requested.
- **Investigation** LED output now skips identical completed RGB frames, including repeated black frames in silence. The previous 25 ms refresh threshold plus 10 ms task ticks can create roughly 33 Hz switching, matching part of the residual microphone pattern; electrical coupling is a hypothesis, not a confirmed cause. Color changes and initial black output still transmit normally; microphone filtering is unchanged. Build passed, flashed with verified hashes, and HTTP capture remained functional with no reported read errors/clipping. Uncontrolled before/after captures contained different ambient events and did not establish a reduction of the intended noise; the LED coupling hypothesis remains unconfirmed. The user subsequently accepted the overall recording quality (see baseline above); LED-specific audible benefit and physical LED appearance are not independently verified.
- **Experiment** Evaluated offline notches at 33.4/66.7/200/266.7 Hz on mic-29: quiet-section total RMS decreased only 0.4–0.5 dB and the user reported the intended sound remained. The rejected prototype was removed and not added to capture; the approved profile suppressor remains unchanged.
- **Feature** Added optional profile-based spectral microphone noise suppression calibrated from the excess noise in mic-18 seconds 5–8 versus quiet mic-27 seconds 3–9, correcting the different HP100/HP180 responses. Fixed-storage 512-point WOLA processing before gain/clipping provides soft, smoothed frequency-selective suppression with 32 ms delay; raw I2S diagnostics remain untouched. Added numeric profile generation, a firmware-identical host audition tool, reconstruction/delay/bypass/silence/attenuation tests, and diagnostic processing-time/delay metadata. After user-requested stronger suppression (up to 20 dB per targeted bin), offline mic-18 noisy-section RMS fell 9.7 dB while its louder opening fell 0.8 dB; strong in-band tones are protected from neighboring-bin attenuation. Host tests and `./scripts/idf.sh build` passed; flashed with verified write hashes. A physical 15-second capture confirmed profile suppression enabled, 512-sample delay, no reported read errors and maximum DSP wall time 7.928 ms per block (16 ms of audio). This uncontrolled check still had 90 clipped output samples; perceptual quality, recognition and playback coexistence remain user/hardware checks. Disabled by default, enabled in ignored local sdkconfig for a trial.
- **Tuning** Raised the microphone high-pass cutoff in ignored local sdkconfig from 100 to 180 Hz for a listening trial, following persistent audible buzzing around 140 Hz. The configurable implementation and repository default remain unchanged; this trial also attenuates more low voice frequencies. `./scripts/idf.sh build` passed, flashing verified the written hashes, and a physical 15-second WAV download confirmed `highpass_hz=180`. Audible improvement remains to be assessed by the user.
- **Improvement** Added a configurable second-order Butterworth microphone high-pass (`JOHAN2_MIC_HIGHPASS_HZ`, default 100 Hz; 0 restores legacy DC removal only), applied before gain/clipping to reduce the observed low-frequency rumble. Assist and processed diagnostic channels use the same filtered PCM; raw I2S diagnostics remain untouched. Added cutoff metadata and host response checks covering 30/50 Hz rejection, 100 Hz cutoff, 500/1000 Hz preservation and bypass/configuration behavior. Host tests and the ESP-IDF 6.0.1 build passed. Flashed with verified hashes; a physical simultaneous raw/processed WAV confirmed `highpass_hz=100`, no reported read errors or clipped samples, and 16.2 dB attenuation in 20–80 Hz after correcting for gain while 500–2000 Hz was effectively unchanged. Listening and recognition quality still need user verification.
- **Diagnostics** Added `/mic-compare.wav`: simultaneous 15-second stereo 32-bit PCM with untouched I2S words on the left and exact Assist PCM scaled to 32-bit on the right. Reuses a bounded 1.92 MB PSRAM buffer; the original mono endpoint remains available. Extracted the existing DC removal/gain/clipping into `MicPcm` without changing processing and added host checks for signed polarity, saturation, DC decay and silence. Source review confirms 64 BCLK cycles per frame, Philips timing and left-slot receive; physical signal quality remains under investigation. Host tests and `./scripts/idf.sh build` passed. Flashed with verified write hashes; physical HTTP download returned 240,000 valid stereo frames, no read errors or clipped samples. Low-frequency energy was already present in raw I2S data (97% below 80 Hz in this uncontrolled check), so it is not introduced solely by firmware DC removal/gain.
- **Validation** `./scripts/idf.sh build` passed with diagnostics enabled; flashed the attached ESP32-S3 with write hashes verified and observed HA reconnect/authentication. A physical HTTP capture returned a valid 15-second, 16 kHz mono 16-bit WAV (240,000 samples), zero reported I2S read errors/timeouts and 467 rail-clipped samples (0.195%) at gain 16. The acoustic conditions were uncontrolled; speech intelligibility and DMA/network continuity are not established by this check.
- **Feature** Added optional on-demand 15-second microphone WAV capture on HTTP port 8081 (`/mic.wav`), using the exact PCM submitted to Assist before Home Assistant processing. Capture copies into a bounded PSRAM buffer without networking or allocation in the microphone task; downloads report RMS/peak dBFS, clipped samples, read errors/timeouts and capture timing. Audio is erased after download attempts. Disabled by default, enabled in local sdkconfig for investigation; the temporary unauthenticated LAN endpoint and test procedure are documented. Hardware recording quality remains unverified.

## 2026-10-17
- **Feature** Assist now logs the recognised text (`Heard: …`) and, if `JOHAN2_HOMEDASH_TRANSCRIPT_URL` is set (e.g. `http://bakkieplus:8767/transcript`), posts it to the HomeDash proxy to show on the wall display. Requires the updated homedash proxy.
- **Improvement** `JOHAN2_MIC_GAIN` default raised from 8 to 16 because the INMP441 signal was weak (local sdkconfig set to 16 too); loud close speech may clip, tune after reading the shown transcripts. Builds and host tests pass; recognition quality is unverified on hardware.
- **Feature** Direct reply playback now decodes MP3 (HA's default TTS format) as well as WAV, using the new pinned dependency `espressif/esp_audio_codec` 2.6.2 (`esp_audio_simple_dec`); format is sniffed from the first bytes, and unknown/undecodable replies still fall back to Music Assistant. The tts task stack is 12 KB. Builds and host tests pass; physical playback is unverified.
- **Fix** Direct reply playback now uses the HA `tts_output.url` (HTTP) instead of the `media-source://` media_id, which previously made it always fall back to Music Assistant.
- **Feature** Spoken replies can now play directly on the device (`JOHAN2_TTS_DIRECT`, default on): a TTS task fetches the HA reply WAV over HTTP, resamples 8-48 kHz mono/stereo 16-bit PCM to 48 kHz stereo and writes it to the DAC, bypassing Music Assistant's announcement overhead. During music it is mixed over a ducked stream (`JOHAN2_TTS_VOLUME`); otherwise it owns the I2S channel, with a mutex coordinating enable/disable with Sendspin. Non-WAV or failed-before-audio replies fall back to the reply media_player if set. Builds and host tests pass; physical playback, mixing and latency are unverified.
- **Fix** `scripts/idf.sh` now sets `safe.bareRepository=all` for its own process only, so a global `safe.bareRepository=explicit` no longer breaks the component manager (`git config --get remote.origin.url` failure). Global git config is untouched.
- **Improvement** Assist runs now send a persistent `conversation_id` (random per boot/idle period, renewed after 300 s without a wake word), so the HA agent keeps context across turns.
- **Improvement** Assist logs now show ms from wake word to reply audio ready, and from there to Music Assistant accepting playback, to locate reply start latency.
- **Fix** Removed the `silence_seconds` Assist input: HA's websocket schema does not accept it (fixed 0.7 s VAD), so it could have caused run rejection.
- **Feature** Added spoken Assist replies through the configured HA TTS engine and Music Assistant: select the Johan2 `media_player` entity in menuconfig, run the pipeline through TTS, and forward its generated audio as an announcement. Added distinct monotonic request IDs, reply acknowledgement/error handling, bounded wait before rearming, URL resolution, and duplicate-playback prevention. The firmware restores normal digital gain before the reply. Door state remains dependent on HA entity exposure and the conversation agent.
- **Validation** Rebuilt with the user-configured local HA token, flashed the attached ESP32-S3 successfully (write hashes verified), and confirmed `HA connected` and `HA authenticated` from filtered serial output. Physical Hey Jarvis recognition, command execution and playback coexistence still need a user test.
- **Validation** Assist firmware passed `./scripts/idf.sh build` with ESP-IDF 6.0.1, host protocol tests and whitespace checks. Not flashed; token authentication, Hey Jarvis recognition, microphone gain and music coexistence remain hardware checks.
- **Feature** Added a Home Assistant Assist WebSocket client for `haos.home:8123`: authenticated 16 kHz microphone streaming to the preferred pipeline with server-side Hey Jarvis detection, command intent handling, reconnection and automatic rearming. Bounded queues isolate capture and Sendspin from networking. Music ducks during commands and the existing music/microphone LED effects remain. Spoken Piper responses and device/area registration are not implemented.
- **Improvement** Added menuconfig settings for the HA endpoint, local token, pipeline ID and microphone gain, explicit pinned direct dependencies for the existing WebSocket/ArduinoJson components, and host tests for authentication, pipeline routing, wake detection, audio boundaries, errors and stale events. Physical Assist/Sendspin coexistence remains to be verified after token setup and flashing.
- **Fix** Restored the coloured source-level music LED effect. Microphone sound temporarily overrides it in white and then fades back to music (or off while idle). Added one-second startup ambient calibration and an adaptive noise gate to suppress continuous white from background noise; physical sensitivity and playback response require verification.
- **Feature** Added an INMP441 input on GPIO15 (SCK), GPIO16 (WS), GPIO17 (SD), with L/R grounded. A dedicated task measures DC-corrected RMS at 16 kHz and drives the RGB LED white with increasing brightness; replaces the music colour effect and works while playback is idle. Separate I2S controllers preserve DAC clocks on GPIO6/5/4. Microphone and LED behaviour require physical verification.
- **Fix** Wait for RMT LED transmission before releasing its stack-backed pixel buffer.
- **Validation** `./scripts/idf.sh build` passed with ESP-IDF 6.0.1; firmware has not been flashed and physical microphone/LED response remains unverified.

## 2026-10-16
- **Feature** Created an ESP-IDF 6.0.1 Sendspin AUX player for ESP32-S3 N16R8 and PCM5102A on GPIO6/5/4, so Music Assistant can send Spotify audio to the existing AUX hardware.
- **Feature** Added Wi-Fi retries, mDNS discovery, volume/mute, DMA playback feedback, and persistent player identity/pairing, so the device can operate as a standalone network audio endpoint.
- **Improvement** Reused HomeDash configuration conventions and added a private Wi-Fi import helper, so local settings can be reused without copying C6-specific hardware settings or publishing credentials.
- **Improvement** Verified the complete firmware build against pinned dependencies; kept credentials local and documented that Music Assistant protocol compatibility and physical audio playback still need hardware validation.
- **Improvement** Checked Music Assistant 2.10.4 provider source for Noise/pairing support and documented setup approval, so the existing server can be tried without an unnecessary upgrade.
- **Fix** Pinned sendspin-cpp v0.8.0 and adapted persistence and stable MAC identity for Music Assistant 2.10.x, so playback uses its supported legacy protocol instead of failing the newer psk_category handshake; user explicitly approved unencrypted LAN audio without pairing. Wi-Fi and existing NVS records are preserved. The prior Noise compatibility assessment above was disproven by hardware logs.
- **Improvement** Refreshed the dependency lock explicitly and verified the legacy firmware with `./scripts/idf.sh build`, so the compiled image uses the intended v0.8.0 client rather than the cached newer dependency; physical playback remains to be tested.
- **Improvement** Firmware 0.2.1 reduces the I2S queue from 30 ms to 10 ms, applies volume in 2.5 ms audio chunks, and polls Sendspin every 2 ms with a 1 kHz RTOS tick, so volume and mute changes have less device-side delay. Spotify-to-AUX playback on 0.2.0 was confirmed working by the user; the lower-latency settings passed `./scripts/idf.sh build` and still require a listening test.
- **Fix** Firmware 0.2.2 restores all audio timing settings from the user-confirmed working 0.2.0 build (6 x 240 DMA frames, 2048-byte write buffer, 100 Hz RTOS tick, original main-loop interval), so the 0.2.1 volume-latency experiment no longer degrades playback. User reported bad audio with 0.2.1; exact cause among the combined changes is not isolated.
- **Feedback** User clarified that volume lag is mainly from the Spotify app; compare the direct Music Assistant player slider with Spotify after restoring audio before changing device buffering again.
- **Validation** Restored firmware 0.2.2 passed `./scripts/idf.sh build` and whitespace checks; playback quality must be confirmed after flashing.
- **Feature** Added an HA blueprint for a back-door-open announcement on a selectable Music Assistant player, using MA's configured TTS engine, a closed-to-open trigger, one-second debounce and ten-second cooldown, so the current ESP32 player can announce door events without firmware changes. The HomeDash sensor ID is prefilled; HA was unreachable, so installation and end-to-end testing remain pending.
- **Fix** Changed the door blueprint to HA `tts.speak` with a selectable HA TTS entity after the installed MA action rejected `message`; removed the unsupported per-call announcement volume and corrected setup instructions. This uses HA TTS, not the MA-only OpenAI TTS plugin.
- **Feature** The onboard addressable RGB LED (GPIO48 by default, `JOHAN2_LED_GPIO`, -1 disables; DevKitC-1 v1.1 uses GPIO38) now pulses with the music's peak level via the built-in RMT driver (WS2812 timing, no new dependency), updated from task context only. Compile-verified only; physical LED behaviour needs a hardware check.
- **Improvement** The music LED is dimmer (capped at about 35 % brightness) and cycles through red, green and blue: it jumps to the next colour on each beat and drifts slowly in between. Compile-checked only; look and brightness need a hardware check.
