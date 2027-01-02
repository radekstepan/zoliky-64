/*
 * Host text harness for the platform-neutral game session.
 *
 * Drives the exact SessionState/GameState code the C64 PRG runs (src/game/
 * session.c + engine/rules/ai) and prints a deterministic 40-column text
 * screen built from the shared view model (src/game/view.c) plus a state
 * line (zone, focus, message, sfx, chg) after every step.
 *
 *   session_harness --script <file> [--check <golden>] [--print]
 *   session_harness --play [--seed N]
 *
 * Script lines:
 *   # comment
 *   fixture new <seed> <difficulty>      fresh game (sess_new_game)
 *   fixture meld <0|1|2>                 ui_hook_meld_demo position
 *   fixture sort                         ui_hook_sort_demo position
 *   fixture focusjump                    ui_hook_focus_jump_demo position
 *   fixture nav                          ui_hook_nav_demo position
 *   fixture round2                       round-2 CPU discard about to advance
 *   fixture toprow                       4C 5C + joker(AC) organized to 4C 5C (6C)
 *   IN_UP / IN_FIRE / ...                one session input event
 *   TICK <n>                             n sess_tick() frames
 *   CPUTICK <n>                          n sess_cpu_tick() frames
 *   DUMP                                 print the screen without changing state
 *
 * With --check the output is compared with a golden file and any difference
 * is printed; the exit status is nonzero on mismatch.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "../../src/game/cards.h"
#include "../../src/game/rules.h"
#include "../../src/game/engine.h"
#include "../../src/game/session.h"
#include "../../src/game/view.h"
#include "../../src/game/text.h"

/* deterministic host RNG (independent of test_engine.c) */
static uint32_t rng_state = 0x1234ABCDu;
uint8_t rng_next(void)
{
    rng_state = rng_state * 1664525u + 1013904223u;
    return (uint8_t)(rng_state >> 24);
}
void rng_seed(uint16_t seed)
{
    rng_state = (uint32_t)seed * 2654435761u + 1u;
}

static GameState g;
static SessionState s;

/* ---------------- fixtures (mirror the VICE hook setups) ---------------- */

static void fx_resume(void)
{
    sess_resume_game(&s, &g);
}

static void fx_new(uint16_t seed, uint8_t diff)
{
    rng_seed(seed);
    sess_init(&s);
    sess_new_game(&s, &g, diff);
}

static void fx_meld(uint8_t opened)
{
    static const uint8_t setup[19] = {
        4, 45, 46, 47, 48, 49, 50, 26, 14, 15, 35, 23, 0,
        6, 19, 32, 3, 52, 5
    };
    uint8_t i;
    game_init(&g);
    g.round = 3;
    g.hasBottom = false;
    g.hasOpenedHuman = opened == 1;
    for (i = 0; i < 13; i++) g.pHand[i].id = setup[i];
    for (i = 0; i < 3; i++) {
        g.melds[0][i].id = setup[13 + i];
        g.melds[1][i].id = setup[16 + i];
    }
    g.meldCount = 2;
    g.meldLen[0] = 3;
    g.meldLen[1] = 3;
    rules_organize(g.melds[1], 3);
    if (opened == 2) {
        g.meldCount = 3;
        g.meldLen[2] = 4;
        for (i = 0; i < 4; i++) g.melds[2][i].id = (uint8_t)(46 + i);
        g.turnMeldCount = 1;
        g.turnMelds[0] = 2;
        g.turnPoints = 40;
    }
    sess_init(&s);
    fx_resume();
}

static void fx_sort(void)
{
    static const uint8_t setup[8] = { 37, 0, 52, 46, 12, 29, 39, 51 };
    uint8_t i;
    game_init(&g);
    g.round = 3;
    g.hasBottom = false;
    g.pCount = 8;
    for (i = 0; i < 8; i++) {
        g.pHand[i].id = setup[i];
        g.pHand[i].rep = NO_REP;
    }
    sess_init(&s);
    fx_resume();
}

static void fx_focusjump(void)
{
    static const uint8_t setup[11] = {
        5, 39,
        19, 32, 45,
        2, 3, 4,
        6, 7, 8
    };
    uint8_t i;
    memset(&g, 0, sizeof(g));
    g.turn = TURN_HUMAN;
    g.phase = PHASE_ACTION;
    g.round = 3;
    g.hasOpenedHuman = 1;
    g.pCount = 2;
    g.pHand[0].id = setup[0];
    g.pHand[1].id = setup[1];
    g.meldCount = 3;
    for (i = 0; i < 3; i++) {
        g.meldLen[i] = 3;
        g.melds[0][i].id = setup[2 + i];
        g.melds[1][i].id = setup[5 + i];
        g.melds[2][i].id = setup[8 + i];
    }
    sess_init(&s);
    fx_resume();
}

static void fx_nav(void)
{
    static const uint8_t setup[8] = {
        5, 39,
        19, 32, 45,
        2, 3, 4
    };
    uint8_t i;
    memset(&g, 0, sizeof(g));
    g.turn = TURN_HUMAN;
    g.phase = PHASE_DRAW;
    g.round = 3;
    g.pCount = 2;
    g.deckLen = 1;
    g.deck[0].id = 40;
    g.discardLen = 1;
    g.discard[0].id = 41;
    g.hasBottom = true;
    g.bottom.id = 52;
    g.pHand[0].id = setup[0];
    g.pHand[1].id = setup[1];
    g.meldCount = 2;
    g.meldLen[0] = 3;
    g.meldLen[1] = 3;
    for (i = 0; i < 3; i++) {
        g.melds[0][i].id = setup[2 + i];
        g.melds[1][i].id = setup[5 + i];
    }
    sess_init(&s);
    fx_resume();
    s.zone = ZONE_HAND;
}

/* round 2, CPU has finished thinking and is about to discard (round -> 3) */
static void fx_round2(void)
{
    game_init(&g);
    g.round = 2;
    g.turn = TURN_CPU;
    g.phase = PHASE_DRAW;
    g.hasBottom = false;
    g.pCount = 5;
    g.pHand[0].id = 0; g.pHand[1].id = 15; g.pHand[2].id = 30;
    g.pHand[3].id = 45; g.pHand[4].id = 52;
    g.cCount = 3;
    g.cHand[0].id = 6; g.cHand[1].id = 20; g.cHand[2].id = 34;
    g.cpuDiscardId = 20;
    g.deckLen = 1;
    g.discard[0].id = 50;
    g.discardLen = 1;
    sess_init(&s);
    fx_resume();
    s.zone = ZONE_NONE;
    s.cpuState = 2;
    s.cpuTimer = 0;
}

/* screenshot defect regression: a joker pinned to AC in a 4C 5C run must be
 * reorganized to the missing 6C (rank index 4), never drawn as AC */
static void fx_toprow(void)
{
    memset(&g, 0, sizeof(g));
    g.turn = TURN_HUMAN;
    g.phase = PHASE_ACTION;
    g.round = 3;
    g.hasOpenedHuman = 1;
    g.pCount = 3;
    g.pHand[0].id = 41;     /* 4C */
    g.pHand[1].id = 42;     /* 5C */
    g.pHand[2].id = 43;     /* 6C */
    g.meldCount = 1;
    g.meldLen[0] = 3;
    g.melds[0][0].id = 41;  /* 4C */
    g.melds[0][1].id = 42;  /* 5C */
    g.melds[0][2].id = 52;  /* joker with a stale AC rep from the screenshot */
    g.melds[0][2].rep = (uint8_t)(SUIT_CLUBS * 13 + RANK_ACE);
    rules_organize(g.melds[0], 3);
    sess_init(&s);
    fx_resume();
}

/* ---------------- 40-column text screen ---------------- */

static void put_at(char scr[25][41], uint8_t row, uint8_t col, const char *txt)
{
    uint8_t i = 0;
    if (row >= 25) return;
    while (txt[i] && (uint8_t)(col + i) < 40) {
        scr[row][col + i] = txt[i];
        i++;
    }
}

static char rank_char(uint8_t rank)
{
    static const char rc[] = "23456789TJQKA";
    return rc[rank < NUM_RANKS ? rank : 0];
}

static char suit_char(uint8_t suit)
{
    static const char sc[] = "HSDC";
    return sc[suit < NUM_SUITS ? suit : 0];
}

/* natural "8H", ghost "(6H)", joker "JK", selected "[8H]" */
static void card_token(const ViewCard *vc, char *out)
{
    char *p = out;
    if (vc->selected) *p++ = '[';
    if (vc->face.joker) {
        *p++ = 'J'; *p++ = 'K';
    } else {
        if (vc->face.ghost) *p++ = '(';
        *p++ = rank_char(vc->face.rank);
        *p++ = suit_char(vc->face.suit);
        if (vc->face.ghost) *p++ = ')';
    }
    if (vc->selected) *p++ = ']';
    *p = 0;
}

static void render_screen(const GameState *gp, const SessionState *sp, FILE *out)
{
    char scr[25][41];
    uint8_t r, c, i;
    char buf[120];
    ViewText vt;
    ViewHand vh;
    ViewActions va;
    ViewMeld vm;
    ViewPile vp;
    ViewMeldMsgs mm;
    TextBuf tb;

    for (r = 0; r < 25; r++) {
        for (c = 0; c < 40; c++) scr[r][c] = ' ';
        scr[r][40] = 0;
    }

    /* row 0: top bar */
    put_at(scr, 0, 1, "ZOLIKY/64");
    put_at(scr, 0, 16, "CPU");
    text_reset(&tb);
    text_app(&tb, "(");
    text_app(&tb, view_diff_name(gp->difficulty));
    text_app(&tb, ")");
    put_at(scr, 0, 23, tb.data);
    view_round_text(gp, &tb);
    put_at(scr, 0, (uint8_t)(40 - tb.len), tb.data);

    /* row 1: CPU info */
    view_cpu_cards(gp, &tb);
    put_at(scr, 1, 1, tb.data);
    for (i = 0; i < gp->cCount && i < 12; i++) {
        if ((uint8_t)(9 + i) < 20) put_at(scr, 1, (uint8_t)(9 + i), "#");
    }
    view_cpu_open(gp, &vt);
    if (vt.text[0] == 'N' && vt.text[1] == 'O' && vt.text[2] == 'T') {
        uint8_t n = 0;
        while (vt.text[n]) n++;
        put_at(scr, 1, (uint8_t)(40 - n), vt.text);
    } else {
        put_at(scr, 1, 24, vt.text);
    }

    /* row 2: turn banner */
    {
        const char *b = view_banner(gp);
        uint8_t n = 0;
        while (b[n]) n++;
        put_at(scr, 2, (uint8_t)((40 - n) / 2), b);
    }

    /* row 3: headers */
    put_at(scr, 3, 0, "STOCK PILE");
    put_at(scr, 3, 11, "MELDS");
    view_meld_header(gp, &tb);
    put_at(scr, 3, (uint8_t)(40 - tb.len), tb.data);

    /* row 4: discard, jolly, stock */
    view_pile(gp, VIEW_DISCARD, &vp);
    if (vp.present) {
        card_token(&vp.card, buf);
        put_at(scr, 4, 15, "PILE ");
        put_at(scr, 4, 20, buf);
    } else {
        put_at(scr, 4, 15, "PILE --");
    }
    view_pile(gp, VIEW_JOLLY, &vp);
    if (vp.present) {
        card_token(&vp.card, buf);
        put_at(scr, 4, 0, "JOLLY ");
        put_at(scr, 4, 6, buf);
    } else {
        put_at(scr, 4, 0, "JOLLY --");
    }
    /* the C64 draws the stock card back whenever deckLen changes; the back
     * itself never changes, so the harness shows it as always present */
    view_pile(gp, VIEW_STOCK, &vp);
    if (vp.present) put_at(scr, 4, 26, "STOCK BACK");

    /* rows 5..: table melds (one per line, plus the empty table message) */
    view_meld_msgs(gp, &mm);
    r = 5;
    if (mm.line1 && r < 25) {
        put_at(scr, r++, 11, mm.line1);
        if (mm.line2 && r < 25) put_at(scr, r++, 11, mm.line2);
    }
    for (i = 0; i < gp->meldCount && r < 14; i++) {
        uint8_t len = 0;
        view_meld(gp, i, sp, &vm);
        len = (uint8_t)(len + (uint8_t)snprintf(buf + len, sizeof(buf) - len, "%sM%d: ",
                        vm.focused ? ">" : " ", i));
        for (c = 0; c < vm.count && len < sizeof(buf) - 8; c++) {
            char tok[12];
            card_token(&vm.cards[c], tok);
            len = (uint8_t)(len + (uint8_t)snprintf(buf + len, sizeof(buf) - len, "%s ", tok));
        }
        if (vm.focused) len = (uint8_t)(len + (uint8_t)snprintf(buf + len, sizeof(buf) - len, "<"));
        put_at(scr, r++, 0, buf);
    }

    /* row 15/16: action bar (heading above the buttons so all of them fit) */
    view_actions((SessionState *)sp, gp, &va);
    {
        uint8_t col = 0;
        put_at(scr, 15, 0, "ACTIONS:");
        for (i = 0; i < va.count && col < 39; i++) {
            const char *lab = view_act_label(va.id[i]);
            uint8_t n = 0;
            char tok[24];
            while (lab[n]) n++;
            tok[0] = (va.focus == i) ? '>' : (va.enabled[i] ? '[' : '(');
            strcpy(tok + 1, lab);
            tok[n + 1] = (va.focus == i) ? '<' : (va.enabled[i] ? ']' : ')');
            tok[n + 2] = 0;
            put_at(scr, 16, col, tok);
            col = (uint8_t)(col + n + 3);
        }
    }

    /* row 17: status line */
    view_status(gp, sp, &vt);
    {
        uint8_t n = 0;
        while (vt.text[n]) n++;
        if (n > 40) n = 40;
        put_at(scr, 17, (uint8_t)((40 - n) / 2), vt.text);
    }

    /* row 20: hand */
    view_hand(gp, sp, &vh);
    put_at(scr, 19, 0, "HAND:");
    for (i = 0; i < vh.count; i++) {
        char tok[12];
        uint8_t row = (uint8_t)(20 + (i >= 8 ? 1 : 0));
        uint8_t col = (uint8_t)((i % 8) * 5);
        card_token(&vh.cards[i], tok);
        if (vh.focusShown && vh.focus == (int8_t)i) strcat(tok, "^");
        put_at(scr, row, col, tok);
    }

    for (r = 0; r < 25; r++) {
        uint8_t last = 39;
        while (last > 0 && scr[r][last] == ' ') last--;
        if (last == 0 && scr[r][0] == ' ') continue;
        scr[r][last + 1] = 0;
        fprintf(out, "%2u|%s\n", r, scr[r]);
    }
    fprintf(out, "STATE zone=%u handFocus=%d tableFocus=%u actionFocus=%u "
                 "msg=\"%s\" msgColor=%u msgTimer=%u sfx=%u req=%u chg=%02X chg2=%02X "
                 "handOp=%u handA=%u handB=%u\n",
            sp->zone, sp->handFocus, sp->tableFocus, sp->actionFocus,
            sess_msg, sp->msgColor, sp->msgTimer, sp->sfx, sp->req, sp->chg, sp->chg2,
            sp->handOp, sp->handA, sp->handB);
}

/* ---------------- script driver ---------------- */

static int parse_in(const char *name, uint8_t *out)
{
    static const char *const names[IN_COUNT] = {
        "IN_UP", "IN_DOWN", "IN_LEFT", "IN_RIGHT", "IN_FIRE",
        "IN_DRAW", "IN_TAKE", "IN_MELD", "IN_DISCARD", "IN_JOLLY",
        "IN_UNDO", "IN_SORT", "IN_HELP", "IN_MENU", "IN_CANCEL"
    };
    uint8_t i;
    for (i = 0; i < IN_COUNT; i++) {
        if (strcmp(name, names[i]) == 0) { *out = i; return 1; }
    }
    return 0;
}

static void apply_fixture(const char *args, unsigned *step, FILE *out)
{
    char name[32] = {0};
    int a = 0, b = 0;
    int n = sscanf(args, "%31s %d %d", name, &a, &b);

    sess_init(&s);
    if (n >= 1 && strcmp(name, "new") == 0) {
        fx_new((uint16_t)(n >= 2 ? a : 1), (uint8_t)(n >= 3 ? b : DIFF_MEDIUM));
    } else if (n >= 1 && strcmp(name, "meld") == 0) {
        fx_meld((uint8_t)(n >= 2 ? a : 0));
    } else if (n >= 1 && strcmp(name, "sort") == 0) {
        fx_sort();
    } else if (n >= 1 && strcmp(name, "focusjump") == 0) {
        fx_focusjump();
    } else if (n >= 1 && strcmp(name, "nav") == 0) {
        fx_nav();
    } else if (n >= 1 && strcmp(name, "round2") == 0) {
        fx_round2();
    } else if (n >= 1 && strcmp(name, "toprow") == 0) {
        fx_toprow();
    } else {
        fprintf(stderr, "session_harness: unknown fixture: %s\n", args);
        exit(2);
    }
    (*step)++;
    fprintf(out, "--- step %u: fixture %s\n", *step, args);
    render_screen(&g, &s, out);
}

static int run_script(const char *path, const char *golden, int print)
{
    FILE *in = fopen(path, "r");
    char line[256];
    unsigned step = 0;
    int rc = 0;
    FILE *out = stdout;

    if (!in) {
        fprintf(stderr, "session_harness: cannot open %s\n", path);
        return 2;
    }
    if (golden) {
        out = tmpfile();
        if (!out) { fclose(in); return 2; }
    }

    while (fgets(line, sizeof(line), in)) {
        char *nl = strpbrk(line, "\r\n");
        if (nl) *nl = 0;
        if (line[0] == 0 || line[0] == '#') continue;
        if (strncmp(line, "fixture ", 8) == 0) {
            apply_fixture(line + 8, &step, out);
            continue;
        }
        {
            char cmd[32] = {0};
            int arg = 0;
            int n = sscanf(line, "%31s %d", cmd, &arg);
            if (n >= 1 && strcmp(cmd, "DUMP") == 0) {
                render_screen(&g, &s, out);
                continue;
            }
            if (n >= 1 && strcmp(cmd, "TICK") == 0) {
                int k;
                for (k = 0; k < (n >= 2 ? arg : 1); k++) sess_tick(&s, &g);
            } else if (n >= 1 && strcmp(cmd, "CPUTICK") == 0) {
                int k;
                for (k = 0; k < (n >= 2 ? arg : 1); k++) sess_cpu_tick(&s, &g);
            } else {
                uint8_t act;
                if (!parse_in(cmd, &act)) {
                    fprintf(stderr, "session_harness: unknown command: %s\n", line);
                    fclose(in);
                    if (golden) fclose(out);
                    return 2;
                }
                sess_key(&s, &g, act);
            }
            step++;
            fprintf(out, "--- step %u: %s\n", step, line);
            render_screen(&g, &s, out);
        }
    }
    fclose(in);
    if (golden) {
        long glen, got;
        char *gotbuf, *want;
        FILE *gfile;

        fflush(out);
        got = ftell(out);
        rewind(out);
        gotbuf = malloc((size_t)got + 1);
        if (!gotbuf || fread(gotbuf, 1, (size_t)got, out) != (size_t)got) {
            fprintf(stderr, "session_harness: cannot buffer output\n");
            fclose(out);
            free(gotbuf);
            return 2;
        }
        gotbuf[got] = 0;
        fclose(out);
        gfile = fopen(golden, "rb");
        if (!gfile) {
            fprintf(stderr, "session_harness: cannot open golden %s\n", golden);
            free(gotbuf);
            return 2;
        }
        fseek(gfile, 0, SEEK_END);
        glen = ftell(gfile);
        fseek(gfile, 0, SEEK_SET);
        want = malloc((size_t)glen + 1);
        if (!want || fread(want, 1, (size_t)glen, gfile) != (size_t)glen) {
            fprintf(stderr, "session_harness: cannot read golden %s\n", golden);
            fclose(gfile);
            free(want);
            free(gotbuf);
            return 2;
        }
        want[glen] = 0;
        fclose(gfile);
        if (strcmp(want, gotbuf) != 0) {
            fprintf(stderr, "session_harness: %s differs from golden %s\n", path, golden);
            fprintf(stderr, "--- want\n%s\n--- got\n%s\n", want, gotbuf);
            rc = 1;
        }
        if (print) fputs(gotbuf, stdout);
        free(want);
        free(gotbuf);
    }
    return rc;
}

/* ---------------- interactive play mode ---------------- */

static int read_stdin_line(char *buf, size_t cap)
{
    size_t n = 0;
    int ch;
    while (n + 1 < cap && (ch = getchar()) != EOF && ch != '\n') buf[n++] = (char)ch;
    buf[n] = 0;
    if (ch == EOF && n == 0) return 0;
    return 1;
}

static int play_mode(uint16_t seed, uint8_t diff)
{
    char line[64];
    fx_new(seed, diff);
    render_screen(&g, &s, stdout);
    printf("commands: up down left right fire draw take meld discard jolly undo sort "
           "help menu cancel tick cputick quit\n");
    while (read_stdin_line(line, sizeof(line))) {
        char cmd[32] = {0};
        int n = 0;
        uint8_t act;
        if (sscanf(line, "%31s%n", cmd, &n) < 1) continue;
        if (strcmp(cmd, "quit") == 0 || strcmp(cmd, "q") == 0) break;
        if (strcmp(cmd, "tick") == 0) {
            sess_tick(&s, &g);
        } else if (strcmp(cmd, "cputick") == 0) {
            sess_cpu_tick(&s, &g);
        } else {
            static const struct { const char *word; const char *in; } map[] = {
                { "up", "IN_UP" }, { "down", "IN_DOWN" }, { "left", "IN_LEFT" },
                { "right", "IN_RIGHT" }, { "fire", "IN_FIRE" }, { "enter", "IN_FIRE" },
                { "draw", "IN_DRAW" }, { "take", "IN_TAKE" }, { "meld", "IN_MELD" },
                { "discard", "IN_DISCARD" }, { "jolly", "IN_JOLLY" }, { "undo", "IN_UNDO" },
                { "sort", "IN_SORT" }, { "help", "IN_HELP" }, { "menu", "IN_MENU" },
                { "cancel", "IN_CANCEL" },
                { "IN_UP", "IN_UP" }, { "IN_DOWN", "IN_DOWN" }, { "IN_LEFT", "IN_LEFT" },
                { "IN_RIGHT", "IN_RIGHT" }, { "IN_FIRE", "IN_FIRE" }, { "IN_DRAW", "IN_DRAW" },
                { "IN_TAKE", "IN_TAKE" }, { "IN_MELD", "IN_MELD" }, { "IN_DISCARD", "IN_DISCARD" },
                { "IN_JOLLY", "IN_JOLLY" }, { "IN_UNDO", "IN_UNDO" }, { "IN_SORT", "IN_SORT" },
                { "IN_HELP", "IN_HELP" }, { "IN_MENU", "IN_MENU" }, { "IN_CANCEL", "IN_CANCEL" }
            };
            size_t i;
            int found = 0;
            for (i = 0; i < sizeof(map) / sizeof(map[0]); i++) {
                if (strcmp(cmd, map[i].word) == 0) {
                    parse_in(map[i].in, &act);
                    sess_key(&s, &g, act);
                    found = 1;
                    break;
                }
            }
            if (!found) {
                printf("unknown command: %s\n", cmd);
                continue;
            }
        }
        render_screen(&g, &s, stdout);
    }
    return 0;
}

int main(int argc, char **argv)
{
    const char *script = NULL, *golden = NULL;
    int print = 0, play = 0;
    uint16_t seed = 1;
    uint8_t diff = DIFF_MEDIUM;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--script") == 0 && i + 1 < argc) script = argv[++i];
        else if (strcmp(argv[i], "--check") == 0 && i + 1 < argc) golden = argv[++i];
        else if (strcmp(argv[i], "--print") == 0) print = 1;
        else if (strcmp(argv[i], "--play") == 0) play = 1;
        else if (strcmp(argv[i], "--seed") == 0 && i + 1 < argc) seed = (uint16_t)atoi(argv[++i]);
        else if (strcmp(argv[i], "--difficulty") == 0 && i + 1 < argc) diff = (uint8_t)atoi(argv[++i]);
        else {
            fprintf(stderr, "usage: %s --script <file> [--check <golden>] [--print]\n"
                            "       %s --play [--seed N] [--difficulty 0..2]\n", argv[0], argv[0]);
            return 2;
        }
    }
    if (play) return play_mode(seed, diff);
    if (!script) {
        fprintf(stderr, "session_harness: --script or --play required\n");
        return 2;
    }
    return run_script(script, golden, print);
}
