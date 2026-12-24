# Add-ons (gadget-downloaded SD packs)

Status: shipped in v1.6.2-beta.15 (beta prerelease
2026-12-23; stable Latest stays v1.6.1), board checks
owed (below). Phase 1 is one official add-on, the English
voice pack for on-device TTS (`audio.speak`, beta.14).
Related:
[voice-actions.md](voice-actions.md),
[ota-update.md](ota-update.md),
[unit-control-push.md](unit-control-push.md),
[versioning.md](versioning.md).

Goal: the gadget downloads and installs its own voice pack
instead of the owner copying a `tts/` folder to the microSD
card by hand. Everything needed already existed (Taiko
hotspot zip streaming unpack, `file.put_url`
download→validate→atomic install, GitHub OTA redirect +
streaming digest); this is assembly, not new machinery.

## User steps

1. Settings → System → **Add-ons**. The row summarises state
   (e.g. "Voice (English) not installed"); the page shows one
   card per add-on: name, size, state, one big button.
2. Tap **Install** on Voice (English). The gadget downloads
   the pack over Wi-Fi (progress % + **Cancel**), verifies
   it, and installs it to the SD card. No computer, no card
   reader.
3. From then on `audio.speak` speaks on-device. The same
   flow can start from a voice turn: the first speak without
   the pack returns `tts_resources_missing`, Muse asks
   "install the voice pack?", and on an explicit yes invokes
   the install remotely, then speaks again. There is **no
   silent auto-download** — first install always needs an
   explicit tap or an explicit yes.
4. **Remove** deletes the pack; spoken replies fall back to
   `audio.play_data`, exactly as on a gadget that never had
   the pack.
5. Any failure (no Wi-Fi, no SD card, not enough space,
   download failed, verify failed) shows a plain reason and
   a **Retry**; a failed/cancelled install installs nothing
   and leaves any previously installed pack untouched.

## Phase 1 design: one hard-coded official add-on

No catalog, no arbitrary URLs, no generic manifest yet.

- Add-on id `voice-en-us`. Payload is exactly the beta.14
  SD pack, installed to the existing layout so beta.14
  speak works unchanged and a manually copied pack is
  detected as Installed:
  - `/tts/en-US_ta.bin` — 650,668 B, SHA-256
    `3a2a4d23de2a44dbbff50f69dcb9486be53b6d0a871d77cdc35f45c3e25e82aa`
  - `/tts/en-US_lh0_sg.bin` — 777,396 B, SHA-256
    `d6946526696d9eb085f7b23b1fbdf7a9986caca658b645e9eb73c6514fd4789d`
  - Source: Ubuntu noble `libttspico-data`
    1.0+git20130326 (SVOX Pico, redistributable).
- Hosting: a dedicated long-lived GitHub release,
  tag `addons-v1`, holding the pack zip as its asset, so
  firmware releases do not churn the URL and the pack
  version is independent of the firmware version.
  Asset `voice-en-us-v1.zip` (1,010,079 B), zip SHA-256
  `bba4e4afdede8971bb7ba71e54e1c275120df87eeb0651c5dfc6cb9991e25b668`.
- Trust: the download URL **and** the zip SHA-256 **and**
  each file's SHA-256 are pinned in firmware. HTTPS only,
  redirects followed, HTTPS→HTTP downgrade refused (reused
  from OTA). A compromised mirror cannot substitute
  content; a new pack version needs a firmware bump to
  re-pin (acceptable for phase 1; a phase-2 manifest
  carries its own hashes).
- Zip shape: **exactly** the two allowlisted entries
  (`tts/en-US_ta.bin`, `tts/en-US_lh0_sg.bin`), no
  extra entries, no path traversal, per-file size caps.
  Note: the beta.14 hand-copy zip
  (`tts-sd-pack-beta14-20261223.zip`, 1,010,381 B) also
  contains `README-tts.txt`, so it does **not** satisfy
  this allowlist and must not be reused as the add-ons
  asset as-is; the add-ons zip is rebuilt with exactly the
  two entries and re-hashed, and that new hash is what
  firmware pins.
- Commands over the Wi-Fi Noise channel (see
  unit-control-push.md): one `addon` command,
  `{action:"list"|"status"|"install"|"remove"|"cancel",
  id:"voice-en-us"}` (`id` defaults to `voice-en-us`;
  unknown params, including any caller URL, are refused).
  `list`/`status` reply synchronously with state,
  `progress_pct`, bytes and per-file presence;
  `install`/`remove` are async and reply when the worker
  finishes; `cancel` signals the worker and replies at
  once. `device.guide` teaches Muse the flow: speak →
  missing → ask → install → speak again. Error codes
  include `unknown_addon`, `addon_unavailable`,
  `addon_busy`, `no_wifi`, `busy_playing`, `ota_busy`,
  `upload_busy`, `no_sd_card`, `sd_full`, `sd_error`,
  `sd_write_failed`, `download_failed`,
  `insecure_redirect`, `invalid_package` (zip/hash
  mismatch), `timeout`, `cancelled`, `out_of_memory`,
  `already_installed`, `not_installed`.
- Settings UI: Settings → System shows Software update,
  Add-ons, Power off. (This supersedes the add-on
  proposal's earlier mock, which kept Beta/Maintenance rows
  on the System page; beta.15 also moves those under
  Software update → Advanced — see ota-update.md.)
  Add-ons page rows drag-scroll like the rest of Settings.

## Install pipeline (memory / OTA safety)

Streaming end to end — the pack never sits in RAM:

1. Preflight, fail-closed before allocating: SD present,
   free space ≥ unpacked size + margin, Wi-Fi up, not
   busy. Busy = music/speech playing, OTA check/install
   running, or a hotspot file upload in flight; install
   and remove refuse (`busy_playing` / `ota_busy` /
   `upload_busy`) rather than racing SD writes, and
   `file.put_url` / `audio.play_url` refuse
   `addon_busy` during an install. Known gap (beta.15):
   starting an OTA check/install while an add-on install
   is already running has no reverse refusal hook yet —
   it may contend and fail retryably; do not start an
   update during an install (board check owed).
2. Download + inflate + hash in one streaming pass with a
   4 KiB chunk buffer (240 s download deadline; cancel is
   honoured between chunks), writing to staging files
   `/tts/.addon-stage0.bin` / `.addon-stage1.bin`. Zip
   entries allowlisted
   as above; CRC checked by the existing unpacker; per-file
   SHA-256 checked against the pinned values.
3. Commit by rename staging → `/tts/` with a backup hop
   (`.addon-bak` files + `.addon-commit` marker), same
   validate-before-commit invariant as `file.put_url`: a
   failed, cancelled or power-cut install leaves the
   previous state (installed pack or nothing) untouched,
   and the next probe/install/remove finishes or rolls
   back an interrupted commit and clears staging.
4. Progress reported to the UI and to the invoking command
   (percent from Content-Length when present). Cancel
   stops, deletes staging, installs nothing.
5. Remove deletes only the two known pack files, after
   quiescing speech.

Memory: one small streaming buffer + the existing TLS/HTTP
client; no PSRAM arena, nothing resident after install —
far below the Pico utterance peak (2,528,064 B + 256 KiB
reserve) that beta.14 already preflights, and install
never overlaps an utterance. The pack lives on SD, so it
survives OTA and segmented flash; no partition, NVS or
version-state writes — add-ons cannot break OTA by
construction, only compete for SD/Wi-Fi, which the mutual
exclusion covers. No SD card = cannot install (plain
error, `play_data` fallback keeps working). Putting the
pack in a flash partition was considered and rejected:
partition redesign is OTA-risky and beta.14 already
decided SD resources + lazy load.

## Requirements

- R1. Settings → System → Add-ons lists each add-on with
  name, size, state (Not installed / Downloading % /
  Installed on SD) and one primary button (Install /
  Cancel / Remove). Errors name the fix and offer Retry.
- R2. Install starts only from an explicit tap or an
  explicit remote invoke after the user's yes; never
  silently, never on first speak without consent.
- R3. Only the pinned official pack can install: pinned
  URL + zip SHA-256 + per-file SHA-256, HTTPS only,
  downgrade refused, zip entries exactly the allowlist.
- R4. A failed, cancelled, hash-mismatched or power-cut
  install changes nothing: previous pack (or absence) is
  preserved; staging is cleaned up at cancel/failure and
  an interrupted commit is finished or rolled back on
  the next probe/install/remove.
- R5. Install/remove refuse while an OTA check/install
  is running, while music/speech plays, or during a
  hotspot upload; `file.put_url`/`audio.play_url` refuse
  during an install. Refusals are plain busy-style
  errors, not queues. (Reverse OTA-during-install hook:
  known gap, see Install pipeline.)
- R6. A manually copied pack in `/tts/` is detected as
  Installed by exact pinned file sizes (content hashes
  are verified at install time, not re-hashed on every
  list poll; a present-but-wrong-sized file is partial,
  never installed), and an add-on-installed pack is
  indistinguishable from a manually copied one.
- R7. No SD card / full SD / no Wi-Fi fail before
  allocating or downloading, with a plain reason; spoken
  replies keep the `audio.play_data` fallback throughout.
- R8. The `addon` command (list/status/install/remove/
  cancel) is advertised in `commands_v2` with a schema,
  and `device.guide` describes
  the ask-then-install flow; unknown ids are refused.
- R9. Add-ons write only their SD directories; they never
  touch firmware partitions, NVS version state, tokens or
  pairing (OTA stays GitHub-only).

## Invariants

- I1. Validate before commit. Origin: `file.put_url`
  contract — a bad download must be indistinguishable from
  "nothing happened" (staging + rename with backup hop).
- I2. Pinned trust, no arbitrary URLs. Origin: a remote
  install command that takes a caller URL would be a
  general SD-write primitive; phase 1 hard-codes the one
  official pack instead.
- I3. No silent auto-download. Origin: same consent
  principle as OTA I1 (never auto-install) — a 1 MB
  download and SD write happen only on explicit consent.
- I4. Install never overlaps speech or OTA. Origin:
  beta.14 quiesce invariant — the Pico peak and the OTA
  parser/TLS buffers must never compete with an install's
  TLS/SD writes, and SD writes must never race an update.
- I5. The `addons-v1` release must never become the newest
  release in the repo, and must be published with the
  GitHub **prerelease** flag on. Origin: release-list
  mechanics — (a) a non-prerelease `addons-v1` would
  become GitHub "Latest", displacing the stable firmware
  release; (b) pre-v1.6.1 firmware reads only the first
  (newest) release in the list, so if `addons-v1` were
  newest those units would see a release with no
  `*-ota.bin` and could no longer discover any firmware
  update; (c) channel-mode firmware (v1.6.1+) skips a
  no-`*-ota.bin` release and offers the highest valid
  firmware release, but `addons-v1` still consumes one of
  the `per_page=10` list slots. Therefore: publish
  `addons-v1` first and a firmware release (beta.15)
  immediately after it in the same session, never
  create/replace an add-ons release without a firmware
  release following it, and verify list order + Latest
  after any add-ons release edit. The add-ons release
  must never contain a `*-ota.bin` asset.
- I6. Streaming only; nothing resident. Origin: beta.14
  memory budget — install must fit beside the running UI
  on the post-XIP-off heap without an arena, and leave
  PSRAM free/largest unchanged after completion.
- I7. Remove deletes only the known pack files. Origin:
  the SD card is the user's; `/tts/` may hold other files
  the gadget did not install.

## Phase 2 (only if a second add-on appears)

Generic manifest in the zip (`addon.json`: id, version,
kind, min_firmware, files[{path,size,sha256}], license),
registry at `/addons/<id>/`, per-kind path allowlists (tts
voices first; character/background/face/taiko keep their
existing kinds), catalog JSON fetched from the repo so new
add-ons do not need a firmware bump; catalog entries still
hash-pinned per file. Do not build this until a second
add-on exists.

## Tests

| Invariant | Test |
|---|---|
| R3/I2 pin + allowlist | Host: `tests/test_addon.py` (catalog pins, pinned archive matches catalog, two-entry zip streams; extra/missing/duplicate entries and truncated archive rejected) |
| R4/I1 staging/commit | Host contract: `tests/test_update_recovery_addons_contract.py`; failed/cancelled/power-cut install leaving prior state is **HARDWARE-GATED** (below) |
| R5/I4 mutual exclusion | Host contract: `tests/test_update_recovery_addons_contract.py`; install refused while OTA/playing and the OTA-during-install gap are **HARDWARE-GATED** (below) |
| I5 release-list safety | Host: OTA parser fixture with an `addons-v1`-shaped release (prerelease, no `*-ota.bin`) at the head of the list — channel mode still offers the highest valid firmware release; plus publish-time checks in the release checklist (prerelease flag, list order, Latest unchanged) |
| R1/R2/R6/R7 UI + consent | **HARDWARE-GATED**: install on real Wi-Fi (progress, cancel, retry); no-SD and full-SD errors; manually copied pack shows Installed; remove → `play_data` fallback |
| R8 commands | **HARDWARE-GATED**: `addon` list/status/install/remove/cancel via Muse; speak → missing → ask → install → speak again end to end |
| I6 memory | **HARDWARE-GATED**: health PSRAM free/largest before/during/after install; OTA check+install immediately after install; power-cut mid-install leaves prior state |

## Board checks owed (beta.15)

Install on real Wi-Fi (progress, cancel, retry);
hash-mismatch installs nothing; power-cut mid-install
leaves prior state; no-SD and full-SD errors; speak
immediately after install; OTA check+install immediately
after install; remove → fallback; manually copied pack
detected as Installed; health PSRAM free/largest
before/during/after install; Settings/Add-ons layout at
320×240 (no overflow/clipping/occlusion).
