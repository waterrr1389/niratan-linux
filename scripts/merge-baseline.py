#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Three-way merge driver for the ratchet baselines in scripts/.

Squads working in parallel edit neighbouring lines of the same baseline,
which a plain text merge reports as a conflict. Entries are keyed by their
first field (the whole line when there is no count). An entry removed on
either side stays removed; an entry changed on one side takes that side's
value; changed on both sides, each count takes the lower value; added on
either side is kept. Comment lines directly above an entry travel with it.
The header (everything before the first entry) comes from the current
side, and entries are written sorted by key.

Git calls it as: merge-baseline.py %O %A %B, and reads the result from %A.
"""

import sys


def parse(path):
    """The header runs to the first blank line; after it, comment lines
    belong to the entry below them."""
    header, entries, pending, in_header = [], {}, [], True
    with open(path, encoding="utf-8") as handle:
        for line in handle.read().splitlines():
            if in_header:
                header.append(line)
                in_header = bool(line.strip())
            elif line.startswith("#"):
                pending.append(line)
            elif line.strip():
                fields = line.split()
                entries[fields[0]] = (fields[1:], pending)
                pending = []
    return header, entries


def merged_counts(base, ours, theirs):
    if ours == base:
        return theirs
    if theirs == base:
        return ours
    if len(ours) != len(theirs):
        return None
    try:
        return [str(min(int(a), int(b))) for a, b in zip(ours, theirs)]
    except ValueError:
        return None


def main():
    base_path, ours_path, theirs_path = sys.argv[1:4]
    _, base = parse(base_path)
    header, ours = parse(ours_path)
    _, theirs = parse(theirs_path)
    result = {}
    for key in set(base) | set(ours) | set(theirs):
        if key in base:
            if key not in ours or key not in theirs:
                continue
            counts = merged_counts(base[key][0], ours[key][0], theirs[key][0])
        elif key in ours and key in theirs:
            counts = merged_counts(None, ours[key][0], theirs[key][0])
        else:
            counts = (ours.get(key) or theirs.get(key))[0]
        if counts is None:
            return 1
        comments = (ours.get(key) or theirs.get(key))[1]
        if key in theirs and theirs[key][1] and not (key in ours and ours[key][1]):
            comments = theirs[key][1]
        result[key] = (counts, comments)
    lines = list(header)
    for key in sorted(result):
        counts, comments = result[key]
        lines.extend(comments)
        lines.append(" ".join([key, *counts]))
    with open(ours_path, "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
