#!/bin/bash
# Fails if a built file contains a build-machine path.
#   ci/check_paths.sh <dir>...
set -euo pipefail
REPO=$(cd "$(dirname "$0")/.." && pwd)
pat="$REPO|${WORK:-$REPO/.ci}|/home/|/Users/|/tmp/|runner"
bad=0
while IFS= read -r -d '' f; do
  if strings -a "$f" | grep -E -q "$pat"; then
    echo "build path in $f:"; strings -a "$f" | grep -E "$pat" | sort -u | head -5; bad=1
  fi
done < <(find "$@" -type f -print0)
exit $bad
