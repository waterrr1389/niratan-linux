#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Report service headers absent from the include graph. This cannot verify
# that an application command calls a service.
#
# A header under src/services is wired when a root includes it, or when the
# header or a source of a wired service includes it (<stem>.cpp, and
# <stem>_<part>.cpp files that have no header of their own). Roots are src/main.cpp,
# src/viewmodels, src/views and tests/flows. Unit tests under tests/<area> are
# not roots: a service only they reach is still unwired.

set -e
cd "$(dirname "$0")/.."
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# Service headers named by the files given on stdin, as src-relative paths.
includes_of() {
    while read -r file; do
        [ -f "$file" ] || continue
        dir=$(dirname "$file" | sed 's|^src/||')
        rg -o --no-filename '#include "[^"]+\.h"' "$file" | sed 's/#include "//; s/"$//' |
            while read -r inc; do
                case "$inc" in
                    services/*) echo "$inc" ;;
                    */*) ;;
                    *) case "$dir" in services/*) echo "$dir/$inc" ;; esac ;;
                esac
            done
    done
}

fd -e h . src/services | sed 's|^src/||' | sort -u >"$work/all"

roots=$(fd -e cpp -e h . src/viewmodels src/views; echo src/main.cpp)
[ -d tests/flows ] && roots="$roots
$(fd -e cpp -e h . tests/flows)"
echo "$roots" | includes_of | sort -u >"$work/wired"

while :; do
    sed 's|^|src/|' "$work/wired" | while read -r header; do
        echo "$header"
        echo "${header%.h}.cpp"
        # A header can have several implementation files:
        # <stem>_<part>.cpp without a header of its own belongs to <stem>.h.
        for part in "${header%.h}"_*.cpp; do
            [ -f "$part" ] && [ ! -f "${part%.cpp}.h" ] && echo "$part"
        done
    done | includes_of | sort -u | comm -13 "$work/wired" - >"$work/new"
    [ -s "$work/new" ] || break
    sort -u "$work/wired" "$work/new" -o "$work/wired"
done

comm -23 "$work/all" "$work/wired" >"$work/unwired"
sed 's|^|unreferenced service header: src/|' "$work/unwired"
