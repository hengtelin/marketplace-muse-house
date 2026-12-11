# Wi-Fi setup

Status: hotspot QR/join verified on hardware 2026-12-09 (Step 0d).
Joining termination and token entry on the setup page are Step 1 —
built/pending hardware gate; do not claim verified until the board
checks below pass. `wifi.txt` is the reliable path today.

## Requirements

- R1. Setup without typing on-device: QR code joins the gadget
  hotspot (`MuseGadget-XXXXXX`, per-session password on screen),
  phone opens the setup page (captive redirect, fallback
  http://192.168.4.1), picks network + password, Connect.
- R2. `wifi.txt` on SD root (line 1 SSID, line 2 password, empty =
  open) imported at boot; file stays, re-imports each boot.
- R3. 2.4 GHz only, stated on screen/page/docs.
- R4. "Skip — use without Wi-Fi" is remembered; no hotspot nag on
  every boot. Manual start from Settings always works.
- R5. Setup page optionally accepts the Muse SDK token (Step 1):
  paste, validated, stored like SD import, token-only submit
  allowed. See [token-and-pairing.md](token-and-pairing.md).
- R6. Hotspot auto-starts only when no network is saved and setup
  not declined; ~10 min timeout.

## Invariants

- I1. Joining always terminates: deadline armed at submit (~40 s),
  countdown on screen, success advances, failure shows the reason
  and the hotspot returns rejoinable. Origin: "Joining…" hung
  >5 min — timeout was never armed at submit (Step 1 fix).
- I2. No blocking call (e.g. HTTP server stop) sits in the join
  path ahead of the deadline. Origin: same hang investigation.
- I3. QR paints on white, result checked, invalidate after paint,
  cache only on success; on failure show SSID+password text —
  never a black box. Origin: QR black box (invalidate-before-
  paint + unchecked result), fixed Step 0d.
- I4. One change at a time in Wi-Fi setup. Origin: wizardfix3–5
  layered fixes (AP-owns-radio, pure AP, prescan, stable
  password) each regressed hotspot join; reverted to the
  wizardfix2 baseline, then minimal Step 1. Any re-added
  behaviour needs evidence it fixes a reproduced failure.
- I5. Setup page never shows a saved password or token back;
  passwords/tokens never logged.
- I6. Wizard never advances on hotspot failure.
- I7. Captive DNS answers A queries only, with an A record;
  captive probes reach the redirect handler.

## Tests

| Invariant | Test |
|---|---|
| I6, I7 | Source-contract: `firmware/sdk-overlay/esp32/tests/test_wizard_first_boot_contract.py` (`test_wizard_never_advances_on_hotspot_failure`, `test_captive_*`, `test_hotspot_ap_goes_down_for_the_join_and_returns_on_failure`). Run: `python3 -m unittest discover -s firmware/sdk-overlay/esp32/tests -p 'test_*.py'`. Contract only — not hardware proof. |
| I1, I2 | HARDWARE-GATED (Step 1 gate) — wrong password: failure + reason ≤~40 s, hotspot returns, phone rejoins; correct password: advances. GAP: host test of deadline/generation logic with fake clock. |
| I3 | HARDWARE-GATED — QR readable by phone camera, or text fallback visible; never black box. |
| I4 | Process invariant — enforced by revert plan + review; no automated test. |
| I5, R5 | GAP — proposed: host test submitting token/password asserting no echo in page/log. Hardware: paste token, page confirms without showing it, Settings shows source+last4. |
| R2, R4, R6 | HARDWARE-GATED — wifi.txt boot import joins network; Skip survives reboot with no hotspot; Settings manual start works. |
