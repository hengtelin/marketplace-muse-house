# UI and first-boot wizard

Status: shipped in v1.5; ghost2 display work and wave-as-first
Home action shipped in v1.5.2 (2026-12-19). Wizard + tabs verified
in the Step 0d hardware gate; introduction power-cycle, ghost2
settled-vs-motion, and wave board checks owed.

## Requirements

- R1. Tiles: Home, Apps, Music, Settings (Radio lives in Apps).
  Settings holds Character picker, Background picker, Wi-Fi,
  Muse/token status, Software update, Setup guide re-run, reset.
- R2. First-boot wizard starts with Ana Bear's introduction
  (Welcome lines); the introduction **reappears after a power-cycle
  until Skip or completion**. Then token → Muse pairing (pairing
  auto-connects Wi-Fi) → manual Wi-Fi only if there is no pairing →
  character choice. Fastest setup: a computer joins the hotspot and
  enters token + Wi-Fi, then the phone Muse pairs (no Bluetooth
  setup of a tokenless gadget). Each step skippable/auto-skipped;
  one done-marker; re-runnable from Settings; factory reset
  clears it.
- R3. BOOT button: push-to-talk on Home; on Settings/Radio tiles
  returns to face without recording. Reset is a two-tap Settings
  entry, not a button hold.
- R4. Attention-grabbing behaviours off by default; errors say
  plainly what went wrong and what to do, with a self-serve
  escape.
- R5. First visible Home idle action is WAVE (~4 s greeting,
  native dance move, then the normal idle cycle; epoch is the
  first visible idle frame, not uptime). WAVE is a greeting, not
  part of the Taiko rotation.

## Invariants

- I1. Wizard must never trap the UI invisibly: layout before
  tile jump, deferred one-shot timer, tick gates on active tile
  not scroll position. Origin: fresh-board wizard showed animated
  face, no swipe, dots hidden — every new unit would hit it.
- I2. Tiles/pages are opaque black; no floating shadow rectangle
  over QR/face. Origin: rectangular shadow overlay reports;
  conditional transparency survived one fix round.
- I3. Touch mapping: driver applies mirrors before swap_xy
  (swap_xy=1 with mirror settings as coded in the board file);
  tuning threshold 40 / rate 20 — hard-coded 128/14 needed repeat
  taps. Origin: mis-mapped touch + repeat-tap reports.
- I4. Character grid: scrolling never selects (see
  [sd-characters.md](sd-characters.md) I3); selected vs
  highlighted are visually distinct and survive ticks/scroll.
- I5. A setup page always terminates in success or a failure
  reason with retry — never hangs silently (see
  [wifi-setup.md](wifi-setup.md) I1).
- I6. Ghost2 display path (v1.5.2): full-height 240-line double
  buffer (no 120-line boundary through the character/bubble),
  no LVGL transform layers on wizard/Home (they re-rendered in
  PSRAM and mixed phases), and a scoped settle repaint ~350 ms
  after motion stops. Origin: setup-guidance and Home residual
  ghosting reported 2026-12-17/18 — ILI9341 ~70 Hz scan vs a
  30.7 ms full-screen SPI flush with no TE sync tears in motion;
  ghost2 makes the settled frame clean (harness 0 px diff) but
  cannot fully eliminate motion tearing without TE/faster SPI.
  Do not reintroduce partial-height buffers or transform layers
  on these screens to save RAM.

## Tests

| Invariant | Test |
|---|---|
| I1, I2 | Source-contract: `firmware/sdk-overlay/esp32/tests/test_wizard_first_boot_contract.py` (deferred jump, layout-before-set-tile, active-tile gating, flush-black tiles/pages, hidden empty caption). Run: `python3 -m unittest discover -s firmware/sdk-overlay/esp32/tests -p 'test_*.py'`. |
| I1, R2 | HARDWARE-GATED — fresh NVS boot: wizard visible + swipeable, skips remembered, re-run from Settings, paired+Wi-Fi unit shows no wizard. |
| I3, I4 | HARDWARE-GATED — tap accuracy at screen corners, single-tap responsiveness, grid scroll vs double-tap select. |
| R3, R4 | HARDWARE-GATED — BOOT on each tile; error captions plain + actionable. |
| I6, R5 | Host harness: settled frame 0 px diff. HARDWARE-GATED — wizard/Home settled-clean vs motion-only tearing; wave is first Home action after boot. |
