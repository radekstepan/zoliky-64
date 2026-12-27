#!/bin/zsh
# usage: run_shot.sh <prg> <cycles> <out.png>
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
# The background launcher runs VICE outside this shell's cwd, so pass
# absolute paths to the PRG and the screenshot.
PRG=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
OUT_DIR=$(cd "$(dirname "$3")" 2>/dev/null && pwd || print -r -- "$PWD")
OUT="${3:t}"
OUT="$OUT_DIR/$OUT"
# x64sc_bg.sh keeps VICE out of the foreground during automated screenshots.
"$ROOT/tests/vice/x64sc_bg.sh" -sounddev dummy -autostartprgmode 1 -autostart "$PRG" -warp -limitcycles "$2" -exitscreenshot "$OUT" >/dev/null 2>&1
# crop the 320x200 screen area and upscale 2x for inspection
sips -c 200 320 --cropOffset 35 32 "$OUT" --out "${OUT%.png}_320.png" >/dev/null 2>&1
sips -z 400 640 "${OUT%.png}_320.png" --out "${OUT%.png}_2x.png" >/dev/null 2>&1
ls -la "$OUT" | awk '{print $5, $9}'
