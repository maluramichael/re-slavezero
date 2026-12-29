#!/bin/sh
# Builds the engine natively on macOS with clang and SDL2 (docs/macos.md): brew install cmake sdl2
# On Linux it is tools/build-linux.sh (docs/linux.md) and the folders end in -linux. JOBS=<n>: builds and tests at once.
#   tools/build-mac.sh                  builds into .local/build-mac, the programs land in .local/bin-mac
#   tools/build-mac.sh -t [name]        then runs the tests: those with `name` in their name, or all, several at a time
#                                       (what each printed: .local/build-mac/tests/<name>.log)
#   tools/build-mac.sh -a [-t [name]]   the same with AddressSanitizer and UBSan, in .local/build-mac-asan
# Game data: SLAVEZERO_GAME_DIR, else .local/game of the main work tree, else ~/Games/slavezero.
# ANVIL_DIR=<path> takes a local checkout of anvil instead of the tag in CMakeLists.txt.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
name=mac
[ "$(uname)" != Linux ] || name=linux
jobs=${JOBS:-6}
flags=""
if [ "${1:-}" = "-a" ]; then
  shift
  name=$name-asan
  flags="-fsanitize=address,undefined,float-cast-overflow -fno-sanitize-recover=all -g -D__SANITIZE_ADDRESS__=1"
fi
cmake -S "$root" -B "$root/.local/build-$name" -DCMAKE_BUILD_TYPE=Release "-DCMAKE_CXX_FLAGS=$flags" \
  "-DCMAKE_RUNTIME_OUTPUT_DIRECTORY=$root/.local/bin-$name" ${ANVIL_DIR:+"-DFETCHCONTENT_SOURCE_DIR_ANVIL=$ANVIL_DIR"}
nice -n 10 cmake --build "$root/.local/build-$name" --parallel "$jobs"
[ "${1:-}" = "-t" ] || exit 0
# Unseen and silent. On Linux a hidden window still needs a screen, unless SDL takes its dummy drivers.
[ "$(uname)" != Linux ] || export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
main=$(dirname "$(git -C "$root" rev-parse --path-format=absolute --git-common-dir)")
game=${SLAVEZERO_GAME_DIR:-}
for folder in "$main/.local/game" "$HOME/Games/slavezero"; do
  if [ -z "$game" ] && [ -d "$folder/Missions" ]; then game=$folder; fi
done
cd "$root"
export TEST="$root/.local/bin-$name/slavezero_test" GAME="${game:-none}" LOGS="$root/.local/build-$name/tests"
export SLAVEZERO_TEST_TIMEOUT_S="${SLAVEZERO_TEST_TIMEOUT_S:-1800}"
if [ -n "${2:-}" ]; then exec nice -n 10 "$TEST" "$GAME" "$2"; fi
mkdir -p "$LOGS"
rm -f "$LOGS"/*.log
[ "$GAME" != none ] || echo "no game data: the cases that need it are skipped"
# A process for each case. Those of app_, assets_ and broken_files_ share files, so each of these groups stays in one
# process.
cases=$(sed -nE 's/^RE_TEST[A-Z_]*\(([a-z0-9_]+).*/\1/p' tests/*.cpp | grep -vE '^(app|assets|broken_files)_' | sort -u)
[ -n "$cases" ] || { echo "no test cases found" >&2; exit 1; }
if printf '%s\n' app_ battle_autopilot_plays_the_first_mission assets_ broken_files_ $cases | awk '!seen[$0]++' |
  nice -n 10 xargs -P "$jobs" -n 1 sh -c 'log="$LOGS/$0.log"
    "$TEST" "$GAME" "$0" > "$log" 2>&1 && exit 0
    echo "FAILED $0"; grep -E "^FAIL" "$log" || tail -n 5 "$log"; exit 1'; then
  echo "all tests passed: $(cat "$LOGS"/*.log | grep -c '^== .*[a-z]$') cases, $(cat "$LOGS"/*.log | grep -c '^== .*)$') skipped"
else
  exit 1
fi
