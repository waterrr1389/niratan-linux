#!/bin/sh
# Prints HEAD and the git tree a commit of the whole working tree would
# record, without touching the index. scripts/check.sh stores it after a
# pass and the pre-commit hook compares it, so one tree is not gated twice.
set -e
cd "$(git rev-parse --show-toplevel)"
index=$(mktemp)
trap 'rm -f "$index"' EXIT
cp "$(git rev-parse --git-path index)" "$index"
GIT_INDEX_FILE="$index" git add -A
echo "$(git rev-parse HEAD) $(GIT_INDEX_FILE="$index" git write-tree)"
