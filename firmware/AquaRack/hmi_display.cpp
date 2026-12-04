#include "hmi_display.h"
#include <stdarg.h>
#include <string.h>

namespace {

constexpr int rgb565(int red, int green, int blue)
{
    return (red >> 3) << 11 | (green >> 2) << 5 | (blue >> 3);
}

constexpr int background = rgb565(9, 29, 22);
constexpr int card = rgb565(17, 49, 36);
constexpr int border = rgb565(42, 100, 75);
constexpr int mint = rgb565(100, 246, 155);
constexpr int white = rgb565(238, 251, 243);
constexpr int muted = rgb565(147, 178, 164);
constexpr int ink = rgb565(10, 45, 30);
constexpr int amber = rgb565(255, 199, 105);

// GB2312 bytes for font 0 in AquaRack.HMI.
constexpr char title[] = "\xD3\xE3\xB2\xCB\xB9\xB2\xD1\xF8";
constexpr char plants[] = "\xD6\xD6\xD6\xB2\xCF\xE4";
constexpr char fishTank[] = "\xD3\xE3\xB8\xD7";
constexpr char linked[] = "\xC1\xAA\xCD\xF8";
constexpr char offline[] = "\xC0\xEB\xCF\xDF";
constexpr char lifting[] = "\xCC\xE1\xC9\xFD\xD6\xD0";
constexpr char returning[] = "\xBB\xD8\xC1\xF7\xD6\xD0";
constexpr char resting[] = "\xD1\xAD\xBB\xB7\xB4\xFD\xBB\xFA";
constexpr char stopped[] = "\xD2\xD1\xCD\xA3\xD6\xB9";
constexpr char faulted[] = "\xB9\xCA\xD5\xCF";
constexpr char liftPump[] = "\xCC\xE1\xC9\xFD\xB1\xC3";
constexpr char returnPump[] = "\xBB\xD8\xC1\xF7\xB1\xC3";
constexpr char airPump[] = "\xD4\xF6\xD1\xF5\xB1\xC3";
constexpr char sim[] = "\xC4\xA3\xC4\xE2\xD6\xB5";
constexpr char measured[] = "\xCA\xB5\xB2\xE2\xD6\xB5";
constexpr char overview[] = "\xD7\xDC\xC0\xC0";
constexpr char pumpState[] = "\xB1\xC3\xD7\xB4\xCC\xAC";
constexpr char warning[] = "\xB8\xE6\xBE\xAF";
constexpr char unmapped[] = "\xCE\xB4\xB1\xEA\xB6\xA8";
constexpr char unavailable[] = "\xC8\xB1\xB2\xE2";

struct Batch {
    uint8_t bytes[512];
    size_t size = 0;
    bool valid = true;

    void add(const char *format, ...)
    {
        char command[96];
        va_list args;
        va_start(args, format);
        const int length = vsnprintf(command, sizeof command, format, args);
        va_end(args);
        if (length < 0 || length >= int(sizeof command) || size + length + 3 > sizeof bytes) {
            valid = false;
            return;
        }
        memcpy(bytes + size, command, length);
        size += length;
        memset(bytes + size, 0xff, 3);
        size += 3;
    }

    void fill(int x, int y, int w, int h, int color) { add("fill %d,%d,%d,%d,%d", x, y, w, h, color); }
    void line(int x0, int y0, int x1, int y1, int color) { add("line %d,%d,%d,%d,%d", x0, y0, x1, y1, color); }
    void box(int x0, int y0, int x1, int y1, int color) { add("draw %d,%d,%d,%d,%d", x0, y0, x1, y1, color); }
    void dot(int x, int y, int radius, int color) { add("cirs %d,%d,%d,%d", x, y, radius, color); }

    void text(int x, int y, int w, int h, int color, const char *value, int align = 0)
    {
        add("xstr %d,%d,%d,%d,0,%d,0,%d,1,3,\"%s\"", x, y, w, h, color, align, value);
    }

    bool send() const
    {
        if (!valid || Serial1.availableForWrite() < int(size)) return false;
        return Serial1.write(bytes, size) == size;
    }
};

struct Reading {
    char height[10];
    char temperature[16];
};

struct View {
    Reading tank[2] = {{"--", "--"}, {"--", "--"}};
    int pump = 0;
    int mode = 1;
    int fault = 0;
    bool air = false;
    bool online = false;
    bool phSimulated = false;
    char ph[10] = "--";
};

View desired, sent;
constexpr uint32_t screenBootMs = 1000;
constexpr uint32_t resyncMs = 60000;
constexpr int baseParts = 5;
uint32_t started, layoutAt;
int nextBase;
uint8_t liveDrawn;

void basePart(Batch &out, int part)
{
    switch (part) {
    case 0:
        out.add("page 0");
        out.add("vis t0,0");
        out.add("cls %d", background);
        out.text(10, 3, 115, 23, white, title);
        out.line(8, 29, 311, 29, border);
        out.line(8, 160, 311, 160, border);
        break;
    case 1:
        out.fill(141, 40, 170, 51, card);
        out.fill(141, 100, 170, 51, card);
        out.text(152, 42, 77, 20, white, plants);
        out.text(152, 102, 77, 20, white, fishTank);
        out.line(222, 64, 222, 85, border);
        out.line(222, 124, 222, 145, border);
        break;
    case 2:
        out.box(34, 69, 111, 82, white);
        out.line(39, 82, 44, 87, white);
        out.line(44, 87, 101, 87, white);
        out.line(101, 87, 106, 82, white);
        for (int x = 50; x <= 94; x += 22) {
            out.line(x, 68, x, 55, mint);
            out.line(x, 60, x - 6, 53, mint);
            out.line(x, 57, x + 7, 50, mint);
        }
        break;
    case 3:
        out.box(26, 111, 118, 147, white);
        out.line(27, 123, 117, 123, border);
        out.dot(71, 135, 6, white);
        out.line(75, 135, 84, 130, white);
        out.line(75, 135, 84, 140, white);
        out.line(84, 130, 84, 140, white);
        out.dot(68, 134, 1, background);
        break;
    case 4:
        out.text(24, 165, 65, 20, white, liftPump);
        out.text(123, 165, 65, 20, white, returnPump);
        out.text(222, 165, 65, 20, white, airPump);
        out.line(8, 190, 311, 190, border);
        out.fill(9, 213, 97, 22, mint);
        out.fill(111, 213, 97, 22, card);
        out.fill(213, 213, 97, 22, card);
        out.text(9, 213, 97, 22, ink, overview, 1);
        out.text(111, 213, 97, 22, white, pumpState, 1);
        break;
    }
}

void arrow(Batch &out, bool lift, bool active)
{
    const int color = active ? mint : border;
    const int x = lift ? 15 : 130;
    out.fill(x, 77, 3, 59, color);
    if (lift) {
        out.fill(x, 77, 16, 3, color);
        out.fill(x, 133, 10, 3, color);
        out.line(25, 73, 31, 78, color);
        out.line(25, 83, 31, 78, color);
    } else {
        out.fill(113, 77, 20, 3, color);
        out.fill(120, 133, 13, 3, color);
        out.line(125, 126, 131, 135, color);
        out.line(137, 127, 131, 135, color);
    }
}

bool prepareLive(Batch &out, int part, bool force)
{
    if (part == 0 || part == 1) {
        const Reading &value = desired.tank[part], &previous = sent.tank[part];
        if (!force && !strcmp(value.height, previous.height) && !strcmp(value.temperature, previous.temperature)) return false;
        const int y = part == 0 ? 63 : 123;
        out.fill(150, y, 69, 23, card);
        out.fill(226, y, 81, 23, card);
        out.text(153, y, 66, 23, mint, value.height);
        out.text(230, y, 75, 23, white, value.temperature, 1);
    } else if (part == 2) {
        if (!force && desired.pump == sent.pump && desired.air == sent.air) return false;
        arrow(out, true, desired.pump == 1);
        arrow(out, false, desired.pump == 2);
        out.dot(16, 175, 4, desired.pump == 1 ? mint : border);
        out.dot(115, 175, 4, desired.pump == 2 ? mint : border);
        out.dot(214, 175, 4, desired.air ? mint : border);
    } else if (part == 3) {
        if (!force && desired.mode == sent.mode && desired.pump == sent.pump &&
            desired.fault == sent.fault && desired.online == sent.online) return false;
        const char *mode = desired.fault ? faulted : desired.pump == 1 ? lifting :
                           desired.pump == 2 ? returning : desired.mode == 2 ? resting : stopped;
        out.fill(149, 2, 163, 24, background);
        out.dot(159, 14, 4, desired.online ? mint : amber);
        out.text(168, 3, 36, 23, desired.online ? mint : amber, desired.online ? linked : offline);
        out.text(211, 3, 99, 23, desired.fault ? amber : white, mode, 2);
        out.fill(213, 213, 97, 22, card);
        char alert[22];
        snprintf(alert, sizeof alert, "%s E%d", warning, desired.fault);
        out.text(213, 213, 97, 22, desired.fault ? amber : muted, alert, 1);
    } else {
        if (!force && desired.phSimulated == sent.phSimulated && !strcmp(desired.ph, sent.ph)) return false;
        out.fill(9, 192, 301, 20, background);
        char ph[32];
        const char *source = desired.ph[0] == '-' ? unavailable : desired.phSimulated ? sim : measured;
        snprintf(ph, sizeof ph, "pH %s  %s", desired.ph, source);
        out.text(10, 192, 210, 20, desired.phSimulated ? amber : white, ph);
    }
    return true;
}

void markSent(int part)
{
    if (part < 2) sent.tank[part] = desired.tank[part];
    else if (part == 2) {
        sent.pump = desired.pump;
        sent.air = desired.air;
    } else if (part == 3) {
        sent.mode = desired.mode;
        sent.fault = desired.fault;
        sent.online = desired.online;
    } else {
        memcpy(sent.ph, desired.ph, sizeof sent.ph);
        sent.phSimulated = desired.phSimulated;
    }
}

}  // namespace

void hmiBegin()
{
    Serial1.setTxBufferSize(640);
    Serial1.begin(9600, SERIAL_8N1, 16, 6);
    started = millis();
}

void hmiUpdate()
{
    const auto now = millis();
    if (now - started < screenBootMs) return;
    if (nextBase == baseParts && now - layoutAt >= resyncMs) {
        nextBase = 0;
        liveDrawn = 0;
    }
    if (nextBase < baseParts) {
        Batch layer;
        basePart(layer, nextBase);
        if (layer.send() && ++nextBase == baseParts) layoutAt = now;
        return;
    }
    // Group 3 also reacts to pump changes, so update it before caching the arrow state.
    constexpr int order[] = {3, 2, 0, 1, 4};
    for (const int part : order) {
        Batch layer;
        const uint8_t mask = 1 << part;
        if (!prepareLive(layer, part, !(liveDrawn & mask))) continue;
        if (!layer.send()) return;
        liveDrawn |= mask;
        markSent(part);
    }
}

void hmiDraw(bool levelsValid, float upper, float lower, int pump, bool air, int mode, int fault, bool online,
             float ph, bool phSimulated, bool tempMapped, float temp0, float temp1)
{
    const float levels[] = {upper, lower};
    const float temperatures[] = {temp0, temp1};
    for (int i = 0; i < 2; ++i) {
        Reading &tank = desired.tank[i];
        if (levelsValid && isfinite(levels[i])) snprintf(tank.height, sizeof tank.height, "%.0f%%", levels[i]);
        else strcpy(tank.height, "--");
        if (!tempMapped) strcpy(tank.temperature, unmapped);
        else if (isfinite(temperatures[i])) snprintf(tank.temperature, sizeof tank.temperature, "%.1f C", temperatures[i]);
        else strcpy(tank.temperature, "--");
    }
    desired.pump = pump;
    desired.air = air;
    desired.mode = mode;
    desired.fault = fault;
    desired.online = online;
    if (isfinite(ph)) snprintf(desired.ph, sizeof desired.ph, "%.2f", ph);
    else strcpy(desired.ph, "--");
    desired.phSimulated = isfinite(ph) && phSimulated;
}
