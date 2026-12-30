#include "text.h"
#include "cards.h"
#include "../c64/assets.h"

/* packed into the 30-byte gap before mus_r2 to save main-region data space */
#pragma section( ro_gap_mid, 0 )
#pragma data( ro_gap_mid )
static const char suit_chars[4] = { CH_HEART, CH_SPADE, CH_DIAM, CH_CLUB };
static const char hex_chars[] = "0123456789ABCDEF";
#pragma data( data )

void text_reset(TextBuf *b)
{
    b->len = 0;
    b->data[0] = 0;
}

void text_app(TextBuf *b, const char *s)
{
    uint8_t n = b->len;
    uint8_t i = 0;
    while (s[i] && (uint8_t)(n + i) < TEXT_CAP - 1) {
        b->data[n + i] = s[i];
        i++;
    }
    b->data[n + i] = 0;
    b->len = (uint8_t)(n + i);
}

void text_appu(TextBuf *b, uint16_t v)
{
    char tmp[6];
    uint8_t k = 0, n;
    if (v == 0) {
        text_app(b, "0");
        return;
    }
    while (v > 0) {
        uint16_t d = (uint16_t)(v / 10);
        tmp[k++] = (char)('0' + (uint8_t)(v - d * 10));
        v = d;
    }
    n = b->len;
    while (k > 0 && n < TEXT_CAP - 1) b->data[n++] = tmp[--k];
    b->data[n] = 0;
    b->len = n;
}

void text_appi(TextBuf *b, int8_t v)
{
    if (v < 0) {
        text_app(b, "-");
        text_appu(b, (uint16_t)(0 - (int16_t)v));
    } else {
        if (v > 0) text_app(b, "+");
        text_appu(b, (uint16_t)v);
    }
}

void text_apphex(TextBuf *b, uint8_t v)
{
    char t[3];
    t[0] = hex_chars[(v >> 4) & 15];
    t[1] = hex_chars[v & 15];
    t[2] = 0;
    text_app(b, t);
}

uint8_t card_name(const Card *c, char *out, uint8_t cap)
{
    char tmp[CARD_NAME_MAX];
    uint8_t n = 0, i;
    uint8_t code = card_code_of_id(c->id);
    bool joker_rep = false;

    if (code >= 52) {
        if (c->rep >= 52) {
            tmp[n++] = 'J'; tmp[n++] = 'K'; tmp[n++] = 'R';
        } else {
            tmp[n++] = 'J'; tmp[n++] = 'K'; tmp[n++] = '(';
            code = c->rep;
            joker_rep = true;
        }
    }
    if (code < 52) {
        uint8_t r = code_rank(code);
        uint8_t s = code_suit(code);
        if (r == 8) {
            tmp[n++] = '1'; tmp[n++] = '0';
        } else if (r < 8) {
            tmp[n++] = (char)('2' + r);
        } else {
            tmp[n++] = "JQKA"[r - 9];
        }
        tmp[n++] = suit_chars[s];
        if (joker_rep) tmp[n++] = ')';
    }

    if (cap == 0) return 0;
    if (n >= cap) n = (uint8_t)(cap - 1);
    for (i = 0; i < n; i++) out[i] = tmp[i];
    out[n] = 0;
    return n;
}

void text_app_card(TextBuf *b, const Card *c)
{
    char tmp[CARD_NAME_MAX];
    card_name(c, tmp, CARD_NAME_MAX);
    text_app(b, tmp);
}

void text_trunc(TextBuf *b, uint8_t max)
{
    if (b->len > max) {
        b->len = max;
        b->data[max] = 0;
    }
}

void text_copy(char *dst, uint8_t cap, const char *src)
{
    uint8_t n = 0;
    if (cap == 0) return;
    while (src[n] && n < cap - 1) {
        dst[n] = src[n];
        n++;
    }
    dst[n] = 0;
}
