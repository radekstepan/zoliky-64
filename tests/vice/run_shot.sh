#!/bin/zsh
# usage: run_shot.sh <prg> <cycles> <out.png>
x64sc -sounddev dummy -autostartprgmode 1 -autostart "$1" -warp -limitcycles "$2" -exitscreenshot "$3" >/dev/null 2>&1
# crop the 320x200 screen area and upscale 2x for inspection
sips -c 200 320 --cropOffset 35 32 "$3" --out "${3%.png}_320.png" >/dev/null 2>&1
sips -z 400 640 "${3%.png}_320.png" --out "${3%.png}_2x.png" >/dev/null 2>&1
ls -la "$3" | awk '{print $5, $9}'
