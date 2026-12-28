---
"zoliky64": patch
---

Fix joystick port-2 input on the real C64 hardware wiring. `raw_scan()` now
releases the keyboard columns and switches CIA1 `PA0–PA4` to inputs
(`DDRA=$E0`) before sampling joystick port 2 active-low from CIA1 PRA
(`$DC00` bits 0–4), restores `DDRA=$FF` for the keyboard scan, and masks
active-low row bits sampled on PRB (`$DC01`) while columns are released out
of `input_key_cols[]` so a joystick cannot ghost keyboard hotkeys. The idle
port state is set in `input_init()`, and the diagnostic label shows
`RAW JOY $DC00/01`. Add the `20_joystick_port2` VICE test scenario, which
drives real port-2 line levels through VICE's joyport I/O simulation (`jpdb`)
with watchpoints stepping every direction, fire, all pressed and release;
the test checks exact raw PRA values, decoded held/edge actions and masked
keyboard columns, while a conditional `$DC00` load tracepoint requires
`DDRA=$E0` for all 7 reads. Update the controller/testing docs. Production
map: code 36,655 B (+5), data 1,776 B, BSS 3 B, 238 B free before the
unchanged 704 B stack; largest scripted hook build 36,879 B code / 1,788 B
data / 3 B BSS with 2 B before the stack; PRG 51,201 B. Verified `make test`
(46 engine + 4 UI text tests, rules 1,500/0, AI 401/0), `make d64` and
`make vice-test` (29/29 checks, 0 failures).
