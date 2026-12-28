#!/bin/bash
# Scripted VICE integration tests / screenshot capture for Zoliky/64.
#
#   tests/vice/run_scenarios.sh test [name...]   build/run matching scenarios
#   tests/vice/run_scenarios.sh shots [name...]  also keep named screenshots
#                                                in build/shots/
#
# Without names every scenario runs. Names match scenario ids as substrings
# (or shell globs), e.g. `test 02_human_turn`, `test meld`, `test '1*_meld*'`.
# Environment:
#   SKIP_SLOW=1  skip scenarios above 50M emulated cycles (D64 boot, saves,
#                settings/music round-trips, pause/resume round-trip)
#   X64SC=x64    faster non-cycle-exact emulator for iteration (frame-exact
#                freezes may shift; screenshot checks only assert size)
#
# Requires x64sc (VICE) and c1541; screenshots are cropped with sips when
# available (macOS), otherwise the full VICE screenshot is kept.
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "$ROOT" || exit 2
MODE=${1:-test}
[ $# -gt 0 ] && shift
FILTERS=("$@")
X64SC=${X64SC:-x64sc}
export X64SC
C1541=${C1541:-c1541}
# Run VICE in the background (background-only app bundle on macOS, xvfb-run
# on Linux when available) so test runs never pop a window over the desktop.
VICE_RUN="$ROOT/tests/vice/x64sc_bg.sh"
VICE="$ROOT/build/vice"
SHOTS="$ROOT/build/shots"
mkdir -p "$VICE" "$SHOTS"
FAILS=0
PASSES=0
SKIPPED=0
SLOW_CYCLES=50000000

SCENARIO_NAMES="title d64boot 02_human_turn 03_cpu_turn 04_help 05_menu 09_diag 10_hof 11_meld_open 12_meld_add 13_meld_swap 14_hand_wrap 15_pause_resume 16_pause_resume_direct 17_sound_irq_io 06_settings 07_round_over 08_saved_game 18_music_toggle 19_cpu_ai_hard 20_joystick_port2"

pass() { PASSES=$((PASSES + 1)); echo "ok   $1"; }
fail() { FAILS=$((FAILS + 1)); echo "FAIL $1"; }
skip() { SKIPPED=$((SKIPPED + 1)); echo "skip $1"; }

match_one() {
    local pat=$1 name=$2
    case "$pat" in
        *[\*\?\[]*)
            # shellcheck disable=SC2254
            case "$name" in $pat) return 0 ;; esac
            ;;
        *)
            case "$name" in *"$pat"*) return 0 ;; esac
            ;;
    esac
    return 1
}

should_run() {
    [ "${#FILTERS[@]}" -eq 0 ] && return 0
    local pat
    for pat in "${FILTERS[@]}"; do
        match_one "$pat" "$1" && return 0
    done
    return 1
}

skip_slow() {
    [ "${SKIP_SLOW:-0}" = "1" ] && [ "$1" -gt "$SLOW_CYCLES" ]
}

# scenario_selected <name> <cycles>: returns 0 to run, 1 when filtered out,
# 2 when skipped as slow (after printing the skip line).
scenario_selected() {
    local name=$1 cycles=$2
    should_run "$name" || return 1
    if skip_slow "$cycles"; then
        skip "$name"
        return 2
    fi
    return 0
}

if [ "${#FILTERS[@]}" -gt 0 ]; then
    for pat in "${FILTERS[@]}"; do
        found=0
        for n in $SCENARIO_NAMES; do
            if match_one "$pat" "$n"; then found=1; break; fi
        done
        if [ "$found" -eq 0 ]; then
            echo "no scenario matches '$pat' (available: $SCENARIO_NAMES)" >&2
            exit 2
        fi
    done
fi

crop() {
    # $1 = raw VICE screenshot, $2 = destination png (320x200 or 640x400 if sips)
    if command -v sips >/dev/null 2>&1; then
        sips -c 200 320 --cropOffset 35 32 "$1" --out "${1%.png}_320.png" >/dev/null 2>&1
        sips -z 400 640 "${1%.png}_320.png" --out "$2" >/dev/null 2>&1
        rm -f "${1%.png}_320.png"
    else
        cp "$1" "$2"
    fi
}

# run_shot <raw> <out> <cycles> [x64sc args...]
# VICE's -exitscreenshot occasionally captures a blank frame (~6 KB); retry
# the same run up to three times. Restore the attached D64 to its pre-run
# state before every retry: a stateful scenario (settings/save/music toggle)
# would otherwise boot from the files written by the failed attempt.
run_shot() {
    local raw=$1 out=$2 cycles=$3
    shift 3
    local tries=0 d64="" prev="" arg d64bak=""
    for arg in "$@"; do
        if [ "$prev" = "-8" ]; then d64=$arg; break; fi
        prev=$arg
    done
    if [ -n "$d64" ] && [ -f "$d64" ]; then
        d64bak="${d64}.runbak"
        cp "$d64" "$d64bak"
    fi
    while :; do
        "$VICE_RUN" "$@" -warp -limitcycles "$cycles" -exitscreenshot "$raw" >/dev/null 2>&1
        crop "$raw" "$out"
        if [ "$(wc -c < "$out" | tr -d ' ')" -ge 10000 ] || [ "$tries" -ge 2 ]; then break; fi
        tries=$((tries + 1))
        if [ -n "$d64bak" ]; then cp "$d64bak" "$d64"; fi
    done
    if [ -n "$d64bak" ]; then rm -f "$d64bak"; fi
}

# shot <name> <script-step> <freeze> [d64] [script-defs] [cycles]
# Returns 0 when the scenario ran (pass or fail), 1 when the build failed or
# the scenario was filtered out, 2 when skipped as slow.
# A blank disk image is always attached (boot.d64 unless step 3/4/11 pass their
# own): with no drive 8 present the KERNAL boot probe waits for an IEC timeout.
shot() {
    local name=$1 step=$2 freeze=$3 d64=${4:-$BOOT} defs=${5:-}
    local cycles=${6:-25000000}
    scenario_selected "$name" "$cycles" || return $?
    local prg="$VICE/$name.prg" raw="$VICE/$name.png" out="$VICE/${name}_2x.png"
    SCRIPT_DEFS="$defs" tests/vice/build_script.sh "$prg" "$step" "$freeze" >/dev/null 2>&1
    if [ ! -f "$prg" ]; then fail "build $name"; return 1; fi
    local args=(-sounddev dummy -autostartprgmode 1 -autostart "$prg")
    if [ -n "$d64" ]; then args+=(-8 "$d64"); fi
    run_shot "$raw" "$out" "$cycles" "${args[@]}"
    if [ "$MODE" = "shots" ]; then cp "$out" "$SHOTS/$name.png"; fi
    local size
    size=$(wc -c < "$out" | tr -d ' ')
    if [ "$size" -lt 10000 ]; then fail "$name screenshot too small ($size bytes)"; else pass "$name screenshot ($size bytes)"; fi
    return 0
}

mkd64() {
    local img=$1
    rm -f "$img"
    "$C1541" -format "zoliky,64" d64 "$img" >/dev/null 2>&1
}

# d64_has <d64> <pattern>
d64_has() {
    "$C1541" "$1" -list 2>/dev/null | grep -qi "$2"
}

echo "== Zoliky/64 scripted VICE scenarios ($MODE)"

BOOT="$VICE/boot.d64"
mkd64 "$BOOT"

# 1. production PRG boots to the title screen
if scenario_selected title 25000000; then
    raw="$VICE/title.png"
    run_shot "$raw" "$VICE/title_2x.png" 25000000 -sounddev dummy -autostartprgmode 1 -autostart "$ROOT/build/zoliky64.prg" -8 "$BOOT"
    size=$(wc -c < "$VICE/title_2x.png" | tr -d ' ')
    if [ "$size" -ge 10000 ]; then pass "production PRG title screen ($size bytes)"; else fail "production PRG title screen ($size bytes)"; fi
    [ "$MODE" = "shots" ] && cp "$VICE/title_2x.png" "$SHOTS/01_title.png"
fi

# 1b. the D64 image boots through a real IEC LOAD (emulated 1541; slow);
# rebuild it from the current PRG first so the boot test cannot run stale bytes
if scenario_selected d64boot 600000000; then
    mkd64 "$ROOT/build/zoliky64.d64"
    "$C1541" "$ROOT/build/zoliky64.d64" -write "$ROOT/build/zoliky64.prg" zoliky64.prg >/dev/null 2>&1
    raw="$VICE/d64boot.png"
    run_shot "$raw" "$VICE/d64boot_2x.png" 600000000 -sounddev dummy -autostart "$ROOT/build/zoliky64.d64"
    size=$(wc -c < "$VICE/d64boot_2x.png" | tr -d ' ')
    if [ "$size" -ge 20000 ]; then pass "D64 image boots via IEC LOAD ($size bytes)"; else fail "D64 image boot ($size bytes)"; fi
fi

# 2. UI / gameplay scenarios (frame-exact freezes)
shot 02_human_turn 8 165
shot 03_cpu_turn   9 174
shot 04_help       2 140
shot 05_menu       1 140
shot 09_diag       5 100
shot 10_hof        5 240
shot 11_meld_open  13 120 "$BOOT" "-DVICE_HOOKS"
shot 12_meld_add   13 168 "$BOOT" "-DVICE_HOOKS"
shot 13_meld_swap  14 84  "$BOOT" "-DVICE_HOOKS"
shot 14_hand_wrap  15 130
if should_run 15_pause_resume; then mkd64 "$VICE/menu.d64"; fi
if shot 15_pause_resume 16 260 "$VICE/menu.d64" "-DVICE_HOOKS" 60000000; then
    if d64_has "$VICE/menu.d64" "zoliky.cfg"; then pass "pause resume: ZOLIKY.CFG on disk"; else fail "pause resume: ZOLIKY.CFG missing"; fi
    "$C1541" "$VICE/menu.d64" -read zoliky.cfg "$VICE/menu.cfg" >/dev/null 2>&1
    hex=$(od -An -tx1 -N7 "$VICE/menu.cfg" 2>/dev/null | tr -d ' \n')
    if [ "$hex" = "5a360101010101" ]; then pass "pause resume: table blue cfg $hex"; else fail "pause resume: cfg bytes '$hex' (expected 5a360101010101)"; fi
fi
shot 16_pause_resume_direct 17 160 "$BOOT" "-DVICE_HOOKS"
if should_run 17_sound_irq_io; then mkd64 "$VICE/tick.d64"; fi
shot 17_sound_irq_io 18 60 "$VICE/tick.d64" "-DVICE_HOOKS"

# 3. settings are written to ZOLIKY.CFG on the disk image (step 3 toggles:
#    SFX off/on, MUSIC off, TABLE blue)
if should_run 06_settings; then mkd64 "$VICE/set.d64"; fi
if shot 06_settings 3 140 "$VICE/set.d64" "" 40000000; then
    if d64_has "$VICE/set.d64" "zoliky.cfg"; then pass "settings: ZOLIKY.CFG on disk"; else fail "settings: ZOLIKY.CFG missing"; fi
    "$C1541" "$VICE/set.d64" -read zoliky.cfg "$VICE/set.cfg" >/dev/null 2>&1
    hex=$(od -An -tx1 -N7 "$VICE/set.cfg" 2>/dev/null | tr -d ' \n')
    if [ "$hex" = "5a360101010001" ]; then pass "settings: cfg bytes $hex"; else fail "settings: cfg bytes '$hex' (expected 5a360101010001)"; fi
fi

# 4. round-over screen inserts a high score and saves ZOLIKY.CFG (VICE hook)
if should_run 07_round_over; then mkd64 "$VICE/over.d64"; fi
if shot 07_round_over 11 140 "$VICE/over.d64" "-DVICE_HOOKS" 60000000; then
    if d64_has "$VICE/over.d64" "zoliky.cfg"; then pass "high score: ZOLIKY.CFG on disk"; else fail "high score: ZOLIKY.CFG missing"; fi
fi

# 5. save game -> quit -> continue: ZOLIKY.SAV is written and reloaded
if should_run 08_saved_game; then mkd64 "$VICE/save.d64"; fi
if shot 08_saved_game 4 600 "$VICE/save.d64" "" 120000000; then
    if d64_has "$VICE/save.d64" "zoliky.sav"; then pass "save/load: ZOLIKY.SAV on disk"; else fail "save/load: ZOLIKY.SAV missing"; fi
fi

# 6. MUSIC OFF -> ON via settings (two config writes while the IRQ ticks,
#    music restarts from the beginning and the overlay returns to the title)
if should_run 18_music_toggle; then mkd64 "$VICE/music.d64"; fi
if shot 18_music_toggle 19 270 "$VICE/music.d64" "" 65000000; then
    if d64_has "$VICE/music.d64" "zoliky.cfg"; then pass "music toggle: ZOLIKY.CFG on disk"; else fail "music toggle: ZOLIKY.CFG missing"; fi
    "$C1541" "$VICE/music.d64" -read zoliky.cfg "$VICE/music.cfg" >/dev/null 2>&1
    hex=$(od -An -tx1 -N7 "$VICE/music.cfg" 2>/dev/null | tr -d ' \n')
    if [ "$hex" = "5a360101010100" ]; then pass "music toggle: cfg bytes $hex"; else fail "music toggle: cfg bytes '$hex' (expected 5a360101010100)"; fi
fi

# 7. a 13-card round-3 CPU turn must finish with the expected meld/discard
#    (catches the recursive DP overflowing the soft stack into bss/state)
shot 19_cpu_ai_hard 20 620 "$BOOT" "-DVICE_HOOKS" 30000000

# 8. real joystick port-2 line levels via VICE's joyport I/O simulation:
#    jpdb drives active-low lines on CIA1 PRA ($DC00); watchpoints on
#    CFF0-CFF5 step through every direction, fire, all pressed and release,
#    the test program verifies the logical/action/key-matrix state, and the
#    conditional load tracepoint proves the read happens with DDRA=$E0
if scenario_selected 20_joystick_port2 25000000; then
    name=20_joystick_port2
    prg="$VICE/$name.prg" raw="$VICE/$name.png" out="$VICE/${name}_2x.png"
    mon="$VICE/$name.mon" monlog="$VICE/$name.monlog"
    SCRIPT_DEFS="" tests/vice/build_script.sh "$prg" 21 0 >/dev/null 2>&1
    if [ ! -f "$prg" ]; then fail "build $name"; else
        {
            printf 'trace exec 0880\n'
            printf 'command 1 "jpdb 1 $1e"\n'
            j=0
            for val in 1d 1b 17 0f 00; do
                printf 'trace store cff%x\n' "$j"
                printf 'command %d "jpdb 1 $%s"\n' "$((j + 2))" "$val"
                j=$((j + 1))
            done
            printf 'trace store cff5\n'
            printf 'command 7 "jpdb 1 $1f"\n'
            printf 'trace load c:$dc00 if @io:$dc02 == $e0\n'
        } > "$mon"
        rm -f "$monlog"
        run_shot "$raw" "$out" 25000000 \
            -sounddev dummy -controlport1device 0 -controlport2device 37 \
            -autostartprgmode 1 -autostart "$prg" -8 "$BOOT" \
            -moncommands "$mon" -monlog -monlogname "$monlog"
        size=$(wc -c < "$out" | tr -d ' ')
        hits=$(grep -c '(Trace  load dc00)' "$monlog" 2>/dev/null || true)
        if [ "$size" -ge 10000 ] && [ "${hits:-0}" -ge 7 ]; then
            pass "$name joystick port-2 lines ($size bytes, $hits reads)"
        else
            fail "$name joystick port-2 lines ($size bytes, ${hits:-0} DDRA-input reads)"
        fi
    fi
fi

if [ "$SKIPPED" -gt 0 ]; then
    echo "== $PASSES passed, $FAILS failed, $SKIPPED skipped"
else
    echo "== $PASSES passed, $FAILS failed"
fi
[ "$FAILS" -eq 0 ]
