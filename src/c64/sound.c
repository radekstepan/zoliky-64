#include "sound.h"
#include "input.h"
#include "music_blob.h"
#include <c64/sid.h>
#include <c64/vic.h>
#include <c64/cia.h>

bool snd_sfx_on = true;
bool snd_music_on = true;

/* sound state lives in the AI region; sound_init()/sfx_play() set every field
 * before it is used (bss_ai is not cleared by startup) */
#pragma section( bss_ai, 0, , , bss )
#pragma bss(bss_ai)
static bool sfx_active;
static uint8_t sfx_id;
static uint8_t sfx_note;
static uint8_t sfx_timer;
static int16_t sfx_freq;
static uint8_t sfx_gate;
static bool music_playing;
#pragma bss(bss)

/* ------------------------- note frequency table (PAL) ------------------------- */
/* note index = (octave - 2) * 12 + pitch class; octaves 2..6 */
static const uint16_t note_freq[60] = {
    1114, 1180, 1250, 1325, 1403, 1487, 1575, 1669, 1768, 1873, 1985, 2103, /* octave 2 */
    2228, 2360, 2500, 2649, 2807, 2973, 3150, 3338, 3536, 3746, 3969, 4205, /* octave 3 */
    4455, 4720, 5001, 5298, 5613, 5947, 6300, 6675, 7072, 7493, 7938, 8410, /* octave 4 */
    8910, 9440, 10001, 10596, 11226, 11894, 12601, 13350, 14144, 14985, 15876, 16820, /* octave 5 */
    17820, 18880, 20003, 21192, 22452, 23787, 25202, 26700, 28288, 29970, 31752, 33640, /* octave 6 */
};

#define NI(oct, pc) ((uint8_t)(((oct) - 2) * 12 + (pc)))
#define PC_C 0
#define PC_CS 1
#define PC_D 2
#define PC_DS 3
#define PC_E 4
#define PC_F 5
#define PC_FS 6
#define PC_G 7
#define PC_GS 8
#define PC_A 9
#define PC_AS 10
#define PC_B 11
#define REST 0xFF

/* ------------------------------- SFX bank ------------------------------- */
typedef struct {
    uint8_t ctrl;
    uint16_t pw;
    uint8_t ad;
    uint8_t sr;
    uint8_t step;       /* frames per note */
    uint8_t count;
    int16_t slide;      /* frequency register delta per frame */
    const uint8_t *notes;
} SfxDef;

static const uint8_t sfx_sel_notes[]   = { NI(5, PC_E), NI(5, PC_A) };
static const uint8_t sfx_move_notes[]  = { NI(5, PC_D), NI(5, PC_A) };
static const uint8_t sfx_deal_notes[]  = { NI(5, PC_C), NI(4, PC_A), NI(4, PC_F) };
static const uint8_t sfx_draw_notes[]  = { NI(4, PC_A) };
static const uint8_t sfx_disc_notes[]  = { NI(5, PC_C) };
static const uint8_t sfx_meld_notes[]  = { NI(5, PC_D), NI(5, PC_F), NI(5, PC_A), NI(6, PC_D) };
static const uint8_t sfx_bad_notes[]   = { NI(3, PC_D), REST, NI(3, PC_CS), REST };
static const uint8_t sfx_jolly_notes[] = { NI(5, PC_A), NI(5, PC_CS), NI(5, PC_E), NI(6, PC_A) };
static const uint8_t sfx_win_notes[]   = { NI(5, PC_D), NI(5, PC_F), NI(5, PC_A), NI(6, PC_D), REST, NI(6, PC_C), NI(6, PC_D), NI(6, PC_F) };
static const uint8_t sfx_lose_notes[]  = { NI(5, PC_A), NI(5, PC_F), NI(5, PC_D), NI(4, PC_A), NI(4, PC_D) };

#define WAVE_TRI   (SID_CTRL_TRI)
#define WAVE_PULSE (SID_CTRL_RECT)
#define WAVE_SAW   (SID_CTRL_SAW)
#define WAVE_NOISE (SID_CTRL_NOISE)

static const SfxDef sfx_bank[SFX_COUNT] = {
    /* SELECT  */ { WAVE_TRI,   0x0000, 0x02, 0x00, 2, 2,    0, sfx_sel_notes },
    /* MOVE    */ { WAVE_PULSE, 0x0200, 0x02, 0x00, 2, 2,    0, sfx_move_notes },
    /* DEAL    */ { WAVE_NOISE, 0x0000, 0x02, 0x00, 2, 3, -700, sfx_deal_notes },
    /* DRAW    */ { WAVE_PULSE, 0x0300, 0x12, 0x25, 7, 1,  420, sfx_draw_notes },
    /* DISCARD */ { WAVE_NOISE, 0x0000, 0x12, 0x25, 7, 1, -520, sfx_disc_notes },
    /* MELD    */ { WAVE_PULSE, 0x0200, 0x12, 0x35, 3, 4,    0, sfx_meld_notes },
    /* INVALID */ { WAVE_PULSE, 0x0800, 0x04, 0x14, 4, 4,    0, sfx_bad_notes },
    /* JOLLY   */ { WAVE_TRI,   0x0000, 0x12, 0x35, 3, 4,    0, sfx_jolly_notes },
    /* WIN     */ { WAVE_PULSE, 0x0400, 0x12, 0x46, 7, 8,    0, sfx_win_notes },
    /* LOSE    */ { WAVE_TRI,   0x0000, 0x13, 0x36, 8, 5,    0, sfx_lose_notes },
};


void sfx_play(uint8_t id)
{
    const SfxDef *d;
    if (!snd_sfx_on || id >= SFX_COUNT) return;
    d = &sfx_bank[id];
    __asm { sei }
    sfx_id = id;
    sfx_active = true;
    sfx_note = 0;
    sfx_gate = 0;
    sfx_timer = 0;
    sfx_freq = 0;
    sid.voices[2].ctrl = d->ctrl;               /* gate off */
    sid.voices[2].pwm = d->pw;
    sid.voices[2].attdec = d->ad;
    sid.voices[2].susrel = d->sr;
    __asm { cli }
}

/* ------------------------------- music ------------------------------- */
/* The music is the actual BAL8TRO track (bal8tro.prg $B000-$BF50): a
 * 25-register SID snapshot player with 3 voices, fast pulse arpeggios/chords,
 * filter sweeps, noise percussion and its real song/pattern tables. The
 * relocated engine and data live in music_blob.c; the player ticks once per
 * PAL frame from the raster IRQ below and writes the full $D400-$D418
 * snapshot itself. Voice 2 is shared with the SFX bank: after the music tick
 * the active SFX is overlaid on voice 2 so music writes never clobber SFX. */

/* save the two zero-page bytes the BAL8TRO player uses as its data pointer,
 * because the tick can interrupt KERNAL disk I/O (which may rely on them) */
static void music_tick(void)
{
    __asm volatile {
        pha
        txa
        pha
        tya
        pha
        lda $fe
        pha
        lda $ff
        pha
        jsr $bafc
        pla
        sta $ff
        pla
        sta $fe
        pla
        tay
        pla
        tax
        pla
    }
}

/* restore the player's writable state and self-modified operands to the
 * exact bytes present in the pristine bal8tro image before a fresh start */
static void music_reset_player(void)
{
    volatile uint8_t *st = (volatile uint8_t *)MUS_STATE_ADDR;
    const uint8_t *p = &mus_r2[MUS_STATE_PAIR_OFF];
    volatile uint8_t *code = (volatile uint8_t *)MUS_CODE_ADDR;
    const uint8_t *q = &mus_r2[MUS_CODE_RESET_OFF];
    uint8_t i;
    uint16_t off;

    for (i = 0; i < MUS_STATE_LEN; i++) st[i] = 0;
    for (i = 0; i < MUS_STATE_PAIR_COUNT; i++) {
        st[p[0]] = p[1];
        p += 2;
    }
    for (i = 0; i < MUS_CODE_RESET_COUNT; i++) {
        off = (uint16_t)(q[0] | ((uint16_t)q[1] << 8));
        code[off] = q[2];
        q += 3;
    }
}

/* called once at boot (before gfx_init clears the colour matrix) to copy the
 * initial $0400 image out of its temporary PRG load position at $CC00 */
void music_boot_copy(void)
{
    volatile uint8_t *dst = (volatile uint8_t *)MUS_STATE_ADDR;
    uint16_t i;
    for (i = 0; i < MUS_BOOT_SIZE; i++) dst[i] = mus_boot[i];
}

static void music_silence(void)
{
    /* stop all music voices; preserve an active SFX on voice 2 */
    sid.voices[0].ctrl = 0;
    sid.voices[0].freq = 0;
    sid.voices[1].ctrl = 0;
    sid.voices[1].freq = 0;
    if (!sfx_active) {
        sid.voices[2].ctrl = 0;
        sid.voices[2].freq = 0;
    }
    sid.resfilt = 0;
    sid.ffreq = 0;
    sid.fmodevol = 0x0F;
}

void music_start(void)
{
    __asm { sei }
    music_reset_player();
    music_playing = snd_music_on ? true : false;
    if (!music_playing) music_silence();
    __asm { cli }
}

void music_stop(void)
{
    __asm { sei }
    music_playing = false;
    music_silence();
    __asm { cli }
}

#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 28)
/* test-build-only hooks for the title-music regression scenario */
volatile uint8_t sound_hook_music_ticks;
uint8_t sound_hook_music_ticks_get(void)
{
    return sound_hook_music_ticks;
}
uint8_t sound_hook_music_state(void)
{
    return music_playing ? 1 : 0;
}
#endif

void sound_init(void)
{
    uint8_t i;
    __asm { sei }
    for (i = 0; i < 3; i++) {
        sid.voices[i].freq = 0;
        sid.voices[i].pwm = 0x0800;
        sid.voices[i].ctrl = 0;
        sid.voices[i].attdec = 0;
        sid.voices[i].susrel = 0;
    }
    sid.resfilt = 0;
    sid.ffreq = 0;
    sid.fmodevol = 0x0F;

    /* sfx voice defaults */
    sid.voices[2].attdec = 0x02;
    sid.voices[2].susrel = 0x00;

    sfx_active = false;
    sfx_id = 0;
    sfx_gate = 0;
    sfx_freq = 0;
    music_playing = false;
    music_reset_player();
    __asm { cli }
}

/* Raster IRQ at line 250 (once per PAL frame) keeps sound/music running even
 * while the main loop is busy redrawing a screen or blocked in KERNAL disk I/O.
 * In $01=$35 mode the CPU IRQ vector comes from RAM ($FFFE); while KERNAL ROM
 * is visible during disk I/O the KERNAL IRQ entry jumps through $0314. The
 * relocated BAL8TRO player lives in RAM under BASIC ($BA00-$BFFF, visible in
 * both modes) and $C622-$CBFF/$0400, so it keeps ticking during disk I/O too. */
#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 18)
volatile uint16_t sound_hook_ticks;
__noinline uint16_t sound_hook_get_ticks(void)
{
    return sound_hook_ticks;
}
#endif

__interrupt void music_irq_tick(void)
{
#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 18)
    sound_hook_ticks++;
#endif
    sound_frame();
    input_irq_sample();
}

__asm music_irq_hw
{
    pha
    txa
    pha
    tya
    pha
    lda #$01
    sta $d019
    jsr music_irq_tick
    pla
    tay
    pla
    tax
    pla
    rti
}

__asm music_irq_kernal
{
    lda #$01
    sta $d019
    jsr music_irq_tick
    jmp $ea81
}

void sound_irq_init(void)
{
    /* bss_ai is not cleared by startup: keep the first raster ticks silent
     * until sound_init()/music_start() configure the player */
    music_playing = false;
    sfx_active = false;
    *((void **)0x0314) = music_irq_kernal;
    *((void **)0xFFFE) = music_irq_hw;
    cia1.icr = 0x7F;                    /* disable CIA1 timer IRQs */
    if (cia1.icr) { }
    vic.intr_ctrl = VIC_INTR_RST;
    vic.intr_enable = VIC_INTR_RST;
    vic.raster = 250;
    __asm { cli }
}

void sound_frame(void)
{
    /* --- BAL8TRO music tick (writes the full $D400-$D418 snapshot) --- */
    if (music_playing) {
        if (snd_music_on) {
#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 28)
            sound_hook_music_ticks++;
#endif
            music_tick();
        } else {
            music_playing = false;
            music_silence();
        }
    }

    /* --- SFX overlay on voice 2 (priority over the music snapshot) --- */
    if (sfx_active) {
        const SfxDef *d = &sfx_bank[sfx_id];
        /* the music tick rewrote voice 2: put the SFX instrument back */
        sid.voices[2].pwm = d->pw;
        sid.voices[2].attdec = d->ad;
        sid.voices[2].susrel = d->sr;
        if (sfx_timer == 0) {
            if (sfx_note >= d->count) {
                sid.voices[2].ctrl = d->ctrl;       /* gate off: release */
                sfx_active = false;
            } else {
                uint8_t n = d->notes[sfx_note++];
                sid.voices[2].ctrl = d->ctrl;       /* gate off for retrigger */
                if (n == REST) {
                    sfx_gate = 0;
                    sfx_freq = 0;
                } else {
                    sfx_freq = (int16_t)note_freq[n];
                    sid.voices[2].freq = (unsigned)sfx_freq;
                    sid.voices[2].ctrl = (uint8_t)(d->ctrl | SID_CTRL_GATE);
                    sfx_gate = 1;
                }
                sfx_timer = d->step;
            }
        } else {
            sfx_timer--;
            if (sfx_gate && d->slide != 0) {
                sfx_freq = (int16_t)(sfx_freq + d->slide);
                if (sfx_freq < 1) sfx_freq = 1;
                if (sfx_freq > 30000) sfx_freq = 30000;
                sid.voices[2].freq = (unsigned)sfx_freq;
            }
        }
    }
}
