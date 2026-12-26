#!/bin/sh
# The Libretro core's package for macOS on ARM64, as
#   dist/openscreamer_libretro-<version>-macos-arm64.zip
# with the core, its info file, openscreamer-pack (the tool that packs disc images into the
# archives the core loads), LICENSE, THIRD-PARTY-NOTICES.md and Nuked OPL3's licence.
# usage: tools/release_libretro_macos.sh      (on such a Mac; needs cmake and Apple's command-line tools)
#
# Built in a folder of its own from the files as they are, and refused if a file of the
# source is changed and not committed: a package is a commit's.  Nothing of the games goes
# in -- the core holds none, and the script puts six files in the archive by name.
set -e
cd "$(dirname "$0")/.."
[ "$(uname -s)-$(uname -m)" = Darwin-arm64 ] || { echo "release_libretro_macos.sh: for a Mac with an ARM64 processor" >&2; exit 1; }
[ -z "$(git status --porcelain --untracked-files=no)" ] || { echo "release_libretro_macos.sh: commit the changes first" >&2; exit 1; }
V=$(sh tools/version.sh)
NAME=openscreamer_libretro-$V-macos-arm64
W=build/release-libretro-macos

rm -rf $W "dist/$NAME" "dist/$NAME.zip"
mkdir -p "dist/$NAME"
cmake -S port -B $W -DOS_LIBRETRO=ON -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 > /dev/null
cmake --build $W -j"$(sysctl -n hw.ncpu)" > $W/build.log 2>&1 || { grep -E ' error' $W/build.log >&2; exit 1; }
CORE=$W/openscreamer_libretro.dylib

# what a package must be: for macOS 11, nothing but the system's library, only the API's names
vtool -show-build $CORE | grep -q 'minos 11.0' || { echo "release_libretro_macos.sh: the core does not say macOS 11" >&2; exit 1; }
[ "$(otool -L $CORE | tail -n +2 | grep -v -c /usr/lib/libSystem.B.dylib)" = 0 ] || { echo "release_libretro_macos.sh: the core asks for another library" >&2; exit 1; }
[ "$(nm -gU $CORE | grep -v -c ' _retro_')" = 0 ] || { echo "release_libretro_macos.sh: the core shows a name that is not the API's" >&2; exit 1; }
codesign --verify $CORE
# and the packing tool, built beside the core: for macOS 11 too, nothing but the system's library
PACK=$W/openscreamer-pack
[ -x $PACK ] || { echo "release_libretro_macos.sh: openscreamer-pack was not built" >&2; exit 1; }
vtool -show-build $PACK | grep -q 'minos 11.0' || { echo "release_libretro_macos.sh: openscreamer-pack does not say macOS 11" >&2; exit 1; }
[ "$(otool -L $PACK | tail -n +2 | grep -v -c /usr/lib/libSystem.B.dylib)" = 0 ] || { echo "release_libretro_macos.sh: openscreamer-pack asks for another library" >&2; exit 1; }
codesign --verify $PACK

cp $CORE $PACK $W/openscreamer_libretro.info LICENSE THIRD-PARTY-NOTICES.md "dist/$NAME/"
cp port/src/common/nuked/LICENSE "dist/$NAME/LICENSE-LGPL-2.1"
(cd dist && zip -q -X -r "$NAME.zip" "$NAME")
echo "dist/$NAME.zip"
shasum -a 256 "dist/$NAME.zip" "dist/$NAME/openscreamer_libretro.dylib" "dist/$NAME/openscreamer-pack"
