# Provisioning reuse + non-destructive failure (beta.35)

Lin 2026-12-27: onboarding connects Muse first, app asks Wi-Fi
password, then pairing bounces to unpaired. User onboarding order
is correct; the device side was destructive:

1. `on_provision` disconnected a working Wi-Fi link and rejoined
   from scratch with the app-typed password. Against an AP
   rate-limiting this MAC (reason=2 AUTH_EXPIRE, beta.34) the
   rejoin fails where the live link was fine.
2. `setup_fail_for_session` wiped saved Wi-Fi networks + tokens,
   so each retry started from no Wi-Fi.
3. Failure showed nothing on screen: silent bounce to unpaired.
4. `config_clear_pairing` left `setup_complete=1` with no token,
   a dead state where BLE refuses new pairing.

Fix: reuse live association when SSID matches (saved password
kept; only remembered if never saved); failure rollback clears
pairing only (tokens/endpoints/setup_complete together), saved
Wi-Fi + connection + SDK token stay; home caption shows
"Pairing failed: <stage> (<status>, reason N)"; explicit
reset/unpair still wipes everything. Multilayer renumbers beta.36.

## Beta.36 auth-stage fix
Pairing still bounced after Wi-Fi password (app back to device
select, Muse never connected). Provisioning minted the device
token pair inline: a TLS call while BLE+Wi-Fi+UI are up (the heap
squeeze PAIR_THEN_RESTART avoids), carrying the SDK token in the
mint body -- a stale compiled-in token could get mint rejected,
and mint AUTH wiped pairing. Fixes: store app access token only,
mint after pair-then-restart boot (ensure_access_token_ready
access-without-refresh path, BLE never started); mint/refresh
retry once without SDK token on auth rejection; imported SD token
wins over compiled-in; failed mint keeps pairing and retries.
