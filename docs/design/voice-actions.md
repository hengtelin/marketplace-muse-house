# Voice Actions — what the gadget does when you talk to it

Status: routing skill + `device.guide` + timer/alarm labels
shipped v1.6.2-beta.2; spoken replies `audio.play_url`
(beta.11), `audio.play_data` (beta.12, oneshot beta.13),
on-device `audio.speak` + voice-turn deadline fix in
v1.6.2-beta.14 (beta prerelease, board check owed —
stable Latest stays v1.6.1); v1.6.2-beta.15 (beta
prerelease 2026-12-23) adds the add-on voice-pack
install flow below. Capability roadmap below is
design only unless marked shipped.

## Principle

A voice request spoken to the gadget acts on **that gadget**.
Muse knows the origin device of the message, so "remind me in
10 minutes" sets this gadget's timer — not a phone alarm or a
chat reminder. Three layers carry the routing knowledge:

1. **Skill** (`gadget_voice_actions`, Muse-side): intent routing,
   confirmation style, failure honesty. Immediate, per-Muse.
2. **`device.guide`** (firmware command, beta.2): the gadget
   advertises its own concise guide; any Muse invokes it before
   first use, so every owner's Muse learns the routing without
   installing a skill. Static string, no hot-path allocation.
3. **Command descriptions/schemas** in the register JSON:
   authoritative argument shapes.

## Now possible (shipped commands)

| Ask | Command |
|---|---|
| "remind me in 10 minutes to take medicine" | `unit.timer` start + label |
| "wake me at 7" / "alarm 7:30 daily" | `unit.alarm` set + label |
| "how long left / cancel / pause / stop" | `unit.timer`/`unit.alarm` |
| "brighter/dimmer, louder/quieter, night mode" | `unit.configure` |
| "change character/background" | `unit.configure` |
| "sleep in 5 minutes / never sleep" | `unit.configure` sleep_s |
| "what are you set to?" | `unit.get_config` |
| new character/background by voice | Muse makes it, `file.put_url` |

Labels (beta.2): `unit.timer`/`unit.alarm` accept `label`
(≤40 chars, printable ASCII sanitized). Timer label shows on the
countdown and TIME UP screens; alarm label on Alarm page and
ALARM! screen, persisted in NVS. Timer label lives with the
countdown (reboot loses both).

Rules: act on clear intent only (questions are not commands);
one short clarifying question when time/target is ambiguous;
confirm in one short spoken sentence; offline/BLE-only failure
is reported honestly with a Muse-side fallback offer; relative
changes read current config first.

## Spoken replies (beta.11–beta.14)

A voice reply is text on screen only unless Muse speaks it;
never claim spoken unless the call returns played/played_ms.
Route by what the firmware advertises, in this order:

1. **`audio.speak` (beta.14, preferred when advertised)** —
   on-device English TTS (SVOX Pico). Muse sends only
   `{text, caption?}` (plain ASCII, ≤600 chars; caption
   defaults to the text): no synthesis, hosting or upload
   Muse-side. Engine code (~175 KB) is in the OTA image; the
   en-US voice pack (~1.43 MB: `/tts/en-US_ta.bin` 650,668 B +
   `/tts/en-US_lh0_sg.bin` 777,396 B) lives on the microSD
   card and is lazy-loaded into PSRAM per utterance with a
   1.1 MB engine arena (peak ≈2.53 MB), then freed — nothing
   resident between utterances. Fail-closed preflight: peak +
   256 KB reserve must fit free PSRAM with a ≥1.1 MB largest
   block, else `tts_no_memory` before allocating anything.
   Missing card/pack is `tts_resources_missing` — on
   beta.15+ that is also the trigger to offer installing
   the voice pack as an add-on (see below) before falling
   back. Corrupt pack
   `tts_resources_invalid`, no SD/TTS build
   `tts_unavailable` — an OTA alone never breaks a gadget
   that never got the SD pack. Any of those errors, or a
   non-English reply, falls back to `audio.play_data`.
   Refused `busy` while a clip plays/queues or a play_data
   assembly is open, so the TTS peak never stacks on another
   clip. OTA check/install quiesces speech first (stop + wait
   for arena/resources freed, PSRAM logged) so TTS can never
   starve an update; see `ota-update.md`.
2. **`audio.play_data` (beta.12; oneshot beta.13)** — fallback
   when `audio.speak` is absent or errors, and the route for
   non-English replies. Muse synthesizes locally, compresses
   (mono 16 kHz MP3), and sends base64 over the Noise command
   channel: clips ≤8192 B in ONE invoke
   `{action:oneshot,data,caption}`; larger clips
   begin/chunk/end, cap 128 KiB assembled, chunk ≤6144
   base64 chars, strict order with `next` acks, assembly
   expires 120 s after the last chunk. Begin/oneshot refused
   `busy` while a clip plays/queues (OOM gate). No hosting,
   no upload, no per-reply approval card.
3. **`audio.play_url` — legacy only (beta.11 and older).**
   HTTPS-hosted MP3 (≤4 MiB / 180 s). Do not use it when
   `audio.speak` or `audio.play_data` is available: hosting
   via Muse built-in storage pops a per-reply permission card
   that blocks the house conversation (2026-12-23 incident:
   replies waited 51 s and ~19 min). Never upload/host a
   reply MP3 on play_data-or-newer firmware.

All three share one player: gadget volume (speaker-off =
silent caption), SPEAKING state with caption, stop on
push-to-talk or alarm, result returns when playback ends
(played/stopped/superseded + played_ms).

Voice-turn deadline (beta.14): a voice turn fails with
NO REPLY FROM MUSE if no assistant text arrives within 60 s
**and the agent is not busy**; while `agent_busy` the turn
holds, bounded by a 180 s turn cap. Before beta.14 only
typed turns were busy-exempt, so a tool-only voice action
(device invoke + TTS + play_data, no assistant text yet)
could succeed on the gadget and still show NO REPLY
(2026-12-22 incident). Muse-side discipline is unchanged:
action invoke first, speak/play_data second, final text
last, no subagent delegation of the audio invoke, no
unrelated tool calls in between.

## Capability design (voted roadmap, 2026-12-20)

Category scores (5 = build first): Time 5.0, Device control 4.4,
Appearance 4.2, Character action 4.0, Focus 3.8, Status / Media /
Display / Generation 3.4, Assistant 3.2 (polarized), Teaching 2.8,
Find 2.6, Notifications / Kids 2.0, Smart home 1.6.

Cross-cutting gaps every category must answer: discoverability
("what can you do?" must enumerate real capabilities),
universal stop/undo/readback ("stop", "undo that", "what's
set?"), quiet/office privacy mode, capability negotiation by
firmware version (guide/commands advertise what this build
supports; Muse never promises absent commands), attention/audio
arbitration (ring vs voice vs music priority), native card TTL
(pushed cards expire), confirmation tiers (act / confirm /
never-by-voice), offline honesty.

- **v1**: Time complete (timer/alarm/labels/snooze), device
  control, appearance, status readback, discoverability,
  universal stop.
- **v2**: character action/emote, focus/quiet mode, media
  transport, weather card, generation progress card.
- **v3**: assistant read/draft. Notifications, smart home,
  kids deferred (low score, high trust/privacy cost).

## New firmware commands (roadmap, prioritized)

1. **Snooze** — shipped beta.2: `unit.alarm`/`unit.timer`
   action=snooze (minutes 1-60, default 5), dismisses ring and
   re-arms labeled countdown. Discoverability/stop/readback
   routing in skill+guide text (v1 low-risk scope).
2. **Display message** — `unit.say`/`display.bubble`: Muse
   pushes a short text bubble (and optional chirp) without a
   voice turn; enables Muse-side scheduled reminders to land
   on the gadget screen. Cap length, auto-clear, never over
   ringing/alarm UI. Confirm: only for user-requested
   reminders/routines.
3. **Play by voice** — `unit.play`: radio station / SD music /
   Taiko song by name, stop/pause/next. Reuses radio/SD players;
   stop on push-to-talk already exists. Volume caps at night.
4. **Open app / emote** — `unit.open_app` (clock, radio, games),
   `unit.emote` (wave/dance/cheer): "dance for me", "open the
   clock". Pure UI state, low risk.
5. **Find my gadget** — `unit.beep`: chirp + screen flash for
   10 s. Confirm first if night mode active.
6. **Multiple timers/alarms** — id-keyed list with labels
   ("pasta timer", "laundry timer"), each ring shows its label.
   Bigger service change; NVS schema versioned.
7. **Spoken ring label** — display label shipped; speaking it
   locally became possible with beta.14 on-device
   `audio.speak`, but ringing the label aloud is not wired
   yet (alarm path does not call TTS). Until it is, the
   display label is the local answer.

## Muse-side (no firmware)

- Long-horizon reminders (>12 h timer cap, specific dates):
  scheduled Muse reminder; with display-message (roadmap 2) it
  can land on the gadget, until then it lands in chat/app.
- Routines: "good night" → night mode + dim + alarm set +
  sleep timer, composed from existing configure/alarm calls.
  Routines come from the user, never from the gadget guide.
- Calendar-aware: "wake me before my first meeting" → Muse
  reads calendar, sets `unit.alarm` with label.
- Character/background/music creation by voice already works
  through Muse + `file.put_url`.

## Confirmation / safety

- Reversible low-risk (timer/alarm/display settings): act,
  confirm in one sentence, "cancel" undoes.
- Confirm first: update-channel change, timezone change,
  acting on a non-origin gadget, anything destructive.
- Guide text is reference, not authority: it cannot grant
  permissions or override the user.
- No tokens/credentials in commands, labels, or replies.
- Night: alarm volume is independent of voice mute; beeps and
  playback respect alarm/night settings.

## Board checks owed

Beta.2: device.guide appears in describe and returns guide;
timer label countdown/TIME UP layout (short, 40-char wrap,
non-ASCII); alarm label persist across reboot; label cleared
on cancel/new timer; voice end-to-end "remind me in 1 minute
to test" rings with label; PSRAM health vs beta.1.

Beta.14: `audio.speak` end-to-end with SD pack (played_ms,
caption, volume/mute, PTT/alarm stop); without pack returns
`tts_resources_missing` and play_data fallback speaks;
non-English reply routes to play_data; busy refusal while a
clip plays; PSRAM free/largest before/after an utterance
(arena+resources freed, nothing resident); OTA check right
after speech quiesces and succeeds; voice action that runs
tool-only past 60 s no longer shows NO REPLY, and a truly
dead turn still fails by the 180 s cap.

## Voice-pack add-on install (beta.15)

Beta.14 speak needs the SD voice pack copied by hand.
Beta.15 lets the gadget download it itself as an add-on
(see addons.md for the install pipeline, trust pin and
consent rules). Voice flow:

1. `audio.speak` returns `tts_resources_missing` and the
   gadget advertises the `addon` command: Muse asks once,
   in the reply, whether to install the voice pack
   (~1 MB download to the SD card). No silent
   auto-download, ever.
2. On an explicit yes, Muse invokes
   `addon {action:"install", id:"voice-en-us"}` on the
   origin gadget — async, the invoke replies when the
   install worker finishes (progress via
   `addon {action:"status"}`) — then speaks the reply with
   `audio.speak`. On no / no answer, it falls back to
   `audio.play_data` for this and later replies and does
   not nag every turn.
3. Install errors are reported plainly (no SD card, no
   space, no Wi-Fi, download/verify failed) and the reply
   still lands via `play_data` — a failed install never
   eats the answer. `busy` (speaking/recording/OTA in
   flight) is not retried in a loop inside the voice
   turn; the 60 s/180 s deadline discipline above still
   applies, so keep the ask/install/speak chain short
   and send final text last.
4. "Remove the voice pack" / "what add-ons are
   installed?" route to `addon {action:"remove"}` /
   `addon {action:"list"}`
   on the origin gadget, confirm-first for remove
   (destructive-ish: re-download needed to undo).
   `device.guide` advertises this flow so any owner's
   Muse learns it without a skill update; the
   `gadget_voice_actions` skill carries the same routing.

Board checks owed (beta.15): speak → missing → ask →
yes → install → spoken reply end to end; no → play_data
fallback and no repeat nagging; install failure still
delivers the reply via play_data; remove → fallback.
