#!/usr/bin/env python3
"""Compare two frames from game-probe --page-at (colour RAM indices, 32-bit little-endian words).

  compare_pages.py CPU.bin GPU.bin [--min PERCENT]

Prints the share of pixels with the same index; exit status 1 below --min. CI's ROM parity job runs it on the
CPU rasterizer's frames against the Xbox 360 GPU shader's C twin's (docs/xbox360.md, "The GPU renderer").
"""
import argparse
import sys

ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("cpu")
ap.add_argument("gpu")
ap.add_argument("--min", type=float, default=0.0, help="the least share, in percent, to pass")
args = ap.parse_args()
a = open(args.cpu, "rb").read()
b = open(args.gpu, "rb").read()
if len(a) != len(b) or len(a) % 4:
    sys.exit(f"compare_pages: {args.cpu} and {args.gpu} differ in size")
n = len(a) // 4
same = sum(1 for i in range(0, len(a), 4) if a[i:i + 4] == b[i:i + 4])
share = 100.0 * same / n
print(f"{args.gpu}: {share:.3f}% of {n} pixels the same colour index as {args.cpu}")
sys.exit(0 if share >= args.min else 1)
