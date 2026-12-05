#!/usr/bin/env python3
"""Repo memory: append-only task log in system/work-log.md.

Claude (or you) records every ask/task done on this repo so the next session knows what happened and why.

Usage:
  python scripts/log_task.py --tail 5                       # print the last 5 entries (start of a session)
  python scripts/log_task.py --title "Rename board ids" \\
      --ask "what the user asked, in one line" \\
      --did "what was changed or found" \\
      --files system/boards.yaml scripts/check_interconnect.py \\
      --verified "ran check_interconnect.py: 0 mismatches" \\
      --open "anything left undone or unknown"             # append an entry
Only --title and --did are required. Entries are never edited or deleted by this script.
"""
import argparse
import datetime
import re
import sys
from pathlib import Path

LOG = Path(__file__).resolve().parents[1] / "system" / "work-log.md"


def entries(text):
    parts = re.split(r"(?m)^(?=## )", text)
    return [p for p in parts if p.startswith("## ")]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--tail", type=int, metavar="N")
    ap.add_argument("--title")
    ap.add_argument("--ask")
    ap.add_argument("--did")
    ap.add_argument("--files", nargs="*", default=[])
    ap.add_argument("--verified")
    ap.add_argument("--open")
    a = ap.parse_args()

    if a.tail is not None:
        if not LOG.exists():
            sys.exit("no system/work-log.md yet")
        print("".join(entries(LOG.read_text(encoding="utf-8"))[-a.tail:]).rstrip())
        return
    if not (a.title and a.did):
        ap.error("--title and --did are required to append an entry (or use --tail N)")
    lines = [f"## {datetime.date.today().isoformat()}: {a.title}"]
    if a.ask:
        lines.append(f"- Ask: {a.ask}")
    lines.append(f"- Done: {a.did}")
    if a.files:
        lines.append("- Files: " + ", ".join(f"`{f}`" for f in a.files))
    if a.verified:
        lines.append(f"- Verified: {a.verified}")
    if a.open:
        lines.append(f"- Open: {a.open}")
    with LOG.open("a", encoding="utf-8", newline="\n") as f:
        f.write("\n" + "\n".join(lines) + "\n")
    print(f"appended to {LOG}")


if __name__ == "__main__":
    main()
