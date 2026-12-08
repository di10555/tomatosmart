#include "aqua_control.h"

static void drive(AquaControl *c, AquaPump out, uint32_t now)
{
    if (out != c->output) {
        c->output = out;
        c->output_since_ms = now;
    }
}

static AquaPump fault_stop(AquaControl *c, AquaFault f, uint32_t now)
{
    c->fault = f;
    c->mode = AQUA_STOP;
    drive(c, AQUA_PUMPS_OFF, now);
    return c->output;
}

void aqua_init(AquaControl *c, AquaConfig config, uint32_t now)
{
    c->config = config;
    c->mode = AQUA_STOP;
    c->output = AQUA_PUMPS_OFF;
    c->fault = AQUA_NO_FAULT;
    c->output_since_ms = now;
    c->return_next = false;

    if (!config.settle_ms || !config.lift_limit_ms || !config.return_limit_ms) {
        c->fault = AQUA_BAD_CONFIG;
    }
}

static void complete_stroke(AquaControl *c, AquaPump done, uint32_t now)
{
    drive(c, AQUA_PUMPS_OFF, now);
    if (c->mode == AQUA_AUTO) {
        c->return_next = (done == AQUA_LIFT_PUMP);
    } else {
        c->mode = AQUA_STOP;
    }
}

AquaPump aqua_step(AquaControl *c, AquaLevels lv, AquaRequest req, uint32_t now)
{
    const bool levels_ok = lv.valid && (!lv.upper_at_max || lv.upper_above_min);
    const bool empty_tank = c->config.empty_tank;
    if (empty_tank && (req == AQUA_AUTO || req == AQUA_RESET_FAULT)) req = AQUA_NONE;

    if (req == AQUA_STOP) {
        c->mode = AQUA_STOP;
        drive(c, AQUA_PUMPS_OFF, now);
        return c->output;
    }

    if (c->fault != AQUA_NO_FAULT) {
        if (req == AQUA_RESET_FAULT && levels_ok && c->fault != AQUA_BAD_CONFIG &&
            (c->fault != AQUA_LOWER_TANK_LOW || lv.lower_above_min)) {
            c->fault = AQUA_NO_FAULT;
        }
        return AQUA_PUMPS_OFF;
    }

    if (req == AQUA_AUTO || req == AQUA_FILL_ONCE || req == AQUA_RETURN_ONCE) {
        if (req != c->mode) {
            drive(c, AQUA_PUMPS_OFF, now);
            c->mode = req;
            c->return_next = lv.upper_at_max;
        }
    }

    if (c->mode == AQUA_STOP) return AQUA_PUMPS_OFF;
    if (!empty_tank && !levels_ok) return fault_stop(c, AQUA_LEVEL_INVALID, now);

    const uint32_t elapsed = now - c->output_since_ms;
    const AquaPump want = (c->mode == AQUA_RETURN_ONCE || (c->mode == AQUA_AUTO && c->return_next))
                          ? AQUA_RETURN_PUMP : AQUA_LIFT_PUMP;

    if (!empty_tank && want == AQUA_LIFT_PUMP && !lv.lower_above_min &&
        (c->output == AQUA_LIFT_PUMP || !lv.upper_at_max)) {
        return fault_stop(c, AQUA_LOWER_TANK_LOW, now);
    }

    const bool at_end = (want == AQUA_LIFT_PUMP) ? lv.upper_at_max : !lv.upper_above_min;
    if (!empty_tank && at_end) {
        complete_stroke(c, want, now);
        return c->output;
    }

    if (c->output == AQUA_PUMPS_OFF) {
        if (elapsed >= c->config.settle_ms) drive(c, want, now);
    } else {
        const uint32_t limit = (want == AQUA_LIFT_PUMP) ? c->config.lift_limit_ms
                                                        : c->config.return_limit_ms;
        if (elapsed >= limit) {
            if (!empty_tank) return fault_stop(c, AQUA_PUMP_TIMEOUT, now);
            complete_stroke(c, want, now);
        }
    }
    return c->output;
}

void aqua_demo_colors(AquaRgb pixels[AQUA_LED_COUNT], uint8_t cap, bool reverse)
{
    for (unsigned i = 0; i < AQUA_LED_COUNT; ++i) {
        AquaRgb color = {0, 0, cap};
        if (i >= 21)      color = {cap, cap, cap};
        else if (i >= 14) color = {cap, 0, 0};
        else if (i >= 7)  color = {cap, 0, cap};
        pixels[reverse ? AQUA_LED_COUNT - 1 - i : i] = color;
    }
}
