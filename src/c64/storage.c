#include "storage.h"
#include "iec.h"
#include "../game/engine.h"
#include <string.h>
#include <c64/vic.h>

#define CFG_MAGIC0 'Z'
#define CFG_MAGIC1 '6'
#define CFG_VERSION 1
#define ST_CHUNK 64

/* cfg/save_exists/job state live in the AI region; storage_defaults()
 * initializes all fields before any read (bss_ai is not cleared by startup) */
#pragma section( bss_ai, 0, , , bss )
#pragma bss(bss_ai)
Settings cfg;
bool save_exists;
static uint8_t cfg_dirty;
static uint8_t cfg_status;
static uint8_t cfg_idle;
static uint8_t cfg_job;
#pragma bss(bss)

static const char *cfg_w_name = "@0:ZOLIKY.CFG,P,W";
static const char *cfg_r_name = "@0:ZOLIKY.CFG,P,R";
static const char *sav_w_name = "@0:ZOLIKY.SAV,P,W";
static const char *sav_r_name = "@0:ZOLIKY.SAV,P,R";

static void kernal_enter(void)
{
    *((volatile __memmap uint8_t *)0x01) = 0x36;   /* KERNAL + I/O visible, BASIC off */
    __asm { cli };
}

static void kernal_leave(void)
{
    *((volatile __memmap uint8_t *)0x01) = 0x35;   /* RAM under BASIC + KERNAL, I/O visible */
}

static bool stor_write(const char *name, const void *data, uint16_t len)
{
    bool ok;
    kernal_enter();
    if (!iec_disk_open(name)) { kernal_leave(); return false; }
    ok = iec_disk_write(data, len);
    if (!iec_disk_close()) ok = false;
    if (ok && !iec_disk_status_ok()) ok = false;
    kernal_leave();
    return ok;
}

static int stor_read(const char *name, void *data, uint16_t len)
{
    int r;
    kernal_enter();
    if (!iec_disk_open(name)) { kernal_leave(); return -1; }
    r = iec_disk_read(data, len);
    iec_disk_close();
    kernal_leave();
    return r;
}

void storage_defaults(void)
{
    memset(&cfg, 0, sizeof(cfg));
    cfg.magic0 = CFG_MAGIC0;
    cfg.magic1 = CFG_MAGIC1;
    cfg.version = CFG_VERSION;
    cfg.difficulty = 1;         /* NORMAL */
    cfg.sfx_on = 1;
    cfg.music_on = 1;
    save_exists = false;
    cfg_dirty = 0;
    cfg_status = STOR_IDLE;
    cfg_job = 0;
}

bool storage_load_settings(void)
{
    Settings tmp;
    int r;
    iec_init();
    storage_defaults();
    r = stor_read(cfg_r_name, &tmp, (uint16_t)sizeof(tmp));
    if (r != (int)sizeof(tmp)) return false;
    if (tmp.magic0 != CFG_MAGIC0 || tmp.magic1 != CFG_MAGIC1 || tmp.version != CFG_VERSION) return false;
    if (tmp.hofCount > HOF_MAX) tmp.hofCount = HOF_MAX;
    if (tmp.difficulty > 2) tmp.difficulty = 1;
    if (tmp.table_color > 1) tmp.table_color = 0;
    cfg = tmp;
    cfg.sfx_on = cfg.sfx_on ? 1 : 0;
    cfg.music_on = cfg.music_on ? 1 : 0;
    return true;
}

void storage_settings_touch(void)
{
    cfg_dirty = 1;
    cfg_idle = 0;
    cfg_status = STOR_SAVING;
}

/* Coalesce settings edits behind a dirty flag; start a non-blocking IEC job
 * after an idle period or immediately when leaving a screen. */
#define SAVE_IDLE_FRAMES 30

#define CFG_WAIT_TICKS 200u

static void cfg_job_start(void)
{
    cfg_dirty = 0;
    cfg_status = STOR_SAVING;
    cfg_job = 1;
}

/* Phases: 1 open + LISTEN ATN, 2 wait data ready then write+close ATN,
 * 3 wait close ready then unlisten + DOS status. */
static uint8_t cfg_job_step(void)
{
    uint8_t r = 0;
    kernal_enter();
    switch (cfg_job) {
    case 1:
        if (!iec_disk_open(cfg_w_name) || !iec_disk_atn_begin()) r = 2;
        else { cfg_idle = CFG_WAIT_TICKS; cfg_job = 2; }
        break;
    case 2:
        if (!iec_data_ready()) {
            if (--cfg_idle == 0) r = 2;
        } else if (!iec_disk_write_end(&cfg, (uint16_t)sizeof(cfg)) ||
                   !iec_disk_close_begin()) {
            r = 2;
        } else {
            cfg_idle = CFG_WAIT_TICKS;
            cfg_job = 3;
        }
        break;
    default:
        if (!iec_data_ready()) {
            if (--cfg_idle == 0) r = 2;
        } else if (!iec_disk_unlisten_end() || !iec_disk_status_ok()) {
            r = 2;
        } else {
            r = 1;
        }
        break;
    }
    kernal_leave();
    if (r == 2) iec_init();
    return r;
}

static void cfg_job_advance(void)
{
    uint8_t r = cfg_job_step();
    if (r == 1) {
        cfg_job = 0;
        if (cfg_dirty) cfg_job_start();
        else cfg_status = STOR_SAVED;
    } else if (r == 2) {
        cfg_job = 0;
        cfg_dirty = 0;
        cfg_status = STOR_FAILED;
    }
}

/* finish a pending background settings write before another disk transfer */
static void cfg_job_drain(void)
{
    while (cfg_job) cfg_job_advance();
}

void storage_tick(void)
{
    if (cfg_job) {
        cfg_job_advance();
        return;
    }
    if (!cfg_dirty) {
        cfg_idle = 0;
        return;
    }
    if (++cfg_idle >= SAVE_IDLE_FRAMES) cfg_job_start();
}

bool storage_flush_settings(void)
{
    if (cfg_job) return true;
    if (!cfg_dirty) return cfg_status != STOR_FAILED;
    cfg_job_start();
    return true;
}

uint8_t storage_status(void)
{
    return cfg_status;
}

bool storage_save_settings(void)
{
    bool ok;
    cfg_job_drain();
    storage_settings_touch();
    cfg_dirty = 0;
    cfg_idle = 0;
    ok = stor_write(cfg_w_name, &cfg, (uint16_t)sizeof(cfg));
    cfg_status = ok ? STOR_SAVED : STOR_FAILED;
    return ok;
}

bool storage_probe_save(void)
{
    uint8_t hdr[4];
    int r;
    save_exists = false;
    r = stor_read(sav_r_name, hdr, 4);
    if (r == 4 && hdr[0] == 'Z' && hdr[1] == 'S' && hdr[2] == 1) save_exists = true;
    return save_exists;
}

static uint16_t checksum(const uint8_t *p, uint16_t n)
{
    uint16_t s = 0x5A5Au;
    uint16_t i;
    for (i = 0; i < n; i++) {
        s = (uint16_t)((s << 1) | (s >> 15));
        s = (uint16_t)(s + p[i]);
    }
    return s;
}

typedef struct {
    uint8_t m0, m1, ver;
    uint16_t len;
    uint16_t sum;
} SaveHeader;

/* on-disk ZOLIKY.SAV header is exactly 7 bytes; with GameState it is 1,180 B */
typedef char storage_assert_save_header[(sizeof(SaveHeader) == 7) ? 1 : -1];
typedef char storage_assert_save_size[(sizeof(SaveHeader) + sizeof(GameState) == 1180) ? 1 : -1];

/* All game data (cfg in $A51B-$B9FB, game state in $C01D-$C61F) and the
 * code/stack in $0880-$A50C stay visible while the KERNAL is mapped in
 * ($01=$36, BASIC off): the custom IEC routines read and write our buffers
 * directly. The save is first loaded into the AI scratch area (RAM under
 * BASIC in bss_ai, also visible in $01=$36); only after the header, checksum
 * and full GameState validation pass is it copied over the live state. */
extern void *ai_scratch(void);

bool storage_save_game(const void *state, uint16_t len)
{
    SaveHeader h;
    bool ok;

    h.m0 = 'Z'; h.m1 = 'S'; h.ver = 1;
    h.len = len;
    h.sum = checksum((const uint8_t *)state, len);

    cfg_job_drain();
    kernal_enter();
    if (!iec_disk_open(sav_w_name)) { kernal_leave(); return false; }
    ok = iec_disk_write(&h, (uint16_t)sizeof(h));
    if (ok) ok = iec_disk_write(state, len);
    if (!iec_disk_close()) ok = false;
    if (ok && !iec_disk_status_ok()) ok = false;
    kernal_leave();

    if (ok) save_exists = true;
    return ok;
}

bool storage_load_game(GameState *state)
{
    SaveHeader h;
    uint8_t *tmp = (uint8_t *)ai_scratch();
    const uint16_t len = (uint16_t)sizeof(GameState);
    int r;
    bool ok;

    cfg_job_drain();
    kernal_enter();
    if (!iec_disk_open(sav_r_name)) { kernal_leave(); return false; }
    r = iec_disk_read(&h, (uint16_t)sizeof(h));
    if (r != (int)sizeof(h) || h.m0 != 'Z' || h.m1 != 'S' || h.ver != 1 || h.len != len) {
        iec_disk_close();
        kernal_leave();
        return false;
    }
    r = iec_disk_read(tmp, len);
    ok = iec_disk_close();
    ok = ok && (r == (int)len) && checksum(tmp, len) == h.sum &&
         game_state_restore(state, (const GameState *)tmp);
    kernal_leave();
    return ok;
}

uint8_t hof_submit(int8_t score, uint16_t rounds, uint8_t difficulty, uint8_t won)
{
    uint8_t pos, i;
    HofEntry e;
    if (cfg.hofCount >= HOF_MAX && score <= cfg.hof[cfg.hofCount - 1].score) return 0;
    /* find insertion position (higher score first; ties go below) */
    pos = 0;
    while (pos < cfg.hofCount && cfg.hof[pos].score >= score) pos++;
    if (pos >= HOF_MAX) return 0;
    if (cfg.hofCount < HOF_MAX) cfg.hofCount++;
    for (i = (uint8_t)(cfg.hofCount - 1); i > pos; i--) cfg.hof[i] = cfg.hof[i - 1];
    e.score = score;
    e.rounds = rounds;
    e.difficulty = difficulty;
    e.won = won;
    cfg.hof[pos] = e;
    return (uint8_t)(pos + 1);
}
