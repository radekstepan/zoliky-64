#include "ai.h"
#include <string.h>

#define MAX_AI_HAND   13                         /* CPU starts with 12 cards and draws one */
#define MAX_CAND      392
#define MEMO_SIZE     512

/* ---------- working memory (BSS, reused every CPU turn) ----------
 * The large arrays live in "bss_ai" ($A51B-$B9FB in production, the RAM under
 * the BASIC ROM, see main.c). It is visible while the KERNAL ROM is banked out
 * ($01=$35/$36, normal gameplay), so no extra banking is needed here. On the
 * host build the section pragmas are ignored by the compiler. */
#pragma section( bss_ai, 0, , , bss )
#pragma bss(bss_ai)
static struct {
    uint16_t mask[MAX_CAND];
    uint16_t next[MAX_CAND];
    uint8_t  pts[MAX_CAND];
    uint8_t  info[MAX_CAND];
    uint16_t memo_key[MEMO_SIZE];
    uint8_t  memo_p0[MEMO_SIZE];
    uint8_t  memo_p1[MEMO_SIZE];
    uint8_t  memo_hi[MEMO_SIZE];   /* low nibble: v0 cards, high nibble: v1 cards */
    uint8_t  disc_cnt[52];
    uint8_t  disc_dead[52];
} ai_ram;

uint16_t ai_work_used;
uint8_t  ai_budget_hits;
uint16_t ai_cand_limit;
static uint16_t ai_head[MAX_AI_HAND];
static uint16_t ai_gen_count;
static bool     ai_has_opened;
static uint8_t  ai_hand_n;
#pragma bss(bss)

#define AI_STATIC_ASSERT(name, cond) typedef char ai_assert_##name[(cond) ? 1 : -1]
AI_STATIC_ASSERT(max_ai_hand, MAX_AI_HAND <= 15);
AI_STATIC_ASSERT(scratch_game_state, sizeof(ai_ram) >= sizeof(GameState));
AI_STATIC_ASSERT(scratch_seen_tail, sizeof(ai_ram) >= sizeof(GameState) + NUM_CARDS);

#define ai_chunk_mask ai_ram.mask
#define ai_chunk_next ai_ram.next
#define ai_chunk_pts  ai_ram.pts
#define ai_chunk_info ai_ram.info
#define ai_memo_key   ai_ram.memo_key
#define ai_memo_p0    ai_ram.memo_p0
#define ai_memo_p1    ai_ram.memo_p1
#define ai_memo_hi    ai_ram.memo_hi

/* ---------- helpers ---------- */

static uint8_t ctz16(uint16_t m)
{
    uint8_t c = 0;
    while (!(m & 1)) { m >>= 1; c++; }
    return c;
}

#ifdef __C64__
#define AI_INLINE __forceinline static
#else
#define AI_INLINE static inline
#endif
AI_INLINE bool ai_spend(uint8_t units)
{
    ai_work_used = (uint16_t)(ai_work_used + units);
    if (ai_work_used <= AI_WORK_LIMIT) return false;
    ai_budget_hits++;
    return true;
}

static void gen_add(uint16_t mask, uint8_t points, uint8_t cards, uint8_t pureRun)
{
    uint8_t b;
    uint16_t idx;
    if (ai_gen_count >= ai_cand_limit) return;
    if (ai_spend(4)) return;
    b = ctz16(mask);
    idx = ai_gen_count++;
    ai_chunk_mask[idx] = mask;
    ai_chunk_pts[idx] = points;
    ai_chunk_info[idx] = (uint8_t)((cards << 1) | ((!ai_has_opened && pureRun) ? 1 : 0));
    ai_chunk_next[idx] = ai_head[b];
    ai_head[b] = idx;
}

static void gen_set(uint8_t i0, uint8_t i1, uint8_t i2, uint8_t i3, uint8_t pts)
{
    uint16_t mask = (uint16_t)((1u << i0) + (1u << i1) + (1u << i2));
    if (i3 != 0xFF) {
        gen_add((uint16_t)(mask + (1u << i3)), pts, 4, 0);
    } else {
        gen_add(mask, pts, 3, 0);
    }
}

static uint8_t rank_pts(uint8_t rank)
{
    return (rank >= 8) ? 10 : (uint8_t)(rank + 2);
}

static void hand_attrs(const Card *hand, uint8_t n, uint8_t *r, uint8_t *s)
{
    uint8_t i;
    for (i = 0; i < n; i++) {
        uint8_t code = hand[i].id;
        if (code >= 54) code = (uint8_t)(code - 54);
        if (code < 13) { s[i] = 0; r[i] = code; }
        else if (code < 26) { s[i] = 1; r[i] = (uint8_t)(code - 13); }
        else if (code < 39) { s[i] = 2; r[i] = (uint8_t)(code - 26); }
        else if (code < 52) { s[i] = 3; r[i] = (uint8_t)(code - 39); }
        else { s[i] = 0; r[i] = 0xFF; }
    }
}

static void gen_run_nat(uint16_t mask, uint8_t len, const uint8_t *sc,
                        uint8_t start, const uint8_t *r)
{
    uint8_t q, rs[5];
    for (q = 0; q < len; q++) rs[q] = r[sc[start + q]];
    for (q = 1; q < len; q++) {
        if (rs[q] != (uint8_t)(rs[q - 1] + 1)) break;
    }
    if (q == len) {
        uint8_t pts = 0;
        for (q = 0; q < len; q++) pts = (uint8_t)(pts + rank_pts(rs[q]));
        gen_add(mask, pts, len, 1);
        return;
    }
    if (rs[len - 1] != RANK_ACE) return;
    for (q = 0; q + 1 < len; q++) {
        if (rs[q] != q) return;
    }
    {
        uint8_t pts = 1;
        for (q = 0; q + 1 < len; q++) pts = (uint8_t)(pts + q + 2);
        gen_add(mask, pts, len, 1);
    }
}

/* find all possible melds, mirroring zoliky-95 AiSolver.findAllPossibleMelds */
static void generate_melds(const Card *hand, uint8_t n)
{
    uint8_t r[MAX_AI_HAND], s[MAX_AI_HAND];
    uint8_t jokers[MAX_AI_HAND];
    uint8_t nj = 0;
    uint8_t i, rk, su, k, a, b, c;
    uint16_t len;

    hand_attrs(hand, n, r, s);
    for (i = 0; i < n; i++) {
        if (r[i] == 0xFF) jokers[nj++] = i;
    }

    /* 1. sets (same rank, different suits, 3-4 cards) */
    for (rk = 0; rk < NUM_RANKS; rk++) {
        uint8_t grp[MAX_AI_HAND];
        uint8_t g = 0;
        for (i = 0; i < n; i++) {
            if (r[i] == rk) grp[g++] = i;
        }
        if (g >= 3) {
            uint8_t rv = rank_pts(rk);
            uint8_t p3 = (uint8_t)(rv + rv + rv);
            uint8_t p4 = (uint8_t)(rv << 2);
            for (a = 0; a < g; a++) {
                uint8_t sa = s[grp[a]];
                for (b = (uint8_t)(a + 1); b < g; b++) {
                    uint8_t sb = s[grp[b]];
                    if (sa == sb) continue;
                    for (c = (uint8_t)(b + 1); c < g; c++) {
                        uint8_t scs = s[grp[c]];
                        if (scs == sa || scs == sb) continue;
                        gen_set(grp[a], grp[b], grp[c], 0xFF, p3);
                        for (k = (uint8_t)(c + 1); k < g; k++) {
                            uint8_t sk = s[grp[k]];
                            if (sk == sa || sk == sb || sk == scs) continue;
                            gen_set(grp[a], grp[b], grp[c], grp[k], p4);
                        }
                    }
                }
            }
        }
        if (g >= 2 && nj >= 1) {
            uint8_t rv = rank_pts(rk);
            uint8_t p3 = (uint8_t)(rv + rv + rv);
            uint8_t p4 = (uint8_t)(rv << 2);
            for (i = 0; i < nj; i++) {
                uint8_t jk = jokers[i];
                for (a = 0; a < g; a++) {
                    uint8_t sa = s[grp[a]];
                    for (b = (uint8_t)(a + 1); b < g; b++) {
                        uint8_t sb = s[grp[b]];
                        if (sa == sb) continue;
                        gen_set(grp[a], grp[b], jk, 0xFF, p3);
                        for (c = (uint8_t)(b + 1); c < g; c++) {
                            uint8_t scs = s[grp[c]];
                            if (scs == sa || scs == sb) continue;
                            gen_set(grp[a], grp[b], grp[c], jk, p4);
                        }
                    }
                }
            }
        }

    }

    /* 2. runs (same suit, consecutive, 3-5 cards, or one joker + two cards) */
    for (su = 0; su < NUM_SUITS; su++) {
        uint8_t sc[MAX_AI_HAND];
        uint8_t m = 0;
        for (i = 0; i < n; i++) {
            if (r[i] != 0xFF && s[i] == su) {
                uint8_t ord = r[i];
                uint8_t j = m;
                while (j > 0 && r[sc[j - 1]] > ord) {
                    sc[j] = sc[j - 1];
                    j--;
                }
                sc[j] = i;
                m++;
            }
        }
        for (len = 3; len <= 5; len++) {
            for (i = 0; i + len <= m; i++) {
                uint8_t q;
                uint16_t mask = 0;
                for (q = 0; q < len; q++) mask = (uint16_t)(mask + (uint16_t)(1u << sc[i + q]));
                gen_run_nat(mask, (uint8_t)len, sc, i, r);
            }
        }
        if (nj > 0) {
            for (i = 0; i < nj; i++) {
                uint8_t jk = jokers[i];
                for (k = 0; k + 1 < m; k++) {
                    uint8_t r0 = r[sc[k]];
                    uint8_t r1 = r[sc[k + 1]];
                    uint8_t d = (uint8_t)(r1 - r0);
                    if (d == 2) {
                        uint16_t mask = (uint16_t)((1u << sc[k]) + (1u << sc[k + 1]) + (1u << jk));
                        uint8_t pts = (uint8_t)(rank_pts(r0) + rank_pts(r0 + 1) + rank_pts(r1));
                        gen_add(mask, pts, 3, 0);
                    }
                    if (d == 1) {
                        uint16_t mask = (uint16_t)((1u << sc[k]) + (1u << sc[k + 1]) + (1u << jk));
                        uint8_t pts = (uint8_t)(rank_pts(r0) + rank_pts(r1) +
                                                rank_pts(r1 < RANK_ACE ? (uint8_t)(r1 + 1) : (uint8_t)(r0 - 1)));
                        gen_add(mask, pts, 3, 0);
                    }
                }
            }
        }
    }
}

static void reset_candidates(void)
{
    uint8_t b;
    for (b = 0; b < MAX_AI_HAND; b++) ai_head[b] = 0xFFFF;
    ai_gen_count = 0;
}

/* ---------- exact solver: maximum (cards, pure run, points) packing ----------
 * For every card mask the solver keeps two values packed as (cards << 8) | points:
 *   v0 = best packing without a pure run
 *   v1 = best packing that contains at least one pure run (0 = impossible)
 * This two-state DP is exact for the lexicographic objective
 * (most cards, then pure run when not opened yet, then points).              */

/* Explicit DFS stack instead of recursion: each recursive dp_solve() call
 * used a 24 B dynamic soft-stack frame, so a 13-card hand needed 14 nested
 * frames (main's 6 B + 14 * 24 = 342 B) against 333 B of usable STACK before
 * 0.1.26, silently using the padding below the stack region. The fixed frame
 * array lives in the compiler's static stack area, so depth is bounded by
 * MAX_AI_HAND + 1 and cannot grow the dynamic stack. */
#define DP_MAX_DEPTH  (MAX_AI_HAND + 1)

typedef struct {
    uint16_t mask;
    uint16_t i;         /* candidate chain head / current candidate */
    uint16_t probe;     /* memo slot to fill on completion */
    uint16_t best0;
    uint16_t best1;
    uint8_t  state;     /* 0 entry, 1 skip pending, 2 scan, 3 candidate pending */
    uint8_t  pad[5];
} DpFrame;

AI_STATIC_ASSERT(dp_frame_size, sizeof(DpFrame) == 16);
AI_STATIC_ASSERT(dp_depth, DP_MAX_DEPTH >= MAX_AI_HAND + 1);

static uint16_t dp_solve(uint16_t mask, uint16_t *out1)
{
    DpFrame frames[DP_MAX_DEPTH];
    uint8_t depth = 1;
    uint16_t r0 = 0, r1 = 0;

    frames[0].mask = mask;
    frames[0].state = 0;

    for (;;) {
        DpFrame *f = &frames[depth - 1];

        if (ai_spend(1)) {
            *out1 = 0;
            return 0;
        }
        if (f->state == 0) {
            uint16_t probe, bit;
            uint8_t hi;

            if (f->mask == 0) {
                r0 = 0;
                r1 = 0;
                goto dp_pop;
            }

            probe = (uint16_t)((f->mask ^ (f->mask >> 5)) & (MEMO_SIZE - 1));
            if (ai_memo_key[probe] == f->mask) {
                hi = ai_memo_hi[probe];
                r1 = (uint16_t)(((uint16_t)(hi >> 4) << 8) | ai_memo_p1[probe]);
                r0 = (uint16_t)(((uint16_t)(hi & 0x0F) << 8) | ai_memo_p0[probe]);
                goto dp_pop;
            }
            f->probe = probe;
            bit = (uint16_t)(f->mask & (uint16_t)(-(int16_t)f->mask));
            f->i = ai_head[ctz16(bit)];
            f->state = 1;
            frames[depth].mask = (uint16_t)(f->mask ^ bit);
            frames[depth].state = 0;
            depth++;
            continue;
        }

        {
            uint16_t i = f->i;
            while (i != 0xFFFF) {
                uint16_t cm;
                if (ai_spend(1)) {
                    *out1 = 0;
                    return 0;
                }
                cm = ai_chunk_mask[i];
                if ((cm & f->mask) == cm) {
                    f->i = i;
                    f->state = 3;
                    frames[depth].mask = (uint16_t)(f->mask ^ cm);
                    frames[depth].state = 0;
                    depth++;
                    goto dp_next;
                }
                i = ai_chunk_next[i];
            }
            {
                ai_memo_key[f->probe] = f->mask;
                ai_memo_p0[f->probe] = (uint8_t)f->best0;
                ai_memo_p1[f->probe] = (uint8_t)f->best1;
                ai_memo_hi[f->probe] = (uint8_t)((uint8_t)(f->best0 >> 8) | (uint8_t)((f->best1 >> 8) << 4));
            }
            r0 = f->best0;
            r1 = f->best1;
        }

dp_pop:
        depth--;
        if (depth == 0) {
            *out1 = r1;
            return r0;
        }
        {
            DpFrame *p = &frames[depth - 1];
            if (p->state == 1) {
                p->best0 = r0;
                p->best1 = r1;
                p->state = 2;
            } else {
                uint16_t i = p->i;
                uint8_t info = ai_chunk_info[i];
                uint16_t add = (uint16_t)(((uint16_t)(info >> 1) << 8) | ai_chunk_pts[i]);
                if (info & 1) {
                    uint16_t rb = (r1 >= r0) ? r1 : r0;
                    uint16_t v = (uint16_t)(rb + add);
                    if (v > p->best1) p->best1 = v;
                } else {
                    uint16_t v = (uint16_t)(r0 + add);
                    if (v > p->best0) p->best0 = v;
                    if (r1 != 0) {
                        v = (uint16_t)(r1 + add);
                        if (v > p->best1) p->best1 = v;
                    }
                }
                p->i = ai_chunk_next[i];
                p->state = 2;
            }
        }
dp_next:
        ;
    }
}

static void decode_candidate(const Card *hand, uint16_t cm, Card *out, uint8_t *outLen)
{
    uint8_t i, len = 0;
    for (i = 0; i < ai_hand_n; i++) {
        if (cm & (uint16_t)(1u << i)) {
            out[len] = hand[i];
            out[len].rep = NO_REP;
            len++;
        }
    }
    *outLen = len;
}

/* reconstruct the optimal meld set; wantPure selects the v1 or v0 solution */
static void reconstruct(const Card *hand, uint16_t full_mask, bool wantPure, AiMove *out)
{
    uint16_t mask = full_mask;
    uint16_t target;
    uint8_t count = 0;
    uint16_t r1;

    {
        uint16_t r0 = dp_solve(full_mask, &r1);
        target = wantPure ? r1 : r0;
    }

    while (mask && count < MAX_AI_MELDS) {
        uint8_t b;
        if (ai_work_used > AI_WORK_LIMIT) { out->meldCount = 0; return; }
        b = ctz16(mask);
        uint16_t bit = (uint16_t)(1u << b);
        uint16_t skip0, skip1, skip;
        uint16_t i;
        bool found = false;

        skip0 = dp_solve((uint16_t)(mask ^ bit), &skip1);
        skip = wantPure ? skip1 : skip0;
        if (skip == target) {
            mask ^= bit;
            continue;
        }
        for (i = ai_head[b]; i != 0xFFFF; i = ai_chunk_next[i]) {
            uint16_t cm = ai_chunk_mask[i];
            if ((cm & mask) != cm) continue;
            {
                uint16_t r0, rv1, add;
                uint8_t info = ai_chunk_info[i];
                r0 = dp_solve((uint16_t)(mask ^ cm), &rv1);
                add = (uint16_t)(((uint16_t)(info >> 1) << 8) | ai_chunk_pts[i]);
                if (info & 1) {
                    uint16_t rb;
                    bool remPure;
                    if (!wantPure) continue;
                    /* remainder can be either state; same choice as in dp_solve */
                    if (rv1 != 0 && rv1 >= r0) { rb = rv1; remPure = true; }
                    else { rb = r0; remPure = false; }
                    if ((uint16_t)(rb + add) == target) {
                        decode_candidate(hand, cm, out->melds[count], &out->meldLen[count]);
                        count++;
                        mask ^= cm;
                        target = rb;
                        wantPure = remPure;
                        found = true;
                        break;
                    }
                } else {
                    if (wantPure) {
                        if (rv1 != 0 && (uint16_t)(rv1 + add) == target) {
                            decode_candidate(hand, cm, out->melds[count], &out->meldLen[count]);
                            count++;
                            mask ^= cm;
                            target = rv1;
                            found = true;
                            break;
                        }
                    } else {
                        if ((uint16_t)(r0 + add) == target) {
                            decode_candidate(hand, cm, out->melds[count], &out->meldLen[count]);
                            count++;
                            mask ^= cm;
                            target = r0;
                            found = true;
                            break;
                        }
                    }
                }
            }
        }
        if (!found) mask ^= bit;
    }
    out->meldCount = count;
}

/* ---------- joker swaps on table sets (zoliky-95 AiSolver.findJokerSwaps) ---------- */

static void find_joker_swaps(const GameState *g, AiMove *out)
{
    uint8_t mi, i, s;

    for (mi = 0; mi < g->meldCount; mi++) {
        uint8_t len = g->meldLen[mi];
        uint8_t jokerIdx = NO_CARD;
        uint8_t non = 0, rank0 = 0, rank1 = 0, suitMask = 0;

        for (i = 0; i < len; i++) {
            const Card *c = &g->melds[mi][i];
            if (card_is_joker(c)) {
                if (jokerIdx == NO_CARD) jokerIdx = i;
            } else {
                uint8_t r = card_rank(c);
                if (non == 0) rank0 = r;
                else if (non == 1) rank1 = r;
                non++;
                suitMask |= (uint8_t)(1 << card_suit(c));
            }
        }
        if (jokerIdx == NO_CARD) continue;
        if (non < 2 || rank0 != rank1) continue;   /* only sets */
        if (non < 3) continue;                      /* set must become complete (4 suits) */

        for (s = 0; s < NUM_SUITS; s++) {
            if (!(suitMask & (uint8_t)(1 << s))) break;
        }
        if (s >= NUM_SUITS) continue;

        for (i = 0; i < g->cCount; i++) {
            const Card *hc = &g->cHand[i];
            if (!card_is_joker(hc) && card_rank(hc) == rank0 && card_suit(hc) == s) {
                out->swapMeld[out->swapCount] = mi;
                out->swapCard[out->swapCount] = hc->id;
                out->swapCount++;
                return;     /* zoliky-95 only ever applies swaps[0] */
            }
        }
    }
}

/* ---------- discard heuristic (zoliky-95 AiSolver.pickBestDiscard) ---------- */

static bool observed_bit(const GameState *g, uint8_t id)
{
    return ((g->observed[id >> 3] >> (id & 7)) & 1) != 0;
}

static bool fits_on_table(const GameState *g, const Card *card)
{
    uint8_t mi;
    for (mi = 0; mi < g->meldCount; mi++) {
        uint8_t len = g->meldLen[mi];
        Card tmp[MAX_MELD_CARDS];
        if (ai_spend(24)) return false;
        if (len + 1 > MAX_MELD_CARDS) continue;
        memcpy(tmp, g->melds[mi], (unsigned int)len * sizeof(Card));
        tmp[len] = *card;
        tmp[len].rep = NO_REP;
        if (rules_validate(tmp, (uint8_t)(len + 1)).valid) return true;
    }
    return false;
}

static void pick_best_discard(const GameState *g, const Card *hand, uint8_t n, Card *outCard, bool *has)
{
    uint8_t cr[MAX_AI_HAND], cs[MAX_AI_HAND], njIdx[MAX_AI_HAND];
    uint8_t fit_cache[52];
    uint8_t nj = 0;
    uint8_t i, k, q, s;
    uint8_t *cnt = ai_ram.disc_cnt;
    uint8_t *dead = ai_ram.disc_dead;
    int16_t bestScore = 0;
    uint8_t bestIdx = 0;
    bool first = true;

    *has = false;
    if (n == 0) return;

    hand_attrs(hand, n, cr, cs);
    for (i = 0; i < n; i++) {
        if (cr[i] != 0xFF) njIdx[nj++] = i;
    }
    if (nj == 0) {
        *outCard = hand[0];
        outCard->rep = NO_REP;
        *has = true;
        return;
    }
    if (g->difficulty == DIFF_EASY) {
        *outCard = hand[njIdx[rng_next() % nj]];
        outCard->rep = NO_REP;
        *has = true;
        return;
    }

    memset(cnt, 0, 52);
    for (i = 0; i < g->meldCount; i++) {
        for (k = 0; k < g->meldLen[i]; k++) {
            uint8_t code = g->melds[i][k].id;
            if (code >= 54) code = (uint8_t)(code - 54);
            if (code < 52) cnt[code]++;
        }
    }
    for (i = 0; i < 52; i++) dead[i] = (cnt[i] >= 2) ? 1 : 0;
    if (g->difficulty == DIFF_HARD) memset(fit_cache, 0, sizeof(fit_cache));

    for (k = 0; k < nj; k++) {
        uint8_t ci = njIdx[k];
        uint8_t rank = cr[ci];
        uint8_t suit = cs[ci];
        int16_t synergy = 0;
        int8_t dir;

        uint8_t sameRank = 0, suitMask = (uint8_t)(1 << suit);
        for (q = 0; q < nj; q++) {
            if (q == k) continue;
            uint8_t oi = njIdx[q];
            if (cr[oi] == rank) {
                sameRank++;
                suitMask |= (uint8_t)(1 << cs[oi]);
            }
        }
        if (sameRank > 0) {
            uint8_t missing = 0, deadMissing = 0;
            for (s = 0; s < NUM_SUITS; s++) {
                if (!(suitMask & (uint8_t)(1 << s))) {
                    missing++;
                    if (dead[s * 13 + rank]) deadMissing++;
                }
            }
            if (missing > 0 && deadMissing == missing) synergy += 1;
            else synergy += (int16_t)(sameRank * 5);
        }

        for (dir = -1; dir <= 1; dir += 2) {
            int8_t target = (int8_t)(rank + dir);
            bool hasNeighbor = false;
            for (q = 0; q < nj; q++) {
                if (q == k) continue;
                uint8_t oi = njIdx[q];
                if (cs[oi] == suit && (int8_t)cr[oi] == target) { hasNeighbor = true; break; }
            }
            if (hasNeighbor) {
                int8_t prevOrder = (rank < target) ? (int8_t)(rank - 1) : (int8_t)(target - 1);
                int8_t nextOrder = (rank > target) ? (int8_t)(rank + 1) : (int8_t)(target + 1);
                bool prevDead = (prevOrder >= 0 && prevOrder < 13) && dead[suit * 13 + (uint8_t)prevOrder];
                bool nextDead = (nextOrder >= 0 && nextOrder < 13) && dead[suit * 13 + (uint8_t)nextOrder];
                synergy += (prevDead && nextDead) ? 1 : 3;
            } else {
                int8_t gapOrder = (int8_t)(target + (target > rank ? 1 : -1));
                if (gapOrder >= 0 && gapOrder < 13) {
                    bool gapNeighbor = false;
                    for (q = 0; q < nj; q++) {
                        if (q == k) continue;
                        uint8_t oi = njIdx[q];
                        if (cs[oi] == suit && (int8_t)cr[oi] == gapOrder) { gapNeighbor = true; break; }
                    }
                    if (gapNeighbor) {
                        if (target >= 0 && target < 13 && dead[suit * 13 + (uint8_t)target]) synergy -= 5;
                        else synergy += 2;
                    }
                }
            }
        }

        int16_t score = (int16_t)(2 * synergy - (int16_t)rank_pts(rank));

        if (g->difficulty == DIFF_HARD) {
            const Card *card = &hand[ci];
            uint8_t code = card->id;
            if (code >= 54) code = (uint8_t)(code - 54);
            if (g->meldCount > 0) {
                uint8_t fc = fit_cache[code];
                if (!fc) {
                    fc = fits_on_table(g, card) ? 2 : 1;
                    fit_cache[code] = fc;
                }
                if (fc == 2) score += (g->pCount <= 2) ? 2000 : 40;
            }
            for (q = 0; q < g->pCount; q++) {
                const Card *oc = &g->pHand[q];
                if (!observed_bit(g, oc->id)) continue;
                if (card_rank(oc) == rank) score += 100;
                if (!card_is_joker(oc) && card_suit(oc) == suit) {
                    int8_t d = (int8_t)((int8_t)card_rank(oc) - (int8_t)rank);
                    if (d >= -1 && d <= 1) score += 100;
                }
            }
        }

        if (first || score < bestScore) {
            bestScore = score;
            bestIdx = ci;
            first = false;
        }
    }

    *outCard = hand[bestIdx];
    outCard->rep = NO_REP;
    *has = true;
}

/* ---------- main entry ---------- */

void ai_cpu_move(const GameState *g, AiMove *out)
{
    uint8_t n = g->cCount;
    const Card *hand = g->cHand;
    uint8_t i, m, k;
    uint16_t full_mask, total;
    uint8_t points, hasPure;
    bool play = false;
    Card rem[MAX_AI_HAND];
    uint8_t remN = 0;

    ai_work_used = 0;
    ai_budget_hits = 0;
    ai_cand_limit = (g->difficulty == DIFF_EASY) ? AI_CAND_EASY :
                    ((g->difficulty == DIFF_MEDIUM) ? AI_CAND_MEDIUM : AI_CAND_HARD);
    memset(out, 0, sizeof(*out));
    out->swapCount = 0;
    out->meldCount = 0;
    out->hasDiscard = false;

    if (n > MAX_AI_HAND) n = MAX_AI_HAND;
    ai_hand_n = n;

    /* 1. look for a joker swap on the table (set swaps only, as zoliky-95) */
    if (g->hasOpenedCpu && g->difficulty != DIFF_EASY) {
        bool skip = (g->difficulty == DIFF_MEDIUM) && ((rng_next() & 0x80) != 0);
        if (!skip) find_joker_swaps(g, out);
    }

    /* 2. exact best meld configuration */
    ai_has_opened = g->hasOpenedCpu;
    reset_candidates();
    generate_melds(hand, n);

    memset(ai_memo_key, 0xFF, sizeof(ai_memo_key));

    full_mask = (uint16_t)((1u << n) - 1u);
    {
        uint16_t v0, v1;
        bool usePure;
        bool canOpen = true;
        if (!g->hasOpenedCpu) {
            uint16_t ci;
            canOpen = false;
            for (ci = 0; ci < ai_gen_count; ci++) {
                if (ai_chunk_info[ci] & 1) { canOpen = true; break; }
            }
        }
        if (!canOpen) {
            out->meldCount = 0;
        } else {
            v0 = dp_solve(full_mask, &v1);
            usePure = (!g->hasOpenedCpu) && v1 != 0 && (v1 >> 8) >= (v0 >> 8);
            total = usePure ? v1 : v0;
            hasPure = usePure ? 1 : 0;
            points = (uint8_t)(total & 255);
            if (!g->hasOpenedCpu) {
                play = (points >= 36 && hasPure);
            } else {
                play = true;
            }
            if (play && total != 0) reconstruct(hand, full_mask, usePure, out);
            else out->meldCount = 0;
        }
    }

    if (ai_work_used > AI_WORK_LIMIT) { play = false; out->meldCount = 0; }

    /* 3. opening rules and difficulty limits (zoliky-95 solve()) */
    if (g->hasOpenedCpu && g->difficulty == DIFF_EASY && out->meldCount > 1) out->meldCount = 1;
    if (!play) out->meldCount = 0;

    /* 4. discard from what is left after the melds that will be played */
    for (i = 0; i < n; i++) {
        bool used = false;
        for (m = 0; m < out->meldCount && !used; m++) {
            for (k = 0; k < out->meldLen[m]; k++) {
                if (out->melds[m][k].id == hand[i].id) { used = true; break; }
            }
        }
        if (!used) rem[remN++] = hand[i];
    }
    pick_best_discard(g, rem, remN, &out->discard, &out->hasDiscard);
}

/* scratch buffer shared with the loader (AI is never running while loading);
 * it lives in bss_ai, which storage.c maps in while loading ($01=$36) */
void *ai_scratch(void)
{
    return (void *)&ai_ram;
}
