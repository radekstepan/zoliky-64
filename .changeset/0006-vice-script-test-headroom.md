---
"zoliky64": patch
---

Give plain scripted VICE test builds 0x100 bytes of test-only headroom
borrowed from the start of the AI region (hook builds keep 0x300 bytes), so
the save/load scenario compiles again after the game-logic regression pass
grew the production engine by 3 bytes. Test-only change; the shipped PRG and
memory map are unchanged.
