# Live audio and connection recovery

The configured model is `gemini-3.8-live`, with the Puck voice. The public prompt
is deliberately generalized; it is not a copy of an owner's private persona or
voice recordings. No LLM runs on the ESP32-S3.

## One completed microphone turn

Local VAD collects a qualified utterance into bounded PSRAM. At the end it sends
one USER `clientContent` turn containing fixed device metadata and a 16 kHz mono
PCM audio Part, with `turnComplete=true`. The clip is erased after submission or
cancellation, is not written to a recording file/NVS and is not replayed after
reconnect. Google still receives submitted speech and applies its own data terms.

The per-turn metadata directs the model to use only speech actually in that clip
for a new action, while retaining earlier conversation for clear follow-ups.
An `ignore_audio_input` acknowledgement lets noise end silently. An exact
`<no speech>` notice is also handled; zero-valued audio does not prove that a
question was answered. These mechanisms do not guarantee perfect classification
of every motor sound, TV or room noise.

The buffer holds about 20 seconds including preroll and trailing silence.
Overflow discards the whole clip and requests a shorter utterance, rather than
executing a truncated home command. Empty, unqualified and all-zero clips are
dropped. The microphone remains gated while a reply/tool is pending and during
speaker playback; this is not acoustic echo cancellation or unrestricted barge-in.

## Quiet sessions and recovery

- While idle, a generated 32ms zero-PCM packet is sent about every 20 seconds
  and closed. It is not a room recording or meaningful user interaction.
- After six minutes, a quiet opportunity renews the WebSocket using the latest
  available resumption handle. Server GoAway messages are handled separately.
- Transient retries use 1/2/4/8/16/30-second delays, capped at 30 seconds. Quota
  backoff is separate; invalid authentication is not retried indefinitely.
- A rejected/expired handle can open a fresh session of the same model. This
  can lose unsaved conversation history. Explicit NVS notes/profiles are separate.
- Spoken requests, photos and home actions are never automatically replayed
  after a failed connection. A fresh voice request must receive a real answer,
  a blocking tool handoff or a noise acknowledgement; otherwise recovery applies.

The transport uses the ordinary Live API Content/Part contract. See the
[message reference](https://ai.google.dev/api/live) and
[session-management guide](https://ai.google.dev/gemini-api/docs/live-api/session-management).

## Evidence and limits

Prototype 1.2.43 was observed for 660 seconds without a device restart. One
generation timeout required automatic recovery; one planned renewal also
completed. A subsequent spoken arithmetic question was audibly answered without
restarting the robot. This is evidence of recovery, not uninterrupted service.
The public fork has a separate generalized prompt and its own build/host checks;
it is not flashed during publication. See [validation](status.md).

`scripts/test_live_transport.py` compiles clip/marker/retry and servo regressions,
extracts the actual C++ keepalive packet from ELF, and checks the exact outgoing
USER audio JSON/base64 envelope. Run it in the ESP-IDF Python environment with
an exported Xtensa toolchain. It makes no cloud requests and requires no key.

