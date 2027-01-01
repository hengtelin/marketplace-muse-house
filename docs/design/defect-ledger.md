# Defect Ledger

Status: **Approved by Lin 2027-01-01.** Dev-only documentation: not compiled into
firmware, not embedded in any `.bin`, not shipped to the
gadget.

Shared by the three harness docs
([firmware-eval-harness.md](firmware-eval-harness.md),
[avatar-dev-harness.md](avatar-dev-harness.md),
[game-dev-harness.md](game-dev-harness.md)). Every defect an
owner, a board run, or a judge/reviewer catches that an
earlier layer missed gets one row here. The row is what turns
an incident into a bench negative, a detector/gate rule, or a
skill change; a fix with no row has not closed the loop.

## Ownership and format

- Dev owns this file (sole writer of the public repo,
  English only). Test, character, and game work supply entries
  through their reports; Dev appends the row in the same
  change that fixes or classifies the defect.
- One row per defect instance. Fields: date, domain
  (firmware / avatar / game), defect class, example
  (build/character/game + version), who caught it first
  (coded gate / judge / reviewer / owner / board), gap type
  (generation / detection / judging), and the resulting bench
  negative, detector, gate rule, or skill change.
- Generic names only; no personal data, no tokens, no private
  links. Owner labels for judge/reviewer calibration live in
  `docs/design/eval-labels/<domain>.jsonl`, not here.

## Entries

| Date | Domain | Defect class | Example | Caught first by | Gap type | Resulting check / change |
|---|---|---|---|---|---|---|
| 2026-12-30 | avatar | Junction gaps at extreme poses after host PASS | Electric Mouse on device | owner (device) | detection | Layered rendering route + junction close-ups + interior-hole census (avatar harness I2) |
| 2026-12-31 | game | Soak judged on wrong screen (title page) while op checks passed | Market Farm soak, twice | owner | detection | Three-evidence rule: entry screenshots, motion, mode marker (firmware harness I1); sim pre-run of same plan |
| 2026-12-31 | firmware | Checker phase-scoping scored OTA flow FAIL while flow passed | OTA upgrade rounds r2–r4 | board evidence review | detection | Per-phase checker scoping, floors unchanged (firmware harness I3) |
