#!/usr/bin/env python3
"""Regenerate the machine-readable exports for every board that has KiCad source.

For each board in system/boards.yaml that has a `schematic` (and optionally `pcb`) it writes
to boards/<board-id>/hardware/exports/:
    netlist.xml      KiCad XML netlist (every net with every pin; the source of truth for checks)
    erc.json         schematic ERC report
    bom.csv          BOM
    connectors.json  connector pin -> net table (J*, P*, U10, BT* ...) pulled out of netlist.xml
    drc.json         PCB DRC report (only with --drc)
    manifest.json    kicad-cli version + timestamp

Generated files: do not hand-edit them, regenerate and commit.

Usage:
  python scripts/export_all.py                  # all boards
  python scripts/export_all.py battery-monitor         # one board
  python scripts/export_all.py --drc            # also run PCB DRC
  python scripts/export_all.py --kicad-cli "C:/Program Files/KiCad/9.0/bin/kicad-cli.exe"
"""
import argparse
import datetime
import glob
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

try:
    import yaml
except ImportError:
    sys.exit("PyYAML is required:  pip install pyyaml")

sys.path.insert(0, str(Path(__file__).resolve().parent))
import kicad_parse as kp  # noqa: E402


def find_kicad_cli(explicit=None):
    if explicit:
        return explicit
    on_path = shutil.which("kicad-cli")
    if on_path:
        return on_path
    pats = [r"C:\Program Files\KiCad\*\bin\kicad-cli.exe",
            "/Applications/KiCad/KiCad.app/Contents/MacOS/kicad-cli",
            "/usr/bin/kicad-cli", "/usr/local/bin/kicad-cli"]
    hits = sorted(h for p in pats for h in glob.glob(p))
    return hits[-1] if hits else None


def run(cmd, allow_fail_codes=()):
    print("   $", " ".join(f'"{c}"' if " " in c else c for c in cmd))
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0 and r.returncode not in allow_fail_codes:
        print(r.stdout[-800:], r.stderr[-800:])
        raise RuntimeError(f"kicad-cli failed ({r.returncode})")
    return r


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("boards", nargs="*", help="board ids (default: all with KiCad source)")
    ap.add_argument("--root", default=str(Path(__file__).resolve().parents[1]))
    ap.add_argument("--kicad-cli")
    ap.add_argument("--drc", action="store_true")
    args = ap.parse_args()
    root = Path(args.root)

    cli = find_kicad_cli(args.kicad_cli)
    if not cli:
        sys.exit("kicad-cli not found. Install KiCad 8+ or pass --kicad-cli <path>.")
    ver = subprocess.run([cli, "--version"], capture_output=True, text=True).stdout.strip()
    print("using", cli, ver)

    boards = yaml.safe_load((root / "system/boards.yaml").read_text(encoding="utf-8"))["boards"]
    todo = [b for b in boards if b.get("schematic") and (not args.boards or b["id"] in args.boards)]
    failures = []
    for b in todo:
        sch = root / b["schematic"]
        if not sch.exists():
            # Boards whose KiCad project has not been moved into the repo yet are skipped, not failed,
            # unless the board was named on the command line.
            print(f"[{b['id']}] SKIP: schematic not in repo: {b['schematic']}")
            if args.boards:
                failures.append(b["id"])
            continue
        out = root / b.get("dir", f"boards/{b['id']}") / "hardware" / "exports"
        out.mkdir(parents=True, exist_ok=True)
        print(f"[{b['id']}] -> {out.relative_to(root)}")
        try:
            run([cli, "sch", "export", "netlist", "--format", "kicadxml", "--output", str(out / "netlist.xml"), str(sch)])
            run([cli, "sch", "erc", "--format", "json", "--severity-all", "--output", str(out / "erc.json"), str(sch)])
            run([cli, "sch", "export", "bom", "--output", str(out / "bom.csv"), str(sch)])
            nets = kp.xml_connector_nets(out / "netlist.xml")
            table = {ref: {pin: sorted(n) for pin, n in sorted(pins.items(), key=lambda kv: (len(kv[0]), kv[0]))}
                     for ref, pins in sorted(nets.items())}
            (out / "connectors.json").write_text(json.dumps(table, indent=1), encoding="utf-8")
            if args.drc and b.get("pcb") and (root / b["pcb"]).exists():
                run([cli, "pcb", "drc", "--format", "json", "--severity-all", "--output", str(out / "drc.json"), str(root / b["pcb"])])
            (out / "manifest.json").write_text(json.dumps({
                "board": b["id"], "kicad_cli": ver,
                "generated_utc": datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="seconds"),
                "schematic": b["schematic"]}, indent=1), encoding="utf-8")
        except Exception as e:  # keep going so one broken board does not hide the others
            print(f"[{b['id']}] FAILED: {e}")
            failures.append(b["id"])
    print("\ndone.", "failures: " + ", ".join(failures) if failures else "all exports written.")
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
