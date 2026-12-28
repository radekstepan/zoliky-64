/*
 * Zoliky/64 - Czech Rummy ("Zoliky") for the Commodore 64 / C64 Ultimate
 *
 * Native 6502 build with Oscar64: VIC-II hires bitmap UI, SID sound,
 * keyboard + joystick port 2 input and custom CBM IEC disk storage.
 * Game mechanics follow the sibling "zoliky-95" rules engine (see src/game/).
 *
 * Memory map (see docs/MEMORY.md):
 *   $0801-$087F  BASIC stub + Oscar64 startup
 *   $0880-$9FFF  program: code, data, BSS, heap, soft stack ($9E50-$9FFF)
 *   $A000-$BFFF  AI working memory (bss_ai) - RAM under BASIC ROM, visible in
 *                gameplay ($01=$35) and during KERNAL I/O ($01=$36)
 *   $C000-$CBFF  game state + UI/engine scratch (bss_high)
 *   $CC00-$CFE7  VIC hires colour matrix, $CFF8-$CFFF sprite pointers (VIC bank 3)
 *   $D000-$DFFF  I/O
 *   $E000-$FF3F  hires bitmap (8000 bytes, RAM under KERNAL ROM)
 *   $FF40-$FF7F  sprite 0 pattern (unused tail of the bitmap block)
 *   $FFFA-$FFFF  CPU vectors (RAM, active while KERNAL is banked out)
 *
 * CPU banking: gameplay runs with $01=$35 (RAM under KERNAL visible, BASIC ROM
 * still mapped in, I/O visible). KERNAL calls temporarily switch to $01=$36
 * (KERNAL + I/O visible, BASIC off); the CPU AI switches to $01=$36 while it
 * uses its working arrays under BASIC and then switches back.
 */
#include <c64/vic.h>
#include <c64/cia.h>
#include <c64/sid.h>

#include "game/cards.h"
#include "c64/gfx.h"
#include "c64/input.h"
#include "c64/sound.h"
#include "c64/storage.h"
#include "c64/ui.h"

/* no heap: all data is static; the soft stack is small (static call analysis) */
#pragma heapsize(0)
#pragma stacksize(432)

#pragma region( main, 0x0880, 0xA000, , , {code, data, bss, stack} )
#pragma section( bss_high, 0, , , bss )
#pragma region( bss_high, 0xC000, 0xCC00, , , {bss_high} )
#pragma section( bss_ai, 0, , , bss )
#pragma region( bss_ai, 0xA000, 0xC000, , , {bss_ai} )
/* relocated BAL8TRO music blob (see tools/music/gen_music.py) */
#pragma section( mus_boot, 0 )
#pragma region( mus_boot, 0xCC00, 0xD000, , , {mus_boot} )
#pragma section( mus_r1, 0 )
#pragma region( mus_r1, 0xBA00, 0xC000, , , {mus_r1} )
#pragma section( mus_r2, 0 )
#pragma region( mus_r2, 0xC622, 0xCC00, , , {mus_r2} )

extern uint16_t rng_mix(uint16_t a, uint16_t b);

/* a single RTI opcode used as the RAM IRQ/NMI vector target while the KERNAL
 * ROM is banked out (IRQs are masked; NMI = RESTORE just returns) */
static uint8_t rti_opcode = 0x40;

static void enter_kernal_ram_mode(void)
{
    uint16_t addr = (uint16_t)&rti_opcode;
    __asm { sei };
    *((volatile uint8_t *)0x01) = 0x35;   /* RAM under BASIC + KERNAL, I/O visible */
    /* vectors $FFFA-$FFFF are taken from RAM when HIRAM=0 (writes always reach RAM) */
    *((volatile uint8_t *)0xFFFA) = (uint8_t)(addr & 0xFF);
    *((volatile uint8_t *)0xFFFB) = (uint8_t)(addr >> 8);
    *((volatile uint8_t *)0xFFFC) = (uint8_t)(addr & 0xFF);
    *((volatile uint8_t *)0xFFFD) = (uint8_t)(addr >> 8);
    *((volatile uint8_t *)0xFFFE) = (uint8_t)(addr & 0xFF);
    *((volatile uint8_t *)0xFFFF) = (uint8_t)(addr >> 8);
}

int main(void)
{
    uint16_t seed;

    enter_kernal_ram_mode();     /* $01 = $35 so the bitmap under KERNAL is writable */
    music_boot_copy();           /* copy music image from $CC00 to $0400 before gfx_init clears it */
    gfx_init();                  /* VIC bank 3: bitmap $E000, colour matrix $CC00 */
    sound_irq_init();            /* raster IRQ drives sound_frame every frame */

    /* seed the PRNG from the SID noise register, raster and CIA timer B */
    seed = rng_mix((uint16_t)((sid.random << 8) | vic.raster),
                   (uint16_t)(cia1.tb ^ (uint16_t)(cia1.todt << 8)));
    rng_seed(seed);

    /* settings + high scores from disk (defaults if the file is absent) */
    storage_defaults();
    storage_load_settings();
    snd_sfx_on = cfg.sfx_on ? true : false;
    snd_music_on = cfg.music_on ? true : false;

    sound_init();
    input_init();
    storage_probe_save();

    ui_init();

    for (;;) {
        gfx_wait_frame();
        input_poll();
        ui_frame();
    }
    return 0;
}
