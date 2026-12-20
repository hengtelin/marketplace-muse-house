# Voice Actions — what the gadget does when you talk to it

Status: routing skill + `device.guide` + timer/alarm labels in
v1.6.2-beta.2 (published beta prerelease, board check owed). Capability roadmap
below is design only unless marked shipped.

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
7. **Spoken ring label** — TTS is server-side; gadget cannot
   speak the label offline. Display label (shipped) is the
   local answer; Muse-side reminder can speak via bubble+audio
   only while online.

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

## Board checks owed (beta.2)

device.guide appears in describe and returns guide; timer label
countdown/TIME UP layout (short, 40-char wrap, non-ASCII);
alarm label persist across reboot; label cleared on cancel/new
timer; voice end-to-end "remind me in 1 minute to test" rings
with label; PSRAM health vs beta.1.
