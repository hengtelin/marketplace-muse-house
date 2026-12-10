# Contributed characters

One subfolder per contributed character. See `../CONTRIBUTING.md`
for the full submission contract and `../skill/character_creation/SKILL.md`
for the creation process.

- `_template/` — copy this to start a submission.
- `check_character.py` — mechanical gates for a submission folder:
  `python3 characters/check_character.py characters/<name>`
- `manifest.json` — shipped characters, frame, author, NVS value,
  status. NVS values are append-only, never reused or reordered.

The five shipped characters (Mapupu, Chubby Mapupu, Little Girl,
Ana Bear, Sketchy Mapupu) predate this folder; their sources live
in `../engine/` and `../cycle/`. New characters land here first and
are wired into engine/cycle/firmware when merged.
