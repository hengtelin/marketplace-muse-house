# Scripts / artifacts index (verified 2026-12-26)

Eval (standalone skill skill/avatar_eval/, frozen without Lin approval):
- tools/avatar-eval/similarity_score.py
- tools/avatar-eval/dynamic_score.py
- tools/avatar-eval/validate.py, validate_dynamic.py, README.md

Fit iteration (versioned, revertible):
- docs/design/ALGORITHM.md, ITERATION_FRAMEWORK.md, OSS_RESEARCH.md
- docs/design/versions/fit_v1.py … fit_v21.py
- params: v22_root_head_params.json, v23_temple_params.json, v24_round_head_params.json (approved head)

Multi-layer:
- docs/design/multilayer-character.md, layers.py, warp.py, exporter.py
- (local sample, not in repo)/EVALUATION.md
- sample/make_sample.py, sample/check_ear_border.py, sample/cheeked_3record.mchar (body/tail/hands), cheeked_4record.mchar, cheeked_9layer.mchar
- previews: sample/cheeked_3record_ref_before_after_white.png, cheeked_3record_head_ear_junction_zoom_white.png, cheeked_3record_sampled_sheet.png, cheeked_3record_dance_white.gif

Character base process:
- skill/character_creation/SKILL.md + references/templates.md
