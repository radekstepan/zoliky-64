---
"zoliky64": patch
---

Restart the BAL8TRO title music after a finished game. `ui_enter_over()`
stops the music, but `ui_init()` was the only caller of `music_start()` at
boot, so returning to the title left it silent until the music toggle or a new
game. `ui_enter_title()` now calls `music_start()`, which resets the player
and honors `snd_music_on` (staying silent when MUSIC is OFF); the duplicate
boot call in `ui_init()` is removed. Returning to the title from the round-over
screen or the pause menu therefore resumes the theme when enabled and stays
silent when disabled. VICE scenario `31_title_music` (step 28,
`-DVICE_HOOKS`, freeze 210, no drive) uses step-gated test hooks for the music
state and tick counter: after a finished game it requires the title state on
with the tick counter advancing, then toggles MUSIC OFF in Settings, finishes a
second game and requires the off state with no ticks across the OFF interval
(hook blanks the screen on failure). Moving the startup call shifted
instruction timing by a few cycles and exposed a missing listener-release
settle gap in `iec_writeb()`: the post-`wait_line(DATAIN,1)` delay is now
`delay(10)` instead of `delay(5)`, so the cycle-exact 1541 handshake in
settings writes (`06_settings`, `26_cfg_coalesce`) succeeds deterministically
without changing code size. Production layout is unchanged: code
37,164 B, data 1,988 B, BSS 0 B, 683 B stack (318 B STACK `$A261–$A39F` / 316 B
usable, 365 B static frames, empty `sstack`), 241 B free before the stack at
`$A261`; PRG 51,201 B. Tightest scripted build (`27_cpu_ai_budget`, step 22)
stays at 37,382 B code + 2,001 B data ending `$A257` (10 B free); frame-budget
and key-edge hooks end at `$A1E3`/`$A1B8` (126/169 B free), wide-meld step 27
at `$A230` (49 B free), and title-music step 28 at `$A223` (62 B free,
37,327 B code + 2,004 B data). Verified `make`, `make test` (49 engine + 4 UI
text, rules 1,500/0, AI 401/0), `make d64` and full `make vice-test` (40
checks, 0 failures; `28_frame_budget` worst 17,947 cycles <= 19,656, min 492;
`27_cpu_ai_budget` 960,223 cycles).
