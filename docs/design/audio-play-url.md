# Spoken replies (`audio.play_url`) — design

Status: beta candidate, embedded version 1.6.2-beta.11 (stacked on
the beta.11 Customize/Settings changes). Not published.

## Why

Board check on beta.10: SPEAKING caption, no sound (chirp fine,
volume 50, speaker on). Root cause: the chat session has no TTS
endpoint. `start_tts()` in `muse_chat_session.cpp` paces the reply
text with silence frames; `muse_voice.c` writes those frames and
flips to SPEAKING, so the gadget looked like it was speaking while
playing silence. There is no on-device or server TTS to turn on.

Fix: Muse speaks by sending audio. New unit command over the Wi-Fi
Noise channel:

```
audio.play_url {url: "https://…/reply.mp3", caption: "reply text"}
```

Muse synthesizes the reply (its own TTS), hosts the MP3 at an
https URL it controls, and calls this as soon as the reply text is
ready. `device.guide` and the `commands_v2` registration say so, so
any Muse paired to the gadget learns the route. The gadget never
claims to have spoken when the call errors.

## Behaviour

- Download-then-play: the clip is fetched whole into PSRAM first
  (https only, redirects must stay https, max 5 hops, 60 s
  deadline, 4 MiB cap), then decoded with minimp3, downmixed and
  resampled to the speaker's 16 kHz mono, and written through
  `muse_audio_write()` — the radio's decode path
  (`muse_play_url_proto.h`, shared with the host test). Speech
  clips are small; downloading first trades a little start latency
  for no network underruns mid-sentence. Not a streaming player:
  max 180 s played.
- While downloading: mode THINKING (from idle), caption shown.
  While playing: mode SPEAKING with the live playback level, so
  character/face mouths move with the voice.
- Volume and speaker-off mute are respected exactly like a voice
  reply (`muse_audio_write`): muted, the caption paces in silence.
- Async result when playback ends: `{played, stopped, superseded,
  bytes, played_ms, sample_rate, channels, caption_shown, speaker,
  volume}`. Errors carry a code (`insecure_url`,
  `insecure_redirect`, `http_error`, `too_large`, `too_long`,
  `not_mp3`, `download_failed`, `timeout`, `busy`,
  `audio_unavailable`, `speaker_error`, `out_of_memory`) plus HTTP
  status/bytes/ms in the message. Advertised timeout 240 s.
- A newer `audio.play_url` supersedes the current/queued clip
  (its result says `superseded`).
- Refused up front (`busy`) while the alarm/timer is ringing or
  the user is mid-recording (LISTENING).

## Speaker ownership

One owner at a time, same etiquette as radio/SD:

- Starting a clip stops radio and SD music.
- Push-to-talk (including barge-in during a reply turn), the
  alarm/timer ring and its preview, radio/SD playback, Taiko
  countdown and OTA check/install stop the clip. Its result says
  `stopped` with the ms actually played.
- The voice pipeline's silence pacing yields while a clip speaks:
  `hatch_reply()` consumes the turn's silence frames by delay
  instead of writing them (writing would chop the speech with
  silence chunks), does not overwrite the clip's caption, does not
  zero its level, and `go_idle()` leaves mode/caption to the
  player, which settles to idle when the clip ends. The end-of-
  note chirp is skipped while a clip is speaking.
- Speech wakes the gadget (screen + codecs) and pokes while
  playing so auto-sleep/resting cannot power the codecs down
  mid-clip. Wi-Fi power save is off during the download, restored
  after (muse_link may re-apply its own mode; acceptable, as with
  the radio).

`unit.get_config` gains `audio: "idle" | "buffering" | "speaking"`.
`file.put_url` SD installs also defer while a clip is active
(the existing `playing()` guard).

## Files

- `components/muse/muse_play_url.{c,h}` — player task, download,
  ownership, result callback.
- `components/muse/muse_play_url_proto.h` — pure core: https
  validation, resampler, minimp3 pump with the chat session's
  hold-back (minimp3 drops a frame whose next header is not yet
  visible). Host-tested by `tests/test_play_url.py` against the
  embedded `test_reply.mp3` (24 kHz mono: 153 frames, 3.67 s at
  16 kHz, audible RMS/peak/level; abort, junk, URL table).
- `main/unit_control.c` — dispatch, validation, async result,
  guide text. `main/noise_control.cpp` — registration + schema.
- Stops/gates: `muse_voice.c`, `muse_alarm.c`, `muse_radio.c`,
  `muse_sdplay.c`, `muse_github_ota.c`, `apps/app_taiko.c`.

## Known limits / board checks owed

- Needs Muse to host the MP3 at a URL the gadget can fetch
  (public https or signed URL; the gadget sends no credentials).
- Download-then-play: start latency is the full download.
- Other game beeps (Mario/Raiden/Flappy synth) do not stop a clip;
  starting a game mid-clip can mix. Radio/SD/Taiko/alarm/PTT are
  covered.
- Board check owed: real clip audibility at volume 50, caption +
  SPEAKING mouth, PTT barge-in stop, alarm stop, muted caption
  pacing, supersede, error caption on a bad URL. Host tests cover
  decode/abort/validation only — no speaker was heard here.
