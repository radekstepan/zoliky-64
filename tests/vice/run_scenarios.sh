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

SCENARIO_NAMES="title d64boot 02_human_turn 03_cpu_turn 04_help 05_menu 09_diag 10_hof 11_meld_open 12_meld_add 13_meld_swap 14_hand_wrap 15_pause_resume 16_pause_resume_direct 17_sound_irq_io 06_settings 07_round_over 08_saved_game 18_music_toggle 19_cpu_ai_hard 20_joystick_port2 21_no_drive 22_read_wedge 23_disk_fail 24_disk_full 25_dos_status 26_cfg_coalesce 27_cpu_ai_budget 28_frame_budget 29_key_edge_redraw 30_wide_meld 31_title_music 32_meld_all_win 33_async_save 34_hand_wrap_frames 35_settings_redraw 36_over_redraw 37_corrupt_save 38_meld_focus_redraw 39_title_menu_redraw 40_menu_redraw 41_help_redraw 42_intro_slide 43_confetti_fall 46_ghost_suit 47_select_toggle 49_round_counter"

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
    LAST_CHECK_PNG=""
    LAST_CHECK_INFO=""
    LAST_CHECK_OK=0
    while :; do
        "$VICE_RUN" "$@" -warp -limitcycles "$cycles" -exitscreenshot "$raw" >/dev/null 2>&1
        crop "$raw" "$out"
        local csize cout
        csize=$(wc -c < "$out" 2>/dev/null | tr -d ' ')
        if [ "${csize:-0}" -ge 10000 ] && cout=$(python3 "$ROOT/tests/vice/check_shot.py" "$out" 2>&1); then
            LAST_CHECK_PNG=$out; LAST_CHECK_INFO=$cout; LAST_CHECK_OK=1
            break
        fi
        LAST_CHECK_PNG=$out; LAST_CHECK_INFO=$cout; LAST_CHECK_OK=0
        [ "$tries" -ge 2 ] && break
        tries=$((tries + 1))
        if [ -n "$d64bak" ]; then cp "$d64bak" "$d64"; fi
    done
    if [ -n "$d64bak" ]; then rm -f "$d64bak"; fi
}

# shot_check <png> [min-bytes]
# Sets $size to the file size and $shot_ok to 1 only when the shot is at least
# min-bytes (default 10000) and tests/vice/check_shot.py confirms it is a
# rendered screen rather than a blank/flat frame. $shot_info describes it.
shot_check() {
    local png=$1 min=${2:-10000} info
    size=$(wc -c < "$png" 2>/dev/null | tr -d ' ')
    size=${size:-0}
    shot_ok=0
    shot_info="too small ($size bytes)"
    [ "$size" -lt "$min" ] && return 1
    if [ "${LAST_CHECK_PNG:-}" = "$png" ]; then
        if [ "${LAST_CHECK_OK:-0}" = "1" ]; then
            shot_ok=1
            shot_info="$size bytes, $LAST_CHECK_INFO"
            return 0
        fi
        shot_info="blank or flat ($size bytes: $LAST_CHECK_INFO)"
        return 1
    fi
    if ! info=$(python3 "$ROOT/tests/vice/check_shot.py" "$png" 2>&1); then
        shot_info="blank or flat ($size bytes: $info)"
        return 1
    fi
    shot_ok=1
    shot_info="$size bytes, $info"
    return 0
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
    if shot_check "$out"; then pass "$name screenshot ($shot_info)"; else fail "$name screenshot $shot_info"; fi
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
    if shot_check "$VICE/title_2x.png"; then pass "production PRG title screen ($shot_info)"; else fail "production PRG title screen $shot_info"; fi
    [ "$MODE" = "shots" ] && cp "$VICE/title_2x.png" "$SHOTS/01_title.png"
fi

# 1b. the D64 image boots through a real IEC LOAD (emulated 1541; slow);
# rebuild it from the current PRG first so the boot test cannot run stale bytes
if scenario_selected d64boot 600000000; then
    mkd64 "$ROOT/build/zoliky64.d64"
    "$C1541" "$ROOT/build/zoliky64.d64" -write "$ROOT/build/zoliky64.prg" zoliky64.prg >/dev/null 2>&1
    raw="$VICE/d64boot.png"
    run_shot "$raw" "$VICE/d64boot_2x.png" 600000000 -sounddev dummy -autostart "$ROOT/build/zoliky64.d64"
    if shot_check "$VICE/d64boot_2x.png" 20000; then pass "D64 image boots via IEC LOAD ($shot_info)"; else fail "D64 image boot $shot_info"; fi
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
shot 46_ghost_suit 46 115 "$BOOT" "-DVICE_HOOKS"
shot 47_select_toggle 47 100 "$BOOT" "-DVICE_HOOKS"
shot 49_round_counter 49 900 "$BOOT"
shot 14_hand_wrap  15 130
if should_run 15_pause_resume; then mkd64 "$VICE/menu.d64"; fi
if shot 15_pause_resume 16 450 "$VICE/menu.d64" "-DVICE_HOOKS" 60000000; then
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
if shot 06_settings 3 400 "$VICE/set.d64" "" 40000000; then
    if d64_has "$VICE/set.d64" "zoliky.cfg"; then pass "settings: ZOLIKY.CFG on disk"; else fail "settings: ZOLIKY.CFG missing"; fi
    "$C1541" "$VICE/set.d64" -read zoliky.cfg "$VICE/set.cfg" >/dev/null 2>&1
    hex=$(od -An -tx1 -N7 "$VICE/set.cfg" 2>/dev/null | tr -d ' \n')
    if [ "$hex" = "5a360101010001" ]; then pass "settings: cfg bytes $hex"; else fail "settings: cfg bytes '$hex' (expected 5a360101010001)"; fi
fi

# 4. round-over screen inserts a high score and saves ZOLIKY.CFG (VICE hook)
if should_run 07_round_over; then mkd64 "$VICE/over.d64"; fi
if shot 07_round_over 11 400 "$VICE/over.d64" "-DVICE_HOOKS" 60000000; then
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
if shot 18_music_toggle 19 650 "$VICE/music.d64" "" 65000000; then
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
        maddr=$(awk '$0 ~ /: main, NATIVE_CODE:code/ {print $1; exit}' "$VICE/$name.map")
        {
            printf 'trace exec %s\n' "$maddr"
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
        shot_check "$out"
        hits=$(grep -c '(Trace  load dc00)' "$monlog" 2>/dev/null || true)
        if [ "$shot_ok" -eq 1 ] && [ "${hits:-0}" -ge 7 ]; then
            pass "$name joystick port-2 lines ($size bytes, $hits reads)"
        else
            fail "$name joystick port-2 lines ($size bytes, ${hits:-0} DDRA-input reads)"
        fi
    fi
fi

# 9. absent drive (-drive8type 0) must fail the boot config/save probes quickly
if scenario_selected 21_no_drive 6500000; then
    raw="$VICE/21_no_drive.png" out="$VICE/21_no_drive_2x.png"
    run_shot "$raw" "$out" 6500000 -sounddev dummy -drive8type 0 \
        -autostartprgmode 1 -autostart "$ROOT/build/zoliky64.prg"
    shot_check "$out" 20000
    if [ "$shot_ok" -eq 1 ]; then pass "21_no_drive absent-drive boot ($size bytes)"; else fail "21_no_drive absent-drive boot ($size bytes)"; fi
fi

# 10. mid-read wedge: a marker written inside iec_read's bit loop resets the
#     emulated 1541; the bounded per-bit timeout must recover, reset the bus
#     and still boot to the title screen
if scenario_selected 22_read_wedge 20000000; then
    name=22_read_wedge
    prg="$VICE/$name.prg" raw="$VICE/$name.png" out="$VICE/${name}_2x.png"
    img="$VICE/wedge.d64" mon="$VICE/$name.mon" monlog="$VICE/$name.monlog"
    mkd64 "$img"
    dd if=/dev/zero of="$VICE/wedge.cfg" bs=1 count=33 >/dev/null 2>&1
    "$C1541" "$img" -write "$VICE/wedge.cfg" zoliky.cfg >/dev/null 2>&1
    SCRIPT_DEFS="-DVICE_IEC_HOOK" tests/vice/build_script.sh "$prg" 99 20 >/dev/null 2>&1
    if [ ! -f "$prg" ]; then fail "build $name"; else
        {
            printf 'trace store cff0\n'
            printf 'command 1 "reset 8"\n'
        } > "$mon"
        rm -f "$monlog"
        run_shot "$raw" "$out" 20000000 -sounddev dummy \
            -autostartprgmode 1 -autostart "$prg" -8 "$img" \
            -moncommands "$mon" -monlog -monlogname "$monlog"
        shot_check "$out" 20000
        hits=$(grep -c 'Executing: reset 8' "$monlog" 2>/dev/null || true)
        if [ "$shot_ok" -eq 1 ] && [ "${hits:-0}" -ge 1 ]; then
            pass "$name read-wedge recovery ($size bytes, $hits reset)"
        else
            fail "$name read-wedge recovery ($size bytes, ${hits:-0} resets)"
        fi
    fi
fi

# 11. failed settings write (no drive) shows SAVE FAILED on the settings screen
if scenario_selected 23_disk_fail 10000000; then
    name=23_disk_fail
    prg="$VICE/$name.prg" raw="$VICE/$name.png" out="$VICE/${name}_2x.png"
    SCRIPT_DEFS="" tests/vice/build_script.sh "$prg" 23 450 >/dev/null 2>&1
    if [ ! -f "$prg" ]; then fail "build $name"; else
        run_shot "$raw" "$out" 10000000 -sounddev dummy -drive8type 0 \
            -autostartprgmode 1 -autostart "$prg"
        shot_check "$out"
        if [ "$shot_ok" -eq 1 ]; then pass "$name settings write error shown ($size bytes)"; else fail "$name settings write error ($size bytes)"; fi
    fi
fi

# 12. DOS error-channel check: a completely full D64 must report SAVE FAILED
#     rather than accepting the write
if scenario_selected 24_disk_full 40000000; then
    name=24_disk_full
    prg="$VICE/$name.prg" raw="$VICE/$name.png" out="$VICE/${name}_2x.png"
    img="$VICE/full.d64"
    mkd64 "$img"
    dd if=/dev/zero of="$VICE/fill.bin" bs=500 count=337 >/dev/null 2>&1
    "$C1541" "$img" -write "$VICE/fill.bin" fill.bin >/dev/null 2>&1 || true
    SCRIPT_DEFS="" tests/vice/build_script.sh "$prg" 23 450 >/dev/null 2>&1
    if [ ! -f "$prg" ]; then fail "build $name"; else
        run_shot "$raw" "$out" 40000000 -sounddev dummy \
            -autostartprgmode 1 -autostart "$prg" -8 "$img"
        shot_check "$out"
        if [ "$shot_ok" -eq 1 ] && ! d64_has "$img" "zoliky.cfg"; then
            pass "$name full-disk status rejected ($size bytes)"
        else
            fail "$name full-disk status rejected ($size bytes, cfg=$(d64_has "$img" zoliky.cfg && echo yes || echo no))"
        fi
    fi
fi

# 13. DOS error-channel status: a missing-file OPEN leaves status 62 and
#     iec_disk_status_ok() must reject it (nonblank title only if rejected)
if scenario_selected 25_dos_status 30000000; then
    name=25_dos_status
    prg="$VICE/$name.prg" raw="$VICE/$name.png" out="$VICE/${name}_2x.png"
    img="$VICE/io.d64"
    mkd64 "$img"
    dd if=/dev/zero of="$VICE/io.cfg" bs=1 count=33 >/dev/null 2>&1
    dd if=/dev/zero of="$VICE/io.sav" bs=1 count=33 >/dev/null 2>&1
    "$C1541" "$img" -write "$VICE/io.cfg" zoliky.cfg >/dev/null 2>&1
    "$C1541" "$img" -write "$VICE/io.sav" zoliky.sav >/dev/null 2>&1
    SCRIPT_DEFS="" tests/vice/build_script.sh "$prg" 24 60 >/dev/null 2>&1
    if [ ! -f "$prg" ]; then fail "build $name"; else
        run_shot "$raw" "$out" 30000000 -sounddev dummy \
            -autostartprgmode 1 -autostart "$prg" -8 "$img"
        shot_check "$out" 20000
        if [ "$shot_ok" -eq 1 ]; then pass "$name non-00 DOS status rejected ($size bytes)"; else fail "$name non-00 DOS status rejected ($size bytes)"; fi
    fi
fi

# 14. multiple quick settings toggles coalesce into one ZOLIKY.CFG write
if scenario_selected 26_cfg_coalesce 40000000; then
    name=26_cfg_coalesce
    prg="$VICE/$name.prg" raw="$VICE/$name.png" out="$VICE/${name}_2x.png"
    img="$VICE/coalesce.d64" mon="$VICE/$name.mon" monlog="$VICE/$name.monlog"
    mkd64 "$img"
    SCRIPT_DEFS="" tests/vice/build_script.sh "$prg" 3 430 >/dev/null 2>&1
    if [ ! -f "$prg" ]; then fail "build $name"; else
        waddr=$(awk '$0 ~ /: iec_disk_write_end, NATIVE_CODE:code/ {print $1; exit}' "$VICE/$name.map")
        printf 'trace exec %s\n' "$waddr" > "$mon"
        rm -f "$monlog"
        run_shot "$raw" "$out" 40000000 -sounddev dummy \
            -autostartprgmode 1 -autostart "$prg" -8 "$img" \
            -moncommands "$mon" -monlog -monlogname "$monlog"
        writes=$(grep -c 'Trace  exec' "$monlog" 2>/dev/null || true)
        "$C1541" "$img" -read zoliky.cfg "$VICE/coalesce.cfg" >/dev/null 2>&1
        hex=$(od -An -tx1 -N7 "$VICE/coalesce.cfg" 2>/dev/null | tr -d ' \n')
        if [ "${writes:-0}" -eq 1 ] && [ "$hex" = "5a360101010001" ]; then
            pass "$name $writes write for 5 toggles ($hex)"
        else
            fail "$name writes=${writes:-0} cfg=$hex"
        fi
    fi
fi

# 15. worst-case CPU AI turn is capped by the Hard AI work budget, trips the
#     budget fallback and still produces a legal discard (the work budget is
#     larger than the pre-0.1.37 planner: 150 PAL-frame ceiling)
if scenario_selected 27_cpu_ai_budget 12000000; then
    name=27_cpu_ai_budget
    prg="$VICE/$name.prg" raw="$VICE/$name.png" out="$VICE/${name}_2x.png"
    mon="$VICE/$name.mon" monlog="$VICE/$name.monlog"
    SCRIPT_DEFS="-DVICE_HOOKS" tests/vice/build_script.sh "$prg" 22 0 >/dev/null 2>&1
    if [ ! -f "$prg" ]; then fail "build $name"; else
        printf 'trace store cff0\n' > "$mon"
        rm -f "$monlog"
        run_shot "$raw" "$out" 12000000 -sounddev dummy -drive8type 0 \
            -autostartprgmode 1 -autostart "$prg" \
            -moncommands "$mon" -monlog -monlogname "$monlog"
        shot_check "$out"
        c0=$(awk '/STA .CFF0/ && /A:11/ {c=$NF} END{print c}' "$monlog" 2>/dev/null)
        c1=$(awk '/STA .CFF0/ && /A:22/ {c=$NF} END{print c}' "$monlog" 2>/dev/null)
        max=$((150 * 19656))
        if [ "$shot_ok" -eq 1 ] && [ -n "$c0" ] && [ -n "$c1" ] && \
           [ "$c1" -gt "$c0" ] && [ $((c1 - c0)) -le "$max" ]; then
            pass "$name worst-case AI $((c1 - c0)) cycles <= $max (150 frames)"
        else
            fail "$name worst-case AI cycles=${c0:-?}..${c1:-?} (max $max, size $size)"
        fi
    fi
fi

# 16. worst-case render scheduler job fits one PAL frame (19,656 cycles):
#     step 25 sets up 13 overlapping hand cards plus a 13-card table run and
#     runs every dirty scheduler job between VICE monitor trace markers.
if scenario_selected 28_frame_budget 8000000; then
    name=28_frame_budget
    prg="$VICE/$name.prg" raw="$VICE/$name.png" out="$VICE/${name}_2x.png"
    mon="$VICE/$name.mon" monlog="$VICE/$name.monlog"
    SCRIPT_DEFS="-DVICE_HOOKS" tests/vice/build_script.sh "$prg" 25 0 >/dev/null 2>&1
    if [ ! -f "$prg" ]; then fail "build $name"; else
        printf 'trace store cff0\ntrace store cff1\n' > "$mon"
        rm -f "$monlog"
        run_shot "$raw" "$out" 8000000 -sounddev dummy -drive8type 0 \
            -autostartprgmode 1 -autostart "$prg" \
            -moncommands "$mon" -monlog -monlogname "$monlog"
        shot_check "$out"
        stats=$(awk '
            /ST[AXY] .CFF0/ { c0=$NF; have=1; next }
            /ST[AXY] .CFF1/ && have {
                d=$NF-c0; if (d>mx) mx=d; if (n==0 || d<mn) mn=d;
                n++; have=0
            }
            END { print mx+0, mn+0, n+0 }' "$monlog" 2>/dev/null)
        mx=$(echo "$stats" | awk '{print $1}')
        mn=$(echo "$stats" | awk '{print $2}')
        n=$(echo "$stats" | awk '{print $3}')
        max=19656
        if [ "$shot_ok" -eq 1 ] && [ "${n:-0}" -ge 40 ] && \
           [ "${mx:-0}" -gt 0 ] && [ "${mx:-0}" -le "$max" ]; then
            pass "$name $n jobs, worst $mx cycles <= $max (min $mn)"
        else
            fail "$name worst=${mx:-?} cycles, jobs=${n:-0}, min=${mn:-?}, size=$size"
        fi
    fi
fi

# 17. a hardware key edge injected during the heaviest multi-frame redraw
#     (step 26: same worst-case state, VICE jpdb drives joystick fire on the
#     marker store after the joystick is released at boot) must be latched by
#     the raster IRQ input sampler and select the focused hand card after the
#     busy renderer finishes.
if scenario_selected 29_key_edge_redraw 12000000; then
    name=29_key_edge_redraw
    prg="$VICE/$name.prg" raw="$VICE/$name.png" out="$VICE/${name}_2x.png"
    mon="$VICE/$name.mon" monlog="$VICE/$name.monlog"
    SCRIPT_DEFS="-DVICE_HOOKS" tests/vice/build_script.sh "$prg" 26 0 >/dev/null 2>&1
    if [ ! -f "$prg" ]; then fail "build $name"; else
        maddr=$(awk '$0 ~ /: main, NATIVE_CODE:code/ {print $1; exit}' "$VICE/$name.map")
        printf 'trace exec %s\ncommand 1 "jpdb 1 $1f"\n' "$maddr" > "$mon"
        printf 'trace store cff0\ncommand 2 "jpdb 1 $0f"\n' >> "$mon"
        rm -f "$monlog"
        run_shot "$raw" "$out" 12000000 -sounddev dummy -drive8type 0 \
            -controlport1device 0 -controlport2device 37 \
            -autostartprgmode 1 -autostart "$prg" \
            -moncommands "$mon" -monlog -monlogname "$monlog"
        shot_check "$out"
        fired=$(grep -c 'Executing: jpdb 1 \$0f' "$monlog" 2>/dev/null || true)
        if [ "$shot_ok" -eq 1 ] && [ "${fired:-0}" -ge 1 ]; then
            pass "$name key edge survived heavy redraw ($size bytes, $fired injection)"
        else
            fail "$name key edge lost or redraw failed (size $size, injections=${fired:-0})"
        fi
    fi
fi

# 18. a 14-card run (13 natural hearts + joker) must stay inside the 29-column
#     meld area with no column-40 wrap into the stock column; the hook
#     sentinels the wrap targets around an isolated meld repaint, then
#     repaints the full game screen for the non-blank screenshot check.
if scenario_selected 30_wide_meld 12000000; then
    name=30_wide_meld
    prg="$VICE/$name.prg" raw="$VICE/$name.png" out="$VICE/${name}_2x.png"
    SCRIPT_DEFS="-DVICE_HOOKS" tests/vice/build_script.sh "$prg" 27 120 >/dev/null 2>&1
    if [ ! -f "$prg" ]; then fail "build $name"; else
        run_shot "$raw" "$out" 12000000 -sounddev dummy -drive8type 0 \
            -autostartprgmode 1 -autostart "$prg"
        shot_check "$out"
        if [ "$shot_ok" -eq 1 ]; then
            pass "$name 14-card meld clipped without spillover ($size bytes)"
        else
            fail "$name 14-card meld spillover or blank ($size bytes)"
        fi
    fi
fi

# 19. title music after a finished game (step 28, -DVICE_HOOKS): round over
#     stops the music; returning to the title restarts it when MUSIC is ON,
#     and after toggling MUSIC OFF the title stays silent (music state off,
#     player tick counter frozen); hook blanks the screen on failure.
if scenario_selected 31_title_music 30000000; then
    name=31_title_music
    prg="$VICE/$name.prg" raw="$VICE/$name.png" out="$VICE/${name}_2x.png"
    SCRIPT_DEFS="-DVICE_HOOKS" tests/vice/build_script.sh "$prg" 28 210 >/dev/null 2>&1
    if [ ! -f "$prg" ]; then fail "build $name"; else
        run_shot "$raw" "$out" 30000000 -sounddev dummy -drive8type 0 \
            -autostartprgmode 1 -autostart "$prg"
        shot_check "$out"
        if [ "$shot_ok" -eq 1 ]; then
            pass "$name title music restarts ON and stays silent OFF ($size bytes)"
        else
            fail "$name title music state or blank screenshot ($size bytes)"
        fi
    fi
fi

# 20. melding the whole hand through real UI inputs must enter the round-over
#     screen (task 3: do_meld() handles the empty-hand win instead of leaving
#     the player stuck in the action phase); hook blanks on failure
if scenario_selected 32_meld_all_win 12000000; then
    name=32_meld_all_win
    prg="$VICE/$name.prg" raw="$VICE/$name.png" out="$VICE/${name}_2x.png"
    SCRIPT_DEFS="-DVICE_HOOKS" tests/vice/build_script.sh "$prg" 29 130 >/dev/null 2>&1
    if [ ! -f "$prg" ]; then fail "build $name"; else
        run_shot "$raw" "$out" 12000000 -sounddev dummy -drive8type 0 \
            -autostartprgmode 1 -autostart "$prg"
        shot_check "$out"
        if [ "$shot_ok" -eq 1 ]; then
            pass "$name meld-all win opens round-over ($size bytes)"
        else
            fail "$name meld-all win stuck or blank ($size bytes)"
        fi
    fi
fi

# 21. background settings save must not block the UI: leave SETTINGS while the
#     background job is in its drive-busy wait; the title screen must appear
#     while the status is still STOR_SAVING and the CFG must still be written
if scenario_selected 33_async_save 50000000; then
    name=33_async_save
    prg="$VICE/$name.prg" raw="$VICE/$name.png" out="$VICE/${name}_2x.png"
    img="$VICE/async.d64"
    mkd64 "$img"
    SCRIPT_DEFS="-DVICE_HOOKS" tests/vice/build_script.sh "$prg" 31 500 >/dev/null 2>&1
    if [ ! -f "$prg" ]; then fail "build $name"; else
        run_shot "$raw" "$out" 50000000 -sounddev dummy \
            -autostartprgmode 1 -autostart "$prg" -8 "$img"
        shot_check "$out"
        if [ "$shot_ok" -eq 1 ]; then
            pass "$name UI responsive during background save ($size bytes)"
        else
            fail "$name background save blocked UI or blank ($size bytes)"
        fi
        "$C1541" "$img" -read zoliky.cfg "$VICE/async.cfg" >/dev/null 2>&1
        hex=$(od -An -tx1 -N7 "$VICE/async.cfg" 2>/dev/null | tr -d ' \n')
        if [ "$hex" = "5a360101000100" ]; then
            pass "$name background save completed after leaving screen ($hex)"
        else
            fail "$name background save cfg '$hex' (expected 5a360101000100)"
        fi
    fi
fi

# 22. hand focus wrap must redraw the old and new disjoint 4-column ranges in
#     four scheduler jobs instead of scanning all 40 columns (task 18); the
#     hook returns false if the dirty hand work takes more than four jobs
if scenario_selected 34_hand_wrap_frames 12000000; then
    name=34_hand_wrap_frames
    prg="$VICE/$name.prg" raw="$VICE/$name.png" out="$VICE/${name}_2x.png"
    SCRIPT_DEFS="-DVICE_HOOKS" tests/vice/build_script.sh "$prg" 30 120 >/dev/null 2>&1
    if [ ! -f "$prg" ]; then fail "build $name"; else
        run_shot "$raw" "$out" 12000000 -sounddev dummy -drive8type 0 \
            -autostartprgmode 1 -autostart "$prg"
        shot_check "$out"
        if [ "$shot_ok" -eq 1 ]; then
            pass "$name hand wrap redraws in 4 frames ($size bytes)"
        else
            fail "$name hand wrap took more than 4 jobs or blank ($size bytes)"
        fi
    fi
fi

# 23. status transitions must refresh only the status row: monitor the full
#     settings_draw/over_draw functions; task 18 removed the extra full-screen
#     redraw on STOR_SAVING/STOR_SAVED transitions (only *_draw_status runs)
if scenario_selected 35_settings_redraw 40000000; then
    name=35_settings_redraw
    prg="$VICE/$name.prg" raw="$VICE/$name.png" out="$VICE/${name}_2x.png"
    img="$VICE/redraw_set.d64" mon="$VICE/$name.mon" monlog="$VICE/$name.monlog"
    mkd64 "$img"
    SCRIPT_DEFS="" tests/vice/build_script.sh "$prg" 3 400 >/dev/null 2>&1
    if [ ! -f "$prg" ]; then fail "build $name"; else
        si=$(awk '$0 ~ /: settings_draw_item, NATIVE_CODE:code/ {print $1; exit}' "$VICE/$name.map")
        ss=$(awk '$0 ~ /: settings_draw_status, NATIVE_CODE:code/ {print $1; exit}' "$VICE/$name.map")
        printf 'trace exec %s\ntrace exec %s\n' "$si" "$ss" > "$mon"
        rm -f "$monlog"
        run_shot "$raw" "$out" 40000000 -sounddev dummy \
            -autostartprgmode 1 -autostart "$prg" -8 "$img" \
            -moncommands "$mon" -monlog -monlogname "$monlog"
        shot_check "$out"
        ni=$(grep -c "Trace  exec $si" "$monlog" 2>/dev/null || true)
        ns=$(grep -c "Trace  exec $ss" "$monlog" 2>/dev/null || true)
        if [ "$shot_ok" -eq 1 ] && [ "${ni:-0}" -eq 12 ] && [ "${ns:-0}" -ge 2 ]; then
            pass "$name settings_draw_item=$ni settings_draw_status=$ns ($size bytes)"
        else
            fail "$name settings_draw_item=${ni:-0} (want 12) status=${ns:-0} (want >=2) size=$size"
        fi
    fi
fi

if scenario_selected 36_over_redraw 60000000; then
    name=36_over_redraw
    prg="$VICE/$name.prg" raw="$VICE/$name.png" out="$VICE/${name}_2x.png"
    img="$VICE/redraw_over.d64" mon="$VICE/$name.mon" monlog="$VICE/$name.monlog"
    mkd64 "$img"
    SCRIPT_DEFS="-DVICE_HOOKS" tests/vice/build_script.sh "$prg" 11 400 >/dev/null 2>&1
    if [ ! -f "$prg" ]; then fail "build $name"; else
        od=$(awk '$0 ~ /: over_draw_choice, NATIVE_CODE:code/ {print $1; exit}' "$VICE/$name.map")
        ol=$(awk '$0 ~ /: hline, NATIVE_CODE:code/ {print $1; exit}' "$VICE/$name.map")
        os=$(awk '$0 ~ /: disk_status_row, NATIVE_CODE:code/ {print $1; exit}' "$VICE/$name.map")
        printf 'trace exec %s\ntrace exec %s\ntrace exec %s\n' "$od" "$ol" "$os" > "$mon"
        rm -f "$monlog"
        run_shot "$raw" "$out" 60000000 -sounddev dummy \
            -autostartprgmode 1 -autostart "$prg" -8 "$img" \
            -moncommands "$mon" -monlog -monlogname "$monlog"
        shot_check "$out"
        nd=$(grep -c "Trace  exec $od" "$monlog" 2>/dev/null || true)
        nl=$(grep -c "Trace  exec $ol" "$monlog" 2>/dev/null || true)
        ns=$(grep -c "Trace  exec $os" "$monlog" 2>/dev/null || true)
        if [ "$shot_ok" -eq 1 ] && [ "${nd:-0}" -eq 3 ] && [ "${nl:-0}" -eq 1 ] && \
           [ "${ns:-0}" -ge 2 ] && d64_has "$img" "zoliky.cfg"; then
            pass "$name over_choice=$nd full_frame=$nl row_status=$ns ($size bytes)"
        else
            fail "$name over_choice=${nd:-0} (want 3) full=$nl (want 1) row_status=${ns:-0} (want >=2) size=$size"
        fi
    fi
fi

# 24. semantic-invalid save with a valid header/checksum: storage_load_game()
#     must reject it through the staged validator and leave the live state
#     bit-identical (task 6, real disk path) and the 1,180-byte save format
if scenario_selected 37_corrupt_save 120000000; then
    name=37_corrupt_save
    prg="$VICE/$name.prg" raw="$VICE/$name.png" out="$VICE/${name}_2x.png"
    img="$VICE/corrupt.d64"
    mkd64 "$img"
    SCRIPT_DEFS="-DVICE_HOOKS" tests/vice/build_script.sh "$prg" 32 140 >/dev/null 2>&1
    if [ ! -f "$prg" ]; then fail "build $name"; else
        run_shot "$raw" "$out" 120000000 -sounddev dummy \
            -autostartprgmode 1 -autostart "$prg" -8 "$img"
        shot_check "$out"
        if [ "$shot_ok" -eq 1 ]; then
            pass "$name invalid save rejected with live game intact ($size bytes)"
        else
            fail "$name invalid save loaded or blank ($size bytes)"
        fi
        savlen=0
        if d64_has "$img" "zoliky.sav"; then
            "$C1541" "$img" -read zoliky.sav "$VICE/corrupt.sav" >/dev/null 2>&1
            savlen=$(wc -c < "$VICE/corrupt.sav" 2>/dev/null | tr -d ' ')
        fi
        if [ "${savlen:-0}" -eq 1180 ]; then
            pass "$name ZOLIKY.SAV is 1180 bytes (7-byte header + 1173-byte state)"
        else
            fail "$name ZOLIKY.SAV size '${savlen:-0}' (expected 1180)"
        fi
    fi
fi

# 25. moving table focus between two melds must recolour only the old/new
#     melds' visible border cells in one highlight-sync job, leaving card
#     bitmaps/faces untouched (the hook checks both border colours, a sentinel
#     bitmap byte and the single-job count)
if scenario_selected 38_meld_focus_redraw 12000000; then
    name=38_meld_focus_redraw
    prg="$VICE/$name.prg" raw="$VICE/$name.png" out="$VICE/${name}_2x.png"
    SCRIPT_DEFS="-DVICE_HOOKS" tests/vice/build_script.sh "$prg" 33 120 >/dev/null 2>&1
    if [ ! -f "$prg" ]; then fail "build $name"; else
        run_shot "$raw" "$out" 12000000 -sounddev dummy -drive8type 0 \
            -autostartprgmode 1 -autostart "$prg"
        shot_check "$out"
        if [ "$shot_ok" -eq 1 ]; then
            pass "$name meld focus recolours only old/new borders in 1 job ($size bytes)"
        else
            fail "$name meld focus repainted cards or blank ($size bytes)"
        fi
    fi
fi

# 26. moving title-menu focus must repaint only the old/new items (not clear
#     and redraw the whole menu): trace title_draw_hint/title_draw_item over
#     three injected moves; boot draws 7 items once, each move adds exactly
#     2 item draws and no hint redraw (13 items, 1 hint)
if scenario_selected 39_title_menu_redraw 12000000; then
    name=39_title_menu_redraw
    prg="$VICE/$name.prg" raw="$VICE/$name.png" out="$VICE/${name}_2x.png"
    mon="$VICE/$name.mon" monlog="$VICE/$name.monlog"
    SCRIPT_DEFS="" tests/vice/build_script.sh "$prg" 34 70 >/dev/null 2>&1
    if [ ! -f "$prg" ]; then fail "build $name"; else
        dh=$(awk '$0 ~ /: title_draw_hint, NATIVE_CODE:code/ {print $1; exit}' "$VICE/$name.map")
        di=$(awk '$0 ~ /: title_draw_item, NATIVE_CODE:code/ {print $1; exit}' "$VICE/$name.map")
        printf 'trace exec %s\ntrace exec %s\n' "$dh" "$di" > "$mon"
        rm -f "$monlog"
        run_shot "$raw" "$out" 12000000 -sounddev dummy -drive8type 0 \
            -autostartprgmode 1 -autostart "$prg" \
            -moncommands "$mon" -monlog -monlogname "$monlog"
        shot_check "$out"
        nh=$(grep -c "Trace  exec $dh" "$monlog" 2>/dev/null || true)
        ni=$(grep -c "Trace  exec $di" "$monlog" 2>/dev/null || true)
        if [ "$shot_ok" -eq 1 ] && [ "${nh:-0}" -eq 1 ] && [ "${ni:-0}" -eq 13 ]; then
            pass "$name hint=$nh item_draws=$ni ($size bytes)"
        else
            fail "$name hint=${nh:-0} item_draws=${ni:-0} (want 1/13) size=$size"
        fi
    fi
fi

if scenario_selected 40_menu_redraw 15000000; then
    name=40_menu_redraw
    prg="$VICE/$name.prg" raw="$VICE/$name.png" out="$VICE/${name}_2x.png"
    mon="$VICE/$name.mon" monlog="$VICE/$name.monlog"
    SCRIPT_DEFS="" tests/vice/build_script.sh "$prg" 1 150 >/dev/null 2>&1
    if [ ! -f "$prg" ]; then fail "build $name"; else
        md=$(awk '$0 ~ /: menu_draw, NATIVE_CODE:code/ {print $1; exit}' "$VICE/$name.map")
        mi=$(awk '$0 ~ /: menu_draw_item, NATIVE_CODE:code/ {print $1; exit}' "$VICE/$name.map")
        mm=$(awk '$0 ~ /: menu_draw_message, NATIVE_CODE:code/ {print $1; exit}' "$VICE/$name.map")
        printf 'trace exec %s\ntrace exec %s\ntrace exec %s\n' "$md" "$mi" "$mm" > "$mon"
        rm -f "$monlog"
        run_shot "$raw" "$out" 15000000 -sounddev dummy -drive8type 0 \
            -autostartprgmode 1 -autostart "$prg" \
            -moncommands "$mon" -monlog -monlogname "$monlog"
        shot_check "$out"
        nm=$(grep -c "Trace  exec $md" "$monlog" 2>/dev/null || true)
        ni=$(grep -c "Trace  exec $mi" "$monlog" 2>/dev/null || true)
        nx=$(grep -c "Trace  exec $mm" "$monlog" 2>/dev/null || true)
        if [ "$shot_ok" -eq 1 ] && [ "${nm:-0}" -eq 1 ] && [ "${ni:-0}" -eq 10 ] && [ "${nx:-0}" -eq 1 ]; then
            pass "$name menu_draw=$nm items=$ni message=$nx ($size bytes)"
        else
            fail "$name menu_draw=${nm:-0} (want 1) items=${ni:-0} (want 10) message=${nx:-0} (want 1) size=$size"
        fi
    fi
fi

if scenario_selected 41_help_redraw 15000000; then
    name=41_help_redraw
    prg="$VICE/$name.prg" raw="$VICE/$name.png" out="$VICE/${name}_2x.png"
    mon="$VICE/$name.mon" monlog="$VICE/$name.monlog"
    SCRIPT_DEFS="" tests/vice/build_script.sh "$prg" 2 150 >/dev/null 2>&1
    if [ ! -f "$prg" ]; then fail "build $name"; else
        hp=$(awk '$0 ~ /: help_draw_page, NATIVE_CODE:code/ {print $1; exit}' "$VICE/$name.map")
        hl=$(awk '$0 ~ /: hline, NATIVE_CODE:code/ {print $1; exit}' "$VICE/$name.map")
        printf 'trace exec %s\ntrace exec %s\n' "$hp" "$hl" > "$mon"
        rm -f "$monlog"
        run_shot "$raw" "$out" 15000000 -sounddev dummy -drive8type 0 \
            -autostartprgmode 1 -autostart "$prg" \
            -moncommands "$mon" -monlog -monlogname "$monlog"
        shot_check "$out"
        np=$(grep -c "Trace  exec $hp" "$monlog" 2>/dev/null || true)
        nl=$(grep -c "Trace  exec $hl" "$monlog" 2>/dev/null || true)
        if [ "$shot_ok" -eq 1 ] && [ "${np:-0}" -eq 4 ] && [ "${nl:-0}" -eq 1 ]; then
            pass "$name help_page=$np full_frame=$nl ($size bytes)"
        else
            fail "$name help_page=${np:-0} (want 4) full=$nl (want 1) size=$size"
        fi
    fi
fi

if scenario_selected 42_intro_slide 20000000; then
    name=42_intro_slide
    prg="$VICE/$name.prg" raw="$VICE/$name.png" out="$VICE/${name}_2x.png"
    mon="$VICE/$name.mon" monlog="$VICE/$name.monlog"
    SCRIPT_DEFS="" tests/vice/build_script.sh "$prg" 8 50 >/dev/null 2>&1
    if [ ! -f "$prg" ]; then fail "build $name"; else
        gf=$(awk '$0 ~ /: gfx_felt, NATIVE_CODE:code/ {print $1; exit}' "$VICE/$name.map")
        ds=$(awk '$0 ~ /: draw_stock, NATIVE_CODE:code/ {print $1; exit}' "$VICE/$name.map")
        cf=$(awk '$0 ~ /: card_draw_front, NATIVE_CODE:code/ {print $1; exit}' "$VICE/$name.map")
        printf 'trace exec %s\ntrace exec %s\ntrace exec %s\n' "$gf" "$ds" "$cf" > "$mon"
        rm -f "$monlog"
        run_shot "$raw" "$out" 20000000 -sounddev dummy -drive8type 0 \
            -autostartprgmode 1 -autostart "$prg" \
            -moncommands "$mon" -monlog -monlogname "$monlog"
        shot_check "$out"
        stats=$(awk -v gf="$gf" -v ds="$ds" -v cf="$cf" '
            /Trace  exec/ {
                a=$4; sub(/\)/, "", a); n++;
                if (n <= 10 && a != gf) bad=1;
                if (n == 11 && a != ds) bad=2;
                if (n == 12 && a != cf) bad=3;
                if (a == gf) ng++;
                if (a == cf) nc++;
            }
            END { print bad+0, ng+0, nc+0 }' "$monlog" 2>/dev/null)
        bad=$(echo "$stats" | awk '{print $1+0}')
        ng=$(echo "$stats" | awk '{print $2+0}')
        nc=$(echo "$stats" | awk '{print $3+0}')
        if [ "$shot_ok" -eq 1 ] && [ "${bad:-1}" -eq 0 ] && \
           [ "${ng:-0}" -ge 10 ] && [ "${nc:-0}" -ge 10 ]; then
            pass "$name 10 felt strips -> stock -> $nc card draws ($size bytes)"
        else
            fail "$name order bad=$bad felt=$ng card_draws=$nc size=$size"
        fi
    fi
fi

if scenario_selected 43_confetti_fall 20000000; then
    name=43_confetti_fall
    prg="$VICE/$name.prg" raw="$VICE/$name.png" out="$VICE/${name}_2x.png"
    mon="$VICE/$name.mon" monlog="$VICE/$name.monlog"
    SCRIPT_DEFS="-DVICE_HOOKS" tests/vice/build_script.sh "$prg" 11 260 >/dev/null 2>&1
    if [ ! -f "$prg" ]; then fail "build $name"; else
        printf 'trace store d015\ntrace store d003\ntrace store d010\ntrace store d002\ntrace store d00e\n' > "$mon"
        rm -f "$monlog"
        run_shot "$raw" "$out" 20000000 -sounddev dummy -drive8type 0 \
            -autostartprgmode 1 -autostart "$prg" \
            -moncommands "$mon" -monlog -monlogname "$monlog"
        shot_check "$out"
        en=$(grep -c 'STA \$D015.*A:FE' "$monlog" 2>/dev/null || true)
        msb=$(grep -c 'STA \$D010.*A:C0' "$monlog" 2>/dev/null || true)
        # the confetti init loop may compile to either indexed store form
        xl=$(grep -cE 'STA \$D002,[XY].*A:30.*X:00' "$monlog" 2>/dev/null || true)
        xr=$(grep -cE 'STA \$D002,[XY].*A:3E.*(X:0C|Y:0C)' "$monlog" 2>/dev/null || true)
        ys=$(sed -n 's/.*STA \$D003,X.*A:\([0-9A-F][0-9A-F]\).*/\1/p' "$monlog" 2>/dev/null)
        prev=""; steps=0; bad=0
        for y in $ys; do
            if [ -n "$prev" ]; then
                p=$((16#$prev)); c=$((16#$y))
                if [ $(( (c - p + 256) % 256 )) -ne 1 ]; then bad=1; fi
                steps=$((steps + 1))
            fi
            prev=$y
        done
        if [ "$shot_ok" -eq 1 ] && [ "${en:-0}" -ge 1 ] && \
           [ "${steps:-0}" -ge 80 ] && [ "$bad" -eq 0 ] && \
           [ "${msb:-0}" -ge 1 ] && [ "${xl:-0}" -ge 1 ] && [ "${xr:-0}" -ge 1 ]; then
            pass "$name sprites enabled, $steps y updates, x 0x30..0x3E, msb C0 ($size bytes)"
        else
            fail "$name enable=$en steps=$steps bad=$bad msb=$msb xl=$xl xr=$xr size=$size"
        fi
    fi
fi

if [ "$SKIPPED" -gt 0 ]; then
    echo "== $PASSES passed, $FAILS failed, $SKIPPED skipped"
else
    echo "== $PASSES passed, $FAILS failed"
fi
[ "$FAILS" -eq 0 ]
