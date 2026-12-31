#include "ai.h"
#include <string.h>

#define MAX_AI_HAND   13                         /* CPU starts with 12 cards and draws one */
#pragma section( ai_code, 0 )

#define MAX_CAND      392
#define AI_BEAM_WIDTH 16

/* ---------- working memory (BSS, reused every CPU turn) ----------
 * The working arrays live in "bss_ai" ($A51B-$B9F8 in production, the RAM
 * under the BASIC ROM, see main.c). It is visible while the KERNAL ROM is
 * banked out ($01=$35/$36, normal gameplay), so no extra banking is needed
 * here. On the host build the section pragmas are ignored by the compiler. */
#pragma section( bss_ai, 0, , , bss )
#pragma bss(bss_ai)
typedef struct {
    uint16_t mask;                  /* cards used */
    uint16_t sel[MAX_AI_MELDS];     /* selected candidate masks */
    uint16_t score;                 /* (cards << 8) | points */
    uint8_t  pure;                  /* contains a pure run */
    uint8_t  nsel;
} AiBeamState;

static struct {
    uint16_t  mask[MAX_CAND];
    uint8_t   meta[MAX_CAND];       /* (points << 1) | pureRun */
    AiBeamState beam_a[AI_BEAM_WIDTH];
    AiBeamState beam_b[AI_BEAM_WIDTH];
    AiBeamState beam_c[AI_BEAM_WIDTH];
    /* scratch for the hard engine */
    uint8_t   dead[7];              /* 52-bit visible-dead mask */
    uint8_t   seen[7];              /* 52-bit count>=1 mask */
    uint8_t   fit[MAX_AI_HAND];     /* per-hand-index fits-table cache */
    Card      hand_tmp[MAX_AI_HAND];/* working hand */
    Card      over[MAX_MELD_CARDS]; /* table meld override during a swap trial */
    uint8_t   over_idx;             /* 0xFF = no override */
    uint8_t   over_len;
    AiMove    plan;                 /* scratch plan for swap trials/draw choice */
} ai_ram;

uint16_t ai_work_used;
uint8_t  ai_budget_hits;
uint16_t ai_cand_limit;
static uint16_t ai_gen_count;
static bool     ai_has_opened;
static uint8_t  ai_hand_n;
#pragma bss(bss)

#define AI_STATIC_ASSERT(name, cond) typedef char ai_assert_##name[(cond) ? 1 : -1]
AI_STATIC_ASSERT(max_ai_hand, MAX_AI_HAND <= 15);
AI_STATIC_ASSERT(scratch_game_state, sizeof(ai_ram) >= sizeof(GameState));
AI_STATIC_ASSERT(scratch_seen_tail, sizeof(ai_ram) >= sizeof(GameState) + NUM_CARDS);

#define ai_chunk_mask ai_ram.mask
#define ai_chunk_meta ai_ram.meta

/* ---------- basic helpers ---------- */

#ifdef __C64__
#define AI_INLINE __forceinline static
#define AI_NOINLINE __noinline
#else
#define AI_INLINE static inline
#define AI_NOINLINE
#endif

AI_INLINE bool ai_spend(uint8_t units)
{
    ai_work_used = (uint16_t)(ai_work_used + units);
    if (ai_work_used <= AI_WORK_LIMIT) return false;
    ai_budget_hits++;
    return true;
}


#pragma code( ai_code )
static void gen_add(uint16_t mask, uint8_t points, bool pureRun)
{
    uint16_t idx;
    if (ai_gen_count >= ai_cand_limit) return;
    if (ai_spend(4)) return;
    idx = ai_gen_count++;
    ai_chunk_mask[idx] = mask;
    ai_chunk_meta[idx] = (uint8_t)((points << 1) | ((!ai_has_opened && pureRun) ? 1 : 0));
}
#pragma code( code )

static uint8_t rank_pts(uint8_t rank)
{
    return (rank >= 8) ? 10 : (uint8_t)(rank + 2);
}

static uint8_t pos_pts(int8_t p, bool ace_low)
{
    if (p < 0) return 1;
    return rank_value((uint8_t)p, ace_low);
}

#pragma code( ai_code )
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
#pragma code( code )

/* ---------- candidate generation ---------- */

/* One natural rank + joker subset set. Natural cards already have distinct
 * suits; jokers fill the missing suits. */
#pragma code( ai_code )
static void gen_set_combo(uint16_t nmask, uint8_t nc, uint8_t rv,
                          const uint8_t *jk, uint8_t nj)
{
    uint8_t lim, jm, q, k, total;
    uint16_t jmask;

    if (ai_gen_count >= ai_cand_limit) return;
    lim = (uint8_t)(1u << nj);
    for (jm = 0; jm < lim; jm++) {
        k = 0;
        jmask = 0;
        for (q = 0; q < nj; q++) {
            if (jm & (1u << q)) {
                k++;
                jmask = (uint16_t)(jmask + (1u << jk[q]));
            }
        }
        total = (uint8_t)(nc + k);
        if (total < 3 || total > 4) continue;
        gen_add((uint16_t)(nmask + jmask), (uint8_t)(rv * total), false);
        if (ai_gen_count >= ai_cand_limit) return;
    }
}
#pragma code( code )

static void generate_sets(const uint8_t *r, const uint8_t *s, uint8_t n,
                          const uint8_t *jokers, uint8_t nj)
{
    uint8_t rk, i, a, b, c, d, g;
    uint8_t grp[MAX_AI_HAND];

    for (rk = 0; rk < NUM_RANKS; rk++) {
        uint8_t rv;
        g = 0;
        for (i = 0; i < n; i++) {
            if (r[i] == rk) grp[g++] = i;
        }
        if (g == 0) continue;
        rv = rank_pts(rk);

        for (a = 0; a < g; a++) {
            uint8_t sa = s[grp[a]];
            gen_set_combo((uint16_t)(1u << grp[a]), 1, rv, jokers, nj);
            for (b = (uint8_t)(a + 1); b < g; b++) {
                uint8_t sb = s[grp[b]];
                if (sa == sb) continue;
                gen_set_combo((uint16_t)((1u << grp[a]) + (1u << grp[b])), 2, rv, jokers, nj);
                for (c = (uint8_t)(b + 1); c < g; c++) {
                    uint8_t sc = s[grp[c]];
                    if (sc == sa || sc == sb) continue;
                    gen_set_combo((uint16_t)((1u << grp[a]) + (1u << grp[b]) + (1u << grp[c])),
                                  3, rv, jokers, nj);
                    for (d = (uint8_t)(c + 1); d < g; d++) {
                        uint8_t sd = s[grp[d]];
                        if (sd == sa || sd == sb || sd == sc) continue;
                        gen_set_combo((uint16_t)((1u << grp[a]) + (1u << grp[b]) +
                                                 (1u << grp[c]) + (1u << grp[d])),
                                      4, rv, jokers, nj);
                    }
                }
            }
        }
        if (ai_work_used > AI_WORK_LIMIT) return;
    }
}

/* Points of a natural rank mask + kj jokers, mirroring rules_validate's
 * try_sequence (high interpretation first, then ace-low). */
#pragma code( ai_code )
static bool try_run_pts(uint16_t rmask, uint8_t kj, bool ace_low, uint8_t *out_pts)
{
    uint16_t pm = 0;
    uint8_t rk, pts = 0, gaps = 0, rem;
    int8_t first = 0, last = 0, prev = 0, p;
    bool have = false, add_r = false, add_l = false;

    for (rk = 0; rk < NUM_RANKS; rk++) {
        if (!(rmask & (uint16_t)(1u << rk))) continue;
        p = ace_low ? (rk == RANK_ACE ? -1 : (int8_t)rk) : (int8_t)rk;
        pm = (uint16_t)(pm + (uint16_t)(1u << (uint8_t)(p + 1)));
        pts = (uint8_t)(pts + rank_value(rk, ace_low));
    }
    for (rk = 0; rk < 14; rk++) {
        if (!(pm & (uint16_t)(1u << rk))) continue;
        p = (int8_t)(rk - 1);
        if (!have) {
            first = last = prev = p;
            have = true;
        } else {
            int8_t diff = (int8_t)(p - prev);
            if (diff > 2) return false;
            if (diff == 2) {
                gaps++;
                pts = (uint8_t)(pts + pos_pts((int8_t)(prev + 1), ace_low));
            }
            prev = p;
            last = p;
        }
    }
    if (!have || gaps > kj) return false;
    rem = (uint8_t)(kj - gaps);
    if (rem > 2) return false;
    while (rem > 0) {
        if (!add_r && last < RANK_ACE) {
            last++;
            pts = (uint8_t)(pts + pos_pts(last, ace_low));
            add_r = true;
            rem--;
        } else if (!add_l && first > (ace_low ? -1 : 0)) {
            first--;
            pts = (uint8_t)(pts + pos_pts(first, ace_low));
            add_l = true;
            rem--;
        } else {
            return false;
        }
    }
    *out_pts = pts;
    return true;
}

static uint8_t run_value(uint16_t rmask, uint8_t kj)
{
    uint8_t pts = 0;
    if (try_run_pts(rmask, kj, false, &pts)) return pts;
    if ((rmask & (uint16_t)(1u << RANK_ACE)) &&
        try_run_pts(rmask, kj, true, &pts)) return pts;
    return 0xFF;
}

/* Generate every valid run of 3-5 cards from one suit interval, including
 * ace-low, joker gaps/ends and duplicate-card choices. */
static void gen_run_interval(const uint8_t *sr, const uint8_t *rcnt,
                             const uint8_t ridx[][2], uint8_t s,
                             const uint8_t *jokers, uint8_t nj)
{
    uint16_t rmask = 0;
    uint8_t j, k, total, pts;
    uint8_t chosen[MAX_AI_MELD_LEN];

    if (ai_gen_count >= ai_cand_limit) return;
    for (j = 0; j < s; j++) {
        rmask = (uint16_t)(rmask + (uint16_t)(1u << sr[j]));
    }
    for (k = 0; k <= 4; k++) {
        total = (uint8_t)(s + k);
        if (total < 3 || total > MAX_AI_MELD_LEN || k > nj) continue;
        pts = run_value(rmask, k);
        if (pts == 0xFF) continue;
        for (j = 0; j < s; j++) chosen[j] = 0;
        for (;;) {
            uint8_t lim, jm;
            uint16_t nmask = 0;
            for (j = 0; j < s; j++) {
                nmask = (uint16_t)(nmask + (uint16_t)(1u << ridx[sr[j]][chosen[j]]));
            }
            lim = (uint8_t)(k == 0 ? 1u : (1u << nj));
            for (jm = 0; jm < lim; jm++) {
                uint8_t q, kk = 0;
                uint16_t jmask = 0;
                if (k != 0) {
                    for (q = 0; q < nj; q++) {
                        if (jm & (1u << q)) {
                            kk++;
                            jmask = (uint16_t)(jmask + (uint16_t)(1u << jokers[q]));
                        }
                    }
                    if (kk != k) continue;
                }
                gen_add((uint16_t)(nmask + jmask), pts, k == 0);
                if (ai_gen_count >= ai_cand_limit) return;
            }
            if (ai_work_used > AI_WORK_LIMIT) return;
            j = 0;
            while (j < s) {
                chosen[j]++;
                if (chosen[j] < rcnt[sr[j]]) break;
                chosen[j] = 0;
                j++;
            }
            if (j >= s) break;
        }
        if (ai_work_used > AI_WORK_LIMIT) return;
    }
}
#pragma code( code )

static void generate_runs(uint8_t n, const uint8_t *jokers, uint8_t nj)
{
    uint8_t su, i, rk, lo, hi, cnt;
    uint8_t rcnt[13];
    uint8_t ridx[13][2];
    uint8_t sr[MAX_AI_MELD_LEN];

    for (su = 0; su < NUM_SUITS; su++) {
        memset(rcnt, 0, sizeof(rcnt));
        memset(ridx, 0, sizeof(ridx));
        for (i = 0; i < n; i++) {
            uint8_t code = ai_ram.hand_tmp[i].id;
            if (code >= 54) code = (uint8_t)(code - 54);
            if (code >= 52) continue;
            if ((uint8_t)(code / 13) != su) continue;
            rk = (uint8_t)(code % 13);
            if (rcnt[rk] < 2) {
                ridx[rk][rcnt[rk]] = i;
                rcnt[rk]++;
            }
        }
        /* high runs: tight rank intervals of length 1..5 with natural endpoints */
        for (lo = 0; lo < NUM_RANKS; lo++) {
            if (rcnt[lo] == 0) continue;
            for (hi = lo; hi < NUM_RANKS && hi < (uint8_t)(lo + 5); hi++) {
                if (rcnt[hi] == 0) continue;
                cnt = 0;
                for (rk = lo; rk <= hi; rk++) {
                    if (rcnt[rk]) sr[cnt++] = rk;
                }
                gen_run_interval(sr, rcnt, ridx, cnt, jokers, nj);
                if (ai_gen_count >= ai_cand_limit) return;
            }
        }
        /* ace-low runs containing Ace + 2..5 */
        if (rcnt[RANK_ACE]) {
            for (hi = 0; hi < 4; hi++) {
                uint8_t rank = hi; /* ranks 0..3 = 2..5, low positions 1..4 */
                if (rcnt[rank] == 0) continue;
                sr[0] = RANK_ACE;
                cnt = 1;
                for (rk = 0; rk <= rank; rk++) {
                    if (rcnt[rk]) sr[cnt++] = rk;
                }
                gen_run_interval(sr, rcnt, ridx, cnt, jokers, nj);
                if (ai_gen_count >= ai_cand_limit) return;
            }
        }
        if (ai_work_used > AI_WORK_LIMIT) return;
    }
}

static void generate_melds(const uint8_t *r, const uint8_t *s, uint8_t n)
{
    uint8_t jokers[MAX_AI_HAND];
    uint8_t nj = 0, i;

    for (i = 0; i < n; i++) {
        if (r[i] == 0xFF) jokers[nj++] = i;
    }
    generate_sets(r, s, n, jokers, nj);
    if (ai_work_used > AI_WORK_LIMIT || ai_gen_count >= ai_cand_limit) return;
    generate_runs(n, jokers, nj);
}

static void decode_candidate(const uint16_t cm, Card *out, uint8_t *outLen)
{
    uint8_t i, len = 0;
    for (i = 0; i < ai_hand_n; i++) {
        if (cm & (uint16_t)(1u << i)) {
            out[len] = ai_ram.hand_tmp[i];
            out[len].rep = NO_REP;
            len++;
        }
    }
    rules_organize(out, len);
    *outLen = len;
}

static void reset_candidates(void)
{
    ai_gen_count = 0;
}

static uint8_t card_count(uint16_t m)
{
    uint8_t n = 0;
    while (m) { n = (uint8_t)(n + (m & 1)); m >>= 1; }
    return n;
}

/* Approximate bounded solver: beam-search across disjoint candidate melds.
 * The beam keeps the top AI_BEAM_WIDTH packings by (cards, points), with
 * pure-run preference on ties. It is exact when the beam does not fill and
 * preserves a legal partial result if the work budget trips. */
static bool solve_melds(bool opened, AiMove *out)
{
    AiBeamState *cur, *gen, *dst, *tmp;
    uint16_t ci;
    uint8_t nold = 1, pass;
    uint16_t best_score = 0;
    uint8_t best = 0xFF;
    bool any_pure = false;
    uint8_t i, j, q;

    if (!opened) {
        for (ci = 0; ci < ai_gen_count; ci++) {
            if (ai_chunk_meta[ci] & 1) { any_pure = true; break; }
        }
        if (!any_pure) { out->meldCount = 0; return true; }
    }

    cur = ai_ram.beam_a;
    gen = ai_ram.beam_b;
    dst = ai_ram.beam_c;
    cur[0].mask = 0;
    cur[0].score = 0;
    cur[0].pure = 0;
    cur[0].nsel = 0;

    for (pass = 0; pass < (opened ? 1 : 2); pass++) {
        for (ci = 0; ci < ai_gen_count; ci++) {
            uint16_t cm = ai_chunk_mask[ci];
            uint8_t meta = ai_chunk_meta[ci];
            uint16_t cscore;
            uint8_t cpure, nnew = 0, outn = 0;
            bool stop = false;

            if (!opened) {
                bool ispure = (meta & 1) != 0;
                if (pass == 0 && !ispure) continue;
                if (pass == 1 && ispure) continue;
            }
            cscore = (uint16_t)(((uint16_t)card_count(cm) << 8) | (uint8_t)(meta >> 1));
            cpure = (uint8_t)(meta & 1);

            for (i = 0; i < nold; i++) {
                if (ai_spend(1)) { stop = true; break; }
                if ((cur[i].mask & cm) == 0 && cur[i].nsel < MAX_AI_MELDS) {
                    AiBeamState st = cur[i];
                    st.mask = (uint16_t)(st.mask | cm);
                    st.score = (uint16_t)(st.score + cscore);
                    st.pure = (uint8_t)(st.pure | cpure);
                    st.sel[st.nsel++] = cm;
                    gen[nnew++] = st;
                }
            }
            if (stop) return false;

            i = 0; j = 0;
            while (outn < AI_BEAM_WIDTH && (i < nold || j < nnew)) {
                AiBeamState *pick;
                bool take_new;
                if (j >= nnew) take_new = false;
                else if (i >= nold) take_new = true;
                else {
                    const AiBeamState *a = &cur[i], *b = &gen[j];
                    take_new = (b->score > a->score) ||
                               (b->score == a->score && b->pure > a->pure);
                }
                pick = take_new ? &gen[j++] : &cur[i++];
                {
                    bool dup = false;
                    for (q = 0; q < outn; q++) {
                        if (dst[q].mask == pick->mask) { dup = true; break; }
                    }
                    if (!dup) dst[outn++] = *pick;
                }
            }
            tmp = cur; cur = dst; dst = gen; gen = tmp;
            nold = outn;
        }
        if (!opened && pass == 0) {
            uint8_t keep = 0;
            for (i = 0; i < nold; i++) {
                if (cur[i].pure) cur[keep++] = cur[i];
            }
            nold = keep;
            if (nold == 0) { out->meldCount = 0; return true; }
        }
    }

    for (i = 0; i < nold; i++) {
        uint8_t cards = (uint8_t)(cur[i].score >> 8);
        uint8_t points = (uint8_t)(cur[i].score & 255);
        bool feasible = opened || (cur[i].pure && points >= 36);
        if (!feasible) continue;
        if (best == 0xFF ||
            cur[i].score > best_score ||
            (cur[i].score == best_score && cur[i].pure > cur[best].pure)) {
            best = i;
            best_score = cur[i].score;
        }
        if (cards == 0 && opened) continue;
    }
    if (best == 0xFF) { out->meldCount = 0; return true; }
    if (cur[best].score == 0) { out->meldCount = 0; return true; }
    out->meldCount = cur[best].nsel;
    {
        uint8_t m;
        for (m = 0; m < out->meldCount; m++) {
            decode_candidate(cur[best].sel[m], out->melds[m], &out->meldLen[m]);
        }
    }
    return true;
}

/* ---------- table/lay-off helpers ---------- */

#pragma code( ai_code )
static bool can_add_to_meld(const GameState *g, const AiMove *plan, uint8_t mi,
                            uint8_t cardId, uint8_t pure_protect)
{
    Card tmp[MAX_MELD_CARDS];
    uint8_t len, q, had = 0;

    if (mi < g->meldCount) {
        if (mi == ai_ram.over_idx) {
            len = ai_ram.over_len;
            if (len > MAX_MELD_CARDS) return false;
            memcpy(tmp, ai_ram.over, (unsigned int)len * sizeof(Card));
        } else {
            len = g->meldLen[mi];
            if (len > MAX_MELD_CARDS) return false;
            memcpy(tmp, g->melds[mi], (unsigned int)len * sizeof(Card));
        }
    } else {
        uint8_t ni = (uint8_t)(mi - g->meldCount);
        if (ni >= plan->meldCount) return false;
        len = plan->meldLen[ni];
        if (len > MAX_MELD_CARDS) return false;
        memcpy(tmp, plan->melds[ni], (unsigned int)len * sizeof(Card));
    }
    if (pure_protect == mi && card_id_is_joker(cardId)) return false;
    for (q = 0; q < plan->addCount; q++) {
        if (plan->addMeld[q] != mi) continue;
        if (len >= MAX_MELD_CARDS) return false;
        tmp[len].id = plan->addCard[q];
        tmp[len].rep = card_id_is_joker(plan->addCard[q]) ? 0xFE : NO_REP;
        len++;
        had = 1;
    }
    if (len >= MAX_MELD_CARDS) return false;
    {
        uint8_t code = card_code_of_id(cardId);
        for (q = len; q > 0; q--)
            if (tmp[q - 1].rep != NO_REP && (had || tmp[q - 1].rep == code)) return false;
    }
    if (ai_spend(12)) return false;
    if (!ai_has_opened && mi >= g->meldCount) {
        MeldInfo before = rules_validate(tmp, len);
        MeldInfo after;
        if (!before.valid) return false;
        tmp[len].id = cardId;
        tmp[len].rep = NO_REP;
        len++;
        after = rules_validate(tmp, len);
        if (!after.valid) return false;
        if (after.points < before.points) return false;
        if (before.type == MELD_RUN && before.pure &&
            !(after.type == MELD_RUN && after.pure)) return false;
        return true;
    }
    tmp[len].id = cardId;
    tmp[len].rep = NO_REP;
    len++;
    return rules_validate(tmp, len).valid;
}
#pragma code( code )

static uint8_t hand_find_id(const Card *hand, uint8_t n, uint8_t id)
{
    uint8_t i;
    for (i = 0; i < n; i++) if (hand[i].id == id) return i;
    return NO_CARD;
}

#pragma code( ai_code )
static void hand_remove_at(Card *hand, uint8_t *n, uint8_t idx)
{
    uint8_t i;
    for (i = idx; i + 1 < *n; i++) hand[i] = hand[i + 1];
    (*n)--;
}
#pragma code( code )

static void remove_planned_melds(AiMove *out, uint8_t *n)
{
    uint8_t m, k, i;
    for (m = 0; m < out->meldCount; m++) {
        for (k = 0; k < out->meldLen[m]; k++) {
            i = hand_find_id(ai_ram.hand_tmp, *n, out->melds[m][k].id);
            if (i != NO_CARD) hand_remove_at(ai_ram.hand_tmp, n, i);
        }
    }
}

#pragma code( ai_code )
static void plan_layoffs(const GameState *g, AiMove *out, uint8_t *n)
{
    uint8_t pure_protect = 0xFF;
    uint8_t m, pure_count = 0;

    if (!ai_has_opened) {
        for (m = 0; m < out->meldCount; m++) {
            MeldInfo mi = rules_validate(out->melds[m], out->meldLen[m]);
            if (mi.type == MELD_RUN && mi.pure) {
                pure_count++;
                pure_protect = (uint8_t)(g->meldCount + m);
            }
        }
        if (pure_count != 1) pure_protect = 0xFF;
    }

    for (;;) {
        bool added = false;
        uint8_t hi, mi, total;
        for (hi = 0; hi < *n && !added; hi++) {
            uint8_t cid = ai_ram.hand_tmp[hi].id;
            total = (uint8_t)(g->meldCount + out->meldCount);
            for (mi = 0; mi < total; mi++) {
                if (out->addCount >= MAX_AI_ADDS) return;
                if (ai_work_used > AI_WORK_LIMIT) return;
                if (can_add_to_meld(g, out, mi, cid, pure_protect)) {
                    out->addMeld[out->addCount] = mi;
                    out->addCard[out->addCount] = cid;
                    out->addCount++;
                    hand_remove_at(ai_ram.hand_tmp, n, hi);
                    added = true;
                    break;
                }
            }
        }
        if (!added) return;
    }
}
#pragma code( code )

/* ---------- discard heuristic ---------- */

static bool observed_bit(const GameState *g, uint8_t id)
{
    return ((g->observed[id >> 3] >> (id & 7)) & 1) != 0;
}

static bool dead_code(uint8_t code)
{
    return (ai_ram.dead[code >> 3] & (uint8_t)(1u << (code & 7))) != 0;
}

#pragma code( ai_code )
static void mark_visible(uint8_t id)
{
    uint8_t code = card_code_of_id(id);
    uint8_t idx, bit;
    if (code >= 52) return;
    idx = (uint8_t)(code >> 3);
    bit = (uint8_t)(1u << (code & 7));
    if (ai_ram.seen[idx] & bit) ai_ram.dead[idx] |= bit;
    else ai_ram.seen[idx] |= bit;
}
#pragma code( code )

static bool fits_table_card(const GameState *g, const AiMove *plan, uint8_t ci,
                            const Card *card)
{
    uint8_t mi, total;
    if (ai_ram.fit[ci]) return ai_ram.fit[ci] == 2;
    if (ai_work_used > AI_WORK_LIMIT) return false;
    total = (uint8_t)(g->meldCount + plan->meldCount);
    for (mi = 0; mi < total; mi++) {
        if (can_add_to_meld(g, plan, mi, card->id, 0xFF)) {
            ai_ram.fit[ci] = 2;
            return true;
        }
    }
    ai_ram.fit[ci] = 1;
    return false;
}

static void pick_discard(const GameState *g, const AiMove *plan, uint8_t n,
                         uint8_t opened, uint8_t diff, Card *outCard, bool *has)
{
    uint8_t cr[MAX_AI_HAND], cs[MAX_AI_HAND];
    uint16_t suit_ranks[NUM_SUITS];
    uint8_t nat[MAX_AI_HAND], nn = 0;
    uint8_t i, mi, k;
    int16_t best = 0;
    uint8_t bestIdx = 0;
    bool first = true;

    *has = false;
    if (n == 0) return;
    hand_attrs(ai_ram.hand_tmp, n, cr, cs);
    memset(suit_ranks, 0, sizeof(suit_ranks));
    for (i = 0; i < n; i++) {
        if (cr[i] != 0xFF) {
            nat[nn++] = i;
            suit_ranks[cs[i]] |= (uint16_t)(1u << cr[i]);
        }
    }
    if (nn == 0) {
        *outCard = ai_ram.hand_tmp[0];
        outCard->rep = NO_REP;
        *has = true;
        return;
    }
    if (diff == DIFF_EASY) {
        i = nat[rng_next() % nn];
        *outCard = ai_ram.hand_tmp[i];
        outCard->rep = NO_REP;
        *has = true;
        return;
    }

    memset(ai_ram.seen, 0, sizeof(ai_ram.seen));
    memset(ai_ram.dead, 0, sizeof(ai_ram.dead));
    for (mi = 0; mi < g->meldCount; mi++) {
        if (mi == ai_ram.over_idx) {
            for (k = 0; k < ai_ram.over_len; k++) mark_visible(ai_ram.over[k].id);
        } else {
            uint8_t len = g->meldLen[mi];
            for (k = 0; k < len; k++) mark_visible(g->melds[mi][k].id);
        }
    }
    for (k = 0; k < g->discardLen; k++) mark_visible(g->discard[k].id);
    if (diff == DIFF_HARD) memset(ai_ram.fit, 0, sizeof(ai_ram.fit));

    for (k = 0; k < nn; k++) {
        uint8_t ci = nat[k];
        uint8_t rank = cr[ci];
        uint8_t suit = cs[ci];
        int16_t synergy = 0;
        uint8_t same_rank = 0, suit_mask = (uint8_t)(1u << suit);
        uint8_t q;

        for (q = 0; q < n; q++) {
            if (q == ci || cr[q] == 0xFF) continue;
            if (cr[q] == rank) {
                uint8_t sb = (uint8_t)(1u << cs[q]);
                if (!(suit_mask & sb)) {
                    suit_mask |= sb;
                    same_rank++;
                }
            }
        }
        {
            uint16_t rm = suit_ranks[suit];
            uint8_t add = 0;
            bool hi_adj, lo_adj, ace_adj;
            hi_adj = (rank < RANK_ACE) && (rm & (uint16_t)(1u << (rank + 1)));
            lo_adj = (rank > 0) && (rm & (uint16_t)(1u << (rank - 1)));
            ace_adj = ((rank == RANK_ACE && (rm & 1u)) ||
                       (rank == RANK_TWO && (rm & (uint16_t)(1u << RANK_ACE))));
            if (hi_adj) add++;
            if (lo_adj) add++;
            if (ace_adj) add++;
            synergy += (int16_t)(add * 3);
            if (diff == DIFF_HARD && !opened) synergy += (int16_t)(add * 2);
            if (rank < RANK_ACE && !hi_adj && rank + 2 < NUM_RANKS &&
                (rm & (uint16_t)(1u << (rank + 2)))) {
                if (dead_code((uint8_t)(suit * 13 + rank + 1))) synergy -= 5;
                else synergy += 2;
            }
            if (rank >= 2 && !lo_adj && (rm & (uint16_t)(1u << (rank - 2)))) {
                if (dead_code((uint8_t)(suit * 13 + rank - 1))) synergy -= 5;
                else synergy += 2;
            }
            if (rank == RANK_ACE && (rm & (uint16_t)(1u << 3))) {
                if (dead_code((uint8_t)(suit * 13 + RANK_TWO))) synergy -= 5;
                else synergy += 2;
            }
            if (rank == 3 && (rm & (uint16_t)(1u << RANK_ACE))) {
                if (dead_code((uint8_t)(suit * 13 + RANK_TWO))) synergy -= 5;
                else synergy += 2;
            }
        }
        if (same_rank > 0) {
            uint8_t missing = 0, dead_missing = 0, s;
            for (s = 0; s < NUM_SUITS; s++) {
                if (!(suit_mask & (uint8_t)(1u << s))) {
                    missing++;
                    if (dead_code((uint8_t)(s * 13 + rank))) dead_missing++;
                }
            }
            if (missing > 0 && dead_missing == missing) synergy += 1;
            else synergy += (int16_t)(same_rank * 5);
        }

        {
            int16_t score = (int16_t)(2 * synergy - (int16_t)rank_pts(rank));
            {
                uint8_t code = card_code_of_id(ai_ram.hand_tmp[ci].id);
                for (q = 0; q < n; q++) {
                    if (q != ci && cr[q] != 0xFF &&
                        card_code_of_id(ai_ram.hand_tmp[q].id) == code) {
                        score = (int16_t)(score - 28);
                        break;
                    }
                }
            }
            if (diff == DIFF_HARD) {
                const Card *card = &ai_ram.hand_tmp[ci];
                if (fits_table_card(g, plan, ci, card)) {
                    score += (g->pCount <= 2) ? 2000 : 40;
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
            if (first || score < best) {
                best = score;
                bestIdx = ci;
                first = false;
            }
        }
    }
    *outCard = ai_ram.hand_tmp[bestIdx];
    outCard->rep = NO_REP;
    *has = true;
}


/* ---------- full turn plan ---------- */

/* Plans the action phase from ai_ram.hand_tmp (caller fills it) and writes
 * melds/additions/discard into out. The table override (if over_idx != 0xFF)
 * simulates a joker swap on that meld. */
static bool build_plan(const GameState *g, uint8_t n, bool opened,
                       uint8_t must_id, uint8_t must_joker, bool jolly,
                       AiMove *out, uint16_t *qout)
{
    uint8_t r[MAX_AI_HAND], s[MAX_AI_HAND];
    uint8_t nwork = n;
    uint16_t final_cards;
    uint8_t room;

    memset(out, 0, sizeof(*out));
    ai_hand_n = n;
    ai_has_opened = opened;
    hand_attrs(ai_ram.hand_tmp, n, r, s);

    if (g->round < 3) {
        if (n > 0) {
            pick_discard(g, out, n, opened, g->difficulty, &out->discard, &out->hasDiscard);
        }
        *qout = (uint16_t)((13 - (n - (out->hasDiscard ? 1 : 0))) * 256);
        return true;
    }

    reset_candidates();
    if (n > 0) {
        generate_melds(r, s, n);
    }

    if (n > 0 && ai_gen_count > 0) {
        (void)solve_melds(opened, out);
    }
    if (opened && g->difficulty == DIFF_EASY && out->meldCount > 1) out->meldCount = 1;

    /* never exceed available table slots */
    room = (uint8_t)(MAX_MELDS - g->meldCount);
    if (out->meldCount > room) out->meldCount = room;

    remove_planned_melds(out, &nwork);

    if (g->difficulty == DIFF_HARD && (opened || out->meldCount > 0)) {
        plan_layoffs(g, out, &nwork);
    }

    if (must_id != NO_CARD && hand_find_id(ai_ram.hand_tmp, nwork, must_id) != NO_CARD)
        return false;
    if (must_joker != NO_CARD && hand_find_id(ai_ram.hand_tmp, nwork, must_joker) != NO_CARD)
        return false;
    if (jolly && nwork > 1) return false;

    if (nwork == 0) {
        out->hasDiscard = false;
    } else if (jolly && nwork == 1) {
        out->discard = ai_ram.hand_tmp[0];
        out->discard.rep = NO_REP;
        out->hasDiscard = true;
    } else {
        pick_discard(g, out, nwork, opened, g->difficulty, &out->discard, &out->hasDiscard);
    }

    final_cards = (uint16_t)(nwork - (out->hasDiscard ? 1 : 0));
    *qout = (uint16_t)(((final_cards == 0 ? 8192 : 0)) +
                        (uint16_t)((13 - final_cards) * 256) +
                        (uint16_t)((n - nwork) * 16));
    return true;
}

/* ---------- joker swap candidates ---------- */

#pragma code( ai_code )
static bool make_swap_hand(const GameState *g, uint8_t meldIdx, uint8_t handCardId,
                           uint8_t *n_out, uint8_t *jokerId_out)
{
    uint8_t i, len = g->meldLen[meldIdx], jidx = NO_CARD;
    uint8_t n = g->cCount, m = 0;
    for (i = 0; i < len; i++) {
        if (card_is_joker(&g->melds[meldIdx][i])) { jidx = i; break; }
    }
    if (jidx == NO_CARD) return false;
    {
        uint8_t rep = g->melds[meldIdx][jidx].rep;
        if (rep == NO_REP || rep >= NUM_CARD_CODES) return false;
    }
    {
        MeldInfo cur = rules_validate(g->melds[meldIdx], len);
        if (!cur.valid) return false;
        if (cur.type == MELD_SET && len < 4) return false;
    }
    if (hand_find_id(g->cHand, g->cCount, handCardId) == NO_CARD) return false;
    if (n == 0 || n > MAX_AI_HAND) return false;

    /* override table meld: replace the first joker with the natural card */
    memcpy(ai_ram.over, g->melds[meldIdx], (unsigned int)len * sizeof(Card));
    for (i = 0; i < g->cCount; i++) {
        if (g->cHand[i].id == handCardId) {
            ai_ram.over[jidx] = g->cHand[i];
            ai_ram.over[jidx].rep = NO_REP;
            break;
        }
    }
    rules_organize(ai_ram.over, len);
    if (!rules_validate(ai_ram.over, len).valid) return false;
    ai_ram.over_idx = meldIdx;
    ai_ram.over_len = len;

    /* hand after swap: remove natural, append joker from the table meld */
    for (i = 0; i < g->cCount; i++) {
        if (g->cHand[i].id != handCardId) ai_ram.hand_tmp[m++] = g->cHand[i];
    }
    ai_ram.hand_tmp[m] = g->melds[meldIdx][jidx];
    ai_ram.hand_tmp[m].rep = NO_REP;
    m++;
    *jokerId_out = ai_ram.hand_tmp[m - 1].id;
    sort_hand(ai_ram.hand_tmp, m);
    *n_out = m;
    return true;
}
#pragma code( code )

#pragma code( ai_code )

static AI_NOINLINE bool find_swap_for_meld(const GameState *g, uint8_t mi,
                               uint8_t *card_out, uint8_t *joker_out)
{
    uint8_t i, len = g->meldLen[mi], jidx = NO_CARD, rep;
    MeldInfo cur = rules_validate(g->melds[mi], len);
    if (!cur.valid) return false;
    if (cur.type == MELD_SET && len < 4) return false;
    for (i = 0; i < len; i++) {
        if (card_is_joker(&g->melds[mi][i])) { jidx = i; break; }
    }
    if (jidx == NO_CARD) return false;
    rep = g->melds[mi][jidx].rep;
    if (rep == NO_REP || rep >= NUM_CARD_CODES) return false;
    for (i = 0; i < g->cCount; i++) {
        if (!card_is_joker(&g->cHand[i]) && card_code_of_id(g->cHand[i].id) == rep) {
            *card_out = g->cHand[i].id;
            *joker_out = g->melds[mi][jidx].id;
            return true;
        }
    }
    return false;
}


#pragma code( code )

/* ---------- public entry points ---------- */


#pragma code( ai_code )
uint8_t ai_cpu_draw_choice(const GameState *g)
{
    uint8_t n, i;

    if (g->round < 3) return AI_DRAW_STOCK;
    if (g->difficulty != DIFF_HARD) {
        if (g->discardLen > 0 && card_is_joker(&g->discard[g->discardLen - 1]))
            return AI_DRAW_DISCARD;
        return AI_DRAW_STOCK;
    }

    ai_work_used = 0;
    ai_budget_hits = 0;
    ai_cand_limit = AI_CAND_HARD;

    /* Jolly Hand: only if taking the bottom card produces a legal win. */
    if (g->hasBottom && !g->hasOpenedCpu && g->cCount == 12) {
        uint16_t q;
        for (i = 0; i < 12; i++) ai_ram.hand_tmp[i] = g->cHand[i];
        ai_ram.hand_tmp[12] = g->bottom;
        ai_ram.hand_tmp[12].rep = NO_REP;
        sort_hand(ai_ram.hand_tmp, 13);
        ai_ram.over_idx = 0xFF;
        ai_ram.over_len = 0;
        if (build_plan(g, 13, false, NO_CARD, NO_CARD, true, &ai_ram.plan, &q)) {
            return AI_DRAW_JOLLY;
        }
    }

    if (g->discardLen == 0) return AI_DRAW_STOCK;
    if (g->cCount >= MAX_HAND || g->cCount >= MAX_AI_HAND) return AI_DRAW_STOCK;
    n = g->cCount;
    {
        uint8_t topId = g->discard[g->discardLen - 1].id;
        uint16_t q;
        for (i = 0; i < n; i++) ai_ram.hand_tmp[i] = g->cHand[i];
        ai_ram.hand_tmp[n++] = g->discard[g->discardLen - 1];
        ai_ram.hand_tmp[n - 1].rep = NO_REP;
        sort_hand(ai_ram.hand_tmp, n);
        ai_ram.over_idx = 0xFF;
        ai_ram.over_len = 0;
        if (build_plan(g, n, g->hasOpenedCpu != 0, topId,
                       NO_CARD, false, &ai_ram.plan, &q)) {
            return AI_DRAW_DISCARD;
        }
    }
    return AI_DRAW_STOCK;
}
#pragma code( code )


void ai_cpu_move(const GameState *g, AiMove *out)
{
    uint8_t n = g->cCount;
    uint8_t i, nwork;
    uint16_t best_q = 0;
    bool try_swaps;
    uint8_t must_id;

    ai_work_used = 0;
    ai_budget_hits = 0;
    ai_cand_limit = (g->difficulty == DIFF_EASY) ? AI_CAND_EASY :
                    ((g->difficulty == DIFF_MEDIUM) ? AI_CAND_MEDIUM : AI_CAND_HARD);
    memset(out, 0, sizeof(*out));
    ai_ram.over_idx = 0xFF;
    ai_ram.over_len = 0;

    if (n > MAX_AI_HAND) n = MAX_AI_HAND;
    for (i = 0; i < n; i++) ai_ram.hand_tmp[i] = g->cHand[i];
    must_id = g->drawnFromDiscardId;

    /* build baseline plan */
    if (!build_plan(g, n, g->hasOpenedCpu != 0, must_id, NO_CARD,
                    g->isJollyTurn != 0, out, &best_q)) {
        /* should only happen for impossible CPU draws; keep a legal discard */
        memset(out, 0, sizeof(*out));
        if (n > 0) {
            out->discard = g->cHand[0];
            out->discard.rep = NO_REP;
            out->hasDiscard = true;
        }
    }

    try_swaps = g->hasOpenedCpu && g->difficulty != DIFF_EASY && g->round >= 3;
    if (try_swaps && g->difficulty == DIFF_MEDIUM && (rng_next() & 0x80))
        try_swaps = false;

    if (try_swaps) {
        uint8_t mi;
        for (mi = 0; mi < g->meldCount; mi++) {
            uint8_t hcard, joker, jid;
            uint16_t cq;
            if (!find_swap_for_meld(g, mi, &hcard, &joker)) continue;
            if (make_swap_hand(g, mi, hcard, &nwork, &jid)) {
                if (ai_work_used <= AI_WORK_LIMIT &&
                    build_plan(g, nwork, true, must_id, jid, false, &ai_ram.plan, &cq)) {
                    if (cq > best_q) {
                        *out = ai_ram.plan;
                        best_q = cq;
                        out->swapCount = 1;
                        out->swapMeld[0] = mi;
                        out->swapCard[0] = hcard;
                    }
                }
            }
            ai_ram.over_idx = 0xFF;
            ai_ram.over_len = 0;
            if (g->difficulty != DIFF_HARD) break;
            if (ai_work_used > AI_WORK_LIMIT) break;
        }
    }
}

/* scratch buffer shared with the loader (AI is never running while loading);
 * it lives in bss_ai, which storage.c maps in while loading ($01=$36) */
void *ai_scratch(void)
{
    return (void *)&ai_ram;
}
