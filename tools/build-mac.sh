#!/bin/sh
# Builds the engine natively on macOS with clang and SDL2 (docs/macos.md): brew install cmake sdl2
#   tools/build-mac.sh                  builds into .local/build-mac, the programs land in .local/bin-mac
#   tools/build-mac.sh -t [name]        then runs the tests, all of them or those with `name` in their name
#   tools/build-mac.sh -a [-t [name]]   the same with AddressSanitizer and UBSan, in .local/build-mac-asan
# Game data: SLAVEZERO_GAME_DIR, else .local/game of the main work tree, else ~/Games/slavezero.
# ANVIL_DIR=<path> takes a local checkout of anvil instead of the tag in CMakeLists.txt.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
name=mac
flags=""
if [ "${1:-}" = "-a" ]; then
  shift
  name=mac-asan
  flags="-fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=all -g -D__SANITIZE_ADDRESS__=1"
fi
cmake -S "$root" -B "$root/.local/build-$name" -DCMAKE_BUILD_TYPE=Release "-DCMAKE_CXX_FLAGS=$flags" \
  "-DCMAKE_RUNTIME_OUTPUT_DIRECTORY=$root/.local/bin-$name" ${ANVIL_DIR:+"-DFETCHCONTENT_SOURCE_DIR_ANVIL=$ANVIL_DIR"}
nice -n 10 cmake --build "$root/.local/build-$name" --parallel 6
[ "${1:-}" = "-t" ] || exit 0
main=$(dirname "$(git -C "$root" rev-parse --path-format=absolute --git-common-dir)")
game=${SLAVEZERO_GAME_DIR:-}
for folder in "$main/.local/game" "$HOME/Games/slavezero"; do
  if [ -z "$game" ] && [ -d "$folder/Missions" ]; then game=$folder; fi
done
cd "$root"
nice -n 10 "$root/.local/bin-$name/slavezero_test" "${game:-none}" ${2:+"$2"}
