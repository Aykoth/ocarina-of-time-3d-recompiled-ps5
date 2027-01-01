#!/usr/bin/env python3
"""usage: symbolize.py PIE LOG   Names the PS5_CRASH and PS5_STALL frames of a console log."""
import bisect, re, subprocess, sys
nm = "/opt/ps5-sdk/tools/bin/llvm-nm"
rows = []
for l in subprocess.run([nm, "-C", "--defined-only", sys.argv[1]], capture_output=True, text=True).stdout.splitlines():
    p = l.split(None, 2)
    if len(p) == 3 and p[1] in "tTwW": rows.append((int(p[0], 16), p[2]))
rows.sort(); keys = [r[0] for r in rows]
anchor = next(a for a, n in rows if "RawLine(char const*, int)" in n)
for l in open(sys.argv[2], errors="replace"):
    m = re.search(r"anchor([+-]\d+)", l)
    if m:
        a = anchor + int(m[1]); i = bisect.bisect_right(keys, a) - 1
        inside = i >= 0 and i + 1 < len(rows)
        print(f"{l.strip()}  {a:#x}  " + (f"{rows[i][1][:150]} +{a - rows[i][0]:#x}" if inside else "outside the title"))
    elif "PS5_CRASH" in l or "PS5_STALL" in l: print(l.rstrip())
