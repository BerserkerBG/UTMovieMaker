#!/bin/bash
# Prints the release notes for a build made by the Release workflow:
# RELEASE_NOTES.md (what is new in this release), then how to install it.
# GitHub shows each zip's SHA-256 next to it.
# Release notes keep every line break, so a paragraph is one line.
#   ci/notes.sh <version> <dist dir>
set -euo pipefail
REPO=$(cd "$(dirname "$0")/.." && pwd)
V=$1

cat "$REPO/RELEASE_NOTES.md"
cat <<EOT

## Install

Make sure you have the 64-bit version of Unreal Tournament (Windows x64 or Linux x64) with OldUnreal's patch 469f or newer installed. Then download the zip for your system and extract all files in your \`UnrealTournament/System\` folder.

| File | Contents |
|---|---|
| \`UTMovieMaker-${V}_64bit_Windows.zip\` | **Windows**, for 64-bit UT (patch 469f or newer) |
| \`UTMovieMaker-${V}_64bit_Linux.zip\` | **Linux**, for 64-bit UT (patch 469f or newer) |
EOT
