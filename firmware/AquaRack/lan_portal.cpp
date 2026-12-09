#include "lan_portal.h"
#include "lan_portal_page.h"

#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include "esp_random.h"

namespace {

constexpr char storage[] = "aqua-network";
constexpr char configKey[] = "settings-v1";
const IPAddress portalIp(192, 168, 4, 1);
WebServer server(portalIp, 80);
const NetworkConfig *current;
const char *setupReason;
char formToken[17];
uint32_t savedAt;
bool saving;

std::string_view view(const String &text) { return {text.c_str(), text.length()}; }

String escaped(const String &value)
{
    String text(value);
    text.replace("&", "&amp;");
    text.replace("<", "&lt;");
    text.replace(">", "&gt;");
    text.replace("\"", "&quot;");
    return text;
}

bool saveNetwork(const NetworkConfig &config)
{
    Preferences preferences;
    return preferences.begin(storage, false) && preferences.putBytes(configKey, &config, sizeof config) == sizeof config;
}

const char *message(NetworkError error)
{
    switch (error) {
        case NetworkError::Ssid: return "Wi‑Fi 名称须为 1 到 32 字节。中文字符通常占多个字节。";
        case NetworkError::Password: return "请输入 8 至 63 字节的密码、64 位十六进制密钥，或勾选目标网络无密码。";
        case NetworkError::Host: return "请输入部署电脑的 IPv4 或主机名，例如 192.168.1.100。";
        case NetworkError::Port: return "端口须在 1 到 65535 之间，默认 5176。";
        case NetworkError::Key: return "设备密钥须为 24 到 128 个英文字母或数字，与部署电脑的 HYDRO_AQUA_DEVICE_KEY 一致。";
        default: return "";
    }
}

void headers()
{
    server.sendHeader("Cache-Control", "no-store");
    server.sendHeader("Referrer-Policy", "no-referrer");
    server.sendHeader("X-Content-Type-Options", "nosniff");
    server.sendHeader("Content-Security-Policy", "default-src 'none'; style-src 'unsafe-inline'; form-action 'self'; frame-ancestors 'none'; base-uri 'none'");
}

bool setupRequest()
{
    const auto host = server.hostHeader();
    if (server.client().localIP() == portalIp && (host == SETUP_ADDRESS || host == "192.168.4.1:80")) return true;
    server.send(403, "text/plain", "Connect to the rack setup Wi-Fi and open http://192.168.4.1");
    return false;
}

void page(int status = 200, const char *error = nullptr)
{
    String html(setupHead);
    if (saving) {
        html += "<p class=notice>配置已保存。台架即将重启，配网热点会暂时断开。</p>"
                "<p>重新连回目标 Wi‑Fi，再打开原来的台架网页。约 30 秒后如果仍未连接，请从台架屏幕查看配网热点的新密码。</p>";
    } else {
        html += "<p class=notice>";
        html += setupReason;
        html += "</p>";
        if (error) { html += "<p class=\"notice error\" role=alert>"; html += error; html += "</p>"; }
        String form(setupForm);
        form.replace("%TOKEN%", formToken);
        form.replace("%PASSWORD_HINT%", current->ssid[0] ? "同一个网络的密码留空时沿用已保存的密码。" : "开放网络请勾选下方选项。");
        form.replace("%KEY_HINT%", current->key[0] ? "留空沿用已有密钥。更换服务器时可填写新密钥。" : "与部署电脑 .env 中的 HYDRO_AQUA_DEVICE_KEY 一致。");
        form.replace("%PORT%", escaped(error ? server.arg("port") : String(current->port)));
        form.replace("%HOST%", escaped(error ? server.arg("host") : String(current->host)));
        form.replace("%SSID%", escaped(error ? server.arg("ssid") : String(current->ssid)));
        html += form;
    }
    html += "</main></body></html>";
    headers();
    server.send(status, "text/html; charset=utf-8", html);
}

void save()
{
    if (!setupRequest()) return;
    if (server.arg("token") != formToken) { server.send(403, "text/plain", "Reload the setup page."); return; }
    if (saving) { page(); return; }
    const String ssid = server.arg("ssid");
    const String host = server.arg("host");
    const String port = server.arg("port");
    String password = server.arg("password");
    String key = server.arg("key");
    const bool openNetwork = server.arg("open") == "1";
    if (password.isEmpty() && !openNetwork && ssid == current->ssid) password = current->password;
    if ((openNetwork && !password.isEmpty()) || (!openNetwork && password.isEmpty() && ssid != current->ssid)) {
        page(400, message(NetworkError::Password));
        return;
    }
    if (key.isEmpty()) key = current->key;
    NetworkConfig replacement;
    const auto error = makeNetworkConfig(replacement, view(ssid), view(password), view(host), view(port), view(key));
    if (error != NetworkError::None) { page(400, message(error)); return; }
    if (!saveNetwork(replacement)) { page(500, "写入主板闪存失败，原配置仍可使用。请稍后重试。"); return; }
    saving = true;
    savedAt = millis();
    page();
}

}  // namespace

bool readSavedNetwork(NetworkConfig &config)
{
    Preferences preferences;
    NetworkConfig stored;
    if (!preferences.begin(storage, true) || preferences.getBytesLength(configKey) != sizeof stored ||
        preferences.getBytes(configKey, &stored, sizeof stored) != sizeof stored || !validNetworkConfig(stored)) return false;
    config = stored;
    return true;
}

bool openSetupPortal(const NetworkConfig &config, const LanSetupInfo &info)
{
    if (!WiFi.softAPConfig(portalIp, portalIp, IPAddress(255, 255, 255, 0)) ||
        !WiFi.softAP(info.ssid, info.password, 1, false, 2)) {
        WiFi.enableAP(false);
        return false;
    }
    current = &config;
    snprintf(formToken, sizeof formToken, "%08lx%08lx", (unsigned long)esp_random(), (unsigned long)esp_random());
    static bool routesAdded;
    if (!routesAdded) {
        server.on("/", HTTP_GET, [] { if (setupRequest()) page(); });
        server.on("/save", HTTP_POST, save);
        routesAdded = true;
    }
    server.begin();
    Serial.printf("Rack setup Wi-Fi: %s  Password: %s  %s\n", info.ssid, info.password, SETUP_URL);
    return true;
}

void closeSetupPortal()
{
    server.stop();
    WiFi.enableAP(false);
}

void handleSetupPortal(const char *reason)
{
    setupReason = reason;
    server.handleClient();
    if (saving && millis() - savedAt >= 2000) ESP.restart();
}

bool setupSaving() { return saving; }
