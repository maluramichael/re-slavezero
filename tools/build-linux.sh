#!/bin/sh
# The build of tools/build-mac.sh, which tells Linux by itself (docs/linux.md): same switches.
exec "$(dirname "$0")/build-mac.sh" "$@"
