#include "network_config.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {

using std::string_view;

bool alphaNumeric(unsigned char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

bool validHost(string_view host)
{
    if (host.empty() || host.size() > 253) return false;
    size_t label = 0;
    char previous = 0;
    for (char c : host) {
        if (c == '.') {
            if (!label || previous == '-') return false;
            label = 0;
        } else {
            if (++label > 63 || (!alphaNumeric(c) && c != '-') || (label == 1 && c == '-')) return false;
        }
        previous = c;
    }
    if (!label || previous == '-') return false;
    if (!std::all_of(host.begin(), host.end(), [](char c) { return (c >= '0' && c <= '9') || c == '.'; })) {
        return true;
    }
    // Reject mistyped IPv4 literals instead of saving them as hostnames.
    unsigned octets = 0;
    while (!host.empty()) {
        const auto dot = host.find('.');
        const auto digits = host.substr(0, dot);
        if (digits.size() > 3 || (digits.size() > 1 && digits.front() == '0')) return false;
        unsigned value = 0;
        for (char c : digits) value = value * 10 + (c - '0');
        if (value > 255) return false;
        ++octets;
        if (dot == string_view::npos) break;
        host.remove_prefix(dot + 1);
    }
    return octets == 4;
}

template <size_t N>
string_view bounded(const char (&value)[N])
{
    const auto end = std::find(value, value + N, '\0');
    return string_view(value, end - value);
}

template <size_t N>
void copy(char (&target)[N], string_view source)
{
    if (!source.empty()) std::memcpy(target, source.data(), source.size());
}

}  // namespace

NetworkError makeNetworkConfig(NetworkConfig &config, std::string_view ssid, std::string_view password,
                               std::string_view host, std::string_view port, std::string_view key)
{
    if (ssid.empty() || ssid.size() > 32 || std::any_of(ssid.begin(), ssid.end(),
        [](unsigned char c) { return c < 32 || c == 127; })) return NetworkError::Ssid;
    if ((!password.empty() && password.size() < 8) || password.size() > 64 ||
        std::any_of(password.begin(), password.end(), [](unsigned char c) { return c < 32 || c == 127; }) ||
        (password.size() == 64 && !std::all_of(password.begin(), password.end(), [](unsigned char c) {
            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        }))) return NetworkError::Password;
    if (!validHost(host)) return NetworkError::Host;
    if (port.empty() || port.size() > 5) return NetworkError::Port;
    unsigned portNumber = 0;
    for (char c : port) {
        if (c < '0' || c > '9') return NetworkError::Port;
        portNumber = portNumber * 10 + (c - '0');
    }
    if (portNumber == 0 || portNumber > UINT16_MAX) return NetworkError::Port;
    if (key.size() < 24 || key.size() > 128 || !std::all_of(key.begin(), key.end(), alphaNumeric)) {
        return NetworkError::Key;
    }
    NetworkConfig parsed{};
    parsed.port = static_cast<uint16_t>(portNumber);
    copy(parsed.ssid, ssid);
    copy(parsed.password, password);
    copy(parsed.host, host);
    copy(parsed.key, key);
    config = parsed;
    return NetworkError::None;
}

bool validNetworkConfig(const NetworkConfig &config)
{
    char port[6];
    std::snprintf(port, sizeof port, "%u", static_cast<unsigned>(config.port));
    NetworkConfig checked;
    return makeNetworkConfig(checked, bounded(config.ssid), bounded(config.password), bounded(config.host),
                             port, bounded(config.key)) == NetworkError::None;
}

bool importNetworkConfig(NetworkConfig &config, std::string_view ssid, std::string_view password,
                         std::string_view url, std::string_view key)
{
    constexpr std::string_view scheme = "http://";
    constexpr std::string_view path = RACK_DEVICE_PATH;
    if (url.size() <= scheme.size() + path.size() || url.substr(0, scheme.size()) != scheme ||
        url.substr(url.size() - path.size()) != path) return false;
    const auto authority = url.substr(scheme.size(), url.size() - scheme.size() - path.size());
    const auto colon = authority.find(':');
    const auto port = colon == std::string_view::npos ? std::string_view("80") : authority.substr(colon + 1);
    return makeNetworkConfig(config, ssid, password, authority.substr(0, colon), port, key) == NetworkError::None;
}
