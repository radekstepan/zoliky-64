/*
 * storage.h - settings, high scores and saved games on disk (device 8 sequential files)
 */
#ifndef ZOLIKY_STORAGE_H
#define ZOLIKY_STORAGE_H

#include <stdint.h>
#include <stdbool.h>
#include "../game/engine.h"

#define HOF_MAX 5

/* background settings-file job state (visible to the UI) */
enum {
    STOR_IDLE = 0,
    STOR_SAVING,
    STOR_SAVED,
    STOR_FAILED
};

typedef struct {
    int8_t score;           /* + cards left in opponent hand on win, - own cards on loss */
    uint16_t rounds;
    uint8_t difficulty;
    uint8_t won;
} HofEntry;

typedef struct {
    uint8_t magic0, magic1, version;
    uint8_t difficulty;
    uint8_t sfx_on;
    uint8_t music_on;
    uint8_t table_color;    /* 0 = green felt, 1 = blue felt */
    uint8_t hofCount;
    HofEntry hof[HOF_MAX];
} Settings;

extern Settings cfg;
extern bool save_exists;

void storage_defaults(void);
bool storage_load_settings(void);
void storage_settings_touch(void);
void storage_tick(void);
uint8_t storage_status(void);
bool storage_flush_settings(void);
bool storage_save_settings(void);
bool storage_save_game(const void *state, uint16_t len);
bool storage_load_game(GameState *state);
bool storage_probe_save(void);
uint8_t hof_submit(int8_t score, uint16_t rounds, uint8_t difficulty, uint8_t won);

#endif
