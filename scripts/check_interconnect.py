#!/usr/bin/env python3
"""Check system/interconnect.yaml against what the boards actually contain.

For every link and every pin row it looks up the net on each side and compares it with the
expected net name(s) in the YAML. Data source per board (first that exists wins):
  1. boards/<board-id>/hardware/exports/netlist.xml   (made by scripts/export_all.py, ground truth)
  2. the board's .kicad_sch files               (rough tracer, per sheet)
  3. the board's production/netlist.ipc         (boards with no KiCad source in the repo)

Usage:
  python scripts/check_interconnect.py                 # check everything
  python scripts/check_interconnect.py --link brain-primary
  python scripts/check_interconnect.py --strict        # flagged rows (known gaps) also fail
  python scripts/check_interconnect.py --show-sources  # which data source each board used

Exit code 1 if any pin disagrees with the YAML. Needs PyYAML (pip install pyyaml).
"""
import argparse
import collections
import sys
from pathlib import Path

try:
    import yaml
except ImportError:
    sys.exit("PyYAML is required:  pip install pyyaml")

sys.path.insert(0, str(Path(__file__).resolve().parent))
import kicad_parse as kp  # noqa: E402


def board_nets(board, root, used):
    """Return {ref: {pin: set(nets)}} for one board, or None if no data is available."""
    bid = board["id"]
    xml = root / board.get("dir", f"boards/{bid}") / "hardware" / "exports" / "netlist.xml"
    if xml.exists():
        used[bid] = "kicad-cli netlist.xml"
        return kp.xml_connector_nets(xml)
    src = board.get("source_dir")
    if src and (root / src).is_dir():
        sheets = sorted((root / src).glob("*.kicad_sch"))
        if sheets:
            merged = collections.defaultdict(dict)
            for sh in sheets:
                for ref, pins in kp.trace_sheet(sh).items():
                    if kp.CONNECTOR_RE.match(ref):
                        merged[ref].update(pins)
            used[bid] = f"schematic tracer ({len(sheets)} sheets)"
            return merged
    ipc = board.get("ipc_netlist")
    if ipc and (root / ipc).exists():
        used[bid] = "production/netlist.ipc"
        return kp.ipc_connector_nets(root / ipc)
    return None


def norm_pin(p):
    return str(p).strip().casefold()


def lookup(nets, ref, pin):
    pins = nets.get(ref)
    if pins is None:
        return "no-ref", None
    for k, v in pins.items():
        if norm_pin(k) == norm_pin(pin):
            return "ok", v
    return "no-pin", None


def matches(expected, found_names):
    """expected: 'A|B' or '' (unconnected/unnamed). found_names: set of raw net names."""
    cleaned = {kp.clean_net(n).casefold() for n in found_names}
    # kicad-cli prefixes nets that live in sub-sheets with the sheet path ("/board_io/SDA"): also accept the leaf
    cleaned |= {c.rsplit("/", 1)[-1] for c in cleaned if "/" in c}
    exp = {e.strip().casefold() for e in str(expected).split("|")}
    if exp == {""}:
        return cleaned <= {""}
    return bool(cleaned & exp)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--root", default=str(Path(__file__).resolve().parents[1]))
    ap.add_argument("--link")
    ap.add_argument("--strict", action="store_true")
    ap.add_argument("--show-sources", action="store_true")
    args = ap.parse_args()
    root = Path(args.root)

    boards = {b["id"]: b for b in yaml.safe_load((root / "system/boards.yaml").read_text(encoding="utf-8"))["boards"]}
    links = yaml.safe_load((root / "system/interconnect.yaml").read_text(encoding="utf-8"))["links"]
    used, cache = {}, {}

    def nets_for(bid):
        if bid not in cache:
            if bid not in boards:
                sys.exit(f"interconnect.yaml refers to unknown board id '{bid}' (see system/boards.yaml)")
            cache[bid] = board_nets(boards[bid], root, used)
        return cache[bid]

    errors = warnings = checked = skipped = 0
    for link in links:
        if args.link and link["id"] != args.link:
            continue
        cols = link["pin_columns"]
        as_ = link["a"] if isinstance(link["a"], list) else [link["a"]]
        bs_ = link["b"] if isinstance(link["b"], list) else [link["b"]]
        print(f"\n== {link['id']}: {link.get('name', '')}")
        for a in as_:
            a_nets = nets_for(a["board"])
            for b in bs_:
                b_nets = nets_for(b["board"])
                tag = f"{a['board']}.{a['ref']} <-> {b['board']}.{b['ref']}"
                if a_nets is None or b_nets is None:
                    missing = a["board"] if a_nets is None else b["board"]
                    print(f"  SKIP  {tag}: no net data for '{missing}'")
                    skipped += 1
                    continue
                n_err = n_warn = 0
                for row in link["pins"]:
                    r = dict(zip(cols, row))
                    flag = str(r.get("flag", "") or "")
                    checked += 1
                    for side, ep, key in ((a, r["a_pin"], "a_net"), (b, r["b_pin"], "b_net")):
                        nets = a_nets if side is a else b_nets
                        st, found = lookup(nets, side["ref"], ep)
                        where = f"{side['board']}.{side['ref']}.{ep}"
                        if st != "ok":
                            what = f"connector {side['ref']}" if st == "no-ref" else "pin"
                            print(f"  FAIL  {where}: {what} not found in source data")
                            errors += 1
                            n_err += 1
                            continue
                        exp = r[key]
                        if not matches(exp, found):
                            got = sorted({kp.clean_net(n) or "(unnamed)" for n in found})
                            print(f"  FAIL  {where}: expected '{exp or '(unconnected)'}', found {got}")
                            errors += 1
                            n_err += 1
                    if flag:
                        warnings += 1
                        n_warn += 1
                        print(f"  WARN  {tag} pin {r['a_pin']}/{r['b_pin']} ({r.get('signal', '')}): {flag}")
                if not n_err:
                    print(f"  ok    {tag}: {len(link['pins'])} pins match" + (f" ({n_warn} flagged)" if n_warn else ""))
    if args.show_sources:
        print("\nData sources:")
        for bid, s in sorted(used.items()):
            print(f"  {bid:16} {s}")
    nodata = sorted(k for k, v in cache.items() if v is None)
    if nodata:
        print("\nNo net data (KiCad source / netlist not in the repo yet): " + ", ".join(nodata))
    print(f"\n{checked} pin rows checked, {errors} mismatches, {warnings} flagged rows, {skipped} link variants skipped")
    sys.exit(1 if errors or (args.strict and warnings) else 0)


if __name__ == "__main__":
    main()
