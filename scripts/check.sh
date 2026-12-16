#!/bin/sh
# The gate that must pass before every commit. Any failure stops the rest.
# Runs hold a lock on the build directory, so concurrent runs queue instead of
# building over each other. A pass records the tree it proved in
# build/.check-passed; the pre-commit hook accepts that tree without a rerun.
set -e
self="$(cd "$(dirname "$0")" && pwd)/$(basename "$0")"
cd "$(dirname "$self")/.."
if [ -z "$NIRATAN_CHECK_LOCKED" ]; then
    mkdir -p build
    NIRATAN_CHECK_LOCKED=1 exec flock build/.check.lock "$self" "$@"
fi
# The tree this run proves, recorded only if nothing changed while it ran.
rm -f build/.check-passed
proved=$(scripts/worktree-tree.sh)
scripts/check-layers.sh
scripts/check-size.sh
scripts/check-design.sh
scripts/check-style.sh
scripts/check-format.sh
scripts/check-wired.sh
cmake --preset debug
cmake --build build
# Keep concurrent worktrees from oversubscribing the machine during testing.
flock "${TMPDIR:-/tmp}/niratan-ctest.lock" \
    ctest --test-dir build --output-on-failure -j "$(nproc)"
cmake --build build --target all_qmllint
if [ "$proved" = "$(scripts/worktree-tree.sh)" ]; then
    echo "$proved" > build/.check-passed
fi
