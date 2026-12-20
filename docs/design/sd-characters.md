# SD-loaded characters

Status: built + host-tested; device check pending. Format spec:
[../../firmware/sd-characters/README.md](../../firmware/sd-characters/README.md).

## Requirements

- R1. Drop `/characters/<id>.mchar` on the card, reboot, character
  appears as a card after the built-ins (Settings + wizard).
  Up to 8 load; filename stem = internal id.
- R2. `.mchar` v1 is data-only, CRC32-checked, strict validation
  (sizes, palette, mask, landmarks); exporter converts a
  contributed package without compiling contributed C.
- R3. Double-tap a card to choose it; single tap highlights only;
  Done/Keep-current fallback remains. Applies to built-ins too.
- R4. Selected SD character whose card is removed falls back to
  Mapupu, names the missing character in Settings, restores on
  card return + reboot.

- R5. Character-only creators need no ESP-IDF: a prebuilt
  tokenless BIN (name/SHA256 in README) is flashed once and
  characters iterate via `.mchar` on SD. The BIN is a Release
  asset, never committed, and must verify tokenless before
  distribution.

## Invariants

- I1. Invalid files are skipped with a log/Settings note — never
  crash, never block boot. Parser allocates nothing; all
  truncations/mutations rejected safely.
- I2. Resolution is by character id, never by boot-local slot;
  NVS values for built-ins are append-only, never reused.
- I3. Grid scrolling never selects; double-tap needs same card,
  ≤400 ms, ≤12 px, no drag. Origin: scroll-to-bottom-to-select
  was the UX complaint; tap/scroll ambiguity is the bug class.
- I4. Flagged deviation (owner acceptance pending): SD selection
  survives unpair/reset — only erase-flash or picking a built-in
  forgets it. Documented in the how-to with giveaway guidance.
- I5. Reserved ids (built-ins) cannot be shadowed by SD files.

## Tests

| Invariant | Test |
|---|---|
| I1, R2 | Host tests in build workspace (parser ASan/UBSan, all truncations, mutation fuzz, exporter round-trip) — GAP: ship under `firmware/sd-characters/tests/` and link exact commands. |
| I3 | Tap-logic host test in build workspace — GAP: ship with parser tests. HARDWARE-GATED: scroll grid, single vs double tap, Done keep-current. |
| R1, R4, I4, I5 | HARDWARE-GATED — sample `.mchar` sixth card, remove card → fallback + note, reinsert → restore, corrupt file skipped, wizard double-tap. |
| I2 | Source review + manifest check (`characters/manifest.json` append-only). |

## FACE TLV (2026-12-19, shipped v1.6.1)

Skippable section 0x8001, 4 bytes: `face_style` u8 (0 arc happy,
1 flat-bar deadpan happy) + 3 reserved zero bytes. Old firmware
skips it (arc happy); exporter emits it only when the rig data sets
`.face_style = 1`. No version bump.

## FACE1 TLV (2026-12-19, shipped v1.6.1)

Skippable section 0x8002, 4 bytes: version u8 = 1, flags u8
(bit0 voice eyes, bit1 voice mouth), eye_role u8 (0 = sample the
baked eye colour; 1..31 = palette role to stamp, declare C_IRIS
only when trusted), reserved zero. Absent = legacy character:
firmware must not stamp voice eyes/mouth (baked face + blink/
happy/X only), regardless of firmware version. Old firmware skips
the unknown skippable TLV. Exporter emits it only when the rig
source declares `.face1_flags` (new characters default to
declaring after five-state validation; legacy characters migrate
one by one) and refuses a voice-mouth declaration when neither
baked mouth pixels below the eyes nor a face-mask landmark exist.

## Large ring eyes (face3, 2026-12-19, shipped v1.6.1)

No `.mchar` format or declaration change. A baked eye drawn as a
large iris-role ring/disc (13-18px, roughly square, centred on the
eye landmark; Bangboo 15x15) is measured by the firmware as a
connected component, so happy/blink/X erase the whole ring and
stamp only the arc/curve/X in the sampled eye colour. Legacy
characters with such eyes are fixed by firmware alone -- no
re-export or re-push -- and the FACE1 opt-in above is unchanged:
without a declaration they still get no voice eye/mouth stamps
(baked face in listening/thinking/speaking, blink/happy/X only).
Eyes outside the size/aspect/centroid envelope (e.g. tall big
eyes) keep the previous fallback geometry.
