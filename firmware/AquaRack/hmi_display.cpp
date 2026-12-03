#include "hmi_display.h"

static void command(const char *s)
{
    Serial1.print(s);
    const uint8_t end[] = {0xff, 0xff, 0xff};
    Serial1.write(end, sizeof end);
}

static void line(int y, int foreground, int background, const char *text)
{
    char buffer[100];
    snprintf(buffer, sizeof buffer, "xstr 0,%d,320,30,0,%d,%d,1,1,1,\"%s\"",
             y, foreground, background, text);
    command(buffer);
}

void hmiBegin()
{
    Serial1.setTxBufferSize(512);
    Serial1.begin(9600, SERIAL_8N1, 16, 6);
    command("page 0");
}

void hmiDraw(bool levelsValid, float upper, float lower, int pump, int fault, bool online,
             float ph, bool phSimulated, bool tempMapped, float temp0, float temp1)
{
    if (Serial1.availableForWrite() < 420) return;
    constexpr int white = 65535, green = 2950;
    command("vis t0,0");
    line(14, white, green, "AQUA RACK");
    char value[48];
    if (levelsValid) snprintf(value, sizeof value, "UPPER %.0f %%   LOWER %.0f %%", upper, lower);
    else snprintf(value, sizeof value, "LEVEL SENSOR INVALID");
    line(50, green, white, value);
    char t0[12] = "--", t1[12] = "--";
    if (isfinite(temp0)) snprintf(t0, sizeof t0, "%.1f C", temp0);
    if (isfinite(temp1)) snprintf(t1, sizeof t1, "%.1f C", temp1);
    snprintf(value, sizeof value, "%s %s   %s %s", tempMapped ? "UP" : "T0", t0,
             tempMapped ? "DN" : "T1", t1);
    line(82, green, white, value);
    const char *pumpName = pump == 1 ? "LIFT" : pump == 2 ? "RETURN" : "STOP";
    snprintf(value, sizeof value, "%s    E%d", pumpName, fault);
    line(114, green, white, value);
    if (isfinite(ph)) snprintf(value, sizeof value, "pH %.2f  %s", ph, phSimulated ? "SIMULATED" : "MEASURED");
    else snprintf(value, sizeof value, "pH --");
    line(146, green, white, value);
    line(190, white, green, online ? "LAN CONNECTED" : "LAN OFFLINE");
}
