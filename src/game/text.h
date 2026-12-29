/*
 * text.h - bounded UI string builder and card name formatting
 *
 * Shared by the C64 UI and host tests (no platform dependencies). The builder
 * always keeps `data` NUL-terminated within TEXT_CAP bytes and silently
 * truncates when appends exceed the capacity.
 */
#ifndef ZOLIKY_TEXT_H
#define ZOLIKY_TEXT_H

#include <stdint.h>
#include "cards.h"

#define TEXT_CAP        48  /* includes the terminating NUL: max 47 chars */
#define CARD_NAME_MAX    8  /* worst case "JK(10♥)" + NUL */

typedef struct {
    char data[TEXT_CAP];
    uint8_t len;
} TextBuf;

#define TEXT_STATIC_ASSERT(name, cond) \
    typedef char text_assert_##name[(cond) ? 1 : -1]

TEXT_STATIC_ASSERT(cap_fits_u8, TEXT_CAP > 0 && TEXT_CAP < 256);
TEXT_STATIC_ASSERT(card_name_min, CARD_NAME_MAX >= 8);

void text_reset(TextBuf *b);
void text_app(TextBuf *b, const char *s);
void text_appu(TextBuf *b, uint16_t v);
void text_appi(TextBuf *b, int8_t v);
void text_apphex(TextBuf *b, uint8_t v);
void text_app_card(TextBuf *b, const Card *c);
void text_trunc(TextBuf *b, uint8_t max);

/* Bounded copy into a fixed buffer: always NUL-terminates when cap > 0 and
 * silently truncates to cap-1 characters. */
void text_copy(char *dst, uint8_t cap, const char *src);

/* Format a card label into out, truncating to at most cap-1 characters and
 * always NUL-terminating when cap > 0. Returns the written length. */
uint8_t card_name(const Card *c, char *out, uint8_t cap);

#endif
