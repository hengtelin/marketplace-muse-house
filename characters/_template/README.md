# Submission template

Copy this folder to `characters/<name>/` (`<name>` lowercase
`[a-z][a-z0-9_]*`) and replace every placeholder. Full contract:
`../../CONTRIBUTING.md`; process: `../../skill/character_creation/SKILL.md`.

A complete submission contains:

| File | What it is |
|---|---|
| `brief.md` | Frame choice, measured proportions, deviation register (template included) |
| `make_<name>.py` | Draws the rest capture → `chars/<name>/rest_shape.h` + `landmarks.json`. Copy the newest `engine/make_*.py` structure |
| `char_<name>.c` | Rig character data: palette, landmarks, prop, `CHAR_<NAME>` |
| `char_<name>_cycle.c` | 238.4 s cycle data: palette, 12×14 minis, floor item |
| `chars/<name>/rest_shape.h` | Generated rest capture (indices+mask) — never hand-edit |
| `chars/<name>/landmarks.json` | Landmarks measured off the capture |
| `chars/<name>/rest_preview.png` | Rest preview image (recommended) |
| `previews_<name>_v<N>.gif` | Approved 14 s demo, 512×320, versioned name |
| `registry.txt` | Firmware registry entry snippet (template included) |

Worked example: Sketchy Mapupu — `engine/make_sketchy.py`,
`engine/char_sketchy.c`, `engine/chars/sketchy/`,
`cycle/char_sketchy_cycle.c`, and her approved demo GIF (regenerable with `engine/render_generic.py`; omitted from the initial GitHub import).
Gathered into a submission folder with a brief and registry
snippet, she passes `characters/check_character.py` 5/5.

Before opening the PR:

```
python3 characters/check_character.py characters/<name>
```

All gates PASS, output pasted into the PR, plus review-loop
verdicts, likeness scorecard, and flagged deviations.
