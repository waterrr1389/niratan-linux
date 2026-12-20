#!/bin/sh
# Hard size limit for sources: one file, one job.
#
# A file above LIMIT may not grow. Files already above it when the limit was
# introduced are frozen at their size in scripts/size-baseline.txt; that file
# only shrinks. Splitting one of them is the way to lower its entry.
#
# Physical lines are counted, comments included: the limit is about how much a
# reader has to hold at once, not about statements.
#
# A file above NOTICE that the current work changes (against the merge base
# with main, plus uncommitted and untracked files) gets a notice, which never
# fails the gate: files tend to grow until the hard limit stops them, so the
# work that touches one says whether it has a real seam to split along.

set -e
cd "$(dirname "$0")/.."
LIMIT=800
NOTICE=600
baseline="scripts/size-baseline.txt"
fail=0
base=$(git merge-base HEAD main 2>/dev/null || git rev-parse HEAD)
changed=$(git diff --name-only "$base"; git ls-files --others --exclude-standard)

is_changed() {
    printf '%s\n' "$changed" | grep -qxF "$1"
}

limit_of() {
    awk -v f="$1" '$1 == f { print $2; exit }' "$baseline" 2>/dev/null
}

for file in $(git ls-files 'src/*.cpp' 'src/*.h' 'src/*.qml'; \
              git ls-files --others --exclude-standard 'src/*.cpp' 'src/*.h' 'src/*.qml'); do
    [ -f "$file" ] || continue
    lines=$(wc -l < "$file")
    allowed=$(limit_of "$file")
    if [ -n "$allowed" ]; then
        if [ "$lines" -gt "$allowed" ]; then
            echo "size violation: $file has $lines lines, frozen at $allowed"
            fail=1
        elif [ "$lines" -lt "$allowed" ]; then
            echo "baseline entry can be lowered: $file $lines (was $allowed)"
        fi
    elif [ "$lines" -gt "$LIMIT" ]; then
        echo "size violation: $file has $lines lines, limit is $LIMIT"
        fail=1
    elif [ "$lines" -gt "$NOTICE" ] && is_changed "$file"; then
        echo "size notice: $file has $lines lines (notice $NOTICE, limit $LIMIT);" \
            "split it if it has a real seam"
    fi
done

if [ -f "$baseline" ]; then
    while read -r file allowed; do
        case "$file" in ''|'#'*) continue ;; esac
        if [ ! -f "$file" ]; then
            echo "stale baseline entry (file gone): $file"
            fail=1
        fi
    done < "$baseline"
fi

exit "$fail"
