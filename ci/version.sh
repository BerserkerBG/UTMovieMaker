#!/bin/bash
# Prints UTMovieMaker's version from the source: v098 (or v098a, a fix of it) for a release, v099-test002
# for a test build. With an argument, fails unless the argument is that
# version (so a test build's source cannot be released under a release tag).
set -euo pipefail
REPO=$(cd "$(dirname "$0")/.." && pwd)
v=$(sed -n 's/.*WindowTitle="UTMovieMaker \(v[0-9]\+[a-z]\?\(-test[0-9]\+\)\?\)".*/\1/p' "$REPO/UTMovieMaker/Classes/BM_Window.uc")
[ -n "$v" ] || { echo "no version in BM_Window.uc" >&2; exit 1; }
if [ $# -gt 0 ] && [ "$1" != "$v" ]; then echo "tag $1 does not match the source version $v" >&2; exit 1; fi
echo "$v"
