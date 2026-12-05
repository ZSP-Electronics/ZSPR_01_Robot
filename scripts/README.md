# scripts

Tooling that keeps the multi-board description (`system/`) honest. Python 3.11+, plus PyYAML (`pip install pyyaml`).
Run from the repo root.

| Script | What it does |
|---|---|
| `export_all.py` | Runs `kicad-cli` on every board that has KiCad source. Writes `boards/<board-id>/hardware/exports/` (netlist.xml, erc.json, bom.csv, connectors.json, optional drc.json) |
| `check_interconnect.py` | Compares every pin row in `system/interconnect.yaml` with the real nets on both boards. Exit code 1 on any mismatch |
| `kicad_parse.py` | Library used by both: s-expression reader, rough schematic net tracer, IPC-D-356 and KiCad-XML netlist readers |
| `log_task.py` | Repo memory: appends an entry to `system/work-log.md` after each task, or prints the last N (`--tail N`). No dependencies |

## Typical use

```
python scripts/export_all.py                        # needs KiCad 8 or newer installed
python scripts/check_interconnect.py                # see mismatches and flagged rows
python scripts/check_interconnect.py --link battery-link
python scripts/check_interconnect.py --show-sources # which data source each board used
python scripts/export_all.py battery-monitor --drc  # one board, with PCB DRC
```

`export_all.py` skips boards whose schematic is missing (it fails only if you name that board). It looks for `kicad-cli` on PATH, then in `C:\Program Files\KiCad\*\bin`. Pass `--kicad-cli <path>` to override.

## Repo memory (work log)

`system/work-log.md` records every ask and task. `CLAUDE.md` rule 7 tells Claude to read it first and append an entry
after each task with `log_task.py`. To have the last entries shown automatically at the start of each Claude Code session,
create `.claude/settings.json` (Claude cannot write that folder) with:

```json
{ "hooks": { "SessionStart": [ { "hooks": [ { "type": "command", "command": "python scripts/log_task.py --tail 5" } ] } ] } }
```

## Where the checker gets its data (first available wins)

1. `boards/<id>/hardware/exports/netlist.xml` from `export_all.py`: ground truth.
2. The board's `.kicad_sch` files through a rough tracer: per sheet, no buses, hierarchy pins not followed. Good for
   connector pins, not authoritative.
3. `production/netlist.ipc` for boards with no KiCad source in the repo (connector pins only).

## Status

Re-tested on 2026-12-05 after the folder rename, in a sandbox without KiCad, on a scratch copy of the tree. Only boards with data
were checked (`primary-controller-s3`, `battery-monitor` now read from its schematic, `charge-board`, `servo-bus`): 20 pin rows,
0 mismatches, 1 flagged row. Links to boards whose KiCad project is not in the repo (`primary-controller-p4`, `p4-brain`,
`cm5-brain`, `debug-brain`) are skipped and listed at the end. An earlier full run (166 rows, before the move) also had 0 mismatches **`export_all.py` has not been run**
because `kicad-cli` was not available there. The `kicad-cli` argument forms are for KiCad 8/9, so check them if KiCad
reports an unknown option.

## Adding a board or link

1. Create `boards/<id>/hardware/` (and `firmware/` if it has any) and add the board to `system/boards.yaml` (give it `dir`, `source_dir`/`schematic`, or `ipc_netlist` if it has no source).
2. Add a link to `system/interconnect.yaml` (copy an existing one, see the header comment for the format).
3. Run the checker.
