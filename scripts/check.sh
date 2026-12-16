#!/bin/sh
# The gate that must pass before every commit. Any failure stops the rest.
# Runs hold a lock on the build directory, so concurrent runs queue instead of
# building over each other. A pass records the tree it proved in
# build/.check-passed; the pre-commit hook accepts that tree without a rerun,
# and a later run whose tree differs from it only in Markdown passes at once.
set -e
self="$(cd "$(dirname "$0")" && pwd)/$(basename "$0")"
cd "$(dirname "$self")/.."
if [ -z "$NIRATAN_CHECK_LOCKED" ]; then
    mkdir -p build
    NIRATAN_CHECK_LOCKED=1 exec flock build/.check.lock "$self" "$@"
fi
proved=$(scripts/worktree-tree.sh)
# Markdown cannot change the build or the tests, so a tree that differs from
# the last proved one only in Markdown (or not at all, for example after a
# rebase over documentation commits) needs the style gate alone.
if [ -f build/.check-passed ]; then
    last=$(cut -d ' ' -f 2 build/.check-passed)
    if git cat-file -e "$last^{tree}" 2>/dev/null \
        && changed=$(git diff --name-only "$last" "${proved#* }" -- ':(exclude)*.md') \
        && [ -z "$changed" ]; then
        scripts/check-style.sh
        echo "$proved" > build/.check-passed
        echo "check: only Markdown changed since the gate last passed."
        exit 0
    fi
fi
# The tree this run proves, recorded only if nothing changed while it ran.
rm -f build/.check-passed
scripts/check-layers.sh
scripts/check-size.sh
scripts/check-design.sh
scripts/check-style.sh
scripts/check-format.sh
scripts/check-wired.sh
scripts/check-dup.sh
cmake --preset debug
cmake --build build
# Keep concurrent worktrees from oversubscribing the machine during testing.
flock "${TMPDIR:-/tmp}/niratan-ctest.lock" \
    ctest --test-dir build --output-on-failure -j "$(nproc)"
cmake --build build --target all_qmllint
if [ "$proved" = "$(scripts/worktree-tree.sh)" ]; then
    echo "$proved" > build/.check-passed
fi
