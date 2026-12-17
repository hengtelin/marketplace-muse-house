# Batch flashing (many boards, no confirmation clicks)

Status: queue package delivered 2026-12-16 for the 20-unit group
flash of v1.5; untested on real Windows at delivery — suggested
first run is a 2-board batch with 2–3 boards plugged in (powered
hub for 3). Flash semantics: [ota-update.md](ota-update.md) and
the README segmented/merged section.

## Requirements

- R1. Pipeline, not parallel: plug boards in one by one (up to ~3
  at once), unplug finished ones, the script keeps going. No
  per-board confirmation clicks.
- R2. Each board is auto-detected by chip and MAC; only ESP32-S3
  (FNK0104B / ES3C28P) boards are flashed — an ESP32-P4 board on
  the same hub is never mis-flashed.
- R3. The flash is the segmented four-file write (bootloader
  `0x0`, partition-table `0x10000`, ota-data `0x1d000`, ota
  `0x20000`), which skips NVS and preserves Wi-Fi / token /
  pairing / settings. A merged-image mode exists for first
  flash / recovery and is labelled as wiping them.
- R4. Every board is logged to a persistent
  `flash-batch-log.csv`. A MAC already flashed with the same
  version is skipped, and skips do **not** count toward the batch
  total; resume with the remaining count.
- R5. A failed board does not block the queue: replugging it
  retries it.
- R6. Firmware flashed in batch is tokenless, always. Each owner
  supplies their own token afterwards (setup page / `token.txt`);
  no token is ever in a batch image or script.

## Invariants

- I1. Never flash a non-S3 chip with the S3 image. Origin: mixed
  boards on one desk (S3 group units + P4 spike), COM ports change
  between boards and sessions — port names are never assumed.
- I2. A skip must not inflate progress. Origin: counting skips
  toward 20 would silently under-flash the group.
- I3. Segmented preserves, merged wipes — the script's labels say
  so plainly. Origin: earlier docs wrongly claimed a merged
  reflash preserves NVS (corrected 2026-12-16).

## Tests

- HARDWARE-GATED (Windows): first run a 2-board batch with 2–3
  boards; confirm auto-detect, segmented flash, log rows, skip on
  replug of a finished board, retry after a deliberate failure
  (unplug mid-flash), and that a P4 board is ignored.
