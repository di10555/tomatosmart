#ifndef AQUA_CONTROL_H
#define AQUA_CONTROL_H

#include <stdint.h>
#include <stdbool.h>

enum AquaRequest { AQUA_NONE, AQUA_STOP, AQUA_AUTO, AQUA_FILL_ONCE, AQUA_RETURN_ONCE, AQUA_RESET_FAULT };
enum AquaPump { AQUA_PUMPS_OFF, AQUA_LIFT_PUMP, AQUA_RETURN_PUMP };
enum AquaFault { AQUA_NO_FAULT, AQUA_BAD_CONFIG, AQUA_LEVEL_INVALID, AQUA_LOWER_TANK_LOW, AQUA_PUMP_TIMEOUT };

struct AquaConfig {
    uint32_t settle_ms;
    uint32_t lift_limit_ms;
    uint32_t return_limit_ms;
    bool timed_circulation = false;
};

struct AquaLevels {
    bool valid;
    bool lower_above_min;
    bool upper_above_min;
    bool upper_at_max;
};

struct AquaControl {
    AquaConfig config;
    AquaRequest mode;
    AquaPump output;
    AquaFault fault;
    uint32_t output_since_ms;
    bool return_next;
};

void aqua_init(AquaControl *control, AquaConfig config, uint32_t now_ms);
AquaPump aqua_step(AquaControl *control, AquaLevels levels, AquaRequest request, uint32_t now_ms);

enum { AQUA_LED_COUNT = 29 };
struct AquaRgb { uint8_t red, green, blue; };
void aqua_demo_colors(AquaRgb pixels[AQUA_LED_COUNT], uint8_t cap, bool reverse);

#endif
