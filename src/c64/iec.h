/*
 * iec.h - interrupt-friendly CBM IEC serial bus I/O for device 8
 */
#ifndef ZOLIKY_IEC_H
#define ZOLIKY_IEC_H

#include <stdint.h>
#include <stdbool.h>

void iec_init(void);
/* enable yielding to the raster music IRQ during ATN command byte waits
 * (used for settings/high-score writes where the drive can be busy closing
 * the file); game saves/loads keep the bus timing fully masked */
extern bool iec_fast_enabled;
bool iec_disk_open(const char *name);
void iec_disk_close(void);
int iec_disk_write(const void *data, uint16_t len);
int iec_disk_read(void *data, uint16_t max);

#endif
