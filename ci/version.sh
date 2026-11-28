#!/bin/bash
# Prints UTMovieMaker's version from the source (v097). With an argument,
# fails unless the argument is that version.
set -euo pipefail
REPO=$(cd "$(dirname "$0")/.." && pwd)
v=$(sed -n 's/.*WindowTitle="UTMovieMaker \(v[0-9]\+\)".*/\1/p' "$REPO/UTMovieMaker/Classes/BM_Window.uc")
[ -n "$v" ] || { echo "no version in BM_Window.uc" >&2; exit 1; }
if [ $# -gt 0 ] && [ "$1" != "$v" ]; then echo "tag $1 does not match the source version $v" >&2; exit 1; fi
echo "$v"
