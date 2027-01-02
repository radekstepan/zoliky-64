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
 *    boundary of a sent byte, and at the end of every received byte on the
 *    read path.
 *  - wait_line() polls with interrupts enabled after the first 256 polls while
 *    the bus is static; short handshakes stay masked, long drive-busy waits
 *    keep the raster music tick continuous.
 *  - Every bus wait is bounded. ATN acknowledge uses a short timeout so an
 *    absent drive fails quickly; bit clocks in iec_read() are bounded too.
 *    Any error path calls iec_init() to reset the bus lines to idle.
 */
#include "iec.h"
#include <c64/cia.h>

#define ATNOUT   0x08
#define CLKOUT   0x10
#define DATAOUT  0x20
#define CLKIN    0x40
#define DATAIN   0x80

/* short timeout for the ATN acknowledge (~25 ms): an absent drive fails fast */
#define ATN_ACK_TRIES 0x0200u
#define IEC_LINE_TRIES 0xFFFFu
#define IEC_BIT_TRIES  250u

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

#pragma optimize(push)
#pragma optimize(1)
static bool wait_line_t(uint8_t mask, uint8_t want, uint16_t limit);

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

/* Wait for a CIA2 input line state. Short timeouts stay fully masked; long
 * waits enable the raster IRQ during the poll delay after the first 256 polls
 * (tight handshake waits resolve well before that) so music keeps ticking
 * while the drive is busy. Success always returns with interrupts masked.
 * All waits are bounded. */
/* short ATN acknowledge poll: stays fully masked for the whole timeout */
static bool wait_line_ack(uint8_t mask, uint8_t want, uint16_t limit)
{
    uint16_t n = limit;
    do {
        __asm { sei }
        if (((cia2.pra & mask) != 0) == want) return true;
        delay(5);
    } while (--n);
    __asm { sei }
    iec_status = IEC_TIMEOUT;
    return false;
}


static bool wait_line(uint8_t mask, uint8_t want)
{
    return wait_line_t(mask, want, IEC_LINE_TRIES);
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
    /* Poll for the EOI ACK directly: a fixed pre-delay shifts the sampling
     * window with VIC badlines / raster-IRQ phase and can miss the 1541 ACK. */
    return data_check();
}

/* Sender byte transfer. The caller holds interrupts masked through the bit
 * timing and ACK check; only the initial wait_line() poll is interruptible. */
static bool iec_writeb(uint8_t b);
/* 64-byte alignment keeps the bit-loop BNE within one 6502 page so its
 * taken-branch timing never gains the page-cross penalty (1541 serial timing).
 * The DATA update below is branchless so 0 and 1 bits take identical cycles. */
#pragma section( iec_code, 0 )
#pragma code( iec_code )
#pragma align(iec_writeb, 64)
static bool iec_writeb(uint8_t b)
{
    uint8_t i;
    clock_true();
    if (!wait_line(DATAIN, 1)) return false;
    delay(15);                 /* listener-release settle (covers disk writes) */
    irq_window();
    for (i = 0; i < 8; i++) {
        clock_false();
        delay(5);
        /* Branchless DATA update: an if/else here saved one cycle on 1-bits
         * and shifted the bit clock for patterns such as 0x64, breaking the
         * 1541 ACK on some saves. */
        {
            uint8_t bit = (uint8_t)((~b & 1u) << 5);
            cia2.pra = (uint8_t)((cia2.pra & (uint8_t)~DATAOUT) | bit);
        }
        clock_true();
        b >>= 1;
        delay(5);
    }
    clock_false();
    data_true();
    return data_check();
}

/* 64-byte alignment keeps this delay/SEI loop inside one 6502 page so its
 * taken branches never gain a page-cross cycle (IEC line-poll timing). The
 * three NOPs on the timeout exit pad the routine to a full 64-byte block so
 * the aligned iec_writeb follows immediately with no alignment gap. */
#pragma align(wait_line_t, 64)
static bool wait_line_t(uint8_t mask, uint8_t want, uint16_t limit)
{
    uint16_t n = limit;
    do {
        __asm { sei }
        if (((cia2.pra & mask) != 0) == want) return true;
        if (n < 0xFF00u) __asm { cli }
        delay(5);
        __asm { sei }
    } while (--n);
    __asm { sei }
    __asm {
        nop
        nop
        nop
    }
    iec_status = IEC_TIMEOUT;
    return false;
}

#pragma code( code )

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
    uint8_t i, cnt, c;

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
            data_false();
            return 0;
        }
    }

    for (i = 0; i < 8; i++) {
#ifdef VICE_IEC_HOOK
        {
            static bool wedge_marked;
            if (!wedge_marked) {
                wedge_marked = true;
                *((volatile uint8_t *)0xCFF0) = 0x57;
            }
        }
#endif
        cnt = (uint8_t)IEC_BIT_TRIES;
        while (!((c = cia2.pra) & CLKIN)) {
            if (--cnt == 0) goto fail;
        }
        b >>= 1;
        b |= (uint8_t)(c & 0x80);
        cnt = (uint8_t)IEC_BIT_TRIES;
        while (cia2.pra & CLKIN) {
            if (--cnt == 0) goto fail;
        }
    }

    data_false();
    irq_window();
    return b;
fail:
    iec_status = IEC_TIMEOUT;
    data_false();
    return 0;
}

static bool atn_setup(bool short_ack)
{
    clock_true();
    data_true();
    atn_false();
    clock_false();
    delay(200);
    if (short_ack) return wait_line_ack(DATAIN, 0, ATN_ACK_TRIES);
    return wait_line_t(DATAIN, 0, IEC_LINE_TRIES);
}

/* send an ATN command byte and optional secondary address; the initial OPEN
 * command uses the short acknowledge timeout so an absent drive fails fast,
 * while other command/unlisten frames tolerate a busy drive */
static bool iec_atn(uint8_t cmd, uint8_t sec)
{
    bool ok;
    if (!atn_setup(sec == 0xF2)) return false;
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

bool iec_disk_close(void)
{
    if (!iec_disk_close_begin()) return false;
    return iec_disk_unlisten_end();
}

/* Start the data-channel LISTEN: pulse ATN and wait for the drive ACK, then
 * leave CLK low while the caller waits for DATA release across frames. */
bool iec_disk_atn_begin(void)
{
    iec_status = IEC_OK;
    __asm { sei }
    if (!atn_setup(false)) {
        __asm { cli }
        iec_init();
        return false;
    }
    clock_true();
    __asm { cli }
    return true;
}

bool iec_disk_write_end(const void *data, uint16_t len)
{
    const uint8_t *p = (const uint8_t *)data;
    uint16_t i = 0;
    __asm { sei }
    if (iec_writeb(0x28) && iec_writeb(0x62)) {
        atn_true();
        while (i < len) {
            if (!iec_write(p[i])) break;
            i++;
        }
        if (i == len && iec_unlisten()) { __asm { cli } return true; }
    }
    __asm { cli }
    iec_init();
    return false;
}

bool iec_disk_write(const void *data, uint16_t len)
{
    return iec_disk_atn_begin() && iec_disk_write_end(data, len);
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

/* Read the first two bytes of the DOS error/status channel (15) and require
 * "00", then UNTALK. Any bus/read error resets the bus and returns false. */
bool iec_disk_status_ok(void)
{
    uint8_t a = 0, b = 0;
    iec_status = IEC_OK;
    __asm { sei }
    iec_talk(15);
    if (iec_status < IEC_ERROR) {
        a = iec_read();
        if (iec_status < IEC_ERROR) b = iec_read();
        if (iec_status < IEC_ERROR) {
            iec_status = IEC_OK;
            iec_atn(0x5F, 0xFF);
        }
        __asm { cli }
        if (iec_status < IEC_ERROR && a == '0' && b == '0') return true;
    } else {
        __asm { cli };
    }
    iec_init();
    return false;
}

/* Split close/unlisten handshakes for the background settings writer: the
 * long 1541 busy waits happen before the data-channel command byte and before
 * the final close unlisten, so the caller waits for DATA release across
 * frames and calls the short synchronous transfers in between. */
bool iec_disk_close_begin(void)
{
    iec_status = IEC_OK;
    __asm { sei };
    if (!iec_atn(0x28, 0xE2) || !atn_setup(false)) {
        __asm { cli };
        iec_init();
        return false;
    }
    clock_true();
    __asm { cli };
    return true;
}

bool iec_disk_unlisten_end(void)
{
    bool ok;
    __asm { sei };
    ok = iec_writeb(0x3F);
    if (ok) atn_true();
    clock_true();
    __asm { cli };
    if (!ok) iec_init();
    return ok;
}

#pragma optimize(pop)
