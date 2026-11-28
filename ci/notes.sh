#!/bin/bash
# Prints the release notes for a build made by the Release workflow.
#   ci/notes.sh <version> <dist dir>
set -euo pipefail
REPO=$(cd "$(dirname "$0")/.." && pwd)
. "$REPO/ci/inputs.sh"
V=$1; DIST=$2
SRV=${GITHUB_SERVER_URL:-https://github.com}; R=${GITHUB_REPOSITORY:-}
SHA=$(git -C "$REPO" rev-parse HEAD)
gl=$(sed -n 's/^MMOpenGL \(v[0-9]\+\).*/\1/p;q' "$REPO/MMOpenGL/README.txt")
al=$(sed -n 's/^MMOpenAL \(v[0-9]\+\).*/\1/p;q' "$REPO/MMOpenAL/README.txt")

cat <<EOF
UTMovieMaker $V, with MMOpenGL $gl and MMOpenAL $al.

For Unreal Tournament with OldUnreal's patch 469f or newer, 64-bit
(Windows x64 or Linux x64). Built with the SDK and libraries of patch $UT_PATCH.

**Install:** download the zip for your system and extract all files in your
\`UnrealTournament/System\` folder.

| File | Contents |
|---|---|
| \`UTMovieMaker-${V}_64bit_Windows.zip\` | Windows x64 |
| \`UTMovieMaker-${V}_64bit_Linux.zip\` | Linux x64 |
| \`UTMovieMaker-${V}_Source.zip\` | The source these were built from, with FFmpeg's source |

### Build

Built by GitHub Actions from commit [\`${SHA:0:12}\`]($SRV/$R/commit/$SHA)
(tag \`$V\`), in [this run]($SRV/$R/actions/runs/${GITHUB_RUN_ID:-}).
The workflow is \`.github/workflows/release.yml\` and the build scripts are in
\`ci/\`; every download they use is pinned to a hash or commit in
\`ci/inputs.sh\`.
EOF
if [ "${PRIVATE:-true}" = false ]; then cat <<EOF
Each zip has a signed build provenance attestation. To check one:

    gh attestation verify UTMovieMaker-${V}_64bit_Windows.zip -R $R
EOF
fi
echo
echo "SHA-256:"
echo '```'
cat "$DIST/SHA256SUMS.txt"
echo '```'
