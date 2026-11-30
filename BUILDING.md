# Building UTMovieMaker

**UTMovieMaker (UnrealScript)**

1. Copy the `UTMovieMaker` folder into your `UnrealTournament` folder, and
   its `UTMovieMaker.int` into `System`.
2. In `System/UnrealTournament.ini`, under `[Editor.EditorEngine]`, add
   `EditPackages=UTMovieMaker` after the udemo line.
3. Delete `System/UTMovieMaker.u` if it exists, and run `ucc make` from the
   `System` folder.

**MMOpenGL and MMOpenAL (C++)**

Both are built against the
[OldUnreal 469 SDK](https://github.com/OldUnreal/UnrealTournamentPatches).
How to build each one for Windows and Linux, and with which compilers, is in
[MMOpenGL/DEVELOPERS.md](MMOpenGL/DEVELOPERS.md) and
[MMOpenAL/DEVELOPERS.md](MMOpenAL/DEVELOPERS.md). The build scripts are in
each one's `build` folder.

The video formats use FFmpeg, loaded at run time. Its source, licence and
build notes are in [MMOpenGL/ThirdParty/FFmpeg](MMOpenGL/ThirdParty/FFmpeg).

**Release builds**

Every release is built by GitHub Actions from the tagged source
([.github/workflows/release.yml](.github/workflows/release.yml)): the
Windows files are cross-compiled on Ubuntu 24.04, the Linux files are built
on Ubuntu 22.04 with GCC 12, and UTMovieMaker.u is compiled by the patch's
own UCC. The scripts are in [ci](ci), and every download they use (the
OldUnreal patch and SDK, the libraries' sources, the compilers' Windows
headers) is pinned to a hash or commit in [ci/inputs.sh](ci/inputs.sh).
Each release names the commit and the run that built it; GitHub shows each
zip's SHA-256 next to it.

The same scripts build everything on any Ubuntu machine:

    bash ci/build_windows.sh out/windows
    bash ci/build_linux.sh out/linux
    bash ci/build_u.sh out/u
    bash ci/package.sh $(bash ci/version.sh) out/windows out/linux out/u dist

The packages each script needs are listed at its top.
