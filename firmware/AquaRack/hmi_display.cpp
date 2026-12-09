#include "hmi_display.h"
#include "lan.h"
#include "network_config.h"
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
constexpr int stopRed = rgb565(144, 43, 38);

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
constexpr char controlTitle[] = "\xBF\xD8\xD6\xC6";
constexpr char warning[] = "\xB8\xE6\xBE\xAF";
constexpr char unmapped[] = "\xCE\xB4\xB1\xEA\xB6\xA8";
constexpr char unavailable[] = "\xC8\xB1\xB2\xE2";
constexpr char autoCycle[] = "\xD7\xD4\xB6\xAF\xD1\xAD\xBB\xB7";
constexpr char liftOnce[] = "\xCC\xE1\xC9\xFD\xD2\xBB\xB4\xCE";
constexpr char returnOnce[] = "\xBB\xD8\xC1\xF7\xD2\xBB\xB4\xCE";
constexpr char airOn[] = "\xBF\xAA\xC6\xF4\xD4\xF6\xD1\xF5";
constexpr char airOff[] = "\xB9\xD8\xB1\xD5\xD4\xF6\xD1\xF5";
constexpr char stopAll[] = "\xC8\xAB\xB2\xBF\xCD\xA3\xD6\xB9";
constexpr char reset[] = "\xB8\xB4\xCE\xBB\xB9\xCA\xD5\xCF";
constexpr char confirm[] = "\xC8\xB7\xC8\xCF";
constexpr char cancel[] = "\xC8\xA1\xCF\xFB";
constexpr char prompt[] = "\xC7\xEB\xC8\xB7\xC8\xCF\xB2\xD9\xD7\xF7";
constexpr char noFault[] = "\xB5\xB1\xC7\xB0\xCE\xDE\xB9\xCA\xD5\xCF";
constexpr char lowLevel[] = "\xCF\xC2\xB2\xE3\xD2\xBA\xCE\xBB\xB9\xFD\xB5\xCD";
constexpr char badLevel[] = "\xCB\xAE\xCE\xBB\xB4\xAB\xB8\xD0\xD2\xEC\xB3\xA3";
constexpr char pumpTimeout[] = "\xB1\xC3\xD4\xCB\xD0\xD0\xB3\xAC\xCA\xB1";
constexpr char noFlow[] = "\xCE\xB4\xBC\xEC\xB2\xE2\xB5\xBD\xCB\xAE\xCE\xBB\xB1\xE4\xBB\xAF";
constexpr char badConfig[] = "\xC5\xE4\xD6\xC3\xB4\xED\xCE\xF3";
constexpr char waitingLevel[] = "\xB5\xC8\xB4\xFD\xD3\xD0\xD0\xA7\xD2\xBA\xCE\xBB";
constexpr char locked[] = "\xB8\xBA\xD4\xD8\xD2\xD1\xCB\xF8\xB6\xA8";
constexpr char connectFirst[] = "\xC7\xEB\xCF\xC8\xC1\xAA\xCD\xF8";
constexpr char inspectFault[] = "\xC7\xEB\xCF\xC8\xC5\xC5\xB2\xE9\xB9\xCA\xD5\xCF";
constexpr char ready[] = "\xBE\xCD\xD0\xF7";
constexpr char levelEstimate[] = "\xCB\xAE\xCE\xBB\xB9\xC0\xCB\xE3";
constexpr char startCycle[] = "\xC6\xF4\xB6\xAF\xD1\xAD\xBB\xB7";
constexpr char alternatePumps[] = "\xCC\xE1\xC9\xFD\xBB\xD8\xC1\xF7\xBD\xBB\xCC\xE6";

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

struct Rect {
    int x, y, w, h;
    bool contains(int px, int py) const
    {
        return px >= x && px < x + w && py >= y && py < y + h;
    }
};

enum class Screen { Overview, Control, Alarm };
constexpr Rect tabs[] = {{9, 212, 97, 25}, {111, 212, 97, 25}, {213, 212, 97, 25}};
constexpr Rect autoButton{9, 43, 145, 42}, liftButton{165, 43, 145, 42};
constexpr Rect returnButton{9, 93, 145, 42}, airButton{165, 93, 145, 42};
constexpr Rect stopButton{9, 143, 301, 42};
constexpr Rect resetButton{74, 93, 172, 42};

View desired, sent;
HmiControls gates{};
Screen screen = Screen::Overview;
const LanSetupInfo *setupScreen;
bool initializePage = true;
bool controlsDrawn;
bool guardDrawn;
char pending = '.';
char pressed = '.';
uint32_t pressedAt, pendingAt, interactiveSince;
constexpr uint32_t screenBootMs = 1000;
constexpr uint32_t resyncMs = 60000;
constexpr int screenRxPin = 16, screenTxPin = 6;
constexpr int baseParts = 5;
uint32_t started, layoutAt;
int nextBase;
uint8_t liveDrawn;

const char *labelFor(char action)
{
    switch (action) {
    case 'A': return gates.timedCirculation ? startCycle : autoCycle;
    case 'L': return liftOnce;
    case 'R': return returnOnce;
    case 'O': return airOn;
    case 'B': return airOff;
    case 'X': return reset;
    default: return stopAll;
    }
}

const char *faultText(int fault)
{
    switch (fault) {
    case 0: return noFault;
    case 3: return lowLevel;
    case 4: return badLevel;
    case 5: return pumpTimeout;
    case 6: return noFlow;
    case 9: return badConfig;
    default: return inspectFault;
    }
}

const char *cycleText(int pump, int mode)
{
    return pump == 1 ? lifting : pump == 2 ? returning : mode == 2 ? resting : stopped;
}

bool allows(char action)
{
    if (action == 'S' || action == 'B') return true;
    if (!gates.permitted || !gates.online) return false;
    if (gates.timedCirculation) return !gates.fault && (action == 'A' || action == 'O');
    if (!gates.levelsValid) return false;
    if (action == 'X') return gates.fault && gates.fault != 9 && gates.lowerWet;
    if (gates.fault) return false;
    return action == 'R' ? gates.upperWet : gates.lowerWet;
}

void button(Batch &out, Rect rect, const char *label, int fill, int textColor)
{
    out.fill(rect.x, rect.y, rect.w, rect.h, fill);
    out.text(rect.x, rect.y, rect.w, rect.h, textColor, label, 1);
}

void actionButton(Batch &out, Rect rect, char action)
{
    button(out, rect, labelFor(action), allows(action) ? border : card,
           allows(action) ? white : muted);
}

void drawTabs(Batch &out, int alarm)
{
    char alert[22];
    snprintf(alert, sizeof alert, "%s E%d", warning, alarm);
    const char *labels[] = {overview, controlTitle, alert};
    for (int i = 0; i < 3; ++i) {
        const bool selected = i == static_cast<int>(screen);
        button(out, tabs[i], labels[i], selected ? mint : card,
               selected ? ink : (i == 2 && alarm ? amber : white));
    }
}

void redraw(bool initialize)
{
    initializePage = initialize;
    nextBase = 0;
    liveDrawn = 0;
    controlsDrawn = guardDrawn = false;
    pending = pressed = '.';
}

void basePart(Batch &out, int part)
{
    switch (part) {
    case 0:
        if (initializePage) {
            out.add("page 0");
            out.add("vis t0,0");
            out.add("bkcmd=0");
            out.add("sendxy=1");
        }
        out.add("cls %d", background);
        if (setupScreen) {
            out.text(12, 13, 296, 30, mint, "\xCC\xA8\xBC\xDC\xC5\xE4\xCD\xF8", 1);
            out.line(12, 49, 307, 49, border);
            out.text(18, 57, 280, 20, muted, "Wi-Fi");
            out.text(18, 79, 280, 24, white, setupScreen->ssid);
            out.text(18, 110, 280, 20, muted, "\xC3\xDC\xC2\xEB");
            out.text(18, 132, 280, 24, white, setupScreen->password);
            out.text(18, 179, 280, 28, mint, SETUP_URL);
            break;
        }
        out.text(10, 3, 115, 23, white, title);
        out.line(8, 29, 311, 29, border);
        if (screen == Screen::Overview) out.line(8, 160, 311, 160, border);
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
        drawTabs(out, desired.fault);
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
        const char *mode = desired.fault ? faulted : cycleText(desired.pump, desired.mode);
        out.fill(149, 2, 163, 24, background);
        out.dot(159, 14, 4, desired.online ? mint : amber);
        out.text(168, 3, 36, 23, desired.online ? mint : amber, desired.online ? linked : offline);
        out.text(211, 3, 99, 23, desired.fault ? amber : white, mode, 2);
        char alert[22];
        snprintf(alert, sizeof alert, "%s E%d", warning, desired.fault);
        button(out, tabs[2], alert, card, desired.fault ? amber : white);
    } else {
        if (!force && desired.phSimulated == sent.phSimulated && !strcmp(desired.ph, sent.ph)) return false;
        out.fill(9, 192, 301, 20, background);
        char ph[32];
        const char *source = desired.ph[0] == '-' ? unavailable : desired.phSimulated ? sim : measured;
        snprintf(ph, sizeof ph, "pH %s  %s", desired.ph, source);
        out.text(10, 192, 210, 20, desired.phSimulated ? amber : white, ph);
        if (gates.timedCirculation) out.text(226, 192, 81, 20, amber, levelEstimate, 2);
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

void drawControls(Batch &out)
{
    out.fill(9, 35, 301, 151, background);
    if (pending != '.') {
        out.text(9, 42, 301, 22, amber, prompt, 1);
        out.text(9, 65, 301, 22, white, labelFor(pending), 1);
        button(out, returnButton, cancel, card, white);
        button(out, airButton, confirm, mint, ink);
    } else if (screen == Screen::Control) {
        actionButton(out, autoButton, 'A');
        if (gates.timedCirculation) {
            actionButton(out, liftButton, gates.air ? 'B' : 'O');
            out.text(9, 96, 301, 26, muted, alternatePumps, 1);
        } else {
            actionButton(out, liftButton, 'L');
            actionButton(out, returnButton, 'R');
            actionButton(out, airButton, gates.air ? 'B' : 'O');
        }
    } else {
        char fault[32];
        snprintf(fault, sizeof fault, "E%d  %s", gates.fault, faultText(gates.fault));
        out.text(9, 45, 301, 33, gates.fault ? amber : white, fault, 1);
        actionButton(out, resetButton, 'X');
    }
    button(out, stopButton, stopAll, stopRed, white);
}

void drawGuard(Batch &out)
{
    out.fill(149, 2, 163, 24, background);
    out.dot(159, 14, 4, gates.online ? mint : amber);
    out.text(168, 3, 36, 23, gates.online ? mint : amber, gates.online ? linked : offline);
    out.text(210, 3, 100, 23, white, screen == Screen::Control ? controlTitle : warning, 2);
    out.fill(9, 188, 301, 21, background);
    const char *status = !gates.permitted ? locked : !gates.online ? connectFirst :
                         gates.timedCirculation ? (gates.fault ? inspectFault : ready) :
                         !gates.levelsValid ? waitingLevel : gates.fault ? inspectFault :
                         !gates.lowerWet ? lowLevel : ready;
    out.text(9, 188, 301, 21, status == ready ? mint : amber,
             status == ready && screen == Screen::Control ? cycleText(desired.pump, desired.mode) : status, 1);
    drawTabs(out, gates.fault);
}

struct TouchPacket {
    uint8_t bytes[9]{};
    uint8_t used = 0;
    uint32_t lastByteAt = 0;

    bool read(uint8_t byte, uint32_t now, int &x, int &y, bool &down) {
        if (now - lastByteAt > 180) used = 0;
        lastByteAt = now;
        if (!used && byte != 0x67) return false;
        bytes[used++] = byte;
        if (used != sizeof bytes) return false;
        used = 0;
        x = (bytes[1] << 8) | bytes[2];
        y = (bytes[3] << 8) | bytes[4];
        down = bytes[5] == 1;
        return x < 320 && y < 240 && bytes[5] <= 1 &&
               bytes[6] == 0xff && bytes[7] == 0xff && bytes[8] == 0xff;
    }
};

TouchPacket touch;

char targetAt(int x, int y, uint32_t now)
{
    if (nextBase != (screen == Screen::Overview ? baseParts : 1)) return '.';
    for (int i = 0; i < 3; ++i) {
        if (tabs[i].contains(x, y)) return '0' + i;
    }
    if (screen == Screen::Overview) return '.';
    if (stopButton.contains(x, y)) return 'S';
    if (!controlsDrawn || now - interactiveSince < 500) return '.';
    if (pending != '.') {
        if (returnButton.contains(x, y)) return 'N';
        if (airButton.contains(x, y)) return 'Y';
    } else if (screen == Screen::Alarm) {
        if (resetButton.contains(x, y)) return 'X';
    } else {
        if (autoButton.contains(x, y)) return 'A';
        if (gates.timedCirculation) return liftButton.contains(x, y) ? (gates.air ? 'B' : 'O') : '.';
        if (liftButton.contains(x, y)) return 'L';
        if (returnButton.contains(x, y)) return 'R';
        if (airButton.contains(x, y)) return gates.air ? 'B' : 'O';
    }
    return '.';
}

char tap(char target, uint32_t now)
{
    if (target >= '0' && target <= '2') {
        const auto selected = static_cast<Screen>(target - '0');
        if (selected != screen) {
            screen = selected;
            redraw(false);
        }
    } else if (target == 'S' || target == 'B') {
        pending = '.';
        controlsDrawn = false;
        return target;
    } else if (target == 'N' || target == 'Y') {
        const char action = pending;
        pending = '.';
        controlsDrawn = false;
        if (target == 'Y' && action != '.' && allows(action)) return action;
    } else if (target != '.' && allows(target)) {
        pending = target;
        pendingAt = now;
        controlsDrawn = false;
    }
    return '.';
}

}  // namespace

void hmiBegin()
{
    Serial1.setTxBufferSize(640);
    Serial1.begin(9600, SERIAL_8N1, screenRxPin, screenTxPin);
    started = millis();
}

void hmiShowSetup(const LanSetupInfo *info)
{
    if (setupScreen == info) return;
    setupScreen = info;
    screen = Screen::Overview;
    redraw(true);
}

void hmiUpdate()
{
    const auto now = millis();
    if (now - started < screenBootMs) return;
    const int neededParts = !setupScreen && screen == Screen::Overview ? baseParts : 1;
    if (nextBase == neededParts && pending == '.' && now - layoutAt >= resyncMs) {
        redraw(true);
    }
    if (nextBase < neededParts) {
        Batch layer;
        basePart(layer, nextBase);
        if (layer.send() && ++nextBase == neededParts) layoutAt = now;
        return;
    }
    if (setupScreen) return;
    if (screen != Screen::Overview) {
        if (!guardDrawn) {
            Batch layer;
            drawGuard(layer);
            if (!(guardDrawn = layer.send())) return;
        }
        if (!controlsDrawn) {
            Batch layer;
            drawControls(layer);
            if ((controlsDrawn = layer.send())) interactiveSince = now;
        }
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

char hmiReadAction(uint32_t now, HmiControls controls)
{
    if (gates.permitted != controls.permitted || gates.online != controls.online ||
        gates.levelsValid != controls.levelsValid || gates.lowerWet != controls.lowerWet ||
        gates.upperWet != controls.upperWet || gates.air != controls.air || gates.fault != controls.fault ||
        gates.timedCirculation != controls.timedCirculation) {
        controlsDrawn = guardDrawn = false;
    }
    gates = controls;
    if (pending != '.' && (now - pendingAt >= 10000 || !allows(pending))) {
        pending = pressed = '.';
        controlsDrawn = false;
    }
    char action = '.';
    // Limit work per loop even if the serial input is noisy.
    for (int i = 0; i < 72 && Serial1.available() > 0; ++i) {
        int x, y;
        bool down;
        if (!touch.read(Serial1.read(), now, x, y, down) || setupScreen) continue;
        const char target = targetAt(x, y, now);
        if (down) {
            pressed = target;
            pressedAt = now;
        } else {
            const bool valid = target == pressed && now - pressedAt < 1500;
            pressed = '.';
            if (valid) {
                const char candidate = tap(target, now);
                if (candidate != '.' && action != 'S') action = candidate;
            }
        }
    }
    return action;
}

void hmiDraw(bool levelsValid, float upper, float lower, int pump, bool air, int mode, int fault, bool online,
             float ph, bool phSimulated, bool tempMapped, float temp0, float temp1)
{
    const float levels[] = {upper, lower};
    const float temperatures[] = {temp0, temp1};
    for (int i = 0; i < 2; ++i) {
        Reading &tank = desired.tank[i];
        if (gates.timedCirculation) snprintf(tank.height, sizeof tank.height, "~%.0f%%", levels[i]);
        else if (levelsValid && isfinite(levels[i])) snprintf(tank.height, sizeof tank.height, "%.0f%%", levels[i]);
        else strcpy(tank.height, "--");
        if (!tempMapped) strcpy(tank.temperature, unmapped);
        else if (isfinite(temperatures[i])) snprintf(tank.temperature, sizeof tank.temperature, "%.1f C", temperatures[i]);
        else strcpy(tank.temperature, "--");
    }
    if (desired.pump != pump || desired.mode != mode) guardDrawn = false;
    desired.pump = pump;
    desired.air = air;
    desired.mode = mode;
    desired.fault = fault;
    desired.online = online;
    if (isfinite(ph)) snprintf(desired.ph, sizeof desired.ph, "%.2f", ph);
    else strcpy(desired.ph, "--");
    desired.phSimulated = isfinite(ph) && phSimulated;
}
