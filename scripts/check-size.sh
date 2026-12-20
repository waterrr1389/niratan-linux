#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
cd "$(dirname "$0")/.."
base=$(git merge-base HEAD main 2>/dev/null || git rev-parse HEAD)
set -- 'src/*.cpp' 'src/*.h' 'src/*.qml'
{
    git diff --name-only --diff-filter=ACMR "$base" -- "$@"
    git ls-files --others --exclude-standard -- "$@"
} | while IFS= read -r file; do
    [ -f "$file" ] || continue
    lines=$(wc -l < "$file")
    if [ "$lines" -gt 800 ]; then
        echo "size notice: $file has $lines lines; consider splitting independent responsibilities"
    fi
done
