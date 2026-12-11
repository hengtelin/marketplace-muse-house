# Radio and SD music

Status: built; smoothness hardware-gated. Known defect: ~0.5 s
gap roughly every 30 s on radio (ring underrun/rebuffer) —
firmware issue, not board defect, root cause not yet proven.

## Requirements

- R1. Internet radio: five ad-free direct MP3 streams, tap station
  to play, Prev/Stop/Next, now-playing with stream titles, volume
  on the tile.
- R2. SD MP3: scans card root + `/music` (subfolders = playlists),
  folder menu, playback wraps within the current playlist,
  auto-advance, CJK filenames render.
- R3. Radio and SD playback stop each other; both stop for
  push-to-talk and stay off after the reply.

## Invariants

- I1. Decoder is MP3-only: stations must be direct MP3 streams
  (no AAC/HLS). Verify a new station's stream format before
  adding it.
- I2. Playback ring buffer (512 KB) lives in PSRAM; Wi-Fi power
  save off while playing. See
  [boot-and-memory.md](boot-and-memory.md) I1.
- I3. Track cap 256 — the old 64 cap silently hid folders; caps
  must fail visibly, not truncate silently.
- I4. Audio write path tolerates audio unavailable (NULL guard);
  playback UI must not crash when audio init failed.
  Origin: Step 0b NULL-speaker dereference risk.
- I5. SD music mount is lazy and must not fight the boot-time SD
  import mount (token/wifi/characters unmount first).

## Tests

| Invariant | Test |
|---|---|
| I1 | Manual stream check per station (format + direct URL); GAP: script probing station URLs' content type. |
| I3, R2 | HARDWARE-GATED — card with >64 tracks across folders: all listed, wrap within playlist, CJK names scroll. |
| I4 | HARDWARE-GATED — boot with audio unavailable, open Radio/Music: no crash, plain caption. |
| R1, R3, gap | HARDWARE-GATED — full song smoothness + ~3 min serial log to discriminate gap cause; station switch pre-roll; BOOT stops playback. |
| I2, I5 | Code review + boot serial heap lines; GAP: map check (see boot-and-memory I1). |
