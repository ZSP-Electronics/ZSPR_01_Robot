# Work log (repo memory)

Append-only record of every ask and task done on this repo, newest at the bottom. Read the last entries at the start of
a session (`python scripts/log_task.py --tail 5`), append one after every task (`scripts/log_task.py`, or edit by hand
in the same format). Record what was asked, what changed, what was verified, what is still open. Do not rewrite old
entries; add a new one that corrects them.

## 2026-12-05: Repo structure created (history, written retroactively)
- Ask: Review KiCad boards, make a KiCad library for the Waveshare ESP32-P4-Core, and set up the repo so Claude can follow
  board-to-board connections, review schematics and update firmware per board.
- Done: Created `libs/ESP32-P4-Core` (symbol + footprint). Built `system/` (boards.yaml, interconnect.yaml with 6 links and
  166 pin rows, architecture.md, protocols.md, open-questions.md), `scripts/` (kicad_parse, check_interconnect, export_all)
  and `CLAUDE.md`. Layout was redone twice at the user's request and settled on `boards/<id>/{hardware,hardware/exports,firmware}`.
- Verified: checker ran in a sandbox without KiCad (0 mismatches, flagged rows listed). `export_all.py` was never run (no kicad-cli).
- Open: findings in `system/open-questions.md`.

## 2026-12-05: Docs and scripts reconciled with the user's reorganised tree
- Ask: Go through the updated directory, update READMEs and scripts, and give Claude memory of every task on the repo.
- Done: Renamed ids `primary-p4` -> `primary-controller-p4` and `primary-s3` -> `primary-controller-s3` everywhere. `battery-monitor`
  now uses its KiCad source. Firmware path for `fw-primary` is `.../firmware/ZSPR_01_Primary_Controller`. `export_all.py`
  skips boards whose KiCad source is not in the repo; the checker lists boards with no net data. Added this log and `scripts/log_task.py`.
  The optional SessionStart hook (`.claude/settings.json`) could not be written by Claude (writes to `.claude` are blocked), so it is a manual step.
- Verified: checker on a scratch copy: 20 pin rows, 0 mismatches, battery-monitor read from its schematic. Primary P4, P4 Brain,
  CM5 Brain and Debug Brain have no KiCad source in the repo now, so their links are skipped. `export_all.py` still never run.
- Open: move the missing KiCad projects and the P4 / battery firmware into their folders; delete the old top-level `hardware/` and
  `firmware/` folders if still present; `.gitignore` still has old paths; `cad/` (STL/3MF) is not described in `system/` yet.
