# UI and first-boot wizard

Status: wizard + tabs verified in the Step 0d hardware gate;
fine details (tap targets, page-open time) hardware-gated.

## Requirements

- R1. Tabs: Home (face), Music, Radio, Settings. Settings holds
  Character picker, Wi-Fi, Muse/token status, Setup guide
  re-run, reset.
- R2. First-boot wizard: Bluetooth pairing (only if token found)
  → Wi-Fi (only if not done via Bluetooth/wifi.txt) → character
  choice. Each step skippable/auto-skipped; one done-marker;
  re-runnable from Settings; factory reset clears it.
- R3. BOOT button: push-to-talk on Home; on Settings/Radio tiles
  returns to face without recording. Reset is a two-tap Settings
  entry, not a button hold.
- R4. Attention-grabbing behaviours off by default; errors say
  plainly what went wrong and what to do, with a self-serve
  escape.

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

## Tests

| Invariant | Test |
|---|---|
| I1, I2 | Source-contract: `firmware/sdk-overlay/esp32/tests/test_wizard_first_boot_contract.py` (deferred jump, layout-before-set-tile, active-tile gating, flush-black tiles/pages, hidden empty caption). Run: `python3 -m unittest discover -s firmware/sdk-overlay/esp32/tests -p 'test_*.py'`. |
| I1, R2 | HARDWARE-GATED — fresh NVS boot: wizard visible + swipeable, skips remembered, re-run from Settings, paired+Wi-Fi unit shows no wizard. |
| I3, I4 | HARDWARE-GATED — tap accuracy at screen corners, single-tap responsiveness, grid scroll vs double-tap select. |
| R3, R4 | HARDWARE-GATED — BOOT on each tile; error captions plain + actionable. |
