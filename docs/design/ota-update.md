# GitHub OTA update

Status: shipped. Releases v1.1–v1.5 published 2026-12-16; v1.5 is
Latest. OTA works from v1.2 onward — **v1.1-or-older must USB-flash
once** (the v1.1 build cannot follow GitHub's 302 download
redirect). The rollback health gate (below) was fixed in v1.4
after a v1.1 → v1.2 install reverted. Release ordering matters:
the gadget reads the releases list newest-first, so an old
date-prefixed tag (`v20261216.1.1`) sorting first once made a v1.4
unit report "1.4 is latest" while v1.5 existed; that release was
retagged in place to `v1.1`. Keep tags plain dotted (`v1.5`) so
list order and version order agree. Board confirmation that a
unit finds the newest release and an OTA sticks is still owed —
do not claim it until observed.

Goal: a gadget owner updates firmware from the gadget itself —
Settings → Software update → Check → Install — pulling the
app-only image from this repo's GitHub releases. No computer, no
USB cable, no ESP-IDF. This is separate from the Muse
device-channel OTA (`main/ota.c` in the SDK), which stays as is.

## User steps

1. Join the gadget to Wi-Fi (Settings → Wi-Fi) and keep it powered.
2. Settings → **Software update**. The page shows the version this
   gadget runs (e.g. `1.5`).
3. Tap **Check for updates**. The gadget asks GitHub for the newest
   release of `hengtelin/marketplace-muse-house` — **prereleases
   included** (GitHub's `/releases/latest` would hide them).
   Nothing installs at this step.
4. If a newer release exists, the page shows its tag and size and
   the button becomes **Install \<tag\>**. Tap it to confirm —
   that tap is the only way an install starts; there is no
   auto-install, ever.
5. Radio/SD playback stops, the download shows progress %, the
   gadget verifies the image, reboots into it, and comes back with
   settings, character choice and pairing intact (they live in
   NVS/SD, not in the app slot). Settings → Software update now
   shows the new version, and Check reports "Up to date".
6. Any failure (no Wi-Fi, GitHub unreachable, checksum mismatch)
   shows a plain reason with the same button as retry. The running
   firmware is untouched by a failed attempt.

## Design choices

- **Channel**: `GET /repos/hengtelin/marketplace-muse-house/releases?per_page=1`
  (list, newest first, prereleases included), with a
  `User-Agent: MuseGadget/<version> (ESP32-S3; Marketplace House)`
  header (GitHub rejects requests without one) and
  `Accept: application/vnd.github+json`. Only the newest release
  is ever offered. Moving to a stable channel later means
  switching to `/releases/latest` or filtering `prerelease=false`;
  the UI already labels prereleases.
- **Asset convention**: exactly one uploaded app-only asset named
  `*-ota.bin` per release; a second one refuses the release rather
  than guessing between them, and a still-uploading (`starter`)
  asset is never offered. The merged USB image is `*-merged.bin`
  and never matches. A companion `*-ota.bin.sha256` manifest asset
  is optional (see digest fallback).
- **Version scheme**: an embedded constant
  (`MUSE_FW_VERSION_STR`, e.g. `1.4`, shown in Settings) compared
  against the release tag. The canonical tag is dotted numeric
  (`v1.5`, `v1.10`, `v2.0`); a trial-channel build uses a
  prerelease flag plus an `-rcN` suffix (`v1.5-rc1` orders above
  1.4 and below the 1.5 release). Legacy spellings are normalised,
  not compared as raw integer runs: the date-prefixed
  `v20261216.1.1` tag is version 1.1 (equal to an embedded 1.1, so
  no self-re-offer; older than 1.2+, so no downgrade offer), and
  an `ota-trial-YYYYMMDD-vN` string orders by integer runs among
  trial strings but never supersedes a dotted version, while a
  dotted version always supersedes a trial one. Equal versions
  are never "newer", even if spelled differently, so an installed
  update cannot offer itself again. This is deliberately not the
  app-descriptor version (`999.0.0`), which gates the Muse device
  channel and must not move.
- **Digest source**: the GitHub API asset `digest` field
  (`sha256:<hex>`), verified against a streaming SHA-256 of the
  download **before** the boot partition switches. Fallback when
  the API gives no digest: a companion `<asset>.sha256` manifest
  asset is downloaded and its first 64-hex token used. Neither
  present (or a malformed digest): the gadget refuses to install
  rather than install unverified firmware.
- **Install mechanics**: manual `esp_ota_*` write to the inactive
  slot (not `esp_https_ota_finish`, whose flow sets the boot
  partition itself) so the digest gate sits between download and
  boot switch: mismatch → `esp_ota_abort`, never `esp_ota_end`,
  never `esp_ota_set_boot_partition`. `esp_ota_end` then validates
  the image (header/checksum/signature), and only then does the
  boot partition switch and the gadget reboot. The download
  follows GitHub's redirect to the release-asset CDN
  (`max_redirection_count=5`), TLS via the certificate bundle,
  HTTPS only (asset URLs must start `https://`).
- **Rollback**: dual-slot + rollback. A freshly installed image
  boots `PENDING_VERIFY`; `ota_verify_task` marks it valid
  (`esp_ota_mark_app_valid_cancel_rollback`) on the first health
  signal: control WebSocket up, else Wi-Fi up with `app_run`'s main
  loop reached, else 120 s of stable local-only main-loop running.
  It rolls back only if init never reaches the main loop within
  300 s (a crash/reset before marking is reverted by the bootloader
  as usual). History: the gate used to be WS-only within 300 s, so
  a tokenless/unpaired/Wi-Fi-only unit always reverted ~5 minutes
  after a good install (observed v1.1 -> v1.2: installed + reboot,
  back on v1.1). Recovery does not need the WS: GitHub OTA, hotspot
  pages and USB flashing all repair a bad image. Note the fix lives
  in the *new* image, so a unit still on a WS-only-gate build must
  USB-flash a fixed build once (or keep the WS up and not power-cycle
  for 5 minutes after its OTA) before OTA sticks unconditionally.

## Requirements

- R1. Settings → Software update shows the embedded version and a
  Check button; check queries the release list above and reports
  up-to-date / available (tag + size + prerelease label) / a plain
  failure reason. Check never installs.
- R2. Install starts only from the explicit Install tap naming the
  offered tag, and only for the release the last check offered.
- R3. Only a release whose tag is newer than the embedded version
  (scheme above) is offered; drafts and releases without a
  `*-ota.bin` asset are reported, not offered.
- R4. The download is SHA-256-verified (API digest, else
  `.sha256` manifest, else refuse) before the boot partition
  switches; size must match the asset size and fit the 4 MB slot.
- R5. Progress % on screen during download; every path terminates
  in success, a plain reason + retry, or reboot — never a silent
  hang (HTTP timeouts bound every request).
- R6. No Wi-Fi: plain message naming the fix, no request attempted.
  Radio and SD playback stop before an install download.
- R7. Settings, character choice, pairing and tokens survive:
  OTA writes only the inactive app slot (NVS/SD untouched), and a
  failed attempt leaves the running firmware and boot slot as-is.
- R8. Buffers in PSRAM (release JSON ≤64 KB, manifest ≤1 KB,
  4 KB download chunk, status/release structs); the worker task
  stack is internal RAM because `esp_ota_write` touches flash.
  `.dram0.bss` stays under the RAM-budget ceiling.
- R9. Tokenless builds stay tokenless: OTA carries no credentials
  (public repo, unauthenticated API; rate limits surface as a
  plain retry message).

## Invariants

- I1. Never auto-install. Origin: a gadget that updates itself
  unasked can strand a group member mid-demo; the confirm tap is
  the product decision. Check and install are separate states;
  install is reachable only from the offered state.
- I2. A digest mismatch (or missing/malformed digest) never
  boots. Origin: corrupt-asset test requirement; a truncated or
  swapped download must be indistinguishable from "nothing
  happened". The boot partition switches only after digest +
  `esp_ota_end` validation both pass.
- I3. The running slot is never written. Origin: dual-OTA
  geometry; `esp_ota_get_next_update_partition` picks the
  inactive slot, so power loss mid-download still boots the old
  firmware.
- I4. An installed update does not re-offer itself. Origin:
  reinstall-loop risk when tag spelling differs from the embedded
  version; equal version numbers are never newer.
- I5. No silent hang. Origin: the wizard Joining hang
  (2026-12-09) — every network wait has a timeout and every
  terminal state shows a reason or a result.
- I6. Internal RAM stays budgeted. Origin: Step 0c/0d — ~58 KB
  of internal-RAM buffers exhausted the heap and broke audio/QR.
  OTA buffers are PSRAM; only the flash-touching worker stack is
  internal.
- I7. Playback stops for OTA. Origin: radio/SD tasks hold the
  speaker, network and heap the download needs, and a reboot is
  coming on success.
- I8. The merged USB image is never an OTA candidate. Origin:
  flashing a merged image into an app slot would not boot;
  the `*-ota.bin` suffix convention excludes `*-merged.bin`
  by construction.

## Testing (historical trial + current checks)

The original two-build trial (flash an older embedded version,
publish a newer prerelease, Check → Install → reboot → up to date,
plus negative checks: no Wi-Fi, digest mismatch staged by replacing
the asset after Check, radio stops on Install) is superseded by
real releases v1.1–v1.5. Current board checks still owed: a v1.4
unit re-searches and finds v1.5 (release-order fix), an OTA
completes and sticks past the rollback window, and a
tokenless/unpaired unit keeps the new image (health gate).

## Tests

| Invariant | Test |
|---|---|
| R1/R3/I4/I8, asset + digest parsing | Host: `tests/test_github_ota.py` in the SDK tree (11 tests: fixture parse + asset selection, manifest fallback, malformed digest, draft/empty/garbage, oversized/HTTP asset, name convention, version compare incl. no-loop, digest match/mismatch, manifest extract) — `python3 -m unittest tests.test_github_ota` |
| I2 (mismatch reject decision) | Host test above (`test_digest_match_and_mismatch`, `test_malformed_digest_rejected`); the abort-before-boot-switch ordering is **HARDWARE-GATED**: corrupt-asset step 4 above |
| I1 (confirm-only install) | Source contract: install entry point refuses unless state is AVAILABLE (`muse_github_ota_install`); **HARDWARE-GATED** end-to-end (steps 3–4) |
| I3/I7/R6/R7 | **HARDWARE-GATED**: real-release OTA (slot switch + settings survival, radio stop, no-Wi-Fi message) |
| I5 | HTTP timeouts in source; **HARDWARE-GATED**: check with Wi-Fi joined to a dead network |
| I6/R8 | `tools/check_ram_budget.py <build>/muse-gadget.map` on the trial build (numbers in the trial report) |
| Rollback | **HARDWARE-GATED**: OTA a tokenless/unpaired unit, leave it >300 s, confirm it stays on the new version (health gate: WS up / Wi-Fi+main-loop / short stable run); a unit that never reaches the main loop within 300 s reverts |
| Regression | Host: `tests.test_char_upload` + `tests.test_wizard_first_boot_contract` (32 tests) |
