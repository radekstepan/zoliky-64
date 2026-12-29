/*
 * iec.h - interrupt-friendly CBM IEC serial bus I/O for device 8
 */
#ifndef ZOLIKY_IEC_H
#define ZOLIKY_IEC_H

#include <stdint.h>
#include <stdbool.h>

void iec_init(void);
bool iec_disk_open(const char *name);
bool iec_disk_close(void);
int iec_disk_write(const void *data, uint16_t len);
int iec_disk_read(void *data, uint16_t max);
bool iec_disk_status_ok(void);

#endif
