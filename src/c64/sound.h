/*
 * sound.h - native SID sound effects and optional background music
 */
#ifndef ZOLIKY_SOUND_H
#define ZOLIKY_SOUND_H

#include <stdint.h>
#include <stdbool.h>

enum {
    SFX_SELECT = 0, SFX_MOVE, SFX_DEAL, SFX_DRAW, SFX_DISCARD,
    SFX_MELD, SFX_INVALID, SFX_JOLLY, SFX_WIN, SFX_LOSE, SFX_COUNT
};

extern bool snd_sfx_on;
extern bool snd_music_on;

void music_boot_copy(void);
void sound_init(void);
void sound_irq_init(void);
void sound_frame(void);
void sfx_play(uint8_t id);
void music_start(void);
void music_stop(void);

#endif
