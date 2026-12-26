## 1.2.64-public1

- Live voice recovery and conversational context across reconnects.
- Explicit Home Assistant message input and protection against stale read-aloud requests.
- Per-person Local To-do memory with automatic learning, pause and confirmed deletion.
- Local speaker matching, consented enrollment, profile management and face linking.
- Complete three-view dashboard and bilingual setup documentation.
- Public model provenance and privacy audit; no personal recordings or credentials.
- Hardware pairing of the combined voice and face feature remains to be confirmed.

# Changelog

## 1.2.45-public1 - 7 December 2026

- Updated the public source to the prototype's 1.2.45 code while preserving the
  generalized public persona, generated tones and independent OTA credential store.
- Gemini 3.8 Live/Puck now receives completed, qualified USER audio clips from
  temporary PSRAM. Clips are bounded to about 20 seconds, erased after use and
  never replayed after reconnect. Per-clip instructions distinguish noise from
  follow-up speech; silent/no-speech responses do not count as spoken answers.
- Added quiet-input keepalives, six-minute quiet-gap session renewal, bounded
  retry delays and recovery when a session-resumption handle is rejected.
  A fresh session can still lose unsaved conversation context.
- Added one object-based conversation opener per eligible inactivity episode:
  a local left/front/right sweep supplies fresh views; unclear scenes stay silent.
- Added independent pickup speech scheduling with deferral, expiry and cooldown.
  **Known issue:** the latest prototype report says the pickup sentence sometimes
  does not play. That follow-up repair was interrupted and is not claimed here.
- Improved camera-photo/voice handoff and memory-pressure handling so photo
  requests need not leave later questions unanswered.
- Added a final velocity/acceleration limiter for smoother head transitions and
  used the actual commanded output when settling/pausing routines. There is no
  shaft-position sensor or guarantee of a calibrated mechanical angle.
- Pickup and shake/dizzy eyes now use inward `> <` chevrons. Pickup retains its
  three-second local overlay and small bob; display startup checks were updated.
- Included microphone, session, clip, pickup and idle-conversation telemetry,
  compiled transport regressions, and English architecture/privacy/usage notes.

Prototype 1.2.43 passed a post-wait spoken-answer check after a 660-second
observation, one automatic generation-timeout recovery and one planned renewal.
Prototype 1.2.45 passed authenticated OTA/boot and OLED renderer checks. Those
observations are separate from this public fork's build/host checks; the public
fork is not flashed by this publication task. No private state, portraits,
microphone recordings, personal voice samples, keys or signing material are included.

## 1.2.20-public1 - 2 November 2026

- Automatic camera attention follows localized movement without requiring a face.
  Adaptive contrast thresholds detect moving hands/objects; face matching remains separate.
- Fixed corrections being interrupted when microphone VAD paused the routine.
  Listening/thinking can coexist with motion attention; actual priorities remain enforced.
- Added completion/cancellation and detector diagnostics to LAN OTA status.
- Preserved self-motion/IMU suppression, bounded eased steps, manual controls,
  photos, enrollment, sleep and A/B update behavior.
- Included the 1.2.15-1.2.17 improvements: varied idle blinks/gaze, transient moods,
  smoother head curves, one online startup greeting and direct HA head buttons.
- Updated English usage, architecture, privacy and bilingual HA installation files.

Physical motion tracking was confirmed on the assembled prototype running 1.2.20.
This public fork retains a generalized persona and generated neutral tones; it is
separately build/host tested and is not flashed by the publication workflow.
No credentials, face profiles, room images, logs or private persona are included.
