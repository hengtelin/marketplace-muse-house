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
