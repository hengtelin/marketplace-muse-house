# Wi-Fi auth-expire backoff + token preserve (beta.34)

User steps first: changing Wi-Fi in Settings never unpairs the
gadget. If the router stops answering (screen: "Router silent;
retry in Ns"), wait for the countdown or pick the network again in
Settings (an explicit choice retries at once). `token.txt` on the
microSD card is imported even in safe mode.

## What broke (Lin's unit, 2026-12-26/27)

1. Reboot loop (beta.30-32) sent ~108 auth rounds; the AP stopped
   answering auth (reason=2 AUTH_EXPIRE). Other devices connected
   fine: per-MAC cooldown, not password/channel.
2. Keeper retried every 5-15 s (awake cap), renewing the cooldown.
   `wifi_mgr` also retried the identical BSSID-locked config 3x.
3. Forgetting the last saved network + reboot hit boot cleanup:
   "setup done but no saved wifi; clearing for a fresh pair" wiped
   access/refresh tokens. Muse showed not set up.
4. Safe mode skipped the whole SD import, so `token.txt` could not
   restore the SDK token; the app reported no SDK token.

## Fix

- Boot: token without saved Wi-Fi, and setup-complete without saved
  Wi-Fi, both keep pairing + endpoints (Muse joins Wi-Fi from
  Settings; keeper + VM keeper resume). Explicit reset/unpair
  still clears everything. Non-Muse partial-setup clear unchanged.
- Safe mode: SD import is credentials-only (`token.txt`/`wifi.txt`);
  character/background/face scans still skipped.
- `wifi_mgr`: auth-expire never retries the same config. Ladder:
  (1) drop BSSID lock + channel hint, all-channel scan by signal;
  (2) SAE hunt-and-peck + WPA2 threshold. Then fail.
- Keeper: auth-expire backoff 60 s doubling to 10 min, no awake
  cap, level persisted in NVS (`wifi_auth_bo`, keeper/main internal
  stacks only) so reboot loops cannot re-hammer; boot join gated
  by the persisted level. Explicit Settings save/forget/choose and
  successful join reset it; waking the screen does not.
- BLE companion advertising pauses during keeper joins on
  registered devices (coexistence vs auth frames); unpaired setup
  advertising stays up.
- UI detail: "Router silent; retry in Ns" instead of endless
  joining.

## Limits

Host tests model the backoff timeline and assert contracts; they
cannot prove the AP cooldown, BSSID steering, or WPA3-transition
behaviour. Board check: join after countdown, Settings re-choose
retries at once, forget-all + reboot keeps Muse paired, safe-mode
boot imports token.txt (Settings shows source/last4).
