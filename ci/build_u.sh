#!/bin/bash
# Compiles UTMovieMaker.u with the 469 patch's own UCC.exe, run under Wine.
#
#   ci/build_u.sh <out dir>
#
# Needs wine, wine64, xvfb (xvfb-run), p7zip-full, curl, unzip.
. "$(dirname "$0")/common.sh"
OUT=$(mkdir -p "${1:?out dir}" && cd "$1" && pwd)
G=$WORK/ut-win

fetch "$WIN_ZIP" "$WIN_SHA" "$UT_REL/$WIN_ZIP"
if [ ! -f "$G/.done" ]; then
  rm -rf "$G"; mkdir -p "$G"
  unzip -q "$DL/$WIN_ZIP" 'System/*' 'SystemLocalized/*' -d "$G"
  touch "$G/.done"
fi

# The retail packages udemo loads (kept between runs; the CD image is only
# fetched when they are missing).
R=$DL/retail
need=0; for f in $UT_ISO_FILES; do [ -f "$R/$f" ] || need=1; done
if [ $need = 1 ]; then
  say "retail packages from $UT_ISO"
  fetch "$UT_ISO" "$UT_ISO_SHA" $UT_ISO_URLS
  rm -rf "$R"; mkdir -p "$R"
  7z x -y -bd -o"$R" "$DL/$UT_ISO" $UT_ISO_FILES > /dev/null
  rm -f "$DL/$UT_ISO"
fi
for f in $UT_ISO_FILES; do mkdir -p "$G/$(dirname "$f")"; cp "$R/$f" "$G/$f"; done

rm -rf "$G/UTMovieMaker"; cp -r "$REPO/UTMovieMaker" "$G/UTMovieMaker"
rm -f "$G/UTMovieMaker/UTMovieMaker.int"

# Default.ini with only the packages UTMovieMaker builds on.
cd "$G/System"
awk 'BEGIN { split("Core Engine Editor UWindow Fire IpDrv UWeb UBrowser UnrealShare UnrealI UMenu udemo UTMovieMaker", p, " ") }
  /^EditPackages=/ { if (!done) { for (i = 1; i <= 13; i++) printf "EditPackages=%s\r\n", p[i]; done = 1 } next }
  { print }' Default.ini > ci.ini
grep -c '^EditPackages=' ci.ini
rm -f UTMovieMaker.u UCC.log

say "UTMovieMaker.u"
export WINEPREFIX=$WORK/wine
command -v wine > /dev/null && command -v wineboot > /dev/null || { echo "wine not found (packages wine wine64)" >&2; exit 1; }
# Wine runs with a clean environment; some inherited variables stop it from starting.
W="env -i HOME=$HOME PATH=/usr/local/bin:/usr/bin:/bin WINEPREFIX=$WINEPREFIX WINEDEBUG=-all WINEDLLOVERRIDES=mscoree,mshtml="
[ -d "$WINEPREFIX" ] || $W wineboot -i > /dev/null 2>&1 || true
# UCC asks once per new 469 import whether to save anyway.
yes Y | $W timeout 1800 xvfb-run -a wine UCC.exe make -ini=ci.ini > "$WORK/ucc.out" 2>&1 || true
[ -f UCC.log ] || { tail -60 "$WORK/ucc.out"; exit 1; }
tr -d '\r' < UCC.log | grep -E '^(Error|Critical|Log: Success)' | head -40 || true
tr -d '\r' < UCC.log | grep -q '^Log: Success - 0 error(s)' || { tail -60 "$WORK/ucc.out"; exit 1; }
[ -f UTMovieMaker.u ]
cp UTMovieMaker.u "$OUT/"
bash "$REPO/ci/check_paths.sh" "$OUT"
ls -l "$OUT"
