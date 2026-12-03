#ifndef AQUA_DS_H
#define AQUA_DS_H
#include <stdint.h>
#include <stdbool.h>
bool aqua_ds_decode(const uint8_t sp[9], float *celsius);
uint8_t aqua_ds_crc8(const uint8_t *data, int len);
#endif
