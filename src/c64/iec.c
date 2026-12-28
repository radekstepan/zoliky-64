/*
 * iec.c - CBM IEC serial bus I/O for device 8
 *
 * Based on the Oscar64 iecbus protocol (CIA2 port A bit-banging, standard CBM
 * DOS LISTEN/TALK/OPEN/CLOSE commands). The 1541 uses short handshake pulses
 * and expects the C64 to react promptly, so bit-banging, ACK checks and
 * line polling normally run with interrupts masked; letting the raster music
 * IRQ interrupt those phases loses bytes or desyncs the bus.
 *
 * Music / disk-I/O balance:
 *  - irq_window() lets a pending 50 Hz raster IRQ run at the static byte-ready
 *    boundary of a sent byte (after the drive has released the handshake and
 *    before the 8 data bits are clocked out). The drive tolerates pauses there.
 *  - Settings/high-score writes (storage_save_settings) set iec_fast_enabled:
 *    wait_line() polls with interrupts enabled between reads (as the original
 *    Oscar64 driver did), which keeps music ticking at 50 Hz with no missed
 *    frames while the drive is busy opening/closing the small ZOLIKY.CFG file.
 *  - Game save/load transfers keep iec_fast_enabled false: line polling and
 *    bit timing stay interrupt-masked for byte-exact reliability, with music
 *    ticks still let in by irq_window() at write byte boundaries.
 *  - All bus waits are bounded so a missing drive 8 times out instead of hanging.
 */
#include "iec.h"
#include <c64/cia.h>

#define ATNOUT   0x08
#define CLKOUT   0x10
#define DATAOUT  0x20
#define CLKIN    0x40
#define DATAIN   0x80

enum {
    IEC_OK = 0x00,
    IEC_EOF = 0x01,
    IEC_QUEUED = 0x02,
    IEC_ERROR = 0x80,
    IEC_TIMEOUT,
    IEC_DATA_CHECK
};

static uint8_t iec_status;
static uint8_t iec_queue;
bool iec_fast_enabled;

#pragma optimize(push)
#pragma optimize(1)

/* multiples of ~5us (5 cycles per loop iteration) */
static void delay(uint8_t n)
{
    __asm {
        ldx n
    l1:
        dex
        bne l1
    }
}

static inline void data_true(void)  { cia2.pra &= (uint8_t)~DATAOUT; }
static inline void data_false(void) { cia2.pra |= DATAOUT; }
static inline void clock_true(void) { cia2.pra &= (uint8_t)~CLKOUT; }
static inline void clock_false(void){ cia2.pra |= CLKOUT; }
static inline void atn_true(void)   { cia2.pra &= (uint8_t)~ATNOUT; }
static inline void atn_false(void)  { cia2.pra |= ATNOUT; }

static inline bool data_in(void)
{
    return (cia2.pra & DATAIN) != 0;
}

static inline bool clock_in(void)
{
    return (cia2.pra & CLKIN) != 0;
}

/* Let a pending raster IRQ run between two protocol steps while the bus is
 * static. Caller holds interrupts masked; we return with interrupts masked. */
static void irq_window(void)
{
    __asm volatile {
        cli
        nop
        nop
        nop
        sei
    }
}

/* Wait for a CIA2 input line state. In fast (settings write) mode interrupts
 * are enabled during the poll delay after the first 255 polls (tight handshake
 * waits resolve well before that), so the 50 Hz music IRQ keeps running while
 * the drive is busy without stretching a short line transition. Success always
 * returns with interrupts masked so the next line change or bit stays atomic.
 * In normal mode polling stays tight and masked. */
static bool wait_line(uint8_t mask, uint8_t want)
{
    uint16_t n = 0xFFFF;
    do {
        bool fast;
        __asm { sei }
        if (((cia2.pra & mask) != 0) == want) return true;
        fast = iec_fast_enabled && n < 0xFF00;
        if (fast) __asm { cli }
        delay(5);
        if (fast) __asm { sei }
    } while (--n);
    __asm { sei }
    iec_status = IEC_TIMEOUT;
    return false;
}

/* Wait for the listener ACK; caller holds interrupts masked because the drive
 * expects a prompt response once it has acknowledged the byte. */
static bool data_check(void)
{
    uint8_t cnt = 200;
    do {
        if (!data_in()) return true;
        delay(5);
    } while (--cnt);
    iec_status = IEC_DATA_CHECK;
    return false;
}

static bool iec_eoib(void)
{
    clock_true();
    if (!wait_line(DATAIN, 1)) return false;
    delay(40);
    return data_check();
}

/* Sender byte transfer. The caller holds interrupts masked through the bit
 * timing and ACK check; only the initial wait_line() poll is interruptible in
 * fast (settings write) mode. */
static bool iec_writeb(uint8_t b)
{
    uint8_t i;
    clock_true();
    if (!wait_line(DATAIN, 1)) return false;
    delay(5);
    irq_window();
    for (i = 0; i < 8; i++) {
        clock_false();
        delay(5);
        if (b & 1) data_true();
        else data_false();
        clock_true();
        b >>= 1;
        delay(5);
    }
    clock_false();
    data_true();
    return data_check();
}

static bool iec_write(uint8_t b)
{
    if (iec_status == IEC_QUEUED) {
        iec_status = IEC_OK;
        if (!iec_writeb(iec_queue)) return false;
    }
    if (iec_status >= IEC_ERROR) return false;
    iec_queue = b;
    iec_status = IEC_QUEUED;
    return true;
}

static uint8_t iec_read(void)
{
    uint8_t b = 0;
    uint8_t i, c;
    uint8_t cnt;

    if (!wait_line(CLKIN, 1)) return 0;
    data_true();

    cnt = 100;
    while (cnt > 0 && clock_in()) cnt--;

    if (cnt == 0) {
        iec_status = IEC_EOF;
        data_false();
        delay(10);
        data_true();

        cnt = 200;
        while (cnt > 0 && clock_in()) cnt--;

        if (cnt == 0) {
            iec_status = IEC_TIMEOUT;
            return 0;
        }
    }

    for (i = 0; i < 8; i++) {
        while (!((c = cia2.pra) & CLKIN)) ;
        b >>= 1;
        b |= (uint8_t)(c & 0x80);
        while (cia2.pra & CLKIN) ;
    }

    data_false();
    return b;
}

/* send an ATN command byte and optional secondary address */
static bool iec_atn(uint8_t cmd, uint8_t sec)
{
    bool ok;
    clock_true();
    data_true();
    atn_false();
    clock_false();
    delay(200);
    if (!wait_line(DATAIN, 0)) return false;
    ok = iec_writeb(cmd);
    if (ok && sec != 0xFF) ok = iec_writeb(sec);
    if (ok) atn_true();
    return ok;
}

static void iec_talk(uint8_t sec)
{
    iec_status = IEC_OK;
    if (!iec_atn(0x48, (uint8_t)(sec | 0x60))) return;
    data_false();
    clock_true();
    if (!wait_line(CLKIN, 0)) return;
    delay(10);
}

static bool iec_unlisten(void)
{
    if (iec_status == IEC_QUEUED) {
        iec_status = IEC_OK;
        if (!iec_eoib() || !iec_writeb(iec_queue)) return false;
    }
    if (iec_status >= IEC_ERROR || !iec_atn(0x3F, 0xFF)) return false;
    clock_true();
    return true;
}

void iec_init(void)
{
    /* preserve VIC bank bits 0-1; make serial lines outputs, idle released */
    cia2.ddra = 0x3F;
    cia2.pra &= (uint8_t)~0x38;
}

bool iec_disk_open(const char *name)
{
    uint8_t i = 0;
    iec_status = IEC_OK;
    __asm { sei }
    if (iec_atn(0x28, 0xF2)) {
        while (name[i]) {
            if (!iec_write((uint8_t)name[i])) break;
            i++;
        }
        if (!name[i] && iec_unlisten()) { __asm { cli } return true; }
    }
    __asm { cli }
    iec_init();
    return false;
}

void iec_disk_close(void)
{
    iec_status = IEC_OK;
    __asm { sei }
    if (!iec_atn(0x28, 0xE2) || !iec_unlisten()) {
        __asm { cli }
        iec_init();
        return;
    }
    __asm { cli }
}

int iec_disk_write(const void *data, uint16_t len)
{
    const uint8_t *p = (const uint8_t *)data;
    uint16_t i = 0;
    iec_status = IEC_OK;
    __asm { sei }
    iec_atn(0x28, 0x62);
    if (iec_status < IEC_ERROR) {
        while (i < len) {
            if (!iec_write(p[i])) break;
            i++;
        }
        if (i == len && iec_unlisten()) { __asm { cli } return (int)len; }
    }
    __asm { cli }
    iec_init();
    return -1;
}

int iec_disk_read(void *data, uint16_t max)
{
    uint8_t *p = (uint8_t *)data;
    uint16_t i = 0;
    uint8_t ch;
    __asm { sei }
    iec_talk(2);
    if (iec_status < IEC_ERROR) {
        while (i < max) {
            ch = iec_read();
            if (iec_status >= IEC_ERROR) break;
            p[i++] = ch;
            if (iec_status != IEC_OK) break;
        }
        if (iec_status < IEC_ERROR) iec_atn(0x5F, 0xFF);
        if (iec_status < IEC_ERROR) { __asm { cli } return (int)i; }
    }
    __asm { cli }
    iec_init();
    return -1;
}

#pragma optimize(pop)
