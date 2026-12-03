#ifndef AQUA_LEVELS_H
#define AQUA_LEVELS_H

#include <stdint.h>
#include <stdbool.h>

struct AquaLevelCfg {
    uint16_t ao_dry;
    uint16_t ao_wet;
    uint8_t  lo_pct;
    uint8_t  hi_pct;
    uint8_t  hyst_pct;
    bool     do_en;
    bool     do_active_low;
    uint32_t settle_ms;
    uint32_t debounce_ms;
};

struct AquaLevelOut {
    bool     wet;
    bool     at_max;
    bool     valid;
    int16_t  pct;
    uint16_t ao;
};

struct AquaLevelState {
    bool     wet, at_max;
    bool     cand_wet, cand_max;
    uint32_t cand_wet_since, cand_max_since;
    uint32_t boot_at;
    uint32_t mismatch_since;
    bool     mismatch;
    bool     rail_bad;
    bool     started;
};

void aqua_level_init(AquaLevelState *st, uint32_t now_ms);
AquaLevelOut aqua_level_step(AquaLevelState *st, const AquaLevelCfg *cfg,
                             uint16_t ao, int do_level, uint32_t now_ms);

#endif
