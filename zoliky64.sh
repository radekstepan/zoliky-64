#!/bin/sh
# Zoliky/64 launcher for macOS and Linux.
# Builds the PRG if needed, then starts VICE (x64sc) with the game and its
# disk image (drive 8) attached. Extra arguments are passed on to VICE.
set -e

ROOT=$(cd "$(dirname "$0")" && pwd)
cd "$ROOT"

PRG="$ROOT/build/zoliky64.prg"
D64="$ROOT/build/zoliky64.d64"

# 1. build the game if it has not been built yet
if [ ! -f "$PRG" ]; then
    echo "Zoliky/64: $PRG not found, building..."
    if ! make; then
        echo "Zoliky/64: build failed. Install Oscar64" >&2
        echo "  (https://github.com/drmortalwombat/oscar64) and put oscar64 on PATH," >&2
        echo "  or set OSCAR64=/path/to/oscar64." >&2
        exit 1
    fi
fi

# 2. disk image for settings, high scores and saved games (drive 8)
if [ ! -f "$D64" ] && command -v c1541 >/dev/null 2>&1; then
    make d64 >/dev/null 2>&1 || true
fi

# 3. locate VICE (override with X64SC=/path/to/x64sc)
VICE=${X64SC:-}
if [ -z "$VICE" ]; then
    for name in x64sc vice-x64sc x64; do
        if command -v "$name" >/dev/null 2>&1; then
            VICE=$name
            break
        fi
    done
fi
if [ -z "$VICE" ]; then
    for candidate in /Applications/VICE*/bin/x64sc "$HOME"/Applications/VICE*/bin/x64sc; do
        if [ -x "$candidate" ]; then
            VICE=$candidate
            break
        fi
    done
fi
if [ -z "$VICE" ]; then
    echo "Zoliky/64: VICE (x64sc) not found." >&2
    echo "  macOS: brew install vice   Linux: install the 'vice' package" >&2
    echo "  or set X64SC=/path/to/x64sc" >&2
    exit 1
fi

# 4. start the emulator
set -- -autostartprgmode 1 -autostart "$PRG" "$@"
if [ -f "$D64" ]; then
    set -- "$@" -8 "$D64"
else
    echo "Zoliky/64: $D64 not found; running without drive 8 (settings and saves disabled)." >&2
fi
echo "Zoliky/64: starting $VICE"
exec "$VICE" "$@"
