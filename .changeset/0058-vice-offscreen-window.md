---
"zoliky64": patch
---

Keep automated VICE test windows from popping over the desktop. The
background launcher `tests/vice/x64sc_bg.sh` now passes `-windowwidth 32
-windowheight 32 -windowxpos -4000 -windowypos -4000` by default (before the
caller's arguments, which can still override them). GTK3/VICE 3.10 on macOS
only has the quartz backend (no broadway), and a hidden or minimised window
stops rendering so `-exitscreenshot` captures a blank frame; a tiny off-screen
window renders the identical screen (verified: 02_human_turn at 25 M cycles
gives `colours=11 ink=25.47%` both with and without the flags, raw PNG
unchanged). Docs (`tests/vice/x64sc_bg.sh` header, `docs/TESTING.md`,
`docs/ARCHITECTURE.md`) describe the new defaults. Automated suites should be
started detached in the background (`nohup ... > log 2>&1 &`).
