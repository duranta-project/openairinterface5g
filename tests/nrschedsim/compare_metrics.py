#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-CSSL-1.0
"""Compare the metrics of two nr_schedsim runs (-M), e.g. before and after a
scheduler change: prints every numeric metric that differs, with the relative
change.

  compare_metrics.py before.json after.json [--all] [--threshold PCT]
"""

import argparse
import json
import sys


def flatten(obj, prefix=""):
    """Numeric leaves of a metrics document, keyed by their path."""
    out = {}
    if isinstance(obj, dict):
        for k, v in obj.items():
            out.update(flatten(v, f"{prefix}.{k}" if prefix else k))
    elif isinstance(obj, list):
        for i, v in enumerate(obj):
            key = v.get("rnti", str(i)) if isinstance(v, dict) else str(i)
            out.update(flatten(v, f"{prefix}[{key}]"))
    elif isinstance(obj, (int, float)) and not isinstance(obj, bool):
        out[prefix] = obj
    return out


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("before")
    p.add_argument("after")
    p.add_argument("--all", action="store_true", help="also print unchanged metrics")
    p.add_argument("--threshold", type=float, default=0.0, help="hide changes below PCT percent")
    a = p.parse_args()
    with open(a.before) as f:
        before = json.load(f)
    with open(a.after) as f:
        after = json.load(f)
    if before.get("scenario") != after.get("scenario"):
        print(f"warning: scenarios differ: {before.get('scenario')} vs {after.get('scenario')}", file=sys.stderr)
    b, c = flatten(before), flatten(after)
    width = max((len(k) for k in b.keys() | c.keys()), default=10)
    print(f"{'metric':<{width}} {'before':>14} {'after':>14} {'change':>9}")
    for k in sorted(b.keys() | c.keys()):
        x, y = b.get(k), c.get(k)
        if x is None or y is None:
            print(f"{k:<{width}} {x if x is not None else '-':>14} {y if y is not None else '-':>14} {'':>9}")
            continue
        rel = (y - x) / abs(x) * 100 if x else (0.0 if y == x else float("inf"))
        if not a.all and (x == y or abs(rel) < a.threshold):
            continue
        print(f"{k:<{width}} {x:>14.6g} {y:>14.6g} {rel:>+8.1f}%")


if __name__ == "__main__":
    main()
