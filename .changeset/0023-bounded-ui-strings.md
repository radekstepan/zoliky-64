---
"zoliky64": patch
---

Replace the unbounded UI string helpers with the shared bounded `TextBuf`
builder in `src/game/text.c/.h` (48-byte capacity including NUL, explicit
length, silent truncation) and give `card_name()` an output capacity with an
8-byte worst-case contract and safe handling of corrupt ghost-joker `rep >=
52`. `text_app_card()` appends card labels directly to the builder, removing
all six duplicated `char cn[6]` locals; compile-time assertions pin the
builder and 42-byte message buffers. Move the 32-byte meld layout scratch to
`bss_ai` so the extra length byte does not collide with `mus_r2`. Add
`tests/host/test_ui_text.c` (ASan/UBSan, run by `make test` as 4 tests) for
max-length strings, all 108 cards × 256 joker reps, capacities 1–8, every
card-name caller shape and the old 52-character diagnostic overflow. Memory
map: PRG 51,201 B; code 36,225 B (−191), data 1,736 B (+4), BSS 3 B, 704 B
stack (339 B STACK `$9F90–$A0E3` with 337 B usable, 361 B static frames
`$A0E3–$A24C`, 23 B dynamic margin), 708 B free before the stack in `main`;
`bss_high` 1,539 B ends `$C603` (31 B before `mus_r2`), `bss_ai` 6,044 B
ends `$B9EC` (20 B before `mus_r1`); largest scripted hook 36,657 B code /
1,811 B data / 3 B BSS with 201 B before the stack. Verified `make`,
`make test` (44 engine + 4 UI text, rules 1,500/0, AI 401/0), `make d64`
and `make vice-test` (28/28 checks, 0 failures).
