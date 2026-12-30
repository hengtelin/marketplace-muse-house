# Firmware versioning

Status: adopted 2026-12-20, status line updated 2026-12-30.
Current release: v1.6.1 (Latest, stable, published
2026-12-20). Beta chain v1.6.2-beta.1–beta.31 published as
prereleases 2026-12-20–26. v1.6.2-beta.32–beta.42 are
packaged, NOT published; beta.42 failed HIL (真板自动测试)
2026-12-30 (Store-open stack overflow reboot, frame_p95
200ms over the 60ms cap) — do not publish beta.42 as-is.
This status line is updated on every release AND every
packaged beta (Lin-approved 2026-12-30, see workflow.md).

Versions are `vMAJOR.MINOR.PATCH` (betas `vX.Y.Z-beta.N`).
The GitHub tag, **both** embedded firmware version strings
(below), the release title, and the docs status line always
match exactly.

## What bumps what

- **Major** — incompatible change: new/changed hardware target,
  partition-table or flash-layout change, NVS/settings/token/setup
  migration that old firmware cannot read, or any release that
  requires a USB flash instead of OTA. Users must be told before
  updating; never ship a major as a silent OTA.
- **Minor** — new capability: a new app, a new framework
  (character/background/action formats), a visible UX change
  (pager layout, onboarding flow), or a new remote-control
  surface. Backward compatible: old settings, tokens, SD packs,
  and characters keep working.
- **Patch** — bug fixes, polish, a small setting, a character
  adjustment, or performance work. No migration, no new
  capability a user must learn. Example: v1.6.1 bundles the
  resident Clock pager, engine fixes, opt-in voice faces with
  Ana/Girl B2 squint-smile, maintenance update mode, and
  Settings > Display brightness + night mode as a patch-level
  incremental settings/fixes release on v1.6.0.

When a bundle mixes levels, the highest level wins. A pure
refactor with no user-facing capability change (for example the
face profile inheritance refactor) does not bump the version by
itself; it rides the next release that has another reason to
ship.

## Trials

- Trial builds are named `<feature>N` (e.g. `night1`, `face4`)
  stacked on the current release, and keep the **base embedded
  version** — a trial never claims a version it has not earned.
- Trials are never published as Latest. Prefer not publishing
  trials to GitHub at all; hand the segmented zip directly.
- Discovery caution: the gadget reads the newest release in the
  GitHub releases list, prereleases included. A prerelease whose
  tag sorts as newer than the running embedded version will be
  offered over OTA and then re-offered forever (the installed
  embedded version never catches up). If a trial must be
  published, use a prerelease suffix on the **current** version
  (e.g. `v1.6.1-night1`), never a future version number.

## Release rules

- Decide the bump **before** building, and set it in every tree
  that carries the version (SDK, overlays, docs, README status)
  so no artifact disagrees.
- **Set both embedded version strings, before building.** The
  binary carries two independent strings set by two
  mechanisms: (1) app-descriptor version from
  `esp32/version.txt`, and (2) GitHub-OTA version
  `MUSE_FW_VERSION_STR`, set only via the `MUSE_FW_VERSION`
  environment variable at build time (header default is the
  last stable, e.g. `"1.6.1"`; confirm the
  `MUSE_FW_VERSION override: <version>` line in the build
  log). String 2 is what Settings shows, what the
  `MuseGadget/<version>` User-Agent sends, and what OTA
  compares against the tag. Beta.12/13 set only string 1 and
  shipped reporting 1.6.1 to Settings/OTA (possible
  self-re-offer; board verification owed). Post-build binary
  check, stronger than a substring search (the app descriptor
  alone satisfies that): `MuseGadget/<version>` present AND
  `MuseGadget/<previous version>` absent AND no token strings.
  Prefer the env override; do not also bump the header
  default silently.
- **One version, one tree** (Lin-approved 2026-12-30). A
  version number names exactly one source tree. If a second
  tree appears under the same version, rename the superseded
  one with a `-SUPERSEDED` suffix or bump the new one to the
  next beta number; two same-version trees never coexist
  (origin: beta.31 multilayer vs ota-loop-fix trees).
- **Release notes state status first** (Lin-approved
  2026-12-30). Line 1 of every release-notes file is
  `Status: packaged, NOT published`, `Status: published
  <date>`, or `Status: HIL failed <date>, do not publish`;
  when the status changes, edit that line in the same pass
  (origin: beta.42 notes said "first published beta" while
  unpublished and HIL-failed).
- **Bench/HIL builds carry a `-bench` suffix**
  (Lin-approved 2026-12-30). Test-hook firmware embeds
  `<version>-bench`, is never published, and never enters
  an OTA channel, so Settings alone identifies it.
- **Status line sync** (Lin-approved 2026-12-30): the
  status line at the top of this file is a fixed item on
  the release/package checklist, updated in the same pass
  as the release or package it describes.
- Exactly one `*-ota.bin` asset per **firmware** release; the
  segmented USB zip is the second asset. The OTA checker
  rejects a firmware release with zero or multiple OTA
  assets.
- **Add-on pack releases are not firmware releases.** The
  voice pack lives on a dedicated `addons-v1` release
  (beta.15+): prerelease flag **on** (so it never becomes
  Latest), no `*-ota.bin` asset ever, and it must never be
  the newest release in the repo list — pre-v1.6.1
  firmware reads only the newest release and would lose
  update discovery, and channel-mode firmware spends one
  of its `per_page=10` slots on it. Publish an add-ons
  release only immediately before a firmware release in
  the same session, then verify list order and that
  Latest is still the stable firmware release. Pack
  versioning is independent of firmware versioning; a new
  pack needs a firmware bump to re-pin its URL/hashes
  (phase 1). See addons.md I5.
- Before publishing: OTA self-check (discovery order, version
  comparison, redirect handling, digest gate, slot headroom,
  rollback health gate, streaming check parser), **mandatory
  OOM/memory/perf gate** (static delta; worst-case concurrent
  allocation sum incl. superseded/pending/protocol copies;
  timed buffers actually reaped, not lazily expired; PSRAM
  free + largest block vs previous release with ~128 KiB and
  OTA-parser headroom left after the worst case; OTA check
  after exercising the feature at its cap; graceful
  `out_of_memory` refusal), design docs + README status synced
  and pushed together, changelog/release notes written,
  tokenless verified (empty token config, no token strings in
  the binary), secrets scan clean. The gate's evidence file
  (`OOM-VALIDATION-v<version>.md`) ships in the release
  package; **no evidence file, no publish** — the publish step
  stops if it is missing or its hashes do not match the
  assets. Full gate: `docs/DEVELOPER_GUIDE.md`. (Origin:
  missed for v1.6.2-beta.12, 2026-12-21 — the publish brief
  listed docs/OTA/hashes and nobody owned this step.)
- OTA may skip versions: a gadget on any older OTA-capable
  release (v1.2+) updates directly to Latest. v1.1 or older
  needs one USB flash first.
- Notify the group for minor and major releases. Patch releases
  may be announced or left for users to discover in
  Settings > Software update.
- After OTA reboot, leave the gadget alone ~2 minutes while the
  new image is pending verification; do not claim an update
  sticks until a board confirms the new version and a later
  check reports up to date.

## Beta channel (shipped v1.6.1)

Lin approved the beta channel on 2026-12-20 and directed it
ship together with v1.6.1.

- **Stable is the default.** Every gadget checks the stable
  channel unless its owner explicitly opts that device into
  beta. Opt-in is per device, stored on the device, and can be
  turned off at any time.
- **Beta versions** are `vX.Y.Z-beta.N` (e.g. `v1.6.2-beta.1`),
  published as GitHub prereleases. The beta channel reads the
  newest beta-or-stable release; the stable channel reads only
  stable releases. A beta device therefore sees betas first but
  still receives the eventual stable release.
- **Stable supersedes beta:** `v1.6.2` is newer than every
  `v1.6.2-beta.N`. Version comparison must implement this
  ordering explicitly (a prerelease suffix never beats its own
  release).
- **No forced downgrade:** leaving the beta channel never
  installs an older stable over a newer beta. The device stays
  on its beta build until a stable release with a higher version
  appears, then updates normally.
- **Direct device OTA push is auxiliary:** Muse may push a
  specific build to one gadget (`device.ota`-style) for testing,
  but that never replaces the channel rules above. Any direct
  push requires HTTPS transport, SHA-256 verification before
  boot-slot switch, explicit on-device or owner confirmation,
  and the same rollback health gate as channel OTA.
- Beta builds follow the same release rules: one `*-ota.bin`,
  tokenless, OTA self-check, OOM/memory/perf gate, docs synced.
  A beta that breaks OTA — or OOMs the update check — is as
  catastrophic as a stable that does. A beta may publish with
  board-measured memory numbers pending only if the source
  audit and headroom arithmetic pass against the last measured
  device baseline and the pending measurements are named in
  the release notes; stable requires the measured numbers.
