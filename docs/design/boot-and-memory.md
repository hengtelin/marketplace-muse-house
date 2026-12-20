# Boot and memory

Status: verified on hardware 2026-12-09 (Step 0d build). PSRAM
optimization shipped in v1.6.0 (2026-12-19), board check owed.
Board: see [../../HARDWARE.md](../../HARDWARE.md).

## Requirements

- R1. Display comes up first with a visible splash ("WAKING UP…" →
  "Starting audio…") before audio/UI build; no long black screen.
- R2. Audio failure degrades: idle face + plain-language caption
  ("Audio unavailable: <reason>"), retries, never a parked ERROR
  state, never blocks boot.
- R3. Boot logs per-stage heap (start/board/audio/ui/voice) over
  serial so predicted-vs-actual RAM can be checked.
- R4. Large buffers live in PSRAM (8 MB); internal SRAM (~512 KB)
  is reserved for DMA, stacks, Wi-Fi/BLE/TLS working set.
- R5. PSRAM is budgeted like internal RAM (v1.6.0): static PSRAM
  bss plus runtime must leave contiguous headroom — total free is
  not enough (a fragmented ~100 KB free once failed a 64 KB OTA
  check allocation). One core-owned shared app framebuffer
  (153,600 B, zeroed on open; Clock keeps its private background)
  replaces per-app framebuffers; Settings previews and Taiko
  pools allocate lazily on entry and free on exit; the OTA check
  streams its JSON through a ~5.5 KB parser instead of buffering
  it. Together these return ~1.6 MiB of static/idle PSRAM.
  Health reporting includes largest free block (internal + PSRAM),
  not just totals.

## Invariants

- I1. Plain static arrays land in internal RAM. Any buffer >~1 KB
  that is not DMA/internal-only must carry `EXT_RAM_BSS_ATTR` (or
  equivalent). Origin: ~58 KB of avatar/SD buffers were plain
  statics; internal heap was exhausted before boot ordering
  mattered — audio "out of memory", QR black box, slow black boot.
  Fix returned exactly 57,760 B (`.dram0.bss` 100,960 → 43,200 B,
  linker-map verified).
- I2. The sdkconfig PSRAM flag alone does not move `.bss` to
  PSRAM; explicit annotation is required. Origin: bench finding,
  2026-12-07.
- I3. Audio DMA buffers are internal-only (`MALLOC_CAP_INTERNAL |
  DMA`); audio init must not be the last claimant on a fragmented
  internal heap. Origin: Step 0b/0c "out of memory" on fresh board.
- I4. Audio init failure must clean up in reverse order (I2S
  channel, codec interfaces) so retry can succeed; no leaked
  channel, no NULL-speaker dereference in radio/SD write path.
  Origin: Step 0b proven defects.
- I5. Display/backlight init precedes any retrying subsystem;
  backlight duty 0 until first frame reads as "dead board".
  Origin: Step 0c black screen report.
- I6. Zero-sum rule: freeing internal RAM for one subsystem must
  not starve another; check largest free block, not just total.
- I7. No large always-resident pool for an occasionally-open
  screen. Origin: by v1.5.2 static PSRAM bss was ~2.95 MiB
  (Settings previews ~482 KiB, Taiko pools ~520 KiB, per-app
  framebuffers ~750 KiB, rig ~520 KiB) and free PSRAM measured
  ~102,824 B fragmented, so the OTA check OOMed on a ~10–15 KB
  JSON. Lazy/shared allocation (R5) is the fix; re-adding a
  resident pool needs a largest-block measurement, not a total.

## Tests

| Invariant | Test |
|---|---|
| I1, I2 | Automated per build: `python3 tools/check_ram_budget.py <build>/muse-gadget.map` (asserts `.dram0.bss` ≤ 49,152 B and `.ext_ram.bss` in PSRAM window 0x3c2xxxxx). |
| I3, I6 | HARDWARE-GATED — serial boot capture: `audio ready` before UI, heap stage lines show internal free/largest block with margin at every stage. |
| I4 | GAP — proposed: host test with failing codec/I2S stubs asserting cleanup order + retry success. Today: code review + hardware caption check. |
| I5, R1 | HARDWARE-GATED — cold boot: splash within ~1 s, face follows, no black screen. |
| R2 | HARDWARE-GATED — boot with audio forced unavailable: face + caption, BOOT still works, no ERROR park. |
| R5, I7 | Host: streaming OTA parser tests (21/21 + 3,000-payload fuzz, 0 mismatches). HARDWARE-GATED — health free/largest-block before-after on v1.6.0; open/switch/resume games + Clock, reopen Settings pickers, Taiko SD play/exit/reopen, live OTA check. |
