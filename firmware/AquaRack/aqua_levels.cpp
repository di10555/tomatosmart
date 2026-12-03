#include "aqua_levels.h"

enum {
    AQUA_ADC_MAX = 4095,
    AQUA_RAIL_LOW = 6,
    AQUA_RAIL_HIGH = 4089,
    AQUA_MIN_SPAN = 80,
    AQUA_MISMATCH_MS = 2000
};

static bool reached(uint32_t now, uint32_t since, uint32_t ms)
{
    return (uint32_t)(now - since) >= ms;
}

static int16_t clamp16(int32_t v, int32_t lo, int32_t hi)
{
    if (v < lo) return (int16_t)lo;
    if (v > hi) return (int16_t)hi;
    return (int16_t)v;
}

void aqua_level_init(AquaLevelState *st, uint32_t now_ms)
{
    st->wet = st->at_max = false;
    st->cand_wet = st->cand_max = false;
    st->cand_wet_since = now_ms;
    st->cand_max_since = now_ms;
    st->boot_at = now_ms;
    st->mismatch_since = now_ms;
    st->mismatch = false;
    st->rail_bad = false;
    st->started = false;
}

static void debounce(bool *stable, bool *cand, uint32_t *since, bool want,
                     uint32_t now, uint32_t debounce_ms)
{
    if (want == *stable) { *cand = *stable; *since = now; return; }
    if (want != *cand)   { *cand = want;    *since = now; return; }
    if (reached(now, *since, debounce_ms)) *stable = want;
}

AquaLevelOut aqua_level_step(AquaLevelState *st, const AquaLevelCfg *cfg,
                             uint16_t ao, int do_level, uint32_t now)
{
    AquaLevelOut out;
    out.wet = false; out.at_max = false; out.valid = false; out.pct = 0; out.ao = ao;

    if (!st->started) st->started = true;
    if (!reached(now, st->boot_at, cfg->settle_ms)) return out;

    const int32_t span = (int32_t)cfg->ao_wet - (int32_t)cfg->ao_dry;
    if (span > -AQUA_MIN_SPAN && span < AQUA_MIN_SPAN) return out;

    const int32_t pct = ((int32_t)ao - (int32_t)cfg->ao_dry) * 100 / span;
    out.pct = clamp16(pct, -50, 150);

    st->rail_bad = (ao <= AQUA_RAIL_LOW) || (ao >= AQUA_RAIL_HIGH);

    const int32_t lo = cfg->lo_pct, hi = cfg->hi_pct, h = cfg->hyst_pct;
    const bool want_wet = st->wet ? (pct > lo - h) : (pct >= lo + h);
    const bool want_max = st->at_max ? (pct > hi - h) : (pct >= hi + h);

    debounce(&st->wet, &st->cand_wet, &st->cand_wet_since, want_wet, now, cfg->debounce_ms);
    debounce(&st->at_max, &st->cand_max, &st->cand_max_since, want_max, now, cfg->debounce_ms);

    out.wet = st->wet;
    out.at_max = st->at_max;

    const bool in_band = (pct > lo - h - 5) && (pct < lo + h + 5);
    bool mismatch = false;
    if (cfg->do_en && !in_band) {
        const bool do_wet = cfg->do_active_low ? (do_level == 0) : (do_level != 0);
        mismatch = (do_wet != st->wet);
    }
    if (mismatch) {
        if (!st->mismatch) { st->mismatch = true; st->mismatch_since = now; }
    } else {
        st->mismatch = false;
    }

    const bool contradiction = st->at_max && !st->wet;
    const bool do_bad = st->mismatch && reached(now, st->mismatch_since, AQUA_MISMATCH_MS);
    out.valid = !st->rail_bad && !contradiction && !do_bad;
    return out;
}
