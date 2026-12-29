# Background pool (Store backgrounds)

Ready-to-install backgrounds, distributed like `../avatars/` and `../apps/`: catalog + per-background folder. Gadget Store downloads only `files[]` (bg.json + bg.rgb565), verifies size/SHA-256, installs atomically to SD `/backgrounds/<id>/`, hot-reloads, Select is explicit (install does not auto-switch).

Layout: `catalog.json`, `<id>/bg.json`, `<id>/bg.rgb565` (320x240 RGB565, exactly 153600 B), `metadata.json`, previews (repo/web only, gadget never downloads PNG).

Ground contract: horizon_y=168, feet_y=183; ground plane must match character position.
