---
"zoliky64": patch
---

Audit the game logic against sibling zoliky-95 v1.4.9 and lock it down with
regression tests. `game_init()` now defaults to Normal difficulty like a fresh
zoliky-95 `GameState`; the discard-pickup rule and undo correctly handle card
id 0 (zoliky-95's truthiness check misses it). Host tests grow from 24 to 41
(key joker-hunt deal, rules edges, opening/addition gates, turn-point
recalculation, joker-swap obligations, Jolly Hand, CPU split turn, AI
difficulties/opponent tracking/dead cards, state-preserving errors, and
full-state invariants in the random simulation). Add a differential rules test
(`diff_rules`, 1,500 exported validate/organise cases), fix `diff_ai`'s
known-card duplication bug and add its regression case, correct the
documentation's ace value (10, not 11), and update memory-map sizes.
