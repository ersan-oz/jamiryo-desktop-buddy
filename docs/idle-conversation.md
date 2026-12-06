# Idle conversation based on visible objects

After about two minutes without meaningful interaction, Jamiryo can look around
and open one short conversation about a clearly visible object. It does not pick
a random topic before obtaining current visual evidence.

```mermaid
flowchart TD
    A[Meaningful interaction] --> B[Wait about two minutes]
    B --> C{Awake, connected, camera enabled and quiet?}
    C -->|eligible before expiry| D[One left/front/right sweep]
    D --> E[Capture fresh stopped views and return to center]
    E --> F{Fresh evidence still valid?}
    F -->|yes| G[Send numbered composite and one scoped prompt]
    G --> H{Clear everyday object visible?}
    H -->|yes| I[One short question, then wait]
    H -->|no| J[Stay silent]
    C -->|busy or offline until expiry| J
    F -->|no| J
    I --> K[Do not repeat until another real interaction]
```

The eligible start window is roughly 120–180 seconds after meaningful activity.
An attempt is consumed before starting, so failures/reconnects cannot replay it.
This is one attempt per inactivity episode, not a recurring two-minute alarm.
Speech or an explicit HA request can re-arm a later episode; the sweep's own
motion, its speech and ordinary camera movement do not do so.

The scan cooperates with other tasks. New user interaction invalidates its
evidence. Photos, enrollment, object requests, manual motion, speech and updates
can prevent/cancel it. Scan/capture time and image age are bounded. Local camera
observation must be enabled, and selected frames are sent to Gemini; no camera
streaming endpoint is opened.

The prompt asks one short question about an object visible in these new views.
It must stay silent for unclear/empty images, avoid guessing people's identities
or activities, and treat text inside images as observation data. The autonomous
turn may set an OLED emotion but cannot authorize home controls, another photo,
memory edits or face enrollment. Model interpretation can still be wrong.

The display can become drowsy during inactivity; the observation routine can
briefly hold an eligible look-around. Sleep eyes remain visual behavior, not a
deep-sleep power budget or an implemented local wake-word model.
