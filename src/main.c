/*
 * Zoliky/64 - Czech Rummy ("Zoliky") for the Commodore 64 / C64 Ultimate
 *
 * Native 6502 build with Oscar64: VIC-II hires bitmap UI, SID sound,
 * keyboard + joystick port 2 input and custom CBM IEC disk storage.
 * Game mechanics follow the sibling "zoliky-95" rules engine (see src/game/).
 *
 * Memory map (see docs/MEMORY.md; enforced per build by tools/check_map.py):
 *   $0801-$0852  BASIC stub + Oscar64 startup (82 B; $0853-$087F unused)
 *   $0880-$9AAA  program code (37,419 B in the production build)
 *   $9AAB-$A210  read-only data (1,894 B)
 *   $A211-$A260  free padding before the soft stack (80 B)
 *   $A261-$A50B  soft stack (683 B: 251 B STACK + 423 B static + 9 B sstack)
 *   $A50C-$A51A  ro_gap_low packed read-only table (v_cont)
 *   $A51B-$A59C  ro_gap_ai packed read-only tables (130 B)
 *   $A59D-$AE12  AI/UI/sound/cfg/input working region (bss_ai, 2,166 B) - RAM
 *                under BASIC ROM, visible in gameplay ($01=$35) and KERNAL I/O
 *                ($36)
 *   $AE13-$B9D3  Hard AI helper/draw-choice code plus UI action/diagnostic
 *                helpers (ai_code, 3,009 B)
 *   $B9D4-$B9FF  free before mus_r1 (44 B)
 *   $BA00-$BFFF  relocated BAL8TRO music player (mus_r1)
 *   $C000-$C01C  ro_gap_mid packed read-only tables (dot_pat/suit_chars/hex_chars)
 *   $C01D-$C083  ro_gap_hi packed read-only tables (103 B)
 *   $C084-$C61E  game state + UI/engine/rules scratch (bss_high); section ends
 *                $C61F, 3 B free before mus_r2
 *   $C61F-$C621  free before mus_r2
 *   $C622-$CBFF  relocated BAL8TRO music data (mus_r2)
 *   $CC00-$CFE7  VIC hires colour matrix, $CFF8-$CFFF sprite pointers (VIC bank 3)
 *   $D000-$DFFF  I/O
 *   $E000-$FF3F  hires bitmap (8000 bytes, RAM under KERNAL ROM)
 *   $FF40-$FF7F  sprite 0 arrow pattern (block $FD, bitmap tail)
 *   $FF80-$FFBF  win-screen confetti pattern (block $FE, sprites 1-7)
 *   $FFFA-$FFFF  CPU vectors (RAM, active while KERNAL is banked out)
 *
 * CPU banking: gameplay runs with $01=$35 (RAM under both ROMs visible, I/O
 * visible). KERNAL/disk I/O windows use $01=$36 (KERNAL + I/O visible, BASIC
 * RAM); the CPU AI runs in $35 where $A000-$BFFF is already RAM.
 *
 * The regions are physically disjoint: ro_gap_ai + bss_ai + ai_code share
 * region $A51B-$BA00 (actual bss_ai+ai_code ends $B9D4, 44 B before mus_r1),
 * ro_gap_hi + bss_high share region $C01D-$C622 (actual bss_high section ends
 * $C61F), and the three music regions are separate. The same declarations are
 * used by the scripted test builds in tests/vice/script_main.c.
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

/* no heap; 683 B soft stack (beam planner scratch lives in ai_ram) */
#pragma heapsize(0)
#pragma stacksize(683)

#pragma section( iec_code, 0 )
#pragma region( main, 0x0880, 0xA50C, , , {iec_code, code, data, bss, stack} )
#pragma section( bss_high, 0, , , bss )
#pragma section( bss_ai, 0, , , bss )
#pragma section( ai_code, 0 )
/* small read-only tables packed at the start of the working-state regions */
#pragma section( ro_gap_low, 0 )
#pragma section( ro_gap_mid, 0 )
#pragma section( ro_gap_ai, 0 )
#pragma section( ro_gap_hi, 0 )
/* relocated BAL8TRO music blob (see tools/music/gen_music.py) */
#pragma section( mus_boot, 0 )
#pragma section( mus_r1, 0 )
#pragma section( mus_r2, 0 )
#pragma region( ro_gap_low, 0xA50C, 0xA51B, , , {ro_gap_low} )
#pragma region( bss_ai, 0xA51B, 0xBA00, , , {ro_gap_ai, bss_ai, ai_code} )
#pragma region( ro_gap_mid, 0xC000, 0xC01D, , , {ro_gap_mid} )
#pragma region( bss_high, 0xC01D, 0xC622, , , {ro_gap_hi, bss_high} )
#pragma region( mus_boot, 0xCC00, 0xD000, , , {mus_boot} )
#pragma region( mus_r1, 0xBA00, 0xC000, , , {mus_r1} )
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
    input_start_irq();

    for (;;) {
        gfx_wait_frame();
        if (!ui_busy()) input_poll();
        ui_frame();
        storage_tick();
    }
    return 0;
}
