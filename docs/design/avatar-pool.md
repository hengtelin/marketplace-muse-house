# Avatar pool (repo `avatars/` folder + Store Avatars tab)

Status: pool live in the Store Avatars tab (beta.42 line, board
render/switch passed HIL 2026-12-29). Beta.43 published
2026-12-31 with multi-layer rendering and Store gating;
`avatars/catalog-v2.json` went live 2026-12-31 with the layered
re-export of the six pool characters (version 0.2.0) plus Mingu
(0.1.0), all `min_firmware: "1.6.2-beta.43"`,
`requires: ["multi_layer_render"]`, `render_path: "layered"`,
status `version-limited/multi-layer-only/device-unverified`
(board install/select from catalog-v2 still owed). The v1
`avatars/catalog.json` is frozen for pre-beta.43 firmware and
must not change; its sha256 is pinned in
`avatars/tools/validate_avatars.py`. Characters reach a gadget
only through the Store install flow below (or the existing Muse
push / microSD routes).

## Version-limited entries (catalog v2, beta.43+)

- Beta.43+ firmware fetches `avatars/catalog-v2.json`
  (`catalog_version: 2`). Every entry declares `min_firmware`,
  `requires` (capability flags) and `render_path` beside the v1
  fields; `missing_actions` is a list of action-id strings.
- Each `.mchar` carries an in-file `0x8007` MIN_FIRMWARE
  declaration (`ver=1, flags` bit0 = `multi_layer_render`,
  reserved 0, ASCII version string) that must equal the catalog
  declaration exactly; the Store re-checks the gate before
  download and at commit, and refuses a mismatch with nothing
  installed. `render_path: "layered"` also requires decoded
  layers in the file.
- Old firmware keeps fetching the frozen v1 catalog, which never
  lists a version-limited entry. The layered files replace the
  same `<id>/character.mchar` paths, so a fresh install from the
  v1 catalog on old firmware fails size/hash verification rather
  than installing a character that would show junction gaps;
  already-installed copies are unaffected. This is the intended
  gate: shipped old firmware cannot be taught new fields.
- Yellow Dog note: its beret rigid selector originally used
  mask 4 (face), which the parser drops, discarding the whole
  layer set. The 0.2.0 re-export corrects the beret pixels and
  selector to mask 5 (appendage); rest colours are unchanged and
  the file now parses with 7 layers on the beta.43 parser.

## User steps

1. Apps → **Store** gains two tabs: **Apps** (existing Lua app
   catalog) and **Avatars** (this pool). The Avatars tab fetches
   `avatars/catalog-v2.json` on beta.43+ (frozen v1
   `avatars/catalog.json` before that) and lists each character: label,
   description, version, size, and state (not installed /
   installed / update available / selected). A character whose
   `mouth_mode` is `fixed`, or with non-empty `missing_actions`,
   says so in its row detail; system-mouth full-action characters
   need no badge.
2. Tap **Install**: the gadget downloads `character.mchar` over
   Wi-Fi (progress + **Cancel**), verifies size + SHA-256 against
   the catalog, validates the package, installs it to SD
   `/characters/<id>.mchar`, hot-reloads the character list, and
   the row becomes **Select**. Tapping Select makes it the current
   character. Install alone does not switch the current character.
3. **Update** and **Remove** (with a confirm step) work from the
   same list. Removing the selected character falls back to the
   default built-in and says so.
4. Any failure (no Wi-Fi, catalog unreachable, no SD card, verify
   failed) shows a plain reason and a **Retry**; nothing is
   half-installed and the previously installed version (if any)
   keeps working.

## Where avatars come from

```
repo avatars/<id>/character.mchar + metadata.json (+ previews)
        |  avatars/tools/validate_avatars.py (CI gate on the PR)
        v
repo avatars/catalog.json   (generated: id, label, version,
        |                     size, sha256, download, preview…)
        |  gadget fetches over HTTPS (URL pinned in firmware,
        |  same trust root as apps/catalog.json)
        v
Store Avatars tab -> download -> verify -> SD /characters/<id>.mchar
        -> Customize list -> Select
```

- The catalog URL and per-avatar download URLs are pinned in
  firmware to this repo's `avatars/` folder on the default branch.
  HTTPS only, redirects followed, HTTPS→HTTP downgrade refused
  (reused from OTA/add-ons/app Store). The catalog is not signed;
  integrity of each character comes from the SHA-256 in the
  catalog, and trust in the catalog comes from PR review of the
  repo — the same trust root as the app catalog and firmware
  releases.
- Catalog format (`catalog_version: 1`): one entry per avatar
  with `id`, `label`, `version`, `author`, `description`,
  `status`, `mouth_mode` (`system`|`fixed`), `missing_actions`,
  `size` + `sha256` (of `character.mchar`), `download`
  (`<id>/character.mchar`, relative to `avatars/`), `preview` and
  `dance` (repo/web images; the gadget must not download them —
  it has no PNG decoder), and `files: [{path, size, sha256}]`
  covering exactly the files the Store downloads (today just
  `character.mchar`), mirroring `apps/catalog.json`. Generated by
  the validator, never hand-edited; CI runs it with `--check`.
- These are SD characters, not built-ins: no NVS value in
  `characters/manifest.json`, no firmware registry entry, no
  engine wiring. `characters/` remains the contributed-source
  folder; `avatars/` is the installable pool, exactly as `apps/`
  is the installable app pool.
- Old firmware safety: firmware without the Avatars tab ignores
  this folder entirely. The `.mchar` itself is a normal v1 SD
  character: the flattened rest sections render on current
  firmware, and the skippable `0x8004` rigid-bone / `0x8006`
  multi-layer sections are ignored by parsers that do not know
  them (verified against `firmware/sd-characters/mchar.c` on
  host). When multi-layer rendering lands in firmware, the same
  installed file gains the cleaner action rendering with no
  re-download.

## Requirements

- R1. Store shows an **Avatars** tab next to Apps, listing
  `avatars/catalog.json` with label/description/version/size and
  installed/update/selected state. Rows are large tap targets;
  the list drag-scrolls like the app Store list.
- R2. Install downloads only `files[]` (today `character.mchar`),
  verifies size + SHA-256, runs the full `.mchar` validation
  (≤64 KiB, CRC, parser caps — the same gate as `file.put_url`
  kind `"character"`), then commits atomically (tmp + rename) to
  SD `/characters/<id>.mchar`. Any failure or cancel installs
  nothing and leaves a previous version untouched.
- R3. The Store records what it installed (sidecar
  `/characters/<id>.avatar.json` with id/version/sha256 written
  from the catalog entry) so update detection does not depend on
  fields inside the `.mchar` (the format has no version). A
  manually dropped `/characters/<id>.mchar` with no sidecar shows
  as installed with unknown version and offers Update/Reinstall.
- R4. After install/update the character list hot-reloads (no
  restart); if the updated character is currently selected it
  re-renders in place. Select is an explicit tap; install does
  not silently switch the current character.
- R5. Remove deletes the `.mchar` and its sidecar after a
  confirm; removing the selected character falls back to the
  default built-in with a plain note.
- R6. Catalog/preview images are never downloaded by the gadget.
  The row is text; the rendered character is visible in Customize
  after install. (A future `preview.mspr` sprite, hash-covered in
  `files[]`, is the only acceptable device preview route.)
- R7. Busy/exclusion rules reuse the app Store machinery:
  install refuses plainly while speaking/OTA/another install is
  active, and vice versa. No SD card or no Wi-Fi is a plain
  message + Retry, never a partial state.
- R8. `avatars/catalog.json` is generated by
  `avatars/tools/validate_avatars.py`; a stale catalog fails CI
  (`--check`), same as `apps/catalog.json`.

## Invariants

- I1. A catalog entry can only install to
  `/characters/<id>.mchar` where `<id>` equals the catalog id and
  the id inside the `.mchar`; a mismatch refuses before commit.
  Origin: app Store manifest/catalog agreement rule, applied to
  characters so a catalog typo cannot overwrite another character.
- I2. The flattened rest in every pool `.mchar` is the exact
  composite of its `0x8006` layers, so old firmware (flattened)
  and new firmware (layered) show the same rest pose. Enforced by
  the validator; origin: multi-layer fallback contract.
- I3. Pool characters never take NVS values or built-in registry
  slots; promoting one to built-in is a separate change through
  `characters/manifest.json` (append-only) and the registry.
- I4. `mouth_mode`/`missing_actions` in the catalog are
  declarations the Store displays; the `.mchar` face TLVs are the
  behaviour. The validator checks id/label agreement; keeping the
  declaration honest is review's job, as with app manifests.

## Tests

- Host: `python3 avatars/tools/validate_avatars.py --check`
  (catalog freshness + full `.mchar` parse/caps/layer-composite
  for every entry). Run 2026-12-28: pass, 2 avatars.
- Host: `esp32/tests/test_avatar_store.py` (Store contract +
  registry add/replace/remove tombstone harness), 7 tests pass
  2026-12-28.
- Host: repo C parser accepts the first entries
  (`firmware/sd-characters/mchar.c`, err=0, face_profile=arc).
- HARDWARE-GATED: Store Avatars tab list/install/select/update/
  remove on a paired gadget with SD card, including no-Wi-Fi,
  no-SD, cancel-mid-download, and update-while-selected. Exact
  board check owed when the tab lands in firmware; until then
  all entries stay `device-unverified` in the catalog.

## Background pool + Store Backgrounds tab (2026-12-29)

The Store gains a third tab: **Apps | Avatars | Backgrounds**
(tab widths 46/66/100 px at font 14, 40 px tall, ending x226 so
the core Exit overlay at x230 never occludes them; geometry mock
`store-backgrounds-preview.png` in staging). The Backgrounds tab
mirrors the Avatars contract against the repo `backgrounds/`
pool (`backgrounds/catalog.json`, generated by
`backgrounds/tools/validate_backgrounds.py`):

- B1. Catalog parse is strict and skip-and-count: id slug
  `[a-z0-9-]{1,24}` (the SD background rule, not the app id
  rule), reserved built-in ids hidden, label ≤24 (the `bg.json`
  name cap), version charset, `light` bool, ground contract
  `horizon_y` 168..240 and `feet_y` == 183 (the pool validator's
  rule; the renderer floor is fixed, so an entry outside it is
  hidden rather than misaligned), `download` exactly `<id>/`,
  `files[]` exactly `bg.json` (≤4 KiB) + `bg.rgb565` (exactly
  153600 B), each size/SHA-256 exact.
- B2. Install downloads only `files[]` (progress on the 150 KiB
  image, Cancel leaves nothing behind), verifies size + SHA-256
  per file, checks `bg.json` agrees with the catalog (id,
  name == label, light, horizon_y/feet_y), writes the sidecar
  `/backgrounds/<id>.background.json` {id, version, sha256 of
  `bg.rgb565`}, then commits through `muse_bg_install_pack`
  (atomic SD store to `/backgrounds/<id>/` + hot-load, or
  replace-in-place on update). The sidecar is written first but
  only trusted when its sha matches the installed image, so an
  orphan sidecar can never claim a version not on the card.
  Select is an explicit tap; install does not switch the
  current background (restoring a saved-but-missing selection
  is the one exception, as with avatars).
- B3. A manually dropped pack with no sidecar shows installed
  with unknown version and offers Update; a manual drop whose
  image hash matches the catalog shows the catalog version.
- B4. Remove deletes pack + sidecar after a confirm and
  tombstones the registry entry (`muse_sd_bg_remove_id`,
  mirroring the SD character registry: `count()` is the active
  count, slots are never reused within a boot, the 150 KiB
  image buffer stays allocated until reboot). Removing the
  selected background falls back to Classic first, then
  tombstones, so no frame renders the removed pack.
  Enumeration (Customize/Settings cards, unit_control) maps
  over the active set (`muse_sd_bg_active_index`); the 8-pack
  cap is on slots spent, so remove + install of a different
  background in one boot can still hit the restart note.
- B5. Busy/failure rules are the shared Store machinery (R7):
  no Wi-Fi / no SD / verify failure = plain reason + Retry,
  nothing half-installed; preview images are never downloaded
  (R6).
- Host test: `esp32/tests/test_background_store.py` (Store
  contract + registry add/upsert/remove tombstone harness).
- HARDWARE-GATED: list/install/select (feet on ground, light
  contrast)/update/remove, update- and remove-while-selected,
  cancel mid-download of the 150 KiB image, no-Wi-Fi, no-SD,
  manual drop, 8-slot exhaustion note. Until then catalog
  entries stay `device-unverified`.
