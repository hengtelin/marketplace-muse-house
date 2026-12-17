# Token and pairing

Status: SD token import + setup-page entry shipped (v1.5);
end-to-end pairing with a real token is hardware-gated. Firmware
ships tokenless; no token is ever in this repo. User instructions:
[../../firmware/SD-TOKEN-HOWTO.md](../../firmware/SD-TOKEN-HOWTO.md).

## Requirements

- R1. Each person supplies their own maker SDK token
  (gadgets.muse.ai → Account → SDK tokens) via SD `token.txt`
  or the Wi-Fi setup page; pairing happens in the Muse app over
  Bluetooth.
- R2. Precedence: burned-in token wins; stored/imported token is
  the fallback. Settings → Muse → SDK token shows source + last
  4 characters only.
- R3. Import is idempotent: unchanged file no-op, changed file
  overwrites, invalid file ignored and left in place with a
  logged reason (never content).
- R4. Validation: expected prefix, length bound, no embedded
  whitespace/control; trim whitespace/CRLF/BOM.

## Invariants

- I1. Token is never logged, echoed on the setup page, shown in
  Settings beyond last 4, or committed to git (`token.txt` /
  `wifi.txt` gitignored; secrets scan on every push).
- I2. `token.txt` is not deleted by firmware. The card therefore
  carries a credential — docs must say so, with giveaway
  guidance (factory reset + remove file).
- I3. Tokenless pairing working today is not a shipping plan: it
  stops once tokens are required. Never ship units relying on it.
- I4. Reset semantics are explicit: unpair keeps the stored
  token; factory reset removes it and clears the setup marker;
  files on card re-import next boot. OTA and the segmented
  four-file USB flash preserve NVS (pairing + character); the
  merged image at `0x0` spans NVS and wipes it, as does
  `erase-flash` — neither is an update path.
- I5. A tokened build is per-owner, explicit-consent only; token
  values never pass through chat or docs.

## Tests

| Invariant | Test |
|---|---|
| I4 (storage) | Source-contract: `firmware/sdk-overlay/esp32/tests/test_link_unpair_storage_contract.py` (`test_sd_sdk_token_reset_semantics`, `test_token_revocation_is_serialized_through_reboot`, unpair verified-clear tests). Run: `python3 -m unittest discover -s firmware/sdk-overlay/esp32/tests -p 'test_*.py'`. |
| R3, R4 | GAP in repo — host tests for import validation existed in the build workspace (`sdtoken/` harness, not shipped). Proposed: ship them under `firmware/tests/` and link here. |
| I1 | Automated: `python3 tools/check_secrets.py` before every push. |
| R1, R2 | HARDWARE-GATED — real token via SD and via setup page: Settings source+last4 correct, app pairing succeeds, reboot persistence, changed file overwrites. |
