# Validation and limitations

Public snapshot **1.2.64-public1**. See [validation.json](validation.json) for this build's results.

- Prototype firmware 1.2.64 was OTA verified. Public firmware uses regenerated neutral tones and generalized prompts and has not been flashed.
- Motion tracking, pickup eyes and spoken reaction, remote reading, photo notifications and per-speaker notes were exercised on the prototype. Voice matching can miss short or unclear utterances.
- The People tab and linked-face logic were installed and synthetic mismatch, duplicate and isolation checks passed. Actual face-to-voice pairing has not yet been confirmed by a participant.
- New-home installation has not been tested on a separate server.
- No battery percentage, exact local wake word, capacitive touch or mobile base implementation.
- See [privacy](privacy.md) and [setup](../home-assistant/MEMORY.md).
