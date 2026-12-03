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

void hmiDraw(bool levelsValid, float upper, float lower, int pump, int fault, bool online)
{
    if (Serial1.availableForWrite() < 320) return;
    command("vis t0,0");
    line(14, 65535, 7540, "AQUA RACK");
    char value[48];
    if (levelsValid) snprintf(value, sizeof value, "UPPER %.0f %%   LOWER %.0f %%", upper, lower);
    else snprintf(value, sizeof value, "LEVEL SENSOR INVALID");
    line(68, 7540, 65535, value);
    const char *pumpName = pump == 1 ? "LIFT" : pump == 2 ? "RETURN" : "STOP";
    snprintf(value, sizeof value, "%s    E%d", pumpName, fault);
    line(112, 7540, 65535, value);
    line(190, 65535, 7540, online ? "LAN CONNECTED" : "LAN OFFLINE");
}
