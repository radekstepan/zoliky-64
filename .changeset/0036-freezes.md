---
"zoliky64": patch
---

Fix UI freezes, double flashes and the delayed hand-wrap lift. Settings and
high-score writes are now coalesced behind the dirty flag and driven as a
non-blocking IEC job by `storage_tick()` instead of a single synchronous
write: `iec.c` splits the data-channel LISTEN and close-unlisten ATN
handshakes around per-frame `iec_data_ready()` polling of the two long 1541
busy waits (`iec_disk_atn_begin()`, `iec_disk_write_end()`,
`iec_disk_close_begin()`, `iec_disk_unlisten_end()`), so the UI, input and
50 Hz music keep running while settings save; synchronous save/load drains
any pending job before using the bus. Storage-status changes now refresh
only the status row (`disk_status_row()` clears and records `ui_status_seen`;
`settings_draw_status()` / `over_draw_status()`), eliminating the second
full-screen redraw when toggling SFX/music or entering the win screen. Hand
focus wrap queues the old card in `g_handPendL` and redraws the old and new
disjoint 4-column ranges in four frames instead of scanning all 40 columns
for 20 frames. Scripted test boot skips the boot config/save probes except
the read-wedge scenario. Production map: code 37,198 B, data 2,028 B, BSS
0 B, 683 B stack (318 B STACK `$A261–$A39F` / 316 B usable, 365 B static
frames, empty `sstack`), 167 B free before `$A261`; PRG 51,201 B. Tightest
scripted build (`22_read_wedge`, step 99) totals 37,236 B code + 2,028 B
data ending `$A1E0` (129 B free, STACK 316 B / 314 B usable); `30_wide_meld`
(step 27) ends `$A1BE` (163 B free, STACK 354 B / 352 B usable);
`31_title_music` (step 28) ends `$A1AA` (183 B free, 37,166 B code + 2,044 B
data); `27_cpu_ai_budget` (step 22) ends `$A17B` (230 B free), frame-budget
(step 25) ends `$A159` (264 B free) and key-edge (step 26) ends `$A12D`
(308 B free). Verified `make`, `make test` (50 engine + 4 UI text, rules
1,500/0, AI 401/0), `make d64` and full `make vice-test` (40 checks, 0
failures; `28_frame_budget` worst 17,865 cycles <= 19,656, min 509;
`27_cpu_ai_budget` 960,302 cycles, ~48.9 PAL frames; `29_key_edge_redraw`,
`30_wide_meld` and `31_title_music` passed).
