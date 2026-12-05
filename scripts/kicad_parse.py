"""Small, dependency-free helpers for reading KiCad data when kicad-cli is not available.

Three sources of "connector pin -> net name", best first:
  1. KiCad XML netlist exported by kicad-cli   (xml_connector_nets)   <- ground truth
  2. Rough tracer over .kicad_sch files        (trace_sheet)          <- good, per-sheet only
  3. IPC-D-356 production/netlist.ipc          (ipc_connector_nets)   <- for boards with no source

All three return {refdes: {pin_id: set_of_net_names}}.
The tracer is approximate (no buses, hierarchy pins are not followed): use kicad-cli exports
for anything that matters, and treat tracer output as a review aid.
"""
import collections
import math
import re
import xml.etree.ElementTree as ET

CONNECTOR_RE = re.compile(r"^(J|P|U10|CN|X|BT|BAT)\d*$")


# ----------------------------------------------------------------- s-expr ---
def parse(text):
    toks = re.findall(r'\(|\)|"(?:[^"\\]|\\.)*"|[^\s()]+', text)
    stack = [[]]
    for k in toks:
        if k == "(":
            stack.append([])
        elif k == ")":
            done = stack.pop()
            stack[-1].append(done)
        else:
            stack[-1].append(k[1:-1].replace('\\"', '"') if k.startswith('"') else k)
    return stack[0][0]


def kids(node, key):
    return [c for c in node if isinstance(c, list) and c and c[0] == key]


def props(node):
    return {p[1]: p[2] for p in kids(node, "property") if len(p) > 2}


# ------------------------------------------------------------ sheet scan ----
def scan_sheet(path):
    """Return (symbols, sheets, hier_labels) for one .kicad_sch file."""
    tree = parse(open(path, encoding="utf-8").read())
    syms = []
    for s in kids(tree, "symbol"):
        lib = kids(s, "lib_id")
        if not lib:
            continue
        p = props(s)
        ref = p.get("Reference", "?")
        if ref.startswith("#"):
            continue
        syms.append({"ref": ref, "value": p.get("Value", ""), "footprint": p.get("Footprint", ""),
                     "lib": lib[0][1]})
    sheets = [(props(s).get("Sheetname", ""), props(s).get("Sheetfile", "")) for s in kids(tree, "sheet")]
    hier = sorted({g[1] for g in kids(tree, "hierarchical_label")})
    return syms, sheets, hier


# ------------------------------------------------------------ net tracer ----
def _rot(x, y, deg):
    a = math.radians(deg)
    c, s = round(math.cos(a), 6), round(math.sin(a), 6)
    return x * c - y * s, x * s + y * c


def _lib_pins(lib):
    pins = []

    def walk(n):
        for p in kids(n, "pin"):
            at = kids(p, "at")[0]
            nm, nu = kids(p, "name"), kids(p, "number")
            pins.append((float(at[1]), float(at[2]), nm[0][1] if nm else "", nu[0][1] if nu else ""))
        for s in kids(n, "symbol"):
            walk(s)

    walk(lib)
    return pins


def _key(x, y):
    return (round(x, 2), round(y, 2))


def trace_sheet(path):
    """Trace one sheet. Returns {ref: {pin: set(net names)}} for every non-power symbol."""
    tree = parse(open(path, encoding="utf-8").read())
    lib_syms = kids(tree, "lib_symbols")
    libs = {l[1]: l for l in kids(lib_syms[0], "symbol")} if lib_syms else {}
    parent = {}

    def find(a):
        parent.setdefault(a, a)
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    def union(a, b):
        parent[find(a)] = find(b)

    segs = []
    for w in kids(tree, "wire"):
        pts = kids(kids(w, "pts")[0], "xy")
        a = _key(float(pts[0][1]), float(pts[0][2]))
        b = _key(float(pts[1][1]), float(pts[1][2]))
        union(a, b)
        segs.append((a, b))

    def on_seg(p):
        for a, b in segs:
            (x1, y1), (x2, y2), (x, y) = a, b, p
            if (abs((x2 - x1) * (y - y1) - (y2 - y1) * (x - x1)) < 0.02
                    and min(x1, x2) - 0.02 <= x <= max(x1, x2) + 0.02
                    and min(y1, y2) - 0.02 <= y <= max(y1, y2) + 0.02):
                return a
        return None

    for j in kids(tree, "junction"):
        at = kids(j, "at")[0]
        p = _key(float(at[1]), float(at[2]))
        s = on_seg(p)
        if s:
            union(p, s)
    labels = []
    for typ in ("label", "global_label", "hierarchical_label"):
        for l in kids(tree, typ):
            at = kids(l, "at")[0]
            labels.append((l[1], _key(float(at[1]), float(at[2]))))
    for _, p in labels:
        s = on_seg(p)
        if s:
            union(p, s)
        find(p)

    pinpts = []
    for s in kids(tree, "symbol"):
        lib = kids(s, "lib_id")
        if not lib or lib[0][1] not in libs:
            continue
        pr = props(s)
        ref = pr.get("Reference", "?")
        at = kids(s, "at")[0]
        ox, oy = float(at[1]), float(at[2])
        r = float(at[3]) if len(at) > 3 else 0.0
        mir = kids(s, "mirror")
        m = mir[0][1] if mir else ""
        for px, py, _pn, pu in _lib_pins(libs[lib[0][1]]):
            if m == "x":
                py = -py
            if m == "y":
                px = -px
            rx, ry = _rot(px, py, r)
            p = _key(ox + rx, oy - ry)
            sg = on_seg(p)
            if sg:
                union(p, sg)
            find(p)
            pinpts.append((ref, pu, p, pr.get("Value", "")))

    names = collections.defaultdict(set)
    for nm, p in labels:
        names[find(p)].add(nm)
    for ref, _pu, p, val in pinpts:
        if ref.startswith("#PWR"):
            names[find(p)].add(val)
    out = collections.defaultdict(dict)
    for ref, pu, p, _val in pinpts:
        if not ref.startswith("#"):
            out[ref][pu] = set(names.get(find(p), set()))
    return out


# --------------------------------------------------------------- IPC-D-356 --
def ipc_connector_nets(path, ref_re=CONNECTOR_RE):
    out = collections.defaultdict(dict)
    for line in open(path, encoding="utf-8", errors="replace"):
        if not line.startswith(("317", "327")):   # 317 = through-hole pad, 327 = SMD pad
            continue
        net = line[3:17].strip()
        m = re.search(r"\s([A-Za-z]+\d+)\s+-?(\w+)\s", line[17:])
        if m and ref_re.match(m.group(1)):
            out[m.group(1)][m.group(2)] = {net}
    return out


# ------------------------------------------------------------ XML netlist ---
def xml_connector_nets(path, ref_re=CONNECTOR_RE):
    """Parse `kicad-cli sch export netlist --format kicadxml` output."""
    out = collections.defaultdict(dict)
    root = ET.parse(path).getroot()
    for net in root.iter("net"):
        name = net.get("name", "")
        for node in net.iter("node"):
            ref, pin = node.get("ref", ""), node.get("pin", "")
            if ref_re.match(ref):
                out[ref].setdefault(pin, set()).add(name)
    return out


def clean_net(name):
    """Normalise a net name: strip hierarchy prefix, map auto-names to ''."""
    n = name.strip()
    n = n.split("/")[-1] if n.startswith("/") and n.count("/") == 1 else n
    if n.startswith("/"):
        n = n.lstrip("/")
    if re.match(r"^(net-\(|unconnected-|n/c)", n, re.I):
        return ""
    return n
