# Avatar pool (Store characters)

Ready-to-install characters for the Muse gadget, distributed the
same way as Lua apps in `../apps/`: this folder holds a catalog,
and the gadget's Store downloads from it. Nothing here is compiled
into the firmware, and installing a character needs no firmware
update and no restart.

Design: [../docs/design/avatar-pool.md](../docs/design/avatar-pool.md).

## Layout

```
avatars/
  catalog.json            FROZEN v1 index for pre-beta.43 firmware
  catalog-v2.json         generated index for beta.43+ (never edit by hand)
  tools/validate_avatars.py
  <id>/
    character.mchar       the installable character (only file
                          the gadget downloads)
    metadata.json         id, label, version, description,
                          mouth mode, missing actions, size, sha256
    preview.png           rest preview (repo/web only)
    actions.png           action sheet (repo/web only)
    expressions.png       expression sheet (repo/web only)
    dance.gif            dance preview (repo/web only)
```

The gadget has no PNG decoder, so it never downloads the preview
images. They exist so a person browsing the repo can see the
character before installing it.

## How install works

On the gadget, Apps → **Store** → **Avatars** tab lists
`catalog-v2.json` on beta.43+ firmware (older firmware lists the
frozen v1 `catalog.json`). Tapping **Install** downloads
`<id>/character.mchar`, checks its size and SHA-256 against the
catalog, validates the `.mchar` with the same parser used for
microSD characters and Muse push (`file.put_url`,
kind `"character"`), and writes it atomically to the microSD card
as `/characters/<id>.mchar`. It then appears in Customize next to
the built-in characters and can be selected. **Update** is the
same flow over the old file (the old version stays until the new
one verifies); **Remove** deletes the file after a confirm step.

Each `.mchar` carries a flattened rest pose plus skippable
multi-layer sections (rigid bones and complete-shape layers).
The current batch is authored for the layered renderer and is
version-limited: catalog-v2 entries declare
`min_firmware: "1.6.2-beta.43"`, `requires: ["multi_layer_render"]`
and `render_path: "layered"`, and each file carries the matching
in-file `0x8007` MIN_FIRMWARE declaration, which the Store checks
against the catalog before installing. The v1 catalog stays frozen
with its original entries and hashes, so pre-beta.43 firmware never
lists a version-limited entry; because the layered files replace
the same `<id>/character.mchar` paths, a fresh install attempted
from the frozen v1 catalog on old firmware fails size/hash
verification instead of installing a character that would show
junction gaps. Already-installed copies on old firmware are
unaffected.

## Adding or updating a character

1. Export the `.mchar` (id inside the file must equal the folder
   name, display name must equal `label` in `metadata.json`).
2. Add/update `avatars/<id>/` with the files above. Bump
   `version` in `metadata.json` for an update; the Store offers
   updates by version.
3. Regenerate the catalog and commit it with your change:

   ```sh
   python3 avatars/tools/validate_avatars.py
   ```

   It parses every `.mchar` (header, CRC, section caps, figure
   minima, landmark relations, rigid/layer sections, and that the
   layers composite exactly to the flattened rest), checks the
   previews exist, checks the in-file `0x8007` declaration matches
   the metadata gate fields, verifies the v1 catalog is unchanged,
   and rewrites `catalog-v2.json`. CI/review runs it
   with `--check`, so a stale catalog fails.

`mouth_mode` is `"system"` (default: system arc mouth, speaking
mouth moves) or `"fixed"` (original mouth kept in every state,
eyes-only voice face). `missing_actions` lists any standard
actions the character cannot do, as action-id strings
(for example `["speaking"]`); fallback prose goes in `note`. skeleton-full characters list
none. `status` records acceptance state (for example
`accepted-temporary/device-unverified`) so the Store and reviewers
can see what has actually been checked on a board.

These are SD characters, not built-ins: they take no NVS value in
`../characters/manifest.json` and need no firmware registry entry.
