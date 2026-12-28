---
"zoliky64": patch
---

Replace the small D-minor background loop with the exact BAL8TRO soundtrack
by Jammer extracted from `bal8tro.prg $B000-$BF50` (3,921 B; 25-register
three-voice SID snapshot player with real song/pattern data, fast pulse
arpeggios/chords, chromatic lead, filter sweeps, noise percussion, exact
50 Hz tempo and seamless 5,880-frame loop). Relocate the player unchanged into
`$0400-$07FF` (boot-copied from `mus_boot` at `$CC00-$CFFF` before
`gfx_init()` clears the colour matrix), `$BA00-$BFFF` (`mus_r1`) and
`$C622-$CBFF` (`mus_r2`) via `tools/music/gen_music.py`; reset writable state
and self-modified operands on every start/silence; preserve `MUSIC: ON/OFF`,
clean silence/restart, and SFX priority by overlaying SFX on SID voice 3
after each music tick. Replace the blocking stock KERNAL file calls with a
custom CBM IEC layer (`src/c64/iec.c`) that keeps the raster IRQ ticking at
50 Hz through `ZOLIKY.CFG` disk writes via `music_irq_kernal` (`$0314`,
`$01=$36`) and `music_irq_hw` (`$FFFE`, `$01=$35`): pulse-sensitive bit timing
stays masked, `irq_window()` yields at static byte-ready boundaries, and
settings/high-score writes enable `iec_fast_enabled` so line/ACK waits are
interruptible during `ZOLIKY.CFG` writes; game save/load transfers keep those
waits masked for byte-exact reliability. Remove the redundant 1,024 B
`ai_seen` bitmap and use a 432 B soft stack to fit the music regions.
Strengthen the scripted VICE disk-I/O sound check to require continuous ticks
and add a MUSIC OFF/ON scenario. Memory map: PRG 51,201 B, code 36,163 B,
data 1,652 B, BSS 520 B, 432 B stack (59 B dynamic + 369 B static + 4 B
`sstack`), 17 B padding before the stack in `main`; `bss_ai` 6,056 B (480 candidate entries); music
runtime 4,062 B. Max hook/script build: code 36,594 B, data 1,727 B, BSS
520 B, 512 B stack, `bss_ai` `$A250–$B9F7`, 8 B before `mus_r1`.
Verified `make`, `make test`, `make vice-test` (27 checks) and SID write
captures against `bal8tro.prg` (0 mismatches, loop 5,880 frames, clean toggles,
SFX overlay and no gaps during `ZOLIKY.CFG` disk writes).
