#!/bin/bash
# Fetches adyoull/riscos-openttd at the commit in x86/UPSTREAM into work/upstream (its build scripts,
# patch series, SDL overlay and app files are used as they are; nothing of it is copied into this tree).
set -euo pipefail
. "$(dirname "$0")/env.sh"
. "$HERE/UPSTREAM"
if [ -d "$UP/.git" ] && [ "$(git -C "$UP" rev-parse HEAD)" = "$commit" ]; then exit 0; fi
rm -rf "$UP"; mkdir -p "$UP"
git -C "$UP" init -q
git -C "$UP" fetch -q --depth 1 "$repo" "$commit"
git -C "$UP" checkout -q FETCH_HEAD
[ "$(git -C "$UP" rev-parse HEAD)" = "$commit" ] || { echo "fetched the wrong commit" >&2; exit 1; }
echo "upstream: $repo at $commit"
