# GitHub OTA update

Status: shipped; Recovery update (called "maintenance
update" in v1.6.1) + beta channel shipped v1.6.1 (below),
board check owed. Releases v1.1–v1.5
published 2026-12-16, v1.5.1/v1.5.2 and v1.6.0 on
2026-12-19, **v1.6.1 is Latest** (2026-12-20; stable channel
default). The v1.6.2 beta chain beta.1–beta.13 followed as
GitHub prereleases 2026-12-20/21 (beta opt-in per device,
stable unaffected); v1.6.2-beta.14 followed as a beta
prerelease 2026-12-23, and v1.6.2-beta.15 followed as a
beta prerelease 2026-12-23: update-menu redesign
(Advanced + Recovery update + contextual OOM prompt)
and add-on install (see addons.md and the Beta.15
section at the end; board checks owed). Beta.16–beta.17
(Lua apps/Store, remote app open) followed as prereleases;
beta.17 is the newest published beta as of 2026-12-24,
Latest stays v1.6.1.
v1.5.2 fixed the OTA-check OOM (below); v1.6.0
streams the check and returns ~1.6 MiB PSRAM. Board OTA
confirmation that v1.6.1 sticks with no rollback is still
owed (below) — do not claim it until observed. OTA works
from v1.2 onward — **v1.1-or-older must USB-flash once**
(the v1.1 build cannot follow GitHub's 302 download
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
Settings → System → Update → Check now → Install — pulling the
app-only image from this repo's GitHub releases. No computer, no
USB cable, no ESP-IDF. This is separate from the Muse
device-channel OTA (`main/ota.c` in the SDK), which stays as is.

## User steps

1. Join the gadget to Wi-Fi (Settings → Connection → Wi-Fi)
   and keep it powered.
2. Settings → System → **Update** (the Software update page).
   The page shows the version this gadget runs. (Beta.15+
   layout: the System group holds Update / Add-ons / Power
   off; Beta updates and Recovery update live under
   Update → Advanced — see Beta.15 below. Pre-beta.15 pages
   show Beta/Maintenance rows directly, and v1.6.1 Settings
   is flatter.)
3. Tap **Check now**. The gadget asks GitHub for the
   releases of `hengtelin/marketplace-muse-house` and picks
   the newest valid one for its channel (stable by default;
   beta prereleases only if Beta updates is on under
   Update → Advanced). Nothing installs at this step.
4. If a newer release exists, the page shows its tag and size and
   the button becomes **Install \<tag\>**. Tap it to confirm —
   that tap is the only way an install starts; there is no
   auto-install, ever.
5. Radio/SD playback stops, the download shows progress %, the
   gadget verifies the image, reboots into it, and comes back with
   settings, character choice and pairing intact (they live in
   NVS/SD, not in the app slot). Settings → System → Update
   now shows the new version, and Check reports "Up to date".
6. Any failure (no Wi-Fi, GitHub unreachable, checksum mismatch)
   shows a plain reason with the same button as retry. The running
   firmware is untouched by a failed attempt.

## Design choices

- **Channel**: `GET /repos/hengtelin/marketplace-muse-house/releases?per_page=10`
  (list, newest first, streamed parse), with a
  `User-Agent: MuseGadget/<version> (ESP32-S3; Marketplace House)`
  header (GitHub rejects requests without one) and
  `Accept: application/vnd.github+json`. Since v1.6.1 the
  gadget filters by update channel (stable default, beta
  opt-in; see Update channels below): stable sees only full
  releases, beta sees full releases + prereleases, highest
  valid version wins. (Pre-v1.6.1 firmware read `per_page=1`
  newest-first, prereleases included, which is why a
  prerelease then reached every gadget.)
- **Asset convention**: exactly one uploaded app-only asset named
  `*-ota.bin` per release; a second one refuses the release rather
  than guessing between them, and a still-uploading (`starter`)
  asset is never offered. The merged USB image is `*-merged.bin`
  and never matches. A companion `*-ota.bin.sha256` manifest asset
  is optional (see digest fallback).
- **Version scheme — two embedded strings, both must be set.**
  The binary carries two independent version strings, set by
  two different mechanisms; a release build must set **both**
  to the release version before building (see
  `versioning.md`):
  1. **App-descriptor version** — `esp32/version.txt` in the
     build tree (ESP-IDF embeds it in `esp_app_desc_t.version`,
     read via `esp_app_get_description()`; build log:
     `-- App "muse-gadget" version: ...`).
  2. **GitHub-OTA embedded version** — `MUSE_FW_VERSION_STR`
     (default `"1.6.1"` in `muse_github_ota.h`), overridable
     only by the `MUSE_FW_VERSION` environment variable at
     build time (confirm the `MUSE_FW_VERSION override: ...`
     line in the build log). This is the string shown in
     Settings, sent in the `MuseGadget/<version>` User-Agent,
     and compared against the release tag.
  Beta.12 and beta.13 set only string 1: their published OTA
  binaries contain the beta version once (app descriptor) but
  still report `MuseGadget/1.6.1`, so Settings/OTA comparison
  on those builds see 1.6.1 and a beta device may be
  re-offered the beta it already installed instead of
  reporting up to date (board verification owed). Packaging
  checks that only search for the version substring somewhere
  in the binary do not catch this — the app descriptor
  satisfies them. Post-build check: `MuseGadget/<version>`
  present AND the previous version's `MuseGadget/...` absent.
  Comparison: the embedded OTA string against the release
  tag. The canonical tag is dotted numeric (`v1.5`, `v1.10`,
  `v2.0`); beta builds use a prerelease flag plus a
  `-beta.N` suffix (`v1.6.2-beta.14` orders above 1.6.1 and
  below the 1.6.2 release). Legacy spellings are normalised,
  not compared as raw integer runs: the date-prefixed
  `v20261216.1.1` tag is version 1.1 (equal to an embedded 1.1, so
  no self-re-offer; older than 1.2+, so no downgrade offer), and
  an `ota-trial-YYYYMMDD-vN` string orders by integer runs among
  trial strings but never supersedes a dotted version, while a
  dotted version always supersedes a trial one. Equal versions
  are never "newer", even if spelled differently, so an installed
  update cannot offer itself again.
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
- **Outcome notice (beta.29)**: "Downloaded. Rebooting to finish" is
  not success. An install first records a PENDING attempt
  (from-version -> target tag) in NVS (`muse_ota_outcome`); if that
  record cannot be persisted the install refuses rather than risk a
  silent rollback. A later boot running anything but the target
  turns the record into a persistent FAILED notice: Home caption
  ("Update to X failed. Still on Y"), Settings System/Update
  summaries ("Update failed!"), and the Update page naming both
  versions, the reason (recorded by the failing image when it can,
  e.g. verify-timeout; otherwise "did not finish starting; rolled
  back"), and Retry / Recovery update guidance, escalating to USB
  segmented flash after a repeated failure. The notice survives
  reboots until dismissed or a retry succeeds. Success is announced
  only after the health gate marks the image valid. A firmware
  predating beta.29 cannot report a rollback that already happened
  (observed beta.16 -> beta.28, silent return to beta.16); the
  record starts with the first install beta.29+ makes.

## Requirements

- R1. Settings → System → Update shows the embedded version and a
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
- R8. Buffers in PSRAM (manifest ≤1 KB, 4 KB download chunk,
  status/release structs); the worker task stack is internal RAM
  because `esp_ota_write` touches flash. `.dram0.bss` stays
  under the RAM-budget ceiling. The release-list JSON is
  **streamed** through a chunk-fed parser (~5.5 KB state, drain
  capped), never buffered whole: the old ≤64 KB contiguous
  buffer OOMed the check on a fragmented heap (free ~100 KB,
  JSON only ~10–15 KB; observed on v1.5.1, interim 24/16 KB
  fallback in v1.5.2, streaming in v1.6.0). Radio/SD stop before
  the check. On ≤v1.5.1, an out-of-memory Check means restart
  the gadget and check again immediately.
- R9. Tokenless builds stay tokenless: OTA carries no credentials
  (public repo, unauthenticated API; rate limits surface as a
  plain retry message).
- R10. No silent rollback (beta.29): every install attempt ends in
  an explicit persistent outcome — success after the health gate,
  or failure with target/current versions, reason, and
  retry/Recovery/USB guidance — never a quiet return to the old
  version.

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
- I9. Release gate: before pushing any new firmware version to
  GitHub, self-check and confirm it will not break OTA **to**
  the new version (Lin, 2026-12-19 — an upgrade bug is
  catastrophic for users). The check covers: discovery
  (`per_page=10` streamed, channel filtering, plain dotted
  tag, exactly one `*-ota.bin`), version comparison (newer
  than every shipped version, equal never re-offered),
  **both embedded version strings set** (`version.txt` app
  descriptor AND `MUSE_FW_VERSION` OTA string;
  `MuseGadget/<version>` present in the binary, previous
  version absent — beta.12/13 shipped with the OTA string
  still `1.6.1`), download (302 followed,
  HTTPS→HTTP downgrade refused, digest verified before boot
  switch, image fits the 4 MB slot), rollback health gate
  (three signals, not WS-only), check-path memory (streaming
  parser, largest-block headroom, speech quiesced), and
  tokenless build. Publishing a stable release is immediately
  visible to every gadget — there is no gray release; a
  prerelease reaches only beta-opted-in devices — so after
  publish, OTA one
  unit first (Check → Install → new version shown → Check
  "Up to date" → wait >5 min + power-cycle, no rollback)
  before notifying the group. A UI-hang-class fault can be
  marked valid and stick; that residual risk is stated, not
  assumed away.

## Testing (historical trial + current checks)

The original two-build trial (flash an older embedded version,
publish a newer prerelease, Check → Install → reboot → up to date,
plus negative checks: no Wi-Fi, digest mismatch staged by replacing
the asset after Check, radio stops on Install) is superseded by
real releases v1.1–v1.6.1 plus the v1.6.2-beta.1–beta.13
prerelease chain. The v1.6.0 OTA self-check passed
code/mechanism host tests (29/29) before publish. Current board
checks still owed: a unit finds v1.6.1, an OTA completes and
sticks past the rollback window (+ power-cycle) with a later
check reporting up to date, a tokenless/unpaired unit keeps
the new image (health gate), and whether a beta.12/13 unit
(OTA string still 1.6.1) re-offers its own beta.

## Maintenance update mode (maint1, shipped v1.6.1)

Evaluation. Three shapes were considered:

- **Same-image minimal boot (implemented).** A one-shot NVS flag
  (`maint_ota`) makes the next boot skip the tile UI build, apps,
  audio, voice, input, BLE, Noise/VM session, alarm/clock and SD
  import/character loading; only board+settings, the boot splash,
  saved-Wi-Fi join and the existing GitHub OTA worker run. Deliverable
  by ordinary OTA, no partition change, reuses the verified
  check/digest/rollback machinery unchanged. Limit: it is the same
  image, so a fault in early boot/board/display/Wi-Fi/OTA code itself
  is not escaped, and static bss (below) is still reserved.
- **Separate factory/maintenance partition image (deferred).** Flash
  geometry would allow it without moving existing offsets (slots end
  at 0x820000 of 16 MB), and it would survive a main image that
  cannot boot its UI. But existing units cannot gain a partition by
  OTA (the partition table is not OTA-updated), so it needs a USB
  repartition per unit, a second signed image to build/test/release,
  and boot-partition switching semantics of its own. Revisit only if
  a shipped image ever strands units that USB cannot reach.
- **In-place quiesce without reboot (rejected).** Stopping
  apps/audio/BLE/Noise in the running image cannot un-fragment the
  heap or un-hang a wedged UI task; the reboot is the point.

User flow (v1.6.1 name/path; beta.15+ renames this
**Recovery update** under Settings → System → Update →
Advanced, with a confirm page): Settings → Software update
→ **Maintenance update**. That
single tap is the install confirm (I1 preserved): the gadget restarts
into the minimal updater, joins a saved Wi-Fi network, checks GitHub,
installs a newer release if one exists (progress % on the splash),
and otherwise — up to date, no saved Wi-Fi, check/download failure —
shows the reason for 10 s and restarts back into normal firmware.
There is no touch input in maintenance; power-cycling exits safely.

Invariants:

- I10. Maintenance is one-shot and cannot loop. The request flag is
  cleared at maintenance boot, before the sequence runs, so power
  loss or failure at any point returns to a normal boot.
- I11. Entering maintenance never rolls back a working image. The
  request path (and maintenance boot itself) marks the running image
  valid first: the user is looking at a working Settings UI, and
  rebooting a `PENDING_VERIFY` image unmarked would revert it before
  maintenance starts. The newly installed image still goes through
  the normal three-signal health gate on its first normal boot.
- I12. Maintenance sends no credentials. GitHub check/download is
  unauthenticated as in R9; token/pairing/Noise never start, SD is
  not imported or mounted, and NVS/SD settings survive exactly as in
  R7 (only the inactive slot is written, digest gate unchanged).

Memory budget (face1 base, linker map + known runtime claims;
maintenance figures are claims avoided, board heap lines owed):

| Pool | Normal | Maintenance |
|---|---|---|
| Flash image | 3,149,824 B of 4 MiB slot (1,044,480 B headroom) | same image; maint code +1,340 B text / +1,296 B rodata, bin still 3,149,824 B |
| Static internal `.dram0.bss`+`.data` | 59,584 + 26,618 B | unchanged (linker-reserved) |
| Static PSRAM `.ext_ram.bss` | 1,448,840 B | +192 B status buffer (1,449,288 B) |
| Display bands (240-line double buffer) | ~307,200 B PSRAM | kept (splash/progress) |
| Tile UI/apps/settings objects, previews | runtime, lazy pools | skipped |
| Shared app framebuffer / SD background | 153,600 B each when open/loaded | skipped |
| Audio DMA + voice tasks, BLE controller (~30 KB internal block), Noise/TLS/VM session | runtime internal + PSRAM | skipped |
| OTA worker | 16 KB internal stack, 4 KB chunk, ~5.5 KB parser, HTTP/TLS buffers | same, but on an unfragmented heap |

The win is not total bytes — static reservations do not move — it is
contiguity and absence of competitors: no fragmented heap (the v1.5.1
check OOM class), no playback/radio/session holding network, flash or
RAM, and no UI task that can hang the update screen. Maintenance logs
free + largest-block (internal and PSRAM) after Wi-Fi init and after
joining, so the board check can replace this table's estimates.

Known limits: alarm does not ring during maintenance (bounded by the
download; the sequence always reboots); a saved Wi-Fi network is
required (no hotspot/BLE provisioning in maintenance — fix Wi-Fi in
normal firmware first); display failure still leaves serial logs as
the only evidence.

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
| I10/I11/I12 maintenance | Host contract: `tests/test_maintenance_contract.py` (one-shot flag clear-before-run, mark-valid before restart, minimal-boot skips, confirm-tap entry). HARDWARE-GATED: Settings tap → splash progress → up-to-date returns normal; newer release installs and sticks; power-cycle mid-maintenance boots normal; heap lines logged. |
| I9 release gate | Pre-publish self-check per I9 (discovery/version/download/digest/rollback/memory/tokenless); v1.6.0: 29/29 host tests. HARDWARE-GATED: one-unit OTA + stick check before group notice. |
## Update channels (v1.6.1)

- Beta updates switch (v1.6.1: Settings > Software update; beta.15+: Settings > System > Update > Advanced), persisted in NVS (`ota_beta`), default off = **stable**.
- Stable: only full releases (`vX.Y.Z`, GitHub prerelease flag off; a prerelease tag suffix such as `-beta.1` is also excluded even if the flag was forgotten).
- Beta: full releases + prereleases; the highest valid version wins. Check scans the newest 10 releases (`per_page=10`, streamed parse), skipping drafts and invalid releases (no/multiple `*-ota.bin`, malformed digest, bad size/URL are never offered).
- Ordering: `v1.7.0-beta.1 < v1.7.0-beta.2 < v1.7.0`; equal/lower is never offered, so switching beta -> stable never forces a downgrade — the gadget stays until a newer stable ships, and beta gadgets are offered that stable automatically.
- Changing the channel clears any pending offer; install re-checks channel eligibility. Maintenance update uses the same check/install, so it respects the channel (settings getter falls back to NVS before init for the minimal boot).
- Remote: `unit.get_config` -> `update_channel: "stable"|"beta"`; `unit.configure` accepts `update_channel` with those values only.
- Publishing: stable = tag `vX.Y.Z`, full release, one `*-ota.bin` asset (+ optional `.sha256` manifest; GitHub digest is used when present). Beta = tag `vX.Y.Z-beta.N`, **prerelease flag on**, same asset convention, where X.Y.Z is the stable it leads to.
- Future (not in v1.6.1): direct `unit.ota_url` install. Deliberately not shipped: it would bypass release discovery/channel filtering and needs its own digest/signature story (expected SHA-256 supplied out-of-band, HTTPS-only, same rollback gate) before it is safe to expose remotely.

## Beta.14: XIP off PSRAM + speech quiesce (board check owed)

On-device TTS (`audio.speak`, see `voice-actions.md`) needs a
~2.53 MB PSRAM peak per utterance (1.1 MB Pico arena + 1.43 MB
SD voice-pack images), fail-closed preflight included. On
beta.13 arithmetic (PSRAM free ~466 KB, largest block
~425 KB) that cannot fit; the only consumer of that size is
the XIP-from-PSRAM app image. Beta.14 therefore turns XIP
off on the ES3C28P board overlay
(`sdkconfig.muse-lcdwiki-es3c28p`:
`CONFIG_SPIRAM_FETCH_INSTRUCTIONS`, `CONFIG_SPIRAM_RODATA`
and `CONFIG_SPIRAM_XIP_FROM_PSRAM` all not set): the app
executes/reads constants through the flash cache instead of
a PSRAM-resident image copy, returning that PSRAM to the
heap so the TTS preflight can pass. This is a system-wide
performance trade (flash-cache execution vs PSRAM XIP), not
a TTS-local change: frame time, radio/UI responsiveness and
PSRAM free/largest after boot are board checks owed before
any performance claim. If the preflight still cannot fit,
`audio.speak` refuses `tts_no_memory` and Muse falls back
to `audio.play_data`; OTA is untouched either way.

OTA invariant with speech loaded: GitHub check, GitHub
install, `device.ota` and the maintenance boot all call
`muse_play_url_quiesce(10000)` before allocating
parser/TLS/download buffers. It stops playback/speech,
waits until the player is fully idle (Pico arena + SD
resource images freed), and logs PSRAM free/largest before
and after; on timeout the OTA attempt fails retryable
rather than competing with a still-loaded engine. Speech
can therefore never starve an update — including updating
away from a bad build.

## Beta.15: Advanced + Recovery update + OOM prompt

Shipped in v1.6.2-beta.15 (beta prerelease 2026-12-23).
Board checks owed; stable Latest stays v1.6.1.

The beta.14 update page stacks Version + Beta switch +
status + Check/Install + Maintenance button + two long
notes on one page. Beta.15 restructures, Settings UI
only + one structured status field; no OTA protocol,
partition, or minimal-boot logic change:

- **Settings → System**: Update (version + status),
  Add-ons (see addons.md), Power off. No Beta row, no
  Maintenance row.
- **Update / Software update page** (normal): Version + channel, one
  status line, one primary button (Check now /
  Install <tag>), one quiet **Advanced** row at the
  bottom showing `Beta off/on >`. No long notes here.
- **Advanced**: Beta updates toggle; **Recovery update**
  row ("Restart with minimal system"); one short note
  (use only if a normal update keeps failing; settings
  and pairing are kept) and, during transition, a small
  "Formerly Maintenance update." line. Tapping Recovery
  update opens a confirm state with the consent copy
  below — it does not restart on first tap.
- **OOM error state**: when check/install fails out of
  memory, the error card replaces the status line and
  the primary button becomes **Restart & update**, with
  **Retry check** secondary. Copy states the consent
  plainly: restarts minimal, installs a newer release if
  found, settings kept. The user does not need to know
  Advanced exists to recover. Non-OOM errors keep
  Retry-only; Recovery stays reachable via Advanced.

Naming: the user-facing feature is **Recovery update**
(button in the OOM prompt: **Restart & update**), not
"forced update" — it forces nothing: it still checks
first, installs only a *newer* release on the selected
channel, never downgrades, and the tap is explicit
consent (I1 preserved; that one tap authorises
check+install-if-newer, which the copy says). It is also
not "maintenance" on screen (jargon; says nothing about
when to use it). "Maintenance" stays the internal/docs
alias for one release ("Recovery update (maintenance
mode)"); internal identifiers (`muse_maintenance_*`, NVS
flag) are not renamed. The minimal-boot status screen
says "Recovery update" too, so the name tapped is the
name seen after restart.

OOM prompt mechanics: OOM is a structured field on the
OTA status (`error_kind`, `MUSE_GH_OTA_ERR_OUT_OF_MEMORY`
vs NONE/other), set at the OOM
sites (check parser allocation, checksum-manifest
allocation, download chunk allocation). The UI must not
string-match error messages. Wording per phase: check
OOM → "Not enough free memory to check for updates.";
manifest/download OOM → "Not enough free memory to
install the update." Same button. A download-phase OOM
leaves the inactive slot unwritten/uncommitted, so
recovery retry is safe. All maintenance invariants
I10–I12 are unchanged (one-shot flag cleared at minimal
boot, mark-valid before restart, no credentials, channel
respected, digest gate unchanged).

Add-on interaction (addons.md I4): add-on install/remove
refuse (`ota_busy`) while an OTA check/install is in
flight. Beta.18 added the reverse refusal: GitHub OTA
check/install and device-channel OTA refuse while an
add-on or Store install runs (checked at start and again
in the job, closing the simultaneous-start race; a
refused install keeps state AVAILABLE with the reason,
so Install can be re-tapped without a fresh check).
Recovery update boot is unaffected. Speech quiesce
(beta.14 section above) is unchanged, and beta.18
extended unload-before to `audio.play_data`/`play_url`
and add-on jobs vs a running Lua app (lua-apps.md).
Residual: device-channel OTA has no busy flag the SD
jobs poll, so a job starting after its check is unseen;
the user-facing GitHub OTA path closes that race.

Release-list note: beta.15's add-on pack is hosted on a
dedicated `addons-v1` prerelease. That release has no
`*-ota.bin`, so channel-mode checkers skip it — but it
must never be the newest release in the list (pre-v1.6.1
firmware reads only the newest release) and must carry
the prerelease flag so it never becomes Latest. Publish
order and verification: addons.md I5 and the beta.15
publish checklist.

Tests/board checks owed: `tests/test_maintenance_contract.py`
updated to assert the new "Recovery update" label
deliberately (not by deleting the assertion); normal
check/install unchanged; Beta toggle from Advanced;
Recovery confirm → minimal boot → returns; forced/
simulated OOM prompt shows Restart & update; non-OOM
error does not; 320×240 layout of System / Software
update / Advanced / OOM card (no overflow, clipping or
occlusion). HARDWARE-GATED until run on a board.

Beta.30 bridge: first-boot health signal is storage/UI-ready before network blocking; boot breadcrumbs in NVS name the stage a rolled-back image stopped at; network speed no longer gates mark-valid.
