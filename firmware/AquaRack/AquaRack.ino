#include "aqua_control.h"
#include "aqua_levels.h"
#include "aqua_ds.h"
#include "aqua_camera.h"
#include "aqua_ph.h"
#include "settings.h"
#include "lan.h"
#include "hmi_display.h"
#include "esp_random.h"
#include "esp_system.h"
#include "driver/gpio.h"
#include "esp32-hal-rmt.h"

/* ---------------- 引脚 ---------------- */
#define PIN_WL_UP_AO    20
#define PIN_WL_UP_DO     8
#define PIN_WL_DN_AO    17
#define PIN_WL_DN_DO     7
#define PIN_ONEWIRE      9
#define PIN_RELAY_LIFT  27
#define PIN_RELAY_RET   10
#define PIN_RELAY_AIR   23
#define PIN_TDS 18
#define PIN_LED_A 13
#define PIN_LED_B 15

constexpr uint64_t LEVEL_DO_PINS = (1ULL << PIN_WL_UP_DO) | (1ULL << PIN_WL_DN_DO);
constexpr int TIMED_CIRCULATION_TELEMETRY_MODE = 5;

static AquaControl control;
static AquaLevelState upState, dnState;
static AquaLevelCfg upCfg, dnCfg;
static uint8_t roms[2][8];
static uint8_t romCount;
static int upperIndex = -1, lowerIndex = -1;
static bool mappedTemperature;
static uint32_t scanAt;
static uint32_t tempAt;
static bool tempWaiting;
static float tempC[2];
static bool tempOk[2];
static uint32_t bootId;
static bool flowFault;
static bool invalidFault;
static bool airOutput;
static uint32_t airStarted;
enum class AirMode { Automatic, On, Off };
static AirMode airMode = AirMode::Automatic;

/* ---------------- 继电器 ---------------- */
static int relayLevel(int pin, bool on)
{
    const bool activeLow = pin == PIN_RELAY_RET ? AQUA_RETURN_ACTIVE_LOW :
                           pin == PIN_RELAY_LIFT ? AQUA_LIFT_ACTIVE_LOW : AQUA_AIR_ACTIVE_LOW;
    return on == activeLow ? LOW : HIGH;
}

static void relayWrite(int pin, bool on) { gpio_set_level((gpio_num_t)pin, relayLevel(pin, on)); }

static AquaPump applied = AQUA_PUMPS_OFF;
static void applyPumps(AquaPump p)
{
    if (p == applied) return;          /* 只在变化时动，避免继电器每 50 ms 抖一次 */
    relayWrite(PIN_RELAY_LIFT, false);
    relayWrite(PIN_RELAY_RET, false);
    if (p == AQUA_LIFT_PUMP)   relayWrite(PIN_RELAY_LIFT, true);
    if (p == AQUA_RETURN_PUMP) relayWrite(PIN_RELAY_RET, true);
    applied = p;
}

/* ---------------- 1-Wire ---------------- */
static inline void owLow()     { gpio_set_level((gpio_num_t)PIN_ONEWIRE, 0); }
static inline void owRelease() { gpio_set_level((gpio_num_t)PIN_ONEWIRE, 1); }
static inline int owRead()     { return gpio_get_level((gpio_num_t)PIN_ONEWIRE); }

static void initOneWire()
{
    owRelease();
    gpio_config_t io{};
    io.pin_bit_mask = 1ULL << PIN_ONEWIRE;
    io.mode = GPIO_MODE_INPUT_OUTPUT_OD;
    gpio_config(&io);  // The probe modules supply the pull-up to 3.3 V.
}

static bool owReset()
{
    if (owRead() == LOW) return false;
    owLow();
    delayMicroseconds(480);
    owRelease();
    delayMicroseconds(70);
    const bool presence = (owRead() == LOW);
    delayMicroseconds(410);
    return presence;
}

static void owWriteBit(int bit)
{
    owLow();
    if (bit) { delayMicroseconds(6);  owRelease(); delayMicroseconds(64); }
    else     { delayMicroseconds(60); owRelease(); delayMicroseconds(10); }
}

static int owReadBit()
{
    owLow();
    delayMicroseconds(3);
    owRelease();
    delayMicroseconds(10);
    const int bit = owRead();
    delayMicroseconds(53);
    return bit;
}

static void owWriteByte(uint8_t v)
{
    for (int i = 0; i < 8; ++i) { owWriteBit(v & 1); v >>= 1; }
}

static uint8_t owReadByte()
{
    uint8_t v = 0;
    for (int i = 0; i < 8; ++i) v |= (uint8_t)(owReadBit() << i);
    return v;
}

static bool owSearch(uint8_t *rom, int *lastZero, bool *done)
{
    if (!owReset()) return false;
    owWriteByte(0xF0);
    int lastNew = 0;
    for (int bit = 0; bit < 64; ++bit) {
        const int b = owReadBit();
        const int nb = owReadBit();
        if (b && nb) return false;
        int dir;
        if (!b && !nb) {
            if (bit < *lastZero) dir = (rom[bit / 8] >> (bit % 8)) & 1;
            else                 dir = (bit == *lastZero) ? 1 : 0;
            if (dir == 0) lastNew = bit;
        } else {
            dir = b;
        }
        if (dir) rom[bit / 8] |= (uint8_t)(1u << (bit % 8));
        else     rom[bit / 8] &= (uint8_t)~(1u << (bit % 8));
        owWriteBit(dir);
    }
    *lastZero = lastNew;
    *done = (lastNew == 0);
    return true;
}

static void scanRoms()
{
    uint8_t rom[8];
    int lastZero = 0;
    bool done = false;
    romCount = 0;
    upperIndex = lowerIndex = -1;
    mappedTemperature = strlen(UPPER_TEMP_ROM) == 16 && strlen(LOWER_TEMP_ROM) == 16 &&
                        strcasecmp(UPPER_TEMP_ROM, LOWER_TEMP_ROM) != 0;
    for (int i = 0; i < 8; ++i) rom[i] = 0;

    for (unsigned attempt = 0; attempt < 8 && romCount < 2 && !done; ++attempt) {
        noInterrupts();
        const bool found = owSearch(rom, &lastZero, &done);
        interrupts();
        if (!found) break;
        if (rom[0] == 0x28 && aqua_ds_crc8(rom, 7) == rom[7]) {
            for (int i = 0; i < 8; ++i) roms[romCount][i] = rom[i];
            char id[17];
            for (int i = 0; i < 8; ++i) snprintf(id + 2 * i, 3, "%02X", rom[i]);
            Serial.printf("ROM%d %s\n", romCount, id);
            if (mappedTemperature && !strcasecmp(UPPER_TEMP_ROM, id)) upperIndex = romCount;
            if (mappedTemperature && !strcasecmp(LOWER_TEMP_ROM, id)) lowerIndex = romCount;
            romCount++;
        }
    }
    Serial.printf("DS18B20: GPIO%d %u probe(s), idle=%d\n", PIN_ONEWIRE, romCount, owRead());
    if (!mappedTemperature) {
        upperIndex = 0;
        lowerIndex = 1;
    }
}

static void dsConvertAll()
{
    noInterrupts();
    if (owReset()) {
        owWriteByte(0xCC);
        owWriteByte(0x44);
    }
    interrupts();
}

static bool dsRead(uint8_t idx, float *celsius)
{
    if (idx >= romCount) return false;
    bool ok = false;
    noInterrupts();
    if (owReset()) {
        owWriteByte(0x55);
        for (int i = 0; i < 8; ++i) owWriteByte(roms[idx][i]);
        owWriteByte(0xBE);
        uint8_t sp[9];
        for (int i = 0; i < 9; ++i) sp[i] = owReadByte();
        ok = aqua_ds_decode(sp, celsius);
    }
    interrupts();
    return ok;
}

/* ---------------- 水位 ---------------- */
static void readLevels(AquaLevels *lv, float *upPct, float *loPct, uint32_t now)
{
    const uint16_t upAo = (uint16_t)analogRead(PIN_WL_UP_AO);
    const uint16_t dnAo = (uint16_t)analogRead(PIN_WL_DN_AO);
    const int upDo = gpio_get_level((gpio_num_t)PIN_WL_UP_DO);
    const int dnDo = gpio_get_level((gpio_num_t)PIN_WL_DN_DO);

    const AquaLevelOut u = aqua_level_step(&upState, &upCfg, upAo, upDo, now);
    const AquaLevelOut d = aqua_level_step(&dnState, &dnCfg, dnAo, dnDo, now);

    *upPct = (float)u.pct;
    *loPct = (float)d.pct;
    lv->lower_above_min = d.wet;
    lv->upper_above_min = u.wet;
    lv->upper_at_max    = u.at_max;
    lv->valid           = u.valid && d.valid;
}

static bool showLights(int pin, bool on)
{
    AquaRgb colors[AQUA_LED_COUNT];
    aqua_demo_colors(colors, on ? 24 : 0, false);
    rmt_data_t symbols[AQUA_LED_COUNT * 24 + 1]{};
    unsigned i = 0;
    for (auto pixel : colors) {
        uint8_t grb[] = {pixel.green, pixel.red, pixel.blue};
        for (uint8_t component : grb) {
            for (int bit = 7; bit >= 0; --bit) {
                const bool high = component & (1U << bit);
                symbols[i].level0 = 1;
                symbols[i].duration0 = high ? 8 : 4;
                symbols[i].duration1 = high ? 5 : 9;
                ++i;
            }
        }
    }
    symbols[i].duration0 = 1600;
    symbols[i].duration1 = 1600;
    return rmtWrite(pin, symbols, i + 1, 10);
}

static const char *lightState = "disabled";
static bool stripsReady;

static void setLights(bool on)
{
    if (!stripsReady) return;
    const bool a = showLights(PIN_LED_A, on);
    const bool b = showLights(PIN_LED_B, on);
    if (a && b) {
        lightState = on ? "segmented" : "off";
    } else {
        showLights(PIN_LED_A, false);
        showLights(PIN_LED_B, false);
        lightState = "error";
        Serial.printf("WS2812 write failed: GPIO%d=%d GPIO%d=%d\n", PIN_LED_A, a, PIN_LED_B, b);
    }
}

static void initLights()
{
    if (!ENABLE_LED) return;
    const bool a = rmtInit(PIN_LED_A, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_1, 10000000);
    const bool b = rmtInit(PIN_LED_B, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_1, 10000000);
    stripsReady = a && b;
    if (stripsReady) {
        setLights(false);
    } else {
        if (a) showLights(PIN_LED_A, false);
        if (b) showLights(PIN_LED_B, false);
        lightState = "error";
        Serial.printf("WS2812 init failed: GPIO%d=%d GPIO%d=%d\n", PIN_LED_A, a, PIN_LED_B, b);
    }
}

static void initRelay(int pin)
{
    const auto gpio = (gpio_num_t)pin;
    const int off = relayLevel(pin, false);
    gpio_set_level(gpio, off);
    gpio_config_t io{};
    io.pin_bit_mask = 1ULL << pin;
    io.mode = GPIO_MODE_OUTPUT;
    gpio_config(&io);
    gpio_set_level(gpio, off);
}

void setup()
{
    initRelay(PIN_RELAY_LIFT);
    initRelay(PIN_RELAY_RET);
    initRelay(PIN_RELAY_AIR);
    Serial.begin(115200);
    Serial.printf("Rack startup: reset_reason=%d\n", (int)esp_reset_reason());
    Serial.printf("Relay OFF levels: lift GPIO%d=%d, return GPIO%d=%d, air GPIO%d=%d\n",
                  PIN_RELAY_LIFT, relayLevel(PIN_RELAY_LIFT, false), PIN_RELAY_RET, relayLevel(PIN_RELAY_RET, false),
                  PIN_RELAY_AIR, relayLevel(PIN_RELAY_AIR, false));
    gpio_config_t levelInputs{};
    levelInputs.pin_bit_mask = LEVEL_DO_PINS;
    levelInputs.mode = GPIO_MODE_INPUT;
    levelInputs.pull_up_en = GPIO_PULLUP_ENABLE;
    gpio_config(&levelInputs);
    analogReadResolution(12);
    analogSetAttenuation(ADC_11db);
    hmiBegin();
    const uint32_t now = millis();
    upCfg.ao_dry = UP_DRY; upCfg.ao_wet = UP_WET;
    upCfg.lo_pct = 30; upCfg.hi_pct = 80; upCfg.hyst_pct = 5;
    upCfg.do_en = true; upCfg.do_active_low = UPPER_DO_ACTIVE_LOW;
    upCfg.settle_ms = 1500; upCfg.debounce_ms = 300;
    dnCfg = upCfg;
    dnCfg.ao_dry = TIMED_CIRCULATION ? TIMED_LOWER_DRY_ADC : DN_DRY;
    dnCfg.ao_wet = TIMED_CIRCULATION ? TIMED_LOWER_WET_ADC : DN_WET;
    dnCfg.do_active_low = LOWER_DO_ACTIVE_LOW;
    dnCfg.lo_pct = 25; dnCfg.hi_pct = 100;
    aqua_level_init(&upState, now);
    aqua_level_init(&dnState, now);
    aqua_init(&control, AquaConfig{TIMED_CIRCULATION ? CIRCULATION_GAP_MS : 150U,
        TIMED_CIRCULATION ? CIRCULATION_RUN_MS : LIFT_LIMIT_MS,
        TIMED_CIRCULATION ? CIRCULATION_RUN_MS : RETURN_LIMIT_MS,
        TIMED_CIRCULATION}, now);
    initOneWire();
    scanRoms();
    bootId = esp_random();
    initLights();
    Serial.printf("Rack configuration: loads=%d levels_calibrated=%d timed_circulation=%d tds=%d camera=%d\n",
                  ENABLE_LOADS, LEVELS_CALIBRATED, TIMED_CIRCULATION, ENABLE_TDS_AO, ENABLE_USB_CAMERA);
    lanBegin();
    cameraBegin();
}

static bool flowStopped(AquaPump pump, float level, uint32_t now)
{
    static AquaPump last = AQUA_PUMPS_OFF;
    static float reference;
    static uint32_t since;
    if (pump != last || pump == AQUA_PUMPS_OFF) {
        last = pump;
        since = now;
        reference = level;
        return false;
    }
    const float change = pump == AQUA_LIFT_PUMP ? level-reference : reference-level;
    if (change >= 2.0f) {
        since = now;
        reference = level;
    }
    return now - since >= 12000;
}

static int faultCode()
{
    if (invalidFault) return 4;
    if (flowFault) return 6;
    switch (control.fault) {
    case AQUA_PUMP_TIMEOUT: return 5;
    case AQUA_LOWER_TANK_LOW: return 3;
    case AQUA_LEVEL_INVALID: return 4;
    case AQUA_BAD_CONFIG: return 9;
    default: return 0;
    }
}

void loop()
{
    const uint32_t now = millis();
    if (!tempWaiting && now - tempAt >= 2000) {
        if (now - scanAt >= 5000 && (romCount < 2 || !tempOk[0] || !tempOk[1])) {
            scanAt = now;
            scanRoms();
        }
        dsConvertAll();
        tempWaiting = true;
        tempAt = now;
    } else if (tempWaiting && now - tempAt >= 800) {
        tempWaiting = false;
        tempOk[0] = upperIndex >= 0 && dsRead(upperIndex, &tempC[0]);
        tempOk[1] = lowerIndex >= 0 && dsRead(lowerIndex, &tempC[1]);
        tempAt = now;
    }

    AquaLevels levels{};
    float upper, lower;
    readLevels(&levels, &upper, &lower, now);
    const bool permitted = TIMED_CIRCULATION || (ENABLE_LOADS && LEVELS_CALIBRATED);
    const bool measuredLevels = !TIMED_CIRCULATION && levels.valid;
    const bool reportedLowerWet = !TIMED_CIRCULATION && levels.lower_above_min;
    const bool reportedUpperWet = !TIMED_CIRCULATION && levels.upper_above_min;
    const bool online = lanHealthy(now);
    const char webAction = lanCommand();
    hmiShowSetup(lanSetupInfo());
    const char touchAction = hmiReadAction(now, HmiControls{
        permitted, online, measuredLevels, reportedLowerWet,
        reportedUpperWet, TIMED_CIRCULATION ? airMode == AirMode::On : airOutput,
        faultCode(), TIMED_CIRCULATION
    });
    const char action = (webAction == 'S' || touchAction == 'S') ? 'S' :
                        touchAction != '.' ? touchAction : webAction;
    AquaRequest request = AQUA_NONE;
    if (!permitted || !online || action == 'S') request = AQUA_STOP;
    else if (action == 'X' && levels.valid && levels.lower_above_min) {
        invalidFault = false;
        flowFault = false;
        request = AQUA_RESET_FAULT;
    } else if (!invalidFault && !flowFault && (TIMED_CIRCULATION || levels.valid)) {
        if (action == 'A') request = AQUA_AUTO;
        if (action == 'L') request = AQUA_FILL_ONCE;
        if (action == 'R') request = AQUA_RETURN_ONCE;
    }
    if (!TIMED_CIRCULATION && control.mode != AQUA_STOP && !levels.valid) invalidFault = true;
    if (invalidFault || flowFault) request = AQUA_STOP;

    AquaPump output = aqua_step(&control, levels, request, now);
    if (!TIMED_CIRCULATION && flowStopped(output, upper, now)) {
        flowFault = true;
        output = aqua_step(&control, levels, AQUA_STOP, now);
    }
    applyPumps(output);
    const bool airSafe = permitted && online && faultCode() == 0 &&
                         (TIMED_CIRCULATION || (levels.valid && levels.lower_above_min));
    if (!airSafe || action == 'S') airMode = AirMode::Automatic;
    else if (action == 'O' && airMode != AirMode::On) {
        airMode = AirMode::On;
        airStarted = now;
    } else if (action == 'B') {
        airMode = AirMode::Off;
    }
    const bool airOnPhase = !TIMED_CIRCULATION || (now - airStarted) % (AERATION_ON_MS + AERATION_OFF_MS) < AERATION_ON_MS;
    const bool air = airSafe && ((airMode == AirMode::On && airOnPhase) ||
                     (!TIMED_CIRCULATION && airMode == AirMode::Automatic && control.mode != AQUA_STOP));
    relayWrite(PIN_RELAY_AIR, air);
    airOutput = air;
    if (online && action != 'S') {
        if (webAction == 'N') setLights(true);
        if (webAction == 'F') setLights(false);
    }

    static uint32_t uiAt;
    if (now - uiAt >= 1000) {
        uiAt = now;
        const int fault = faultCode();
        const PhReading ph = readPh();
        const char *phSource = ph.source == PhSource::Simulated ? "simulated" :
                               ph.source == PhSource::Measured ? "measured" : "unavailable";
        const float displayedUpper = TIMED_CIRCULATION ? constrain(upper, 0.0f, 100.0f) : upper;
        const float displayedLower = TIMED_CIRCULATION ? constrain(lower, 0.0f, 100.0f) : lower;
        hmiDraw(measuredLevels, displayedUpper, displayedLower, output, air, control.mode, fault, online, ph.value,
                ph.source == PhSource::Simulated, mappedTemperature,
                tempOk[0] ? tempC[0] : NAN, tempOk[1] ? tempC[1] : NAN);
        char t0[20] = "null", t1[20] = "null", tds[20] = "null", phText[20] = "null";
        if (tempOk[0]) snprintf(t0, sizeof t0, "%.2f", tempC[0]);
        if (tempOk[1]) snprintf(t1, sizeof t1, "%.2f", tempC[1]);
        if (ENABLE_TDS_AO) snprintf(tds, sizeof tds, "%lu", (unsigned long)analogReadMilliVolts(PIN_TDS));
        if (isfinite(ph.value)) snprintf(phText, sizeof phText, "%.2f", ph.value);
        char json[512];
        snprintf(json, sizeof json,
                 "{\"boot\":%lu,\"upper\":%.1f,\"lower\":%.1f,\"temp0\":%s,\"temp1\":%s,"
                 "\"tempMapped\":%s,\"ph\":%s,\"phSource\":\"%s\","
                 "\"tdsMv\":%s,\"valid\":%s,\"ready\":%s,\"mode\":%d,\"pump\":%d,\"air\":%s,\"fault\":%d,"
                 "\"protocol\":2,\"upperWet\":%s,\"lowerWet\":%s,\"led\":\"%s\",\"cameraState\":\"%s\"}",
                 (unsigned long)bootId, displayedUpper, displayedLower, t0, t1,
                 mappedTemperature ? "true" : "false", phText, phSource, tds,
                 measuredLevels ? "true" : "false", permitted ? "true" : "false",
                 TIMED_CIRCULATION ? TIMED_CIRCULATION_TELEMETRY_MODE : (int)control.mode,
                 (int)output, air ? "true" : "false", fault,
                 reportedUpperWet ? "true" : "false", reportedLowerWet ? "true" : "false",
                 lightState, cameraStatus());
        lanSubmit(json);
        Serial.println(json);
        Serial.printf("AO_UP=%u AO_DOWN=%u DO_UP=%d DO_DOWN=%d uptime_ms=%lu reset_reason=%d\n",
                      analogRead(PIN_WL_UP_AO), analogRead(PIN_WL_DN_AO), gpio_get_level((gpio_num_t)PIN_WL_UP_DO),
                      gpio_get_level((gpio_num_t)PIN_WL_DN_DO), (unsigned long)now, (int)esp_reset_reason());
    }
    hmiUpdate();
    delay(40);
}
