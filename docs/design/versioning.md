# Firmware versioning

Status: adopted 2026-12-20. Current release: v1.6.1.

Versions are `vMAJOR.MINOR.PATCH`. The GitHub tag, the embedded
firmware version string, the release title, and the docs status
line always match exactly, in plain `vX.Y.Z` form.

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
- Exactly one `*-ota.bin` asset per release; the segmented USB
  zip is the second asset. The OTA checker rejects a release
  with zero or multiple OTA assets.
- Before publishing: OTA self-check (discovery order, version
  comparison, redirect handling, digest gate, slot headroom,
  rollback health gate, streaming check parser), design docs +
  README status synced and pushed together, changelog/release
  notes written, tokenless verified (empty token config, no
  token strings in the binary), secrets scan clean.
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
  tokenless, OTA self-check, docs synced. A beta that breaks
  OTA is as catastrophic as a stable that does.
