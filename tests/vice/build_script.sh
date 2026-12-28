#!/bin/sh
# Build the scripted VICE test binary (tests/vice/script_main.c) with the same
# sources and flags as the production build.
#
# usage: build_script.sh <out.prg> <script-step> [freeze-frame] [fixed-seed]
set -e
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OSC=${OSCAR64:-"$ROOT/tools/oscar64-src/bin/oscar64"}
OUT=$1
STEP=$2
FREEZE=${3:-0}
SEED=${4:-}
if [ -z "$OUT" ] || [ -z "$STEP" ]; then
    echo "usage: $0 <out.prg> <script-step> [freeze-frame] [fixed-seed]" >&2
    exit 2
fi
EXTRA=""
if [ "$FREEZE" != "0" ]; then EXTRA="$EXTRA -DSCRIPT_FREEZE=$FREEZE"; fi
if [ -n "$SEED" ]; then EXTRA="$EXTRA -DFIXED_SEED=$SEED"; fi
# shellcheck disable=SC2086
"$OSC" -tm=c64 -Os -Oo -DSCRIPT_STEP="$STEP" $EXTRA ${SCRIPT_DEFS:-} -o="$OUT" \
    "$ROOT/tests/vice/script_main.c" \
    "$ROOT/src/game/cards.c" "$ROOT/src/game/rules.c" "$ROOT/src/game/engine.c" "$ROOT/src/game/ai.c" \
    "$ROOT/src/c64/random.c" "$ROOT/src/c64/gfx.c" "$ROOT/src/c64/cards_render.c" "$ROOT/src/c64/input.c" \
    "$ROOT/src/c64/sound.c" "$ROOT/src/c64/music_blob.c" "$ROOT/src/c64/iec.c" "$ROOT/src/c64/storage.c" "$ROOT/src/c64/ui.c" "$ROOT/src/c64/assets_data.c" \
    2>&1 | grep -v "warning 2007\|info 1001\|warning 2017" || true
