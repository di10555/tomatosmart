#include "aqua_ds.h"

uint8_t aqua_ds_crc8(const uint8_t *data, int len)
{
    uint8_t crc = 0;
    for (int i = 0; i < len; ++i) {
        uint8_t b = data[i];
        for (int j = 0; j < 8; ++j) {
            const uint8_t mix = (uint8_t)((crc ^ b) & 0x01);
            crc >>= 1;
            if (mix) crc ^= 0x8C;
            b >>= 1;
        }
    }
    return crc;
}

bool aqua_ds_decode(const uint8_t sp[9], float *celsius)
{
    bool all_zero = true;
    for (int i = 0; i < 9; ++i) all_zero &= (sp[i] == 0);
    if (all_zero) return false;
    if (aqua_ds_crc8(sp, 8) != sp[8]) return false;
    const int16_t raw = (int16_t)((uint16_t)(sp[1] << 8) | sp[0]);
    const int16_t k_power_on = 0x0550;
    const int16_t k_low_limit = -880;
    if (raw == k_power_on) return false;
    if (raw <= k_low_limit) return false;
    const float t = raw * 0.0625f;
    if (t < -40.0f || t > 100.0f) return false;
    if (celsius) *celsius = t;
    return true;
}
