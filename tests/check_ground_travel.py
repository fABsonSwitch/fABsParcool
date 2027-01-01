"""Compare measured travel on the straight stone Survival course with Java.

PCQA records the client at input time. The integrated host can already have
moved and applied friction. Determine that phase from the run-up only, then
check both trajectories, including recovery. Keep duplicate frame labels.
"""
import math
from pathlib import Path
import re
import sys


ROW = re.compile(r"PCQA (slide|dodge) (client|host) (\d+) pos=(\S+) v=(\S+) box=(\S+) sp=(\S+) .*stam=(\d+)")


def parse(path):
    runs = []
    for line in Path(path).read_text(encoding="utf-8", errors="replace").splitlines():
        row = ROW.search(line)
        if not row:
            continue
        action, side, frame, pos, vel, height, speed, stamina = row.groups()
        if side == "client" and frame == "1":
            runs.append((action, {"client": [], "host": []}))
        if not runs or runs[-1][0] != action:
            raise ValueError("missing initial client frame")
        runs[-1][1][side].append((tuple(map(float, pos.split(","))), float(height), int(stamina)))
    if not runs:
        raise ValueError("no movement samples")
    return runs


def measure(action, samples):
    c, h = samples["client"], samples["host"]
    slide = action == "slide"
    first, length = (9, 20) if slide else (4, 12)
    if min(len(c), len(h)) < 41:
        raise ValueError("missing recovery samples")
    # Derive lead before the action, independently of the result.
    def gap(lead, count):
        return max(math.dist(c[i+lead][0], h[i][0]) for i in range(count))
    lead = min((0, 1), key=lambda n: gap(n, first-1))
    drift = gap(lead, min(len(c)-lead, len(h)))
    peak = (.156 * 1.25 if slide else .100) / (1 - .91 * .6)
    sign = -1 if slide else 1
    worst = 0.
    totals = []
    for rows, start in [(c, first), (h, first-lead)]:
        for k in range(length):
            expected = sign * peak * (1 - .3*k/length if slide else 1)
            a, b = rows[start+k][0], rows[start+k+1][0]
            worst = max(worst, math.dist(b, (a[0], a[1], a[2]+expected)))
        totals.append(sign*(rows[start+length][0][2]-rows[start][0][2]))
        if slide and any(r[1] != .600 for r in rows[start+1:start+length]):
            raise ValueError("lost clearance")
        if rows[-1][1] != 1.800 or rows[-1][2] != 2000:
            raise ValueError("standing height or stamina did not recover")
        if min(r[2] for r in rows) != (1988 if slide else 1950):
            raise ValueError("incorrect stamina cost")
    ok = worst <= .002 and drift <= .004 and abs(totals[0]-peak*(17.15 if slide else 12)) <= .005
    print(action, "PASS" if ok else "FAIL", f"lead {lead}, {length} steps, client {totals[0]:.3f}, "
          f"host {totals[1]:.3f}, worst step error {worst:.4f}, max drift {drift:.4f}")
    return ok


if __name__ == "__main__":
    results = [measure(action, samples) for path in sys.argv[1:] for action, samples in parse(path)]
    sys.exit(0 if results and all(results) else 1)
