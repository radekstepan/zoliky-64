---
"zoliky64": patch
---

Bound every IEC bus wait and coalesce settings writes. `wait_line_t()` now
uses a short ~25 ms ATN-acknowledge timeout for the initial OPEN command so an
absent drive fails the boot settings/save probes quickly, normal line waits are
bounded and become interruptible after the first 256 polls, and `iec_read()`'s per-bit clock
loops time out after 250 iterations before resetting the bus with
`iec_init()`. The read path yields the raster IRQ at the end of every received
byte, `iec_disk_close()` returns success, and successful writes verify the DOS
error channel (`iec_disk_status_ok()` TALKs channel 15 and requires status
`00`). Settings edits are marked dirty and coalesced into one write flushed
after 30 idle frames or on settings/title/round-over screen exit; the
round-over screen is drawn before the high-score write. Status changes are
shown on settings/round-over (`SAVING TO DISK...`) and failures surface as
`SAVE FAILED - CHECK DRIVE 8!` instead of looking accepted. The AI memo is
packed into 5 bytes per entry and candidate capacity is 392, shifting the
main/bss_ai boundary to `$A50C` so the new code fits in the 64 KB layout
(production: PRG 51,201 B, code 37,307 B, data 1,776 B, BSS 2 B, 704 B stack,
287 B free before the stack; `ai_ram` 5,016 B, `bss_ai` 5,344 B). Add VICE
scenarios `21_no_drive` (`-drive8type 0` fast boot), `22_read_wedge` (drive
reset mid-bit loop recovery), `23_disk_fail` (no-drive error UI), `24_disk_full`
(full-disk status rejection), `25_dos_status` (non-00 error channel rejection)
and `26_cfg_coalesce` (five toggles produce one write), updating the freeze
frames for idle-flushed settings and round-over. Verified `make test` (46
engine tests + 4 UI text tests, rules 1,500/0, AI 401/0), `make d64` and
`make vice-test` (35 checks, 0 failures).
