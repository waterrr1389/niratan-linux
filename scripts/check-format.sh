#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Format gate: C++ lines changed since HEAD must match .clang-format.
#
# Only changed lines are checked, so the existing tree need not be reformatted
# at once. Include staged, unstaged and untracked files under src/ and tests/.

set -e
cd "$(dirname "$0")/.."
fail=0

# Tracked files with staged or unstaged changes. git clang-format compares
# them with HEAD and prints the hunks it would rewrite; --quiet keeps the
# "did not modify any files" message out of the output when nothing changes.
set -- 'src/*.cpp' 'src/*.h' 'tests/*.cpp' 'tests/*.h'
changed=$(git diff --name-only --diff-filter=ACMR HEAD -- "$@")
if [ -n "$changed" ]; then
    IFS='
'
    set -f
    diff=$(git clang-format --quiet --diff HEAD -- $changed) || fail=1
    if [ -n "$diff" ]; then
        echo "$diff" >&2
        fail=1
    fi
fi

# git clang-format only sees tracked files, so an untracked file is checked
# whole; every line of it is new.
untracked=$(git ls-files --others --exclude-standard -- "$@")
if [ -n "$untracked" ]; then
    printf '%s\n' "$untracked" | while IFS= read -r file; do
        clang-format --style=file --dry-run --Werror "$file" || exit 1
    done
fi

exit "$fail"
