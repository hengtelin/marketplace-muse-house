# Unit control push (Muse → gadget over Wi-Fi)

Status: shipped in v1.5.2 (2026-12-19) and live-verified
2026-12-18 (config read, avatar switch, `.mchar` push/select,
background switch). Background push + remote alarm/timer shipped
in v1.6.0, board check owed. The `addon` command
(list/status/install/remove/cancel) shipped in
v1.6.2-beta.15 (beta prerelease 2026-12-23), board
check owed.
Related: [character-transfer.md](character-transfer.md),
[character-server.md](character-server.md), [ota-update.md](ota-update.md).

Once a gadget is paired with Muse, Muse can push a character and
set unit config over the existing encrypted Wi-Fi Noise control
channel — no hotspot switch, no manual server pull, no Bluetooth
sender. GitHub OTA is untouched: these commands never write the
app partitions or version state.

## Commands (advertised in `commands_v2`)

| Command | Params | Result |
|---|---|---|
| `file.put_url` | `url` (HTTPS, required), `sha256` (optional hex), `select` (optional bool), `kind` `"character"` (default) or `"background"` | installed kind/id/name/size/sha256, hot-reloaded, selected |
| `unit.get_config` | — | volume, alarm_volume, brightness, night_mode, effective_brightness, night_active, sleep_s, speaker, mic_gain, character, background, alarm, timer, server state |
| `unit.configure` | any of volume 0–100, alarm_volume 0–100, brightness 10–100, night_mode bool, sleep_s ≥0, speaker bool, mic_gain 0–36, character (built-in name/index or SD id), background (classic/seaside/cozy/office or SD id), timezone | full config after applying |
| `device.guide` | — | concise guide: device, voice routing, labels, limits (beta.2) |
| `unit.alarm` | `action` get/set/on/off/dismiss; set takes `time` "HH:MM" or hour/minute, `enabled`, `repeat` daily/once, `alarm_volume`, `label` <=40 chars | alarm + timer state incl. labels |
| `unit.timer` | `action` get/start/pause/resume/cancel/dismiss; start takes `seconds` 1–43200 or `minutes` 1–720, `label` <=40 chars | alarm + timer state incl. labels |
| `unit.server_autopair` | — | server state; pairing code while pairing |
| `addon` (beta.15) | `action` list/status/install/remove/cancel (default list), `id` `"voice-en-us"` only (default); **no caller URL** — unknown params refused | list/status: add-ons with id, name, version, state (not_installed/installing/installed/removing/error/unavailable), installed/partial/busy/sd_present, progress_pct, bytes_downloaded/bytes_total, zip_sha256, per-file path/bytes/sha256/present; install/remove: async, reply on completion with the add-on snapshot + replaced/removed/cancelled, or a plain error code (unknown_addon/addon_busy/no_wifi/busy_playing/ota_busy/upload_busy/no_sd_card/sd_full/download_failed/invalid_package/timeout/cancelled/out_of_memory/…); cancel: signals the worker, replies at once; remove deletes only the known pack files |

Remote alarm/timer (2026-12-19) ride the same Wi-Fi Noise
channel: they need the gadget on Wi-Fi and registered to this
Muse. BLE-only (no Wi-Fi) cannot carry them — BLE is
pairing/provisioning only. Once set, the alarm/timer themselves
fire locally with no network.

## Requirements

- R1. After character creation/selection, Muse pushes the `.mchar`
  automatically (`file.put_url` with `select:true`) unless the user
  opted out. The file travels via a temporary HTTPS URL (Muse file
  storage) or the character server (backup/registry); the gadget
  downloads it itself.
- R2. `file.put_url` installs only validated packages, SHA-256
  checked when given, destination id from the package, never from
  a caller-supplied path:
  - `kind:"character"` (default): a `.mchar` (≤64 KiB, full
    `mchar_parse`, reserved built-in ids rejected) to SD
    `/characters/<id>.mchar` via tmp+rename, then hot-reload and
    optionally select+persist.
  - `kind:"background"` (v1.6.0): a background pack zip
    (≤256 KiB) with `bg.json` + `bg.rgb565` at the root, in
    `<id>/`, or in `backgrounds/<id>/` — any other entry rejects
    the archive. Manifest/image validated (reserved ids and new
    packs past the 8-pack cap rejected), stored atomically to
    `/backgrounds/<id>/`, hot-loaded or replaced in place (no
    reboot), optionally selected+persisted. See
    [sd-backgrounds.md](sd-backgrounds.md).
- R3. Server autopair: Muse invokes `unit.server_autopair`, claims
  the returned code with `tools/char_server.py autopair-claim`, and
  the gadget auto-approves because pairing was initiated through
  the already-paired Muse channel. No user-relayed code, no
  Approve tap. Manual code+Approve remains the fallback.
- R4. Config writes are bounded and secret-free: no Wi-Fi password,
  token, or pairing secret is readable or writable via
  `unit.get_config`/`unit.configure`.
- R5. Every failure returns a plain reason and installs/changes
  nothing (bad URL, non-HTTPS, oversize, hash mismatch, invalid
  `.mchar`, no SD card, busy). Fallbacks stay: server pull, hotspot
  File Transfer, microSD.

## Invariants

- I1. A failed or interrupted download never replaces the existing
  character file (validate-before-commit, tmp+rename with backup
  hop). Origin: hotspot/server install layer contract.
- I2. Auto-approval is bound to a Muse-initiated autopair session:
  short-lived, single pairing, cleared on connect/expire/reject.
  It must not become a general unauthenticated pairing path.
- I3. The Muse SDK token is never sent to the character server;
  upload credentials never appear in URLs, logs, or chat.
- I4. Temporary storage links expire and are bearer links; push
  promptly and verify arrival from the gadget response, not from
  the upload succeeding.
- I5. `file.put_url` cannot write outside `/characters/*.mchar`
  (character kind) or `/backgrounds/<id>/bg.json` + `bg.rgb565`
  (background kind), and cannot touch firmware partitions (OTA
  stays GitHub-only).

## Tests

- Host: command advertisement/schema and config bounds reviewed in
  source; `.mchar` validation reuses the parser tests; background
  manifest dance kinds + registry upsert (`tests/test_sd_bg.py`)
  and background zip layouts (`tests/test_file_upload.py`).
- HARDWARE-GATED: paired gadget receives `file.put_url` for a real
  `.mchar` (e.g. Huger), installs, hot-reloads, selects; hash
  mismatch installs nothing; `unit.configure` changes
  volume/character/background and persists; `unit.server_autopair`
  completes claim+auto-approve with no tap; already-connected unit
  returns connected.

## Add-on command (beta.15)

`addon {action:"install"}` is deliberately **not** a
generalisation
of `file.put_url`: it takes only an add-on id, never a
caller-supplied URL or path. The one phase-1 add-on
(`voice-en-us`) downloads from a URL pinned in firmware
with pinned zip + per-file SHA-256, installs to SD
`/tts/` via staging+rename, and refuses while music/
speech plays or while an OTA check/install or hotspot
upload is in flight (`busy_playing`/`ota_busy`/
`upload_busy`); `file.put_url`/`audio.play_url` refuse
`addon_busy` during an install. Known gap (beta.15):
starting OTA during an install has no reverse refusal
hook yet and may contend/fail retryably. Consent:
Muse invokes it only after the user's explicit yes (or
the user taps Install in Settings → System → Add-ons);
never silently on first `audio.speak`. Full design,
invariants and board checks: addons.md. Requirements
R4/R5 and invariants I1/I5 above apply unchanged:
bounded, secret-free, failure installs/changes nothing,
and add-on commands cannot write outside their SD
directories or touch firmware partitions.
