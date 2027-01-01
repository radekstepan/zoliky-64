/*
 * ui_game_render.c - game screen layout, dirty scheduler and bounded redraws
 */
#include "ui_internal.h"
#include "gfx.h"
#include "assets.h"
#include "cards_render.h"
#include "../game/cards.h"
#include "../game/rules.h"
#include "../game/engine.h"
#include "../game/text.h"
#include <string.h>

/* screen layout constants (must match tools/art/mock_game.py) */
#define PILE_STOCK_COL 0
#define PILE_DISC_COL  5
#define PILE_CARD_ROW  4
#define JOLLY_ROW      8
#define MELD_X         11
#define MELD_Y         4
#define MELD_AREA_W    29
#define MELD_BANDS     3
#define ACT_ROW        16
#define STATUS_ROW     17
#define HAND_ROW       20
#define HAND_TOP       18
#define HAND_BAND_W    2

#pragma data( data )
static const uint8_t back_pip[8]   = { 0x7E, 0x66, 0x5A, 0x7E, 0x5A, 0x66, 0x7E, 0 };

#pragma section( bss_high, 0, , , bss )
#pragma bss( bss_high )
static uint8_t meld_posX[MAX_MELDS];
#pragma bss( bss )
static uint8_t meld_bandOf[MAX_MELDS];
#pragma bss( bss )

#pragma section( bss_ai, 0, , , bss )
#pragma bss( bss_ai )
uint8_t g_dirty, g_dirty2;
static uint8_t g_feltRow;
static uint8_t g_handL, g_handR, g_handBand;
static uint8_t g_handPendL;
static uint8_t g_meldTile, g_meldMi;
static uint8_t g_meldFresh;
static uint8_t g_tableHlShown;
uint8_t g_flashIndex;
static uint8_t g_meldCi;
static uint8_t g_handX0;
static uint8_t g_cpuRight;
#pragma bss( bss )


static const char *banner_text(void)
{
    if (game.lastWinner != WIN_NONE) return "GAME OVER";
    if (game.turn == TURN_HUMAN) {
        if (game.phase == PHASE_DRAW) return "YOUR TURN: DRAW A CARD";
        return "YOUR TURN: MELD, EXTEND OR DISCARD";
    }
    return cpu_thinking_msg;
}

void mark_hand_cols(uint8_t l, uint8_t r)
{
    if (l > 39) l = 39;
    if (r > 39) r = 39;
    if (l > r) return;
    if (!(g_dirty & DIRTY_HAND)) {
        g_handL = l; g_handR = r; g_handBand = l;
    } else {
        if (l < g_handL) { g_handL = l; g_handBand = l; }
        if (r > g_handR) g_handR = r;
    }
    g_dirty |= DIRTY_HAND;
}

void mark_hand_full(void)
{
    g_handL = 0; g_handR = 39; g_handBand = 0;
    g_handPendL = 0xFF;
    g_dirty |= DIRTY_HAND;
}

/* callers validate idx against the (non-empty) hand first; the closed-form
 * 8-bit arithmetic avoids Oscar64's 16-bit multiply helper */
static uint8_t hand_x(uint8_t idx)
{
    uint8_t n = game.pCount;
    uint8_t n3, i3, x;
    if (n > 13) return (uint8_t)(19 - n + (uint8_t)(idx + idx));
    n3 = (uint8_t)(n + n + n);
    i3 = (uint8_t)(idx + idx + idx);
    x = (uint8_t)((39 - n3) >> 1);
    return (uint8_t)(x + i3);
}

void mark_hand_tail(uint8_t idx)
{
    if (idx >= game.pCount) return;
    mark_hand_cols(hand_x(idx), (uint8_t)(hand_x((uint8_t)(game.pCount - 1)) + 3));
}

void mark_hand_selected(void)
{
    uint8_t i;
    for (i = 0; i < game.pCount; i++) {
        if (sel_get(game.pHand[i].id)) mark_hand_card((int8_t)i);
    }
}

void mark_hand_card(int8_t idx)
{
    uint8_t c;
    if (idx < 0 || idx >= (int8_t)game.pCount) return;
    c = hand_x((uint8_t)idx);
    mark_hand_cols(c, (uint8_t)(c + 3));
}

/* Selection toggle only changes the focused card's outline colour and the
 * yellow mark cells above it. Hand cards always have rep=NO_REP (white face),
 * so their border colour byte is 0x1?; rewrite only those 14 colour-RAM bytes
 * and the two solid mark cells directly instead of clearing/repainting the
 * whole card face over the active display. */
void mark_hand_toggle(int8_t idx, bool selected)
{
    uint8_t c, cb;
    volatile uint8_t *p;
    if (idx < 0 || idx >= (int8_t)game.pCount) return;
    c = hand_x((uint8_t)idx);
    p = (volatile uint8_t *)0xCEF8u + c;
    cb = (uint8_t)((selected ? COL_YELLOW : COL_CYAN) | 0x10u);
    p[0] = cb; p[1] = cb; p[2] = cb; p[3] = cb;
    p[40] = cb; p[43] = cb;
    p[80] = cb; p[83] = cb;
    p[120] = cb; p[123] = cb;
    p[160] = cb; p[161] = cb; p[162] = cb; p[163] = cb;
    p = (volatile uint8_t *)0xCED0u + c;
    cb = selected ? 0x77u : 0x00u;
    p[0] = cb; p[1] = cb;
}

void mark_hand_focus(int8_t oldi, int8_t newi)
{
    uint8_t o = hand_x((uint8_t)oldi);
    uint8_t n = hand_x((uint8_t)newi);
    g_handPendL = 0xFF;
    /* Wrapping across the ends: redraw the new card immediately and queue the
     * old one as a disjoint range instead of scanning all 40 columns between. */
    if ((uint8_t)(o + 3) < n || (uint8_t)(n + 3) < o) {
        g_handPendL = o;
        mark_hand_cols(n, (uint8_t)(n + 3));
    } else {
        uint8_t l = (n < o) ? n : o;
        uint8_t r = ((n > o) ? n : o) + 3;
        mark_hand_cols(l, r);
    }
}

void mark_melds_full(void)
{
    g_meldTile = 0;
    g_meldMi = 0xFF;
    g_meldFresh = 0;
    g_dirty |= DIRTY_MELDS;
    g_dirty2 |= D2_MELD_HDR;
}

static uint8_t current_table_target(void)
{
    uint8_t tc;
    if (g_zone != ZONE_TABLE) return 0xFF;
    tc = (uint8_t)(2 + (game.hasBottom ? 1 : 0) + game.meldCount);
    if (g_tableFocus >= tc) return (uint8_t)(tc - 1);
    return g_tableFocus;
}

static void draw_top0(void)
{
    gfx_bar(0, 0, 40, 1, COL_BLUE, COL_BLUE);
    gfx_text_c6(1, 0, logo_text, COL_YELLOW, COL_BLUE);
    gfx_text_c6(16, 0, "CPU", COL_WHITE, COL_BLUE);
    gfx_text_c6(23, 0, "(", COL_CYAN, COL_BLUE);
    gfx_text_c6(24, 0, diff_names[cfg.difficulty], COL_CYAN, COL_BLUE);
    gfx_text_c6((uint8_t)(24 + gfx_strlen(diff_names[cfg.difficulty])), 0, ")", COL_CYAN, COL_BLUE);
    text_reset(&sbuf);
    text_app(&sbuf, "ROUND ");
    text_appu(&sbuf, game.round);
    gfx_text_c6((uint8_t)(39 - sbuf.len), 0, sbuf.data, COL_YELLOW, COL_BLUE);
}

static void draw_cpuinfo(void)
{
    uint8_t k;
    uint8_t rs = game.hasOpenedCpu ? 0 : ((game.round < 3) ? 1 : 2);
    if (g_cpuRight != rs) {
        gfx_bar(24, 1, 16, 1, COL_BLUE, COL_BLUE);
        if (rs == 0) gfx_text(24, 1, "OPENED", COL_LTGREEN, COL_BLUE);
        else if (rs == 1) gfx_text(24, 1, "NO MELDS YET", COL_GREY, COL_BLUE);
        else gfx_text_right(39, 1, "NOT OPENED", COL_LTRED, COL_BLUE);
        g_cpuRight = rs;
    }
    gfx_bar(0, 1, 24, 1, COL_BLUE, COL_BLUE);
    text_reset(&sbuf);
    text_app(&sbuf, "CARDS ");
    text_appu(&sbuf, game.cCount);
    gfx_text(1, 1, sbuf.data, COL_WHITE, COL_BLUE);
    for (k = 0; k < game.cCount && k < 12; k++) {
        uint8_t col = (uint8_t)(9 + k);
        if (col < 20) gfx_cell(col, 1, back_pip, COL_LTBLUE, COL_BLUE);
    }
}

static void draw_banner(void)
{
    if (game.turn == TURN_HUMAN && game.lastWinner == WIN_NONE) {
        gfx_bar(0, 2, 40, 1, COL_BLACK, COL_YELLOW);
        gfx_text_center_c6(2, banner_text(), COL_BLACK, COL_YELLOW);
    } else {
        gfx_bar(0, 2, 40, 1, COL_CYAN, COL_DKGREY);
        gfx_text_center_c6(2, banner_text(), COL_CYAN, COL_DKGREY);
    }
}

/* returns the table target kind: 0 stock, 1 discard, 2 jolly, 3+ meld index = kind-3 */
uint8_t table_target_count(void)
{
    return (uint8_t)(2 + (game.hasBottom ? 1 : 0) + game.meldCount);
}

static uint8_t table_target_kind(uint8_t f)
{
    uint8_t tc = table_target_count();
    if (f >= tc) f = (uint8_t)(tc - 1);
    if (f == 0) return 0;
    if (f == 1) return 1;
    if (game.hasBottom) {
        if (f == 2) return 2;
        return (uint8_t)(3 + (f - 3));
    }
    return (uint8_t)(3 + (f - 2));
}

uint8_t table_focus_kind(void)
{
    return table_target_kind(g_tableFocus);
}

uint8_t meld_base_target(void)
{
    return (uint8_t)(2 + (game.hasBottom ? 1 : 0));
}

static void draw_headers(void)
{
    uint8_t i;
    uint8_t bg = table_color ? COL_BLUE : COL_BLACK;
    for (i = 0; i < 4; i++)
        gfx_cell(i, 3, stock_hdr_cells[i], COL_LTGREEN, bg);
    gfx_text_c6_r1(PILE_DISC_COL, 3, "PILE", COL_LTGREEN, bg);
    gfx_text_c6_r1(MELD_X, 3, "MELDS", COL_LTGREEN, bg);
}

static uint8_t stock_col(void)
{
    return (g_zone == ZONE_TABLE && table_focus_kind() == 0) ? COL_YELLOW : COL_LTBLUE;
}

static void draw_stock(void)
{
    card_draw_back(PILE_STOCK_COL, PILE_CARD_ROW, stock_col());
}

static uint8_t discard_col(void)
{
    return (g_zone == ZONE_TABLE && table_focus_kind() == 1) ? COL_CYAN : COL_BLACK;
}

static void draw_discard(void)
{
    if (game.discardLen > 0) {
        card_draw_full(PILE_DISC_COL, PILE_CARD_ROW, &game.discard[game.discardLen - 1], discard_col(), 4);
    } else {
        gfx_bar(PILE_DISC_COL, PILE_CARD_ROW, 4, 5, COL_DKGREY, COL_DKGREY);
    }
}

static uint8_t jolly_col(void)
{
    return (g_zone == ZONE_TABLE && table_focus_kind() == 2) ? COL_CYAN : COL_BLACK;
}

static void draw_jolly(void)
{
    if (game.hasBottom) {
        card_draw_full(0, JOLLY_ROW, &game.bottom, jolly_col(), 4);
        /* redraw the stock so its pile covers the Jolly Card's top row */
        draw_stock();
    } else {
        gfx_felt(0, (uint8_t)(JOLLY_ROW + 1), 4, 4, table_color);
    }
}

/* pack melds into bands; returns total bands used */
static uint8_t layout_melds(uint8_t *posX, uint8_t *bandOf)
{
    uint8_t i, x = 0, band = 0;
    for (i = 0; i < game.meldCount; i++) {
        uint8_t w = (uint8_t)(2 * (game.meldLen[i] + 1));
        uint8_t rem;
        if (w > MELD_AREA_W) w = MELD_AREA_W;
        rem = (uint8_t)(MELD_AREA_W - x);
        if (x > 0) {
            if (w < rem) x++;
            else if (w > rem) { band++; x = 0; }
        }
        posX[i] = x;
        bandOf[i] = band;
        x = (uint8_t)(x + w);
    }
    return (uint8_t)(game.meldCount ? band + 1 : 0);
}

static uint8_t focus_meld_index(void)
{
    uint8_t base = meld_base_target();
    uint8_t tc = table_target_count();
    if (g_zone != ZONE_TABLE) return 0xFF;
    if (g_tableFocus >= tc) return 0xFF;
    if (g_tableFocus < base) return 0xFF;
    return (uint8_t)(g_tableFocus - base);
}

static uint8_t meld_top_band(uint8_t bands)
{
    uint8_t fi = focus_meld_index();
    if (fi != 0xFF && bands > MELD_BANDS && meld_bandOf[fi] >= MELD_BANDS)
        return (uint8_t)(meld_bandOf[fi] - (MELD_BANDS - 1));
    return 0;
}

static uint8_t meld_outline(uint8_t i, uint8_t fi)
{
    if (g_zone == ZONE_TABLE && fi == i) return COL_CYAN;
    if (g_cpuFlashTimer > 0 && i >= g_cpuFlashBase) return COL_LTGREEN;
    return COL_BLACK;
}

/* Recolour only a mini card's visible frame cells: the bitmap and interior
 * glyph cells stay untouched, the high nibble keeps white or light-grey
 * ghost-joker faces, and overlapped cards hide their right half. Top/bottom
 * rows are one continuous strip; middle rows show every other column plus
 * the last card's right edge. Callers have already laid out <= MELD_BANDS. */
static void meld_recolor_outline(uint8_t mi, uint8_t outline)
{
    uint8_t y, x, len, w;
    volatile uint8_t r, m;
    volatile uint8_t *p;
    y = (uint8_t)(MELD_Y + meld_bandOf[mi] * CARD_MINI_H);
    x = (uint8_t)(MELD_X + meld_posX[mi]);
    len = game.meldLen[mi];
    w = (uint8_t)(len + len + 2);
    p = (volatile uint8_t *)0xCC00u + (uint16_t)y * 40u;
    r = 2;
    m = 2;
    __asm volatile {
    mrc_strip:
        ldy x
        ldx w
    mrc_scol:
        cpy #40
        bcs mrc_snext
        lda (p),y
        and #$f0
        ora outline
        sta (p),y
    mrc_snext:
        iny
        dex
        bne mrc_scol
        dec r
        beq mrc_done
        lda p
        clc
        adc #40
        sta p
        bcc mrc_mid
        inc p + 1
    mrc_mid:
    mrc_mrow:
        ldy x
        ldx len
    mrc_mleft:
        cpy #40
        bcs mrc_mskip
        lda (p),y
        and #$f0
        ora outline
        sta (p),y
    mrc_mskip:
        iny
        iny
        dex
        bne mrc_mleft
        iny
        cpy #40
        bcs mrc_mnext
        lda (p),y
        and #$f0
        ora outline
        sta (p),y
    mrc_mnext:
        lda p
        clc
        adc #40
        sta p
        bcc mrc_mnoc
        inc p + 1
    mrc_mnoc:
        dec m
        bne mrc_mrow
        jmp mrc_strip
    mrc_done:
    }
}

static void draw_table_target(uint8_t target)
{
    uint8_t kind;
    if (target >= table_target_count()) return;
    kind = table_target_kind(target);
    if (kind == 0) draw_stock();
    else if (kind == 1) draw_discard();
    else if (kind == 2) draw_jolly();
}

/* recolour the stale and new table focus targets' borders directly; layouts
 * taller than MELD_BANDS still repaint all melds so the visible band scrolls */
static bool sync_table_highlight(void)
{
    uint8_t old = g_tableHlShown;
    uint8_t neu = current_table_target();
    if (old == neu) return true;
    {
        uint8_t oldK = (old != 0xFF) ? table_target_kind(old) : 0;
        uint8_t neuK = (neu != 0xFF) ? table_target_kind(neu) : 0;
        uint8_t fi = focus_meld_index();
        bool oldMeld = oldK >= 3;
        bool neuMeld = neuK >= 3;
        if ((oldMeld || neuMeld) && layout_melds(meld_posX, meld_bandOf) > MELD_BANDS) {
            mark_melds_full();
            g_tableHlShown = neu;
            return true;
        }
        if (old != 0xFF && !oldMeld) draw_table_target(old);
        if (neu != 0xFF && !neuMeld) draw_table_target(neu);
        if (oldMeld)
            meld_recolor_outline((uint8_t)(oldK - 3), meld_outline((uint8_t)(oldK - 3), fi));
        if (neuMeld)
            meld_recolor_outline((uint8_t)(neuK - 3), meld_outline((uint8_t)(neuK - 3), fi));
        g_tableHlShown = neu;
    }
    return true;
}

static void draw_meld_hdr(void)
{
    uint8_t bands, topBand, i;
    uint8_t bg = table_color ? COL_BLUE : COL_BLACK;
    gfx_felt(26, 3, 14, 1, table_color);
    if (game.meldCount == 0) return;
    bands = layout_melds(meld_posX, meld_bandOf);
    topBand = meld_top_band(bands);
    text_reset(&sbuf);
    text_appu(&sbuf, game.meldCount);
    text_app(&sbuf, (game.meldCount == 1) ? " MELD" : " MELDS");
    for (i = 0; i < game.meldCount; i++) {
        if (game.meldLen[i] > 13) { text_app(&sbuf, "+"); break; }
    }
    if (bands > MELD_BANDS) {
        text_app(&sbuf, txt_space);
        text_appu(&sbuf, (uint8_t)(topBand + 1));
        text_app(&sbuf, txt_slash);
        text_appu(&sbuf, (uint8_t)((bands + MELD_BANDS - 1) / MELD_BANDS));
    }
    gfx_text_c6_r1((uint8_t)(40 - sbuf.len), 3, sbuf.data, COL_YELLOW, bg);
}

static void draw_meld_msgs(void)
{
    if (game.meldCount != 0) return;
    if (game.round < 3) {
        gfx_text(MELD_X + 1, 8, "NO MELDS IN ROUNDS 1-2", COL_GREY, COL_BLACK);
    } else {
        gfx_text(MELD_X + 4, 8, "EMPTY TABLE", COL_GREY, COL_BLACK);
        gfx_text(MELD_X + 1, 9, "ROUND 3+ MELDS OPEN", COL_GREY, COL_BLACK);
    }
}

static __noinline void draw_meld_tile(void)
{
    uint8_t bands, topBand, fi, i;
    if (g_meldTile >= MELD_BANDS) { g_dirty &= (uint8_t)~DIRTY_MELDS; return; }
    if (g_meldMi == 0xFF) {
        if (g_meldFresh != 3) {
            uint8_t y = (uint8_t)(MELD_Y + g_meldTile * CARD_MINI_H);
            if (g_meldFresh == 2) {
                gfx_felt(MELD_X + 15, y, 14, CARD_MINI_H, table_color);
            } else if (g_meldFresh == 0) {
                gfx_felt(MELD_X, y, 15, CARD_MINI_H, table_color);
                g_meldFresh = 2;
                return;
            }
            g_meldFresh = 0;
            g_meldMi = 0;
            g_meldCi = 0;
            return;
        }
        g_meldMi = 0;
        g_meldCi = 0;
    }
    bands = layout_melds(meld_posX, meld_bandOf);
    topBand = meld_top_band(bands);
    fi = focus_meld_index();
    while (g_meldMi < game.meldCount) {
        i = g_meldMi;
        if (meld_bandOf[i] >= topBand && (uint8_t)(meld_bandOf[i] - topBand) == g_meldTile) {
            uint8_t y = (uint8_t)(MELD_Y + g_meldTile * CARD_MINI_H);
            uint8_t outline = meld_outline(i, fi);
            card_draw_mini((uint8_t)(MELD_X + meld_posX[i] + g_meldCi * 2), y, &game.melds[i][g_meldCi], outline);
            g_meldCi++;
            if (g_meldCi >= game.meldLen[i]) { g_meldCi = 0; g_meldMi++; }
            return;
        }
        g_meldMi++;
    }
    g_meldTile++;
    g_meldMi = 0xFF;
    if (g_meldTile >= MELD_BANDS) {
        g_dirty &= (uint8_t)~DIRTY_MELDS;
        g_dirty2 |= D2_MELD_HDR;
        if (game.meldCount == 0) g_dirty2 |= D2_MELD_MSG;
    }
}

static __noinline const char *act_label(uint8_t id)
{
    switch (id) {
    case ACT_DRAW: return "DRAW";
    case ACT_TAKE: return "TAKE PILE";
    case ACT_JOLLY: return txt_jolly;
    case ACT_MELD: return "MELD";
    case ACT_DISCARD: return "DISCARD";
    case ACT_UNDO: return "UNDO";
    case ACT_SORT: return "SORT";
    default: return txt_menu;
    }
}

void build_actions(void)
{
    uint8_t n = 0;
    if (game.turn == TURN_HUMAN && game.phase == PHASE_DRAW) {
        g_actList[n] = ACT_DRAW; g_actEn[n++] = 1;
        g_actList[n] = ACT_TAKE; g_actEn[n++] = (game.round >= 3 && game.discardLen > 0) ? 1 : 0;
        if (game.round >= 3 && !game.hasOpenedHuman && game.hasBottom) {
            g_actList[n] = ACT_JOLLY; g_actEn[n++] = (game.pCount == 12) ? 1 : 0;
        }
        g_actList[n] = ACT_MENU; g_actEn[n++] = 1;
    } else if (game.turn == TURN_HUMAN) {
        uint8_t sc = count_selected();
        g_actList[n] = ACT_MELD; g_actEn[n++] = (sc >= 1) ? 1 : 0;
        g_actList[n] = ACT_DISCARD; g_actEn[n++] = (sc == 1) ? 1 : 0;
        g_actList[n] = ACT_UNDO; g_actEn[n++] = (game_undo_kind(&game) != GAME_UNDO_NONE) ? 1 : 0;
        g_actList[n] = ACT_SORT; g_actEn[n++] = (game.pCount > 1 && !game.isJollyTurn) ? 1 : 0;
        g_actList[n] = ACT_MENU; g_actEn[n++] = 1;
    } else {
        g_actList[n] = ACT_MENU; g_actEn[n++] = 1;
    }
    g_actCount = n;
    if (g_actionFocus >= n) g_actionFocus = (uint8_t)(n - 1);
}

static const uint8_t act_lens[8] = { 6, 11, 7, 6, 9, 6, 6, 6 };
static const uint8_t act_cb[3] = { 0xCB, 0x16, 0x07 };

#pragma section( ai_code, 0 )
#pragma code( ai_code )
void action_recolor(void)
{
    uint8_t i, col = 1;
    build_actions();
    for (i = 0; i < g_actCount; i++) {
        uint8_t len = act_lens[g_actList[i]];
        uint8_t ci = (g_zone == ZONE_ACTIONS && i == g_actionFocus) ? 2 : g_actEn[i];
        uint8_t cb = act_cb[ci];
        uint8_t k;
        volatile uint8_t *p = (volatile uint8_t *)0xCE80u + col;
        for (k = 0; k < len; k++) p[k] = cb;
        col = (uint8_t)(col + len + 1);
    }
}
#pragma code( code )

static void draw_action_bar(void)
{
    uint8_t i, col = 1;
    gfx_bar(0, ACT_ROW, 40, 1, COL_BLACK, COL_BLACK);
    action_recolor();
    for (i = 0; i < g_actCount; i++) {
        const char *lab = act_label(g_actList[i]);
        uint8_t len = (uint8_t)(gfx_strlen(lab) + 2);
        uint8_t bg = g_actEn[i] ? COL_BLUE : COL_DKGREY;
        uint8_t fg = g_actEn[i] ? COL_WHITE : COL_GREY;
        if (g_zone == ZONE_ACTIONS && i == g_actionFocus) {
            bg = COL_YELLOW;
            fg = COL_BLACK;
        }
        gfx_text_c6((uint8_t)(col + 1), ACT_ROW, lab, fg, bg);
        col = (uint8_t)(col + len + 1);
    }
}

static const char *status_default(uint8_t *kc)
{
    *kc = COL_LTGREEN;

    if (game.turn != TURN_HUMAN) {
        *kc = COL_CYAN;
        return "WATCH THE TABLE - CPU IS PLAYING";
    }
    if (g_zone == ZONE_TABLE) {
        uint8_t kind = table_focus_kind();
        *kc = COL_CYAN;
        if (kind == 0) {
            text_reset(&sbuf);
            text_app(&sbuf, "STOCK: ");
            text_appu(&sbuf, game.deckLen);
            if (game.phase == PHASE_DRAW) text_app(&sbuf, " - FIRE OR D: DRAW");
            else text_app(&sbuf, " CARDS");
        } else if (kind == 1) {
            if (game.discardLen > 0) {
                text_reset(&sbuf);
                text_app(&sbuf, "PILE: ");
                text_app_card(&sbuf, &game.discard[game.discardLen - 1]);
                if (game.phase == PHASE_DRAW && game.round >= 3) text_app(&sbuf, " - FIRE OR P: TAKE IT");
                else text_app(&sbuf, " - TOP CARD");
            } else {
                return "DISCARD PILE IS EMPTY";
            }
        } else if (kind == 2) {
            text_reset(&sbuf);
            text_app(&sbuf, "JOLLY CARD: ");
            text_app_card(&sbuf, &game.bottom);
            if (game_can_take_jolly(&game)) text_app(&sbuf, " - FIRE OR J: TAKE IT!");
            else text_app(&sbuf, " - JOLLY HAND CARD");
        } else {
            uint8_t mi = (uint8_t)(kind - 3);
            MeldInfo r = rules_validate(game.melds[mi], game.meldLen[mi]);
            text_reset(&sbuf);
            text_app(&sbuf, "MELD ");
            text_appu(&sbuf, (uint8_t)(mi + 1));
            text_app(&sbuf, (r.type == MELD_RUN) ? " RUN " : " SET ");
            text_appu(&sbuf, r.points);
            text_app(&sbuf, "P - FIRE: ADD OR SWAP");
        }
        return sbuf.data;
    }
    if (game.phase == PHASE_DRAW) {
        if (game.round < 3) return "ROUNDS 1-2: DRAW AND DISCARD ONLY";
        if (game_can_take_jolly(&game)) {
            *kc = COL_YELLOW;
            return "JOLLY HAND READY! PRESS J OR FIRE";
        }
        return "DRAW: D=STOCK  P=TAKE PILE  UP=TABLE";
    }
    {
        uint8_t sc = count_selected();
        if (game.isJollyTurn) {
            *kc = COL_YELLOW;
            return "JOLLY: MELD ALL BUT ONE, THEN DISCARD";
        }
        if (!game.hasOpenedHuman && (game.turnMeldCount > 0 || game.turnPoints > 0)) {
            *kc = COL_YELLOW;
            text_reset(&sbuf);
            text_app(&sbuf, "OPENING: ");
            text_appu(&sbuf, game.turnPoints);
            text_app(&sbuf, "/36 PTS  PURE RUN: ");
            text_app(&sbuf, game_has_pure_run_this_turn(&game) ? "YES" : "NO");
            return sbuf.data;
        }
        if (game.drawnFromDiscardId != NO_CARD && !game.discardCardUsed) {
            *kc = COL_YELLOW;
            text_reset(&sbuf);
            text_app(&sbuf, "YOU TOOK ");
            text_app_card(&sbuf, &game.discard[game.discardLen - 1]);
            text_app(&sbuf, " - MELD IT THIS TURN!");
            return sbuf.data;
        }
        if (game.swappedJokerCount > 0) {
            *kc = COL_YELLOW;
            return "MELD THE SWAPPED JOKER BEFORE DISCARDING";
        }
        if (sc == 0) return "SELECT CARDS, THEN MELD OR ADD THEM";
        if (sc == 1) return "1 CARD: X=DISCARD  FIRE ON MELD=ADD/SWAP";
        text_reset(&sbuf);
        text_appu(&sbuf, sc);
        text_app(&sbuf, " SELECTED - M=MELD  UP=ADD TO MELD");
        return sbuf.data;
    }
}

static void clear_status_row(void)
{
    __asm volatile {
        ldx #0
        lda #0
    cs_row1:
        sta $f540,x
        sta $f541,x
        sta $f542,x
        sta $f543,x
        inx
        inx
        inx
        inx
        bne cs_row1
        ldx #0
    cs_row2:
        sta $f640,x
        sta $f641,x
        sta $f642,x
        sta $f643,x
        inx
        inx
        inx
        inx
        cpx #64
        bne cs_row2
        ldx #0
        lda #$d0
    cs_col:
        sta $cea8,x
        inx
        cpx #40
        bne cs_col
    }
}

static void draw_status(void)
{
    uint8_t color;
    const char *s;
    clear_status_row();
    if (g_msgTimer > 0 && g_msg[0]) {
        s = g_msg;
        color = g_msgColor;
    } else {
        s = status_default(&color);
        text_trunc(&sbuf, 40);
    }
    gfx_text_center_c6(STATUS_ROW, s, color, COL_BLACK);
}

void clamp_hand_focus(void)
{
    if (game.pCount == 0) { g_handFocus = 0; return; }
    if (g_handFocus < 0) g_handFocus = 0;
    if (g_handFocus >= (int8_t)game.pCount) g_handFocus = (int8_t)(game.pCount - 1);
}

static void draw_hand_band(uint8_t bx0, uint8_t bx1)
{
    uint8_t n = game.pCount;
    uint8_t pitch = (n <= 13) ? 3 : 2;
    uint8_t total, x0, i;
    int8_t focus = -1;

    if (bx0 > bx1) return;
    gfx_bar(bx0, HAND_TOP, (uint8_t)(bx1 - bx0 + 1), 25 - HAND_TOP, COL_BLACK, COL_BLACK);
    if (g_zone == ZONE_HAND && game.turn == TURN_HUMAN) {
        clamp_hand_focus();
        focus = g_handFocus;
    }
    total = (n > 0) ? (uint8_t)(CARD_FULL_W + (n - 1) * pitch) : 0;
    x0 = (n > 0) ? (uint8_t)((40 - total) >> 1) : 0;
    g_handX0 = x0;

    for (i = 0; i < n; i++) {
        uint8_t c;
        if ((int8_t)i == focus) continue;
        if (sel_get(game.pHand[i].id)) continue;
        c = (uint8_t)(x0 + i * pitch);
        if (c > bx1 || (uint8_t)(c + 3) < bx0) continue;
        card_draw_full_band(c, HAND_ROW, &game.pHand[i], COL_BLACK,
                            (i == n - 1) ? CARD_FULL_W : pitch, bx0, bx1);
    }
    for (i = 0; i <= n; i++) {
        int8_t idx;
        uint8_t c, outline;
        bool selected;
        if (i == n) {
            if (focus < 0 || focus >= (int8_t)n) continue;
            idx = focus;
        } else {
            idx = (int8_t)i;
            if (idx == focus) continue;
            if (!sel_get(game.pHand[idx].id)) continue;
        }
        selected = sel_get(game.pHand[idx].id);
        c = (uint8_t)(x0 + (uint8_t)idx * pitch);
        if (c > bx1 || (uint8_t)(c + 3) < bx0) continue;
        outline = selected ? COL_YELLOW : COL_CYAN;
        if (selected) {
            if (c >= bx0 && c <= bx1) gfx_cell_zero(c, (uint8_t)(HAND_ROW - 2), COL_YELLOW, COL_YELLOW);
            if ((uint8_t)(c + 1) >= bx0 && (uint8_t)(c + 1) <= bx1)
                gfx_cell_zero((uint8_t)(c + 1), (uint8_t)(HAND_ROW - 2), COL_YELLOW, COL_YELLOW);
        }
        card_draw_full_band(c, (uint8_t)(HAND_ROW - 1), &game.pHand[idx], outline, CARD_FULL_W, bx0, bx1);
    }
}

static void hand_advance_range(void)
{
    if (g_handPendL != 0xFF) {
        g_handL = g_handPendL;
        g_handR = (uint8_t)(g_handL + 3);
        g_handBand = g_handL;
        g_handPendL = 0xFF;
    } else {
        g_dirty &= (uint8_t)~DIRTY_HAND;
    }
}

static void draw_hand_band_step(void)
{
    uint8_t l = g_handBand;
    uint8_t r = (uint8_t)(l + HAND_BAND_W - 1);
    if (l < g_handL) l = g_handL;
    if (r > g_handR) r = g_handR;
    if (l > g_handR) {
        hand_advance_range();
        return;
    }
    draw_hand_band(l, r);
    if (r >= g_handR) hand_advance_range();
    else g_handBand = (uint8_t)(r + 1);
}

void ui_update_sprites(void)
{
    if (screen == SCR_GAME && g_zone == ZONE_HAND && game.turn == TURN_HUMAN &&
        game.pCount > 0 && !(g_dirty2 & (D2_TABLE | D2_STOCK))) {
        uint8_t c;
        clamp_hand_focus();
        c = (uint8_t)(g_handX0 + (uint8_t)g_handFocus * ((game.pCount <= 13) ? 3 : 2));
        gfx_sprite_show(0, (int16_t)(24 + c * 8 + 4), (uint8_t)(50 + HAND_TOP * 8));
    } else {
        gfx_sprite_hide(0);
    }
}

void game_render_next(void)
{
    /* Full-screen redraws wipe the table felt left-to-right across the whole
     * UI, then draw the stock/Jolly pile and hand cards before the rest of
     * the chrome so a new game slides in cleanly instead of flickering. */
    if (g_dirty2 & D2_TABLE) {
        gfx_felt(g_feltRow, 0, 4, 25, table_color);
        g_feltRow = (uint8_t)(g_feltRow + 4);
        if (g_feltRow >= 40) {
            g_feltRow = 0;
            g_dirty2 &= (uint8_t)~D2_TABLE;
            g_dirty &= (uint8_t)~DIRTY_MELDS;
            g_dirty2 |= D2_HEADERS | D2_STOCK | D2_DISC | D2_JOLLY | D2_MELD_HDR;
            if (game.meldCount > 0) {
                g_meldTile = 0; g_meldMi = 0xFF; g_meldFresh = 3; g_dirty |= DIRTY_MELDS;
            } else {
                g_dirty2 |= D2_MELD_MSG;
            }
            g_tableHlShown = current_table_target();
        }

        return;
    }
    if (g_dirty2 & D2_STOCK) {
        draw_stock(); g_dirty2 &= (uint8_t)~D2_STOCK; return;
    }
    if (g_dirty2 & D2_JOLLY) {
        draw_jolly(); g_dirty2 &= (uint8_t)~D2_JOLLY; return;
    }
    if (g_dirty & DIRTY_HAND) {
        draw_hand_band_step(); return;
    }
    if (g_dirty2 & D2_HEADERS) {
        draw_headers(); g_dirty2 &= (uint8_t)~D2_HEADERS; return;
    }
    if (g_dirty & DIRTY_TOP0) {
        draw_top0(); g_dirty &= (uint8_t)~DIRTY_TOP0; return;
    }
    if (g_dirty & DIRTY_CPUINFO) {
        draw_cpuinfo(); g_dirty &= (uint8_t)~DIRTY_CPUINFO; return;
    }
    if (g_dirty & DIRTY_BANNER) {
        draw_banner(); g_dirty &= (uint8_t)~DIRTY_BANNER; return;
    }
    if (g_dirty2 & D2_DISC) {
        draw_discard(); g_dirty2 &= (uint8_t)~D2_DISC; return;
    }
    if (g_dirty & DIRTY_MELDS) {
        draw_meld_tile(); return;
    }
    if (g_dirty & DIRTY_TABLE_HL) {
        sync_table_highlight();
        g_dirty &= (uint8_t)~DIRTY_TABLE_HL;
        return;
    }
    if (g_dirty & DIRTY_ACTION) {
        draw_action_bar();
        g_dirty &= (uint8_t)~DIRTY_ACTION;
        return;
    }
    if (g_dirty & DIRTY_STATUS) {
        draw_status();
        g_dirty &= (uint8_t)~DIRTY_STATUS;
        return;
    }
    if (g_dirty2 & D2_FLASH) {
        if (g_flashIndex < game.meldCount) {
            if (layout_melds(meld_posX, meld_bandOf) > MELD_BANDS) {
                mark_melds_full();
                g_dirty2 &= (uint8_t)~D2_FLASH;
                return;
            }
            meld_recolor_outline(g_flashIndex, meld_outline(g_flashIndex, focus_meld_index()));
            g_flashIndex++;
        }
        if (g_flashIndex >= game.meldCount) g_dirty2 &= (uint8_t)~D2_FLASH;
        return;
    }
    if (g_dirty2 & D2_MELD_HDR) {
        draw_meld_hdr(); g_dirty2 &= (uint8_t)~D2_MELD_HDR; return;
    }
    if (g_dirty2 & D2_MELD_MSG) {
        draw_meld_msgs(); g_dirty2 &= (uint8_t)~D2_MELD_MSG; return;
    }

}

bool ui_busy(void)
{
    return (screen == SCR_GAME) && ((g_dirty | g_dirty2) != 0);
}

void game_schedule_full(void)
{
    g_dirty = (uint8_t)(DIRTY_ALL & ~DIRTY_TABLE_HL);
    g_dirty2 = (uint8_t)(D2_ALL & ~D2_FLASH);
    g_feltRow = 0;
    g_handL = 0; g_handR = 39; g_handBand = 0;
    g_handPendL = 0xFF;
    g_meldTile = 0; g_meldMi = 0xFF; g_meldFresh = 0;
    g_tableHlShown = 0xFF;
    g_flashIndex = 0;
    g_meldCi = 0;
    g_cpuRight = 0xFF;
}

#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 25 || SCRIPT_STEP == 26 || SCRIPT_STEP == 27)
/* worst-case render state for the frame-budget and key-edge scenarios:
 * 13 overlapping hand cards plus a 13-card table run */
static void ui_hook_heavy_setup(void)
{
    uint8_t i;
    memset(&game, 0, sizeof(game));
    game.turn = TURN_HUMAN;
    game.phase = PHASE_ACTION;
    game.round = 3;
    game.difficulty = DIFF_HARD;
    game.pCount = 13;
    game.meldCount = 1;
    game.meldLen[0] = 13;
    for (i = 0; i < 13; i++) {
        game.pHand[i].id = (uint8_t)(26 + i);
        game.melds[0][i].id = i;
    }
    game.discardLen = 1;
    game.discard[0].id = 40;
    g_zone = ZONE_HAND;
    g_handFocus = 0;
    g_actionFocus = 0;
    sel_clear();
    screen = SCR_GAME;
    game_schedule_full();
}
#if SCRIPT_STEP == 25
void ui_hook_frame_budget(void)
{
    volatile uint8_t *m0 = (volatile uint8_t *)0xCFF0;
    volatile uint8_t *m1 = (volatile uint8_t *)0xCFF1;
    uint8_t step = 0;
    ui_hook_heavy_setup();
    while ((g_dirty | g_dirty2) && step < 100) {
        *m0 = step;
        game_render_next();
        *m1 = step;
        step++;
    }
}
#endif
#if SCRIPT_STEP == 26
void ui_hook_keyedge_setup(void)
{
    ui_hook_heavy_setup();
    *((volatile uint8_t *)0xCFF0) = 0x55;
}
#endif
#endif
#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 27)
/* 14-card run (13 natural hearts + joker) must stay inside the 29-column
 * meld area: sentinel the stock column cells a column-40 wrap would hit,
 * isolate the meld redraw, then schedule the full screen for the scenario */
void ui_hook_wide_meld(void)
{
    ui_hook_heavy_setup();
    game.hasOpenedHuman = 1;
    game.melds[0][13].id = 52;
    game.melds[0][13].rep = NO_REP;
    game.meldLen[0] = 14;
    rules_organize(game.melds[0], 14);

    *((volatile uint8_t *)0xCCC8u) = 0xA5;
    *((volatile uint8_t *)0xCCF0u) = 0xA5;
    *((volatile uint8_t *)0xCD18u) = 0xA5;
    *((volatile uint8_t *)0xCD40u) = 0xA5;
    *((volatile uint8_t *)0xE640u) = 0xA5;
    *((volatile uint8_t *)0xE780u) = 0xA5;
    *((volatile uint8_t *)0xE8C0u) = 0xA5;
    *((volatile uint8_t *)0xEA00u) = 0xA5;
    g_dirty = DIRTY_MELDS;
    g_dirty2 = 0;
    g_meldTile = 0; g_meldMi = 0xFF; g_meldFresh = 0; g_meldCi = 0;
    while (g_dirty & DIRTY_MELDS) draw_meld_tile();
    if (*((volatile uint8_t *)0xCCC8u) != 0xA5 ||
        *((volatile uint8_t *)0xCCF0u) != 0xA5 ||
        *((volatile uint8_t *)0xCD18u) != 0xA5 ||
        *((volatile uint8_t *)0xCD40u) != 0xA5 ||
        *((volatile uint8_t *)0xE640u) != 0xA5 ||
        *((volatile uint8_t *)0xE780u) != 0xA5 ||
        *((volatile uint8_t *)0xE8C0u) != 0xA5 ||
        *((volatile uint8_t *)0xEA00u) != 0xA5) {
        gfx_box(0, 0, 40, 25, COL_BLACK, COL_BLACK);
        for (;;) gfx_wait_frame();
    }
    game_schedule_full();
}
#endif
#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 30)
/* task 18 regression: wrapping focus across the hand must redraw the new and
 * old disjoint 4-column ranges in four scheduler jobs, not scan all 40
 * columns; returns 1 after scheduling the full screen for a screenshot */
uint8_t ui_hook_wrap_test(void)
{
    uint8_t n = 0, i;

    memset(&game, 0, sizeof(game));
    game.turn = TURN_HUMAN;
    game.phase = PHASE_ACTION;
    game.round = 3;
    game.pCount = 13;
    for (i = 0; i < 13; i++) game.pHand[i].id = (uint8_t)(26 + i);
    g_zone = ZONE_HAND;
    g_handFocus = 12;
    screen = SCR_GAME;
    g_dirty = 0;
    g_dirty2 = 0;
    g_handPendL = 0xFF;
    mark_hand_focus(0, 12);
    if (g_handPendL != 0 || g_handL != 36 || g_handR != 39) return 0;
    while ((g_dirty & DIRTY_HAND) && n < 10) {
        game_render_next();
        n++;
        if (n == 2 && (g_handPendL != 0xFF || g_handL != 0 || g_handR != 3))
            return 0;
    }
    if (n != 4 || (g_dirty & DIRTY_HAND)) return 0;
    game_schedule_full();
    return 1;
}
#endif

#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 33)
/* regression: moving table focus between two melds must recolour only the
 * stale and new melds' visible frame cells in one job -- no card bitmap or
 * interior cell is repainted */
uint8_t ui_hook_meld_focus_test(void)
{
    uint8_t m, c, n = 0;
    /* meld0 TL border cell/bitmap at (col 11,row 4); meld1 at col 20 */
    memset(&game, 0, sizeof(game));
    game.turn = TURN_HUMAN;
    game.phase = PHASE_ACTION;
    game.round = 3;
    game.pCount = 3;
    for (m = 0; m < 3; m++) game.pHand[m].id = (uint8_t)(26 + m);
    game.meldCount = 3;
    for (m = 0; m < 3; m++) {
        game.meldLen[m] = 3;
        for (c = 0; c < 3; c++) game.melds[m][c].id = (uint8_t)(m * 4 + c);
    }
    screen = SCR_GAME;
    g_zone = ZONE_TABLE;
    g_handFocus = 0;
    g_tableFocus = meld_base_target();
    g_actionFocus = 0;
    sel_clear();
    game_schedule_full();
    while ((g_dirty | g_dirty2) && n < 120) { game_render_next(); n++; }
    if (g_dirty | g_dirty2) return 0;
    if (*(volatile uint8_t *)0xCCABu != 0x13 ||
        *(volatile uint8_t *)0xCCB4u != 0x10) return 0;
    *(volatile uint8_t *)0xE558u = 0x5A;
    g_tableFocus = (uint8_t)(g_tableFocus + 1);
    g_dirty |= DIRTY_TABLE_HL;
    n = 0;
    while ((g_dirty | g_dirty2) && n < 20) { game_render_next(); n++; }
    if (n != 1 || (g_dirty | g_dirty2)) return 0;
    if (*(volatile uint8_t *)0xCCABu != 0x10 ||
        *(volatile uint8_t *)0xCCB4u != 0x13) return 0;
    if (*(volatile uint8_t *)0xE558u != 0x5A) return 0;
    game_schedule_full();
    return 1;
}
#endif

#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 47)
/* regression: toggling selection of the focused hand card only recolours its
 * outline and yellow mark in colour RAM; the card face/bitmap must not be
 * cleared/redrawn (a sentinel face bitmap byte proves no full redraw ran) */
uint8_t ui_hook_select_step(uint8_t phase)
{
    uint8_t c = hand_x(0), want;
    volatile uint8_t *cell = (volatile uint8_t *)0xCC00u +
        (uint16_t)(HAND_ROW - 1) * 40u + c;
    volatile uint8_t *mark = cell - 40;
    volatile uint8_t *bm = (volatile uint8_t *)0xE000u +
        ((uint16_t)(HAND_ROW + 2) * 40u + c + 1) * 8u;
    if (phase == 0) {
        if (cell[0] != 0x13 || mark[0] != 0x00) return 0;
        bm[0] = 0xFF;
        return 1;
    }
    if (bm[0] != 0xFF || sel_get(game.pHand[0].id) != (phase == 1)) return 0;
    want = (phase == 1) ? 0x17 : 0x13;
    if (cell[0] != want || cell[1] != want || cell[2] != want || cell[3] != want ||
        cell[40] != want || cell[43] != want || cell[80] != want || cell[83] != want ||
        cell[120] != want || cell[123] != want || cell[160] != want ||
        cell[161] != want || cell[162] != want || cell[163] != want) return 0;
    want = (phase == 1) ? 0x77 : 0x00;
    return mark[0] == want && mark[1] == want;
}
#endif

#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 46)
/* regression: overlapped table meld mini cards show rank and suit in their
 * visible left half; a ghost joker must render its represented suit pip in
 * that cell (not the star glyph that looked like a diamond) */
uint8_t ui_hook_ghost_suit_ok(void)
{
    static const uint8_t suits[4] = { SUIT_HEARTS, SUIT_SPADES, SUIT_DIAMONDS, SUIT_CLUBS };
    volatile uint8_t *bm = (volatile uint8_t *)0xE000u;
    Card c;
    uint8_t i, j;
    c.id = 52;
    for (i = 0; i < 4; i++) {
        c.rep = suit_rank_code(suits[i], RANK_QUEEN);
        card_draw_mini(0, 0, &c, COL_BLACK);
        for (j = 0; j < 8; j++)
            if (bm[(2 * 40 + 1) * 8 + j] != pip_small[suits[i]][j]) return 0;
    }
    return 1;
}
#endif
