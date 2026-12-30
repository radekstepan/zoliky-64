/*
 * iec.h - interrupt-friendly CBM IEC serial bus I/O for device 8
 */
#ifndef ZOLIKY_IEC_H
#define ZOLIKY_IEC_H

#include <stdint.h>
#include <stdbool.h>

/* CIA2 PRA bit 7: IEC DATA input line released/high */
#define iec_data_ready() ((*(volatile uint8_t *)0xDD00u & 0x80u) != 0)

void iec_init(void);
bool iec_disk_open(const char *name);
bool iec_disk_close(void);
bool iec_disk_write(const void *data, uint16_t len);
int iec_disk_read(void *data, uint16_t max);
bool iec_disk_status_ok(void);

/* Background settings-writer support: poll DATA readiness while the 1541
 * processes a command, and split the write/close handshakes around that wait. */
bool iec_disk_atn_begin(void);
bool iec_disk_write_end(const void *data, uint16_t len);
bool iec_disk_close_begin(void);
bool iec_disk_unlisten_end(void);

#endif
