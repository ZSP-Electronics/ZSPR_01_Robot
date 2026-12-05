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

## 2026-12-05: Animation playback, Manual_Operation, Controller and Animations apps
- Ask: Analyze the new animations folder and add an interface to play it through Robot_Protocol; move manual robot control into a Manual_Operation class and control it from an Xbox-layout touch app; add an app that lists animations with Run buttons (scroll window past 5 rows); move interface files into interfaces/.
- Done: fw-primary: moved Calibration_Interface.h into src/ZSPR_Robot_01/interfaces/ (added -Isrc/ZSPR_Robot_01/interfaces to platformio.ini); added Joint_Interface.h and Animation_Interface.h there; Robot_Protocol implements them and plays animations (Bezier curves per motor, motor id = default servo bus id, movement 0..8192 -> 0..1023, loop section only when loop=true). Moved gamepad state, tread, pivot and arm control out of Robot_Protocol into Manual_Operation (cInput is gone: use manual.setInput / setArmsExtend). New UI apps Controller_App (UI_Joystick, UI_Trigger) and Animations_App (UI_ScrollList, 5 visible rows); registered in UI_Apps.h; Arms_App updated. Updated EXECUTION_FLOW.md.
- Files: `boards/primary-controller-s3/firmware/ZSPR_01_Primary_Controller/{platformio.ini,EXECUTION_FLOW.md,src/ZSPR_Robot_01/{Manual_Operation.*,Robot_Protocol.*,interfaces/*},src/UI/{UI_Apps.h,UI_Color_Schema.h,apps/{Controller,Animations,Arms}_App.*,widgets/UI_Controls.h,widgets/UI_ScrollList.h}}`
- Verified: pio run builds with no warnings in the changed files. NOT run on hardware: touch layout, scrolling, animation motion and limits are unchecked; Bezier math only read, not tested.
- Open: Animations icon is at {204,368}, below the 4x2 grid and not seen on the panel. Controller A/B/X/Y/Start/Select/L3/R3 do nothing yet. Leaving the Controller app releases the pad (arms retract). After an animation, Manual_Operation's cached arm/pivot state may not match the real pose. Only one animation file is supported (static data in the header).

## 2026-12-05: Removed Arms app
- Ask: Remove the Arms app, its function is in the Controller app.
- Done: Deleted Arms_App.*, IconArms colour, its UI_Apps entry. Reflowed launcher row 2: Bottango 73, Calibration 163, Controller 253, Animations 343 (Animations no longer sits below the grid).
- Files: `src/UI/{UI_Apps.h,UI_Color_Schema.h,apps/{Arms_App.*,Calibration_App.h,Controller_App.h,Animations_App.h}}`
- Verified: pio run builds, no warnings. Not run on hardware.
- Open: Manual_Operation::setArmsExtend() is now unused. The Arms app's two waist-pivot sliders are gone; the right stick covers them.

## 2026-12-05: Animation speed follows curve timing
- Ask: Use the animation command timings to set the SC09 servo speed so motion follows the Bezier interpolation.
- Done: Robot_Protocol::stepAnimation now evaluates each curve ANIM_LOOKAHEAD_MS (2 robot periods, 40 ms) ahead and writes it with move time = that look-ahead (SC WritePos Time field; Servo_Module's 'speed' arg is that Time, 'acc' is the SC Speed field). Updated EXECUTION_FLOW.md.
- Files: `boards/primary-controller-s3/firmware/ZSPR_01_Primary_Controller/{EXECUTION_FLOW.md,src/ZSPR_Robot_01/Robot_Protocol.*}`
- Verified: pio run builds. Not run on hardware: look-ahead length and whether the servos track smoothly are untested.
- Open: First write of each motor jumps from wherever the servo is in 40 ms (not pre-positioned). Existing ServoInitSpeed_SC (800) and ARM_SPEED (750) are therefore move times in ms, not speeds; naming in Servo_Module is misleading.
