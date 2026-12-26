/*
 * random.c - 16-bit xorshift PRNG for the C64 build
 * Seeded from VIC raster, SID noise and the jiffy clock at start-up.
 */
#include "../game/cards.h"
#include <c64/vic.h>
#include <c64/sid.h>

static uint16_t rng_state = 0xACE1u;

void rng_seed(uint16_t seed)
{
    rng_state = seed ? seed : 0xACE1u;
}

uint8_t rng_next(void)
{
    uint16_t x = rng_state;
    x ^= (uint16_t)(x << 7);
    x ^= (uint16_t)(x >> 9);
    x ^= (uint16_t)(x << 8);
    rng_state = x;
    return (uint8_t)(x >> 8);
}

uint16_t rng_mix(uint16_t a, uint16_t b)
{
    uint16_t x = (uint16_t)(a * 0x9E37u + b);
    x ^= (uint16_t)(x >> 7);
    x ^= (uint16_t)(x << 9);
    return x ? x : 0xACE1u;
}
