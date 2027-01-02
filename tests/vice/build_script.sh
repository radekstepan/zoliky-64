#!/bin/sh
# Build the scripted VICE test binary (tests/vice/script_main.c) with the same
# sources and flags as the production build.
#
# usage: build_script.sh <out.prg> <script-step> [freeze-frame] [fixed-seed]
#
# Builds are cached next to the output: <out.prg>.key holds a hash of the
# game sources/headers, script_main.c, scenario step/freeze/seed and
# SCRIPT_DEFS. Re-running with unchanged inputs skips the compiler entirely.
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

hash_stdin() {
    if command -v sha256sum >/dev/null 2>&1; then
        sha256sum | cut -d' ' -f1
    else
        shasum -a 256 | cut -d' ' -f1
    fi
}

KEY=$(
    (
        cd "$ROOT" || exit 1
        printf 'step=%s\nfreeze=%s\nseed=%s\ndefs=%s\ncompiler=%s\nflags=-Os -Oo -Oz -xz\n' \
            "$STEP" "$FREEZE" "$SEED" "${SCRIPT_DEFS:-}" "$OSC"
        find src -type f \( -name '*.c' -o -name '*.h' \) | LC_ALL=C sort | \
        while IFS= read -r f; do
            printf -- '--- %s ---\n' "$f"
            cat "$f"
        done
        printf -- '--- tests/vice/script_main.c ---\n'
        cat tests/vice/script_main.c
    ) | hash_stdin
)
if [ -z "$KEY" ]; then
    echo "build_script.sh: failed to hash build inputs" >&2
    exit 1
fi

KEYFILE="$OUT.key"
if [ -f "$OUT" ] && [ -f "$KEYFILE" ] && [ "$(cat "$KEYFILE" 2>/dev/null)" = "$KEY" ]; then
    exit 0
fi

mkdir -p "$(dirname "$OUT")"
rm -f "$OUT" "$KEYFILE"
# shellcheck disable=SC2086
"$OSC" -tm=c64 -Os -Oo -Oz -xz -DSCRIPT_STEP="$STEP" $EXTRA ${SCRIPT_DEFS:-} -o="$OUT" \
    "$ROOT/tests/vice/script_main.c" \
    "$ROOT/src/game/cards.c" "$ROOT/src/game/text.c" "$ROOT/src/game/rules.c" "$ROOT/src/game/engine.c" "$ROOT/src/game/ai.c" \
    "$ROOT/src/game/session.c" \
    "$ROOT/src/game/view.c" \
    "$ROOT/src/c64/random.c" "$ROOT/src/c64/gfx.c" "$ROOT/src/c64/cards_render.c" "$ROOT/src/c64/input.c" \
    "$ROOT/src/c64/sound.c" "$ROOT/src/c64/music_blob.c" "$ROOT/src/c64/iec.c" "$ROOT/src/c64/storage.c" \
    "$ROOT/src/c64/ui.c" "$ROOT/src/c64/ui_art.c" "$ROOT/src/c64/ui_title.c" "$ROOT/src/c64/ui_game.c" \
    "$ROOT/src/c64/ui_game_render.c" "$ROOT/src/c64/ui_help.c" "$ROOT/src/c64/ui_menu.c" \
    "$ROOT/src/c64/ui_settings.c" "$ROOT/src/c64/ui_hof.c" "$ROOT/src/c64/ui_diag.c" "$ROOT/src/c64/ui_over.c" \
    "$ROOT/src/c64/assets_data.c" \
    2>&1 | grep -v "warning 2007\|info 1001\|warning 2017" || true
if [ ! -s "$OUT" ]; then
    rm -f "$OUT" "$KEYFILE"
    echo "build_script.sh: failed to build $OUT" >&2
    exit 1
fi
if ! python3 "$ROOT/tools/check_map.py" "${OUT%.prg}.map" "${OUT%.prg}.asm"; then
    rm -f "$OUT" "$KEYFILE"
    echo "build_script.sh: map check failed for $OUT" >&2
    exit 1
fi
printf '%s\n' "$KEY" > "$KEYFILE"
