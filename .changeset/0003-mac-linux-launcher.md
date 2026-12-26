---
"zoliky64": patch
---

Add `zoliky64.sh`, a simple launcher for macOS and Linux: it builds
`build/zoliky64.prg` with `make` if missing, creates the D64 with `c1541`
when available, locates VICE (`x64sc`) on `PATH` or in `/Applications/VICE*/bin`
(overridable with `X64SC=`) and boots the game with the disk attached on
drive 8 so settings, high scores and saved games persist.
