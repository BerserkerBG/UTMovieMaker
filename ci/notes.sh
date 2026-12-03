#!/bin/bash
# Prints the release notes for a build made by the Release workflow:
# RELEASE_NOTES.md (what is new in this release), then how to install it
# and where it was built. GitHub shows each zip's SHA-256 next to it.
# Release notes keep every line break, so a paragraph is one line.
#   ci/notes.sh <version> <dist dir>
set -euo pipefail
REPO=$(cd "$(dirname "$0")/.." && pwd)
. "$REPO/ci/inputs.sh"
V=$1
SRV=${GITHUB_SERVER_URL:-https://github.com}; R=${GITHUB_REPOSITORY:-}
SHA=$(git -C "$REPO" rev-parse HEAD)

cat "$REPO/RELEASE_NOTES.md"
cat <<EOT

## Install

Make sure you have the 64-bit version of Unreal Tournament (Windows x64 or Linux x64) with OldUnreal's patch 469f or newer installed. Then download the zip for your system and extract all files in your \`UnrealTournament/System\` folder.

| File | Contents |
|---|---|
| \`UTMovieMaker-${V}_64bit_Windows.zip\` | Windows, for 64-bit UT (patch 469f or newer) |
| \`UTMovieMaker-${V}_64bit_Linux.zip\` | Linux, for 64-bit UT (patch 469f or newer) |

The source code, with FFmpeg's source, is GitHub's "Source code" download below.

Built by GitHub Actions from commit [\`${SHA:0:12}\`]($SRV/$R/commit/$SHA) in [this run]($SRV/$R/actions/runs/${GITHUB_RUN_ID:-}), with the SDK of [OldUnreal's Unreal Tournament patch $UT_PATCH](https://github.com/OldUnreal/UnrealTournamentPatches/releases/tag/v$UT_PATCH).
EOT
if [ "${PRIVATE:-true}" = false ]; then cat <<EOT
Each zip has a signed build provenance attestation: \`gh attestation verify <zip> -R $R\`
EOT
fi
