#!/bin/bash
# build_variant.sh NAME [cmake options]: the program built in build/variants/NAME, one folder a variant and
# always the same one, so that a check of another option or compiler does not leave a new tree each time.
#   tools/build_variant.sh asan "-DCMAKE_C_FLAGS=-fsanitize=address,undefined -g"
#   tools/build_variant.sh no3dfx -DOS_3DFX=OFF
set -eu
name=${1:-}
case "$name" in ''|.*|*[!A-Za-z0-9._-]*) echo "a plain name first, then cmake's options"; exit 2;; esac
shift
root=$(cd "$(dirname "$0")/.." && pwd -P)
folder=$root/build/variants/$name
[ ! -L "$folder" ] || { echo "$folder is a link"; exit 1; }
cmake -S "$root/port" -B "$folder" "$@" > /dev/null
cmake --build "$folder" -j4 --target openscreamer
echo "$folder/openscreamer ($(du -sh "$folder" | cut -f1))"
