---
"zoliky64": patch
---

Run automated VICE tests without launching the emulator in the foreground.
Add `tests/vice/x64sc_bg.sh`: on macOS it wraps `x64sc` in a background-only
app bundle (`LSBackgroundOnly`) and starts it with `open -g -n -W`, so the
VICE window never takes focus or appears on top; on Linux it uses `xvfb-run`
when available. Route `run_scenarios.sh`, `run_shot.sh`, `make vice-test` and
`make shots` through it, and make `run_shot.sh` resolve relative PRG and
screenshot paths since the background app does not inherit the caller's
working directory. Interactive `make run` / `./zoliky64.sh` are unchanged.
