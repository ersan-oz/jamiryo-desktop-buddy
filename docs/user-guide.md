# Using Jamiryo

## Daily use

Switch on the completed robot using its verified normal power arrangement.
Allow it to connect to Wi-Fi and Gemini before trying voice conversation. OLED
eyes and local movement reactions are independent of online AI availability.
Automatic head attention follows visible movement rather
than requiring a face. It depends on its saved setting, mounting direction and
current activity. Keep fingers, cables and objects clear of the rotating head.

The default persona is Turkish, curious and mildly grumpy. Replies are short.
These are example requests; they are not guaranteed fixed keywords:

| Try saying | Intended action |
| --- | --- |
| “Merhaba Jamiryo, nasılsın?” | Start a short conversation |
| “Sağa döner misin?” / “Sola döner misin?” | Request a bounded right/left head target |
| “Önüne bak.” | Return toward the center |
| “Bir etrafı kontrol etsene.” | Look-around sweep and settle |
| “Ne görüyorsun?” | Obtain a current image for a visual answer |
| “Bardak nerede, ona bakar mısın?” | Search stopped head views and aim approximately toward the object |
| “Fotoğraf çekip telefonuma gönder.” | Fresh photo plus OLED shutter effect and HA phone notification |
| “Salon lambasını kapat.” | Explicit HA Assist action, if that actual target is exposed and resolvable |
| “Ev kurulumunu aç.” | Open the setup Wi-Fi through the available tool |

Commands are interpreted by Gemini and validated locally. The robot should
explain unavailable/ambiguous results rather than claim success from a spoken
answer alone. Confirm the physical result of home controls and motor direction.

## Automatic motion attention

Enable **Kafa taraması ve hareket takibi** in robot setup and check the mounting
direction. If sleepy, speak to wake the robot and wait for its reply. Leave it
stationary, then move a hand or object slowly on each side of camera view at
about 30–60 cm. Eyes lead small eased head corrections. Listening/thinking can
continue during tracking; microphone VAD no longer freezes the turn halfway.

A stationary person/object supplies no new motion target. A television, curtain
or another moving object can attract attention. This does not determine who is
speaking. Saved face recognition and occasional name greetings remain separate.
The former conversation-start face sweep is no longer armed.

Manual directions, object searches, photos, enrollment, sleep and updates take
priority. Direction commands hold for about 20 seconds. Playback pauses new
samples; an already started correction can finish. The camera ignores the head's own movement and settling, then rebuilds its baseline. Automatic tracking
does not reset the sleep timer. [Technical details and limitations](motion-tracking.md).

If it does not follow, check that it is awake, camera/tracking are enabled, the
robot is stationary and a manual command has finished. If the direction is
reversed, change the saved **Motor yönü** setting. Test the physical direction
again; software counters do not measure shaft position.

## Expressions and physical interaction

Happy, angry, shy and surprised expressions accompany suitable replies. Eyes
use single, double and slow blinks with varied gaze and small head gestures.
Local character values and reply emotions influence these gestures; they are
not battery measurements or a classification of the user's vocal emotion. Being picked up/moved can show local
`> <` eyes for about three seconds; shaking uses the same inward-facing shape.
The online pickup sentence is deferred during busy turns and can expire. A recent
prototype report says it did not play; this release does not claim that follow-up
issue is fixed. Shake, tilt and pickup are approximate IMU
classifications; sensor thresholds cannot measure exact lift height.

After a period without meaningful interaction, eyes become drowsy, close and
show `Zzz`. Speech or meaningful motion can wake this visual behavior. It is
not battery-saving deep sleep and does not require an exact wake word.

An online startup greeting is requested once per boot after at least ten seconds
when connected and quiet. It is skipped if the user/HA has already started a
conversation or the startup window expires, and is not repeated on reconnect.
The public greeting follows the configured public persona.

## Object-based idle conversation

After roughly two minutes without meaningful interaction, an awake, connected
robot can scan left/front/right and ask one short question about an object it
actually sees. Camera observations must be enabled and the robot must have a
quiet opportunity. It stays silent if no clear object is visible.

This is one attempt per inactivity episode, not a repeating two-minute alarm.
A busy/offline attempt can expire; do not expect a delayed comment much later.
The scan's own motor noise and speech do not re-arm another opener. A new real
interaction can start another episode. See [idle conversation](idle-conversation.md).

## Voice connection and long pauses

The configured model is Gemini 3.8 Live with Puck. Finished speech is submitted
as one temporary audio clip; allow the robot to finish its reply before speaking.
A single clip, including its short lead-in and trailing silence, is limited to
about 20 seconds. Longer clips are discarded and a shorter request is asked for.
The robot does not execute the truncated beginning of a long home command.

Session renewal and retries happen automatically. A rejected resumption can
start a fresh conversation and lose unsaved context. A failed spoken/home request
is not replayed automatically. [Connection details](live-audio.md).

## Memory and faces

With 1.2.64, the People tab links enrolled voices to local faces and per-person HA notes. See [enrollment and privacy](../home-assistant/MEMORY.md).

Explicitly ask Jamiryo to remember or forget a simple fact/preference. Do not
use it as the only copy of important information. Notes are bounded persistent
context, not model training. A new cloud session may lose immediate conversation
history even while explicit notes remain.

Only enroll consenting people. Follow the robot's guided face-enrollment tool
or the corresponding supported USB commands with a user-chosen label. Keep the
face front-lit and visible. A familiar label can trigger an occasional greeting;
false matches and missed faces remain possible. Do not rely on it for security.

## Home Assistant phone features

Install the official HA Companion app, register it with your home, and enable
the intended notification permissions. Select its notification service in the
robot's setup page if more than one phone is available. The photo path uploads
to authenticated HA media. Notification acceptance does not guarantee immediate
phone delivery; remote image loading also needs working HA network access.
Automatic saving to a phone's gallery uses a separate local Android helper;
that helper and its signing material are not bundled in this public source.

The optional native HA dashboard sends questions, read-aloud messages and photo
requests through your existing private HA access, such as Tailscale. Follow the
illustrated [new-home guide](../home-assistant/README.md), or the matching
[Turkish templates](../home-assistant/tr/README.md). Robot setup does not install
this dashboard automatically: each different HA server needs its own helpers,
script and dedicated dashboard.

Write a short draft, save the field, choose **Ask Jamiryo** or **Read aloud at
home**, then press the single **Send message** button. **Request photo** is a
separate shortcut. The **Left / Center / Right** row below it sends direct head
commands without a Gemini request. Install both the updated send script and
dashboard; see [head button setup](../home-assistant/head-controls.md). Wait for completion; failed requests do not replay themselves.
If speech finished without a returned transcript, the panel labels its display
as your requested text. Listen to the actual speaker during handover.

## Moving to another home

Open setup, add or select a home profile, and save that home's Wi-Fi, Gemini
and HA details. Each profile has independent credentials and phone selection.
Repeat the [HA dashboard installation](../home-assistant/README.md) on a new HA
server and test actual phone delivery. A home-profile switch does not copy the
old server's menu or install Tailscale.
Do not give a new owner your pairing registry, flash backup or old personal
profiles. A complete ownership-transfer/reset workflow is not provided here;
plan that separately and revoke credentials that should no longer be usable.

## Charging and updating

Use the charging input of the actual compatible battery board. The prototype
uses a combined TP4056 charger/boost board. A boost converter alone does not
establish load-sharing support. Unless that
board explicitly supports load sharing, turn the robot off while charging.
The firmware has no battery-percentage reading or low-battery alert in this
snapshot. A charger's full-charge LED is not a state-of-charge sensor for the ESP32.

Keep adequate stable power during [Wi-Fi updates](ota.md). An accepted upload
still needs boot/image verification. Preserve the last known-good package.
