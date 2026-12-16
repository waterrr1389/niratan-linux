#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Ratchet on copied code in src/ and tests/.
#
# jscpd (run through bunx, pinned) finds token-identical runs of at least
# 6 lines and 50 tokens in C++, JavaScript and QML (read as JavaScript).
# Each file's duplicated line count is frozen in scripts/dup-baseline.txt;
# a count may only go down, and a file without an entry is allowed none.
# A split may carry a file's count over to the new file as long as the sum
# does not grow. Duplicating code and then rewording it until it no longer
# matches is not a way to pass: share the code instead.
#
#   scripts/check-dup.sh           check against the baseline
#   scripts/check-dup.sh --print   print every nonzero count, baseline format
#   scripts/check-dup.sh --list    print every clone with its line ranges

set -e
cd "$(dirname "$0")/.."
baseline="scripts/dup-baseline.txt"
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT

for tree in src tests; do
    bunx jscpd@4.3.0 "$tree" --format "cpp,javascript" \
        --formats-exts "cpp:cpp,h;javascript:js,qml" \
        --min-lines 6 --min-tokens 50 --reporters json \
        --output "$out/$tree" --silent >/dev/null
done

python3 - "${1:-check}" "$baseline" "$out/src/jscpd-report.json" "$out/tests/jscpd-report.json" <<'EOF'
import json, os, sys

mode, baseline, reports = sys.argv[1], sys.argv[2], sys.argv[3:]
counts, clones = {}, []
for path in reports:
    report = json.load(open(path))
    for fmt in report["statistics"]["formats"].values():
        for name, stats in fmt["sources"].items():
            if stats["duplicatedLines"]:
                counts[name] = stats["duplicatedLines"]
    clones += report["duplicates"]

if mode == "--print":
    for name in sorted(counts):
        print(name, counts[name])
    sys.exit(0)
if mode == "--list":
    for c in sorted(clones, key=lambda c: -c["lines"]):
        a, b = c["firstFile"], c["secondFile"]
        print(f'{c["lines"]:4d}  {a["name"]}:{a["start"]}-{a["end"]}  {b["name"]}:{b["start"]}-{b["end"]}')
    sys.exit(0)

allowed = {}
for line in open(baseline):
    line = line.strip()
    if line and not line.startswith("#"):
        name, value = line.split()
        allowed[name] = int(value)

fail = False
for name in sorted(counts):
    limit = allowed.get(name, 0)
    if counts[name] > limit:
        print(f"duplication: {name} has {counts[name]} copied lines, allowed {limit}"
              " (scripts/check-dup.sh --list shows where)")
        fail = True
for name in sorted(allowed):
    if not os.path.exists(name):
        print(f"stale baseline entry (file gone): {name}")
        fail = True
    elif counts.get(name, 0) < allowed[name]:
        print(f"baseline entry can be lowered: {name} {counts.get(name, 0)} (was {allowed[name]})")
sys.exit(1 if fail else 0)
EOF
