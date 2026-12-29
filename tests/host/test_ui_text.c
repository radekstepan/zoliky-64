/*
 * Host-side tests for the bounded UI string builder and card name formatter.
 * Compiled with AddressSanitizer/UBSan by `make test`; exercises every UI
 * card-name caller shape with maximum-length strings and all joker reps.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/game/text.h"
#include "../../src/game/cards.h"
#include "../../src/c64/assets.h"

/* cards.c references rng_next() for shuffle_cards(), not used here */
uint8_t rng_next(void) { return 0; }
void rng_seed(uint16_t seed) { (void)seed; }

static int tests_run, tests_failed;
static const char *cur_test = "";

#define CHECK(cond) do { \
    if (!(cond)) { \
        tests_failed++; \
        printf("  FAIL %s:%d [%s]: %s\n", __FILE__, __LINE__, cur_test, #cond); \
    } \
} while (0)

#define TEST(name) static void name(void)

static int run_test(void (*fn)(void), const char *name)
{
    int before = tests_failed;
    cur_test = name;
    tests_run++;
    fn();
    if (tests_failed == before) printf("ok   %s\n", name);
    else printf("FAIL %s\n", name);
    return tests_failed == before;
}

static Card make_card(uint8_t id, uint8_t rep)
{
    Card c;
    c.id = id;
    c.rep = rep;
    return c;
}

static const char suit_chars[4] = { CH_HEART, CH_SPADE, CH_DIAM, CH_CLUB };

static uint8_t full_card_name(const Card *c, char *out)
{
    uint8_t n = 0;
    uint8_t code = card_code_of_id(c->id);
    bool joker_rep = false;
    if (code >= 52) {
        if (c->rep >= 52) {
            out[n++] = 'J'; out[n++] = 'K'; out[n++] = 'R';
        } else {
            out[n++] = 'J'; out[n++] = 'K'; out[n++] = '(';
            code = c->rep;
            joker_rep = true;
        }
    }
    if (code < 52) {
        uint8_t r = code_rank(code);
        uint8_t s = code_suit(code);
        if (r == 8) {
            out[n++] = '1'; out[n++] = '0';
        } else if (r < 8) {
            out[n++] = (char)('2' + r);
        } else {
            out[n++] = "JQKA"[r - 9];
        }
        out[n++] = suit_chars[s];
        if (joker_rep) out[n++] = ')';
    }
    out[n] = 0;
    return n;
}

/* Guarded heap builder: bytes after the TextBuf object must stay untouched. */
typedef struct {
    TextBuf b;
    uint8_t guard[16];
} GuardedBuf;

static GuardedBuf *guarded_new(void)
{
    GuardedBuf *g = (GuardedBuf *)malloc(sizeof(*g));
    if (!g) {
        printf("out of memory\n");
        exit(1);
    }
    memset(g, 0xA5, sizeof(*g));
    text_reset(&g->b);
    return g;
}

static int guarded_ok(const GuardedBuf *g)
{
    uint8_t i;
    if (g->b.len > TEXT_CAP - 1) return 0;
    if (g->b.data[g->b.len] != 0) return 0;
    if (strlen(g->b.data) != g->b.len) return 0;
    for (i = 0; i < sizeof(g->guard); i++) {
        if (g->guard[i] != 0xA5) return 0;
    }
    return 1;
}

static void guarded_free(GuardedBuf *g)
{
    free(g);
}

TEST(builder_bounds_and_truncation)
{
    GuardedBuf *g = guarded_new();
    char big[128];
    uint8_t i;

    for (i = 0; i < sizeof(big) - 1; i++) big[i] = (char)('A' + (i % 26));
    big[sizeof(big) - 1] = 0;

    text_app(&g->b, big);                       /* 127 chars into 48 B */
    CHECK(g->b.len == TEXT_CAP - 1);
    CHECK(memcmp(g->b.data, big, TEXT_CAP - 1) == 0);
    CHECK(guarded_ok(g));

    /* appending after full is a silent no-op */
    text_app(&g->b, "TAIL");
    CHECK(g->b.len == TEXT_CAP - 1);
    CHECK(guarded_ok(g));

    /* reset and exact boundary */
    text_reset(&g->b);
    CHECK(g->b.len == 0);
    CHECK(g->b.data[0] == 0);
    for (i = 0; i < TEXT_CAP - 1; i++) text_app(&g->b, "x");
    CHECK(g->b.len == TEXT_CAP - 1);
    CHECK(guarded_ok(g));
    text_app(&g->b, "y");
    CHECK(g->b.len == TEXT_CAP - 1);
    CHECK(guarded_ok(g));

    /* empty string append keeps state valid */
    text_reset(&g->b);
    text_app(&g->b, "");
    CHECK(g->b.len == 0);
    CHECK(guarded_ok(g));

    /* number helpers at and past the boundary */
    text_reset(&g->b);
    text_appu(&g->b, 0);
    CHECK(strcmp(g->b.data, "0") == 0);
    text_reset(&g->b);
    text_appu(&g->b, 65535);
    CHECK(strcmp(g->b.data, "65535") == 0);
    text_reset(&g->b);
    text_appi(&g->b, -128);
    CHECK(strcmp(g->b.data, "-128") == 0);
    text_reset(&g->b);
    text_appi(&g->b, 127);
    CHECK(strcmp(g->b.data, "+127") == 0);
    text_reset(&g->b);
    text_apphex(&g->b, 0);
    CHECK(strcmp(g->b.data, "00") == 0);
    text_reset(&g->b);
    text_apphex(&g->b, 0xFF);
    CHECK(strcmp(g->b.data, "FF") == 0);

    /* fill to 45 chars, then a 5-digit number / hex / long string truncates */
    text_reset(&g->b);
    for (i = 0; i < 45; i++) text_app(&g->b, "z");
    text_appu(&g->b, 12345);
    CHECK(g->b.len == TEXT_CAP - 1);
    CHECK(strcmp(g->b.data + 45, "12") == 0);
    CHECK(guarded_ok(g));

    text_reset(&g->b);
    for (i = 0; i < 46; i++) text_app(&g->b, "q");
    text_apphex(&g->b, 0xAB);
    CHECK(g->b.len == TEXT_CAP - 1);
    CHECK(g->b.data[46] == 'A');
    CHECK(guarded_ok(g));

    text_reset(&g->b);
    for (i = 0; i < 44; i++) text_app(&g->b, "m");
    text_appi(&g->b, -128);
    CHECK(g->b.len == TEXT_CAP - 1);
    CHECK(memcmp(g->b.data + 44, "-12", 3) == 0);
    CHECK(guarded_ok(g));

    /* bounded fixed-buffer copy and truncation helpers */
    {
        char dst[8];
        memset(dst, 0x5A, sizeof(dst));
        text_copy(dst, (uint8_t)sizeof(dst), "ABCDEFGHIJ");
        CHECK(strcmp(dst, "ABCDEFG") == 0);
        CHECK((uint8_t)dst[7] == 0);
        memset(dst, 0x5A, sizeof(dst));
        text_copy(dst, 0, "ABC");
        CHECK((uint8_t)dst[0] == 0x5A);
        text_copy(dst, 1, "ABC");
        CHECK(dst[0] == 0 && (uint8_t)dst[1] == 0x5A);
    }
    text_reset(&g->b);
    for (i = 0; i < 46; i++) text_app(&g->b, "r");
    text_trunc(&g->b, 40);
    CHECK(g->b.len == 40 && g->b.data[40] == 0);
    CHECK(guarded_ok(g));

    guarded_free(g);
}

TEST(card_name_all_reps_and_capacity)
{
    uint8_t id, cap;
    uint16_t rep;
    char expected[CARD_NAME_MAX];

    /* Every physical card and every joker representation byte. */
    for (id = 0; id < NUM_CARDS; id++) {
        for (rep = 0; rep < 256; rep++) {
            Card c = make_card(id, (uint8_t)rep);
            uint8_t elen = full_card_name(&c, expected);
            char out[CARD_NAME_MAX];
            uint8_t n;
            memset(out, 0x5A, sizeof(out));
            n = card_name(&c, out, CARD_NAME_MAX);
            CHECK(n == elen);
            CHECK(n <= CARD_NAME_MAX - 1);
            CHECK(strcmp(out, expected) == 0);
            /* bytes after NUL must not have been written */
            if (n < CARD_NAME_MAX) {
                uint8_t k;
                for (k = (uint8_t)(n + 1); k < CARD_NAME_MAX; k++) {
                    CHECK((uint8_t)out[k] == 0x5A);
                }
            }
        }
    }

    /* Explicit worst-case labels. */
    {
        Card c = make_card(52, 8);          /* joker = 10 of hearts */
        char out[CARD_NAME_MAX];
        CHECK(card_name(&c, out, CARD_NAME_MAX) == 7);
        CHECK(strcmp(out, "JK(10\x06)") == 0);
    }
    {
        Card c = make_card(53, 51);         /* joker = ace of clubs */
        char out[CARD_NAME_MAX];
        CHECK(card_name(&c, out, CARD_NAME_MAX) == 6);
        CHECK(strcmp(out, "JK(A\x09)") == 0);
    }
    {
        Card c = make_card(52, NO_REP);
        char out[CARD_NAME_MAX];
        CHECK(card_name(&c, out, CARD_NAME_MAX) == 3);
        CHECK(strcmp(out, "JKR") == 0);
    }
    {
        Card c = make_card(52, 52);         /* corrupt rep byte */
        char out[CARD_NAME_MAX];
        CHECK(card_name(&c, out, CARD_NAME_MAX) == 3);
        CHECK(strcmp(out, "JKR") == 0);
    }

    /* Every output capacity 1..8 truncates safely with exact-size heap
     * allocations so ASan catches any out-of-bounds write. */
    for (cap = 1; cap <= CARD_NAME_MAX; cap++) {
        for (id = 0; id < NUM_CARDS; id++) {
            Card c = make_card(id, (uint8_t)(id % 52));
            char *out = (char *)malloc(cap);
            uint8_t n, elen;
            char full[CARD_NAME_MAX];
            if (!out) { printf("out of memory\n"); exit(1); }
            memset(out, 0x5A, cap);
            elen = full_card_name(&c, full);
            n = card_name(&c, out, cap);
            CHECK(n == ((elen < cap) ? elen : (uint8_t)(cap - 1)));
            CHECK(out[n] == 0);
            CHECK(memcmp(out, full, n) == 0);
            free(out);
        }
    }
    {
        Card c = make_card(52, 8);
        char dummy = 0x5A;
        CHECK(card_name(&c, &dummy, 0) == 0);
        CHECK(dummy == 0x5A);               /* cap 0 writes nothing */
    }
}

typedef struct {
    const char *prefix;
    const char *suffix;
} CallerShape;

TEST(caller_shapes_all_jokers)
{
    static const CallerShape shapes[] = {
        { "PILE: ", " - FIRE OR P: TAKE IT" },
        { "JOLLY CARD: ", " - FIRE OR J: TAKE IT!" },
        { "YOU TOOK ", " - MELD IT THIS TURN!" },
        { "TOOK ", " - MUST MELD IT THIS TURN!" },
        { "DREW ", "" },
        { "YOU DISCARDED ", " - CPU'S TURN" },
        { "CPU DISCARDS ", "" }
    };
    uint8_t si, id;

    for (si = 0; si < sizeof(shapes) / sizeof(shapes[0]); si++) {
        GuardedBuf *g = guarded_new();
        for (id = 0; id < NUM_CARDS; id++) {
            uint16_t rep_limit = card_id_is_joker(id) ? 256 : 1;
            uint16_t ri;
            for (ri = 0; ri < rep_limit; ri++) {
                Card c = make_card(id, rep_limit == 1 ? NO_REP : (uint8_t)ri);
                char full[CARD_NAME_MAX];
                char expected[96];
                size_t flen;
                full_card_name(&c, full);
                memset(g, 0xA5, sizeof(*g));
                text_reset(&g->b);
                text_app(&g->b, shapes[si].prefix);
                text_app_card(&g->b, &c);
                text_app(&g->b, shapes[si].suffix);
                CHECK(guarded_ok(g));
                CHECK(g->b.len <= TEXT_CAP - 1);
                snprintf(expected, sizeof(expected), "%s%s%s",
                         shapes[si].prefix, full, shapes[si].suffix);
                flen = strlen(expected);
                CHECK(g->b.len == ((flen < TEXT_CAP) ? flen : (size_t)(TEXT_CAP - 1)));
                CHECK(memcmp(g->b.data, expected, g->b.len) == 0);
            }
        }
        guarded_free(g);
    }

    /* Near-capacity prefix forces silent truncation of the card name. */
    {
        GuardedBuf *g = guarded_new();
        Card c = make_card(52, 8);
        char padding[TEXT_CAP];
        memset(padding, 'W', 44);
        padding[44] = 0;
        text_app(&g->b, padding);
        text_app_card(&g->b, &c);
        text_app(&g->b, " - SUFFIX");
        CHECK(g->b.len == TEXT_CAP - 1);
        CHECK(memcmp(g->b.data, padding, 44) == 0);
        CHECK(memcmp(g->b.data + 44, "JK(", 3) == 0);
        CHECK(guarded_ok(g));
        guarded_free(g);
    }
}

TEST(diag_all_actions_and_max_strings)
{
    static const char *const held[] = {
        "UP ", "DOWN ", "LEFT ", "RIGHT ", "FIRE ",
        "D ", "P ", "M ", "X ", "J ", "U ", "S ",
        "HELP ", "MENU ", "DEL "
    };
    char expected[96];
    size_t elen = 0;
    uint8_t i, j;
    GuardedBuf *g = guarded_new();

    /* diag_draw_dynamic's old 52-char all-held line overflowed sbufA[48] */
    for (i = 0; i < sizeof(held) / sizeof(held[0]); i++) {
        text_app(&g->b, held[i]);
        elen += strlen(held[i]);
    }
    CHECK(elen > TEXT_CAP - 1);
    CHECK(g->b.len == TEXT_CAP - 1);
    CHECK(memcmp(g->b.data, "UP DOWN LEFT RIGHT FIRE D P M X J U S HELP MENU DEL ",
                 TEXT_CAP - 1) == 0);
    CHECK(guarded_ok(g));

    /* max-length diagnostic strings */
    text_reset(&g->b);
    text_app(&g->b, "RAW JOY $DC00/01: ");
    text_apphex(&g->b, 0xFF);
    text_apphex(&g->b, 0xFF);
    text_app(&g->b, "  SENSE: ");
    text_apphex(&g->b, 0xFF);
    text_apphex(&g->b, 0xFF);
    CHECK(strcmp(g->b.data, "RAW JOY $DC00/01: FFFF  SENSE: FFFF") == 0);
    CHECK(guarded_ok(g));

    text_reset(&g->b);
    text_app(&g->b, "KEY MATRIX:");
    for (i = 0; i < 8; i++) {
        text_app(&g->b, " ");
        text_apphex(&g->b, 0xFF);
    }
    CHECK(strcmp(g->b.data, "KEY MATRIX: FF FF FF FF FF FF FF FF") == 0);
    CHECK(guarded_ok(g));

    /* every max-length shape string built from oversized input truncates */
    {
        char huge[TEXT_CAP * 2];
        for (j = 0; j < sizeof(huge) - 1; j++) huge[j] = 'K';
        huge[sizeof(huge) - 1] = 0;
        text_reset(&g->b);
        text_app(&g->b, huge);
        text_app(&g->b, huge);
        CHECK(g->b.len == TEXT_CAP - 1);
        for (i = 0; i < TEXT_CAP - 1; i++) expected[i] = 'K';
        expected[TEXT_CAP - 1] = 0;
        CHECK(strcmp(g->b.data, expected) == 0);
        CHECK(guarded_ok(g));
    }

    guarded_free(g);
}

int main(void)
{
    run_test(builder_bounds_and_truncation, "builder_bounds_and_truncation");
    run_test(card_name_all_reps_and_capacity, "card_name_all_reps_and_capacity");
    run_test(caller_shapes_all_jokers, "caller_shapes_all_jokers");
    run_test(diag_all_actions_and_max_strings, "diag_all_actions_and_max_strings");
    printf("%d UI text tests, %d failures\n", tests_run, tests_failed);
    return tests_failed ? 1 : 0;
}
