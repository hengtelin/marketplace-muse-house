# Taiko SD song packs

Status: shipped (v1.4/v1.5). Song list is drag-scrollable big
minimum-clickable rows (gestures are imprecise; avoid mistouch),
VOL 1–10, and v1.4 widened the 3-2-1 count-in windows. Pack
offset calibration on hardware is still owed.

## Requirements
- R1: Everything song-related lives on microSD, not in firmware:
  `/music/taiko/<slug>/` holds `song.json` (title/artist/genre,
  BPM or tempo map, bars, offset_ms, count_in_beats, stage decor +
  colours), `audio.mp3`, `chart.json` (notes), `lyrics.json`
  (karaoke lines), `dance.json` (Rig2 move sequence), and an
  optional `bg.rgb565` stage image (raw little-endian RGB565,
  at most 172x213).
- R2: Firmware is a generic engine + loader: it scans packs,
  lists them in a paged menu, plays the pack audio, renders the
  stage from pack colours/decor/bg image, and judges the chart.
  Adding a song never needs a firmware change.
- R3: One simple built-in stage stays in firmware (synthesized
  rhythmic piano, no audio file — chiptune was rejected as too
  electronic) so the app works with no card.
  All other songs are packs the user copies to the card.
- R4: Timing semantics: audio starts at count-in start; beat 0 is
  after `count_in_beats`; `offset_ms` shifts notes later vs audio
  for per-song calibration. Tempo map `[[beat,bpm],...]` overrides
  the base BPM.
- R5: Best score persists per pack slug in NVS (`tk_<slug>`).
- R6: Invalid packs are skipped with a log line; missing audio
  shows SD AUDIO MISSING on stage instead of silent failure.

## Invariants
- I1: No song data in firmware beyond the built-in synthesized-
  piano fallback. Packs carry no licence information; lyrics are
  optional. (Origin: Lin, 2026-12-15 — stage/chart/lyrics were
  hardcoded per song and every new song needed a rebuild.)
- I2: The loader is bounded: at most 24 packs, shared note/lyric/
  dance/tempo pools, 256 KB per JSON file; a failed pack rolls its
  pool counters back so later packs still load.
- I3: A bg image carries its own static decor; the renderer only
  draws animated decor over it (no double-drawn torii/curtain).
- I4: Pack audio plays once by path and never advances into the
  SD player's track list.

## Tests
- Host sim: `taiko-app/pack-sim/sim_pack.c` compiles the real
  `muse_taiko.c` + `muse_taiko_pack.c`, scans the migrated packs,
  autoplays every pack to CLEAR (built-in + 6 SD packs, 0 misses).
- Pack validator: `taiko-app/song-packs/taiko_pack.py validate`
  over the SD tree; all 6 migrated packs pass.
- HARDWARE-GATED: card scan timing vs the SD player worker mount,
  pack audio start latency vs chart (offset_ms calibration),
  bg image load, best-score persistence, frame rate with bg +
  dancer. Board check: copy `music/taiko/` to card root, open
  Taiko, confirm 7 songs listed, play one SD pack and the
  built-in, reboot and confirm BEST survived.
