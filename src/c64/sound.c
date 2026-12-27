#include "sound.h"
#include <c64/sid.h>
#include <c64/vic.h>
#include <c64/cia.h>

bool snd_sfx_on = true;
bool snd_music_on = true;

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

static bool sfx_active;
static uint8_t sfx_id;
static uint8_t sfx_note;
static uint8_t sfx_timer;
static int16_t sfx_freq;
static uint8_t sfx_gate;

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
#define MUSIC_STEPS 32
#define MUSIC_STEP_FRAMES 12

/* D minor loop: Dm | Bb | C | Dm */
static const uint8_t bass_pat[MUSIC_STEPS] = {
    NI(2, PC_D), REST, NI(3, PC_D), REST, NI(2, PC_A), REST, NI(3, PC_D), REST,
    NI(2, PC_AS), REST, NI(3, PC_AS), REST, NI(3, PC_F), REST, NI(3, PC_AS), REST,
    NI(3, PC_C), REST, NI(4, PC_C), REST, NI(3, PC_G), REST, NI(4, PC_C), REST,
    NI(2, PC_D), REST, NI(3, PC_D), REST, NI(2, PC_A), REST, NI(3, PC_C), REST,
};

static const uint8_t lead_pat[MUSIC_STEPS] = {
    NI(4, PC_A), NI(5, PC_D), NI(5, PC_F), NI(5, PC_E), NI(5, PC_D), NI(4, PC_A), NI(4, PC_F), NI(4, PC_A),
    NI(4, PC_AS), NI(5, PC_D), NI(5, PC_F), NI(5, PC_E), NI(5, PC_D), NI(4, PC_AS), NI(4, PC_F), NI(4, PC_AS),
    NI(5, PC_C), NI(5, PC_E), NI(5, PC_G), NI(5, PC_F), NI(5, PC_E), NI(5, PC_C), NI(4, PC_G), NI(5, PC_C),
    NI(5, PC_D), NI(5, PC_F), NI(5, PC_A), NI(5, PC_G), NI(5, PC_F), NI(5, PC_E), NI(5, PC_D), REST,
};

static bool music_playing;
static uint8_t music_step;
static uint8_t music_timer;

#define BASS_CTRL  (SID_CTRL_TRI | SID_CTRL_GATE)
#define LEAD_CTRL  (SID_CTRL_RECT | SID_CTRL_GATE)

static void music_silence(void)
{
    sid.voices[0].ctrl = SID_CTRL_TRI;
    sid.voices[1].ctrl = SID_CTRL_RECT;
}

static void music_play_step(void)
{
    uint8_t bn, ln;
    if (!snd_music_on || !music_playing) {
        music_silence();
        return;
    }
    bn = bass_pat[music_step];
    ln = lead_pat[music_step];
    sid.voices[0].ctrl = SID_CTRL_TRI;
    if (bn != REST) {
        sid.voices[0].freq = note_freq[bn];
        sid.voices[0].ctrl = BASS_CTRL;
    }
    sid.voices[1].ctrl = SID_CTRL_RECT;
    if (ln != REST) {
        sid.voices[1].freq = note_freq[ln];
        sid.voices[1].ctrl = LEAD_CTRL;
    }
    music_step++;
    if (music_step >= MUSIC_STEPS) music_step = 0;
    music_timer = MUSIC_STEP_FRAMES;
}

void music_start(void)
{
    __asm { sei }
    music_playing = true;
    music_step = 0;
    music_timer = 0;
    __asm { cli }
}

void music_stop(void)
{
    __asm { sei }
    music_playing = false;
    music_silence();
    __asm { cli }
}

void sound_init(void)
{
    uint8_t i;
    __asm { sei }
    for (i = 0; i < 3; i++) {
        sid.voices[i].freq = 0;
        sid.voices[i].pwm = 0x0800;
        sid.voices[i].ctrl = 0;
    }
    sid.resfilt = 0;
    sid.ffreq = 0;
    sid.fmodevol = 0x0F;

    /* bass voice */
    sid.voices[0].attdec = 0x03;
    sid.voices[0].susrel = 0x76;
    /* lead voice */
    sid.voices[1].pwm = 0x0400;
    sid.voices[1].attdec = 0x12;
    sid.voices[1].susrel = 0x46;
    /* sfx voice */
    sid.voices[2].attdec = 0x02;
    sid.voices[2].susrel = 0x00;

    sfx_active = false;
    sfx_id = 0;
    sfx_gate = 0;
    sfx_freq = 0;
    music_playing = false;
    music_step = 0;
    music_timer = 0;
}

/* Raster IRQ at line 250 (once per PAL frame) keeps sound/music running even
 * while the main loop is busy redrawing a screen or blocked in KERNAL disk I/O.
 * In $01=$35 mode the CPU IRQ vector comes from RAM ($FFFE); while KERNAL ROM
 * is visible during disk I/O the KERNAL IRQ entry jumps through $0314. */
#ifdef VICE_HOOKS
volatile uint16_t sound_hook_ticks;
uint16_t sound_hook_get_ticks(void)
{
    return sound_hook_ticks;
}
#endif

__interrupt void music_irq_tick(void)
{
#ifdef VICE_HOOKS
    sound_hook_ticks++;
#endif
    sound_frame();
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
    /* --- SFX voice --- */
    if (sfx_active) {
        const SfxDef *d = &sfx_bank[sfx_id];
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

    /* --- music voices --- */
    if (music_playing) {
        if (music_timer == 0) {
            music_play_step();
        } else {
            music_timer--;
        }
    }
}
