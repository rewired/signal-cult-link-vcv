#pragma once
#include <cstdint>
#include <string>
#include <vector>

struct NetworkInterface {
    std::string address;
    std::string mask;
    std::string name;
    bool loopback = false;
};

// Strict IPv4 parsing (dotted quad, no leading zeros, no trailing junk). Returns host byte order.
inline bool parseIpv4(const std::string& text, uint32_t& outHostOrder) {
    if (text.empty() || text.size() > 15)
        return false;
    uint32_t result = 0;
    size_t pos = 0;
    for (int part = 0; part < 4; ++part) {
        if (pos >= text.size() || text[pos] < '0' || text[pos] > '9')
            return false;
        if (text[pos] == '0' && pos + 1 < text.size() && text[pos + 1] != '.')
            return false;
        unsigned val = 0;
        int digits = 0;
        while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9') {
            val = val * 10 + unsigned(text[pos++] - '0');
            if (++digits > 3 || val > 255)
                return false;
        }
        result = (result << 8) | val;
        if (part < 3) {
            if (pos >= text.size() || text[pos] != '.')
                return false;
            ++pos;
        }
    }
    if (pos != text.size())
        return false;
    outHostOrder = result;
    return true;
}

inline bool isLoopbackIpv4(uint32_t ip) {
    return (ip & 0xff000000u) == 0x7f000000u; // 127.0.0.0/8
}

// Allows 127.0.0.1, RFC1918 (10/8, 172.16/12, 192.168/16), and link-local (169.254/16).
// Rejects 0.0.0.0, multicast, broadcast, and public routable internet addresses.
inline bool isPrivateOrLoopbackIpv4(uint32_t ip) {
    if (ip == 0x7f000001u)
        return true;
    if ((ip & 0xff000000u) == 0x0a000000u) // 10.0.0.0/8
        return true;
    if ((ip & 0xfff00000u) == 0xac100000u) // 172.16.0.0/12
        return true;
    if ((ip & 0xffff0000u) == 0xc0a80000u) // 192.168.0.0/16
        return true;
    if ((ip & 0xffff0000u) == 0xa9fe0000u) // 169.254.0.0/16
        return true;
    return false;
}

inline bool sameSubnetIpv4(uint32_t a, uint32_t b, uint32_t mask) {
    return (a & mask) == (b & mask);
}

// Enumerates Localhost (127.0.0.1) followed by active private IPv4 LAN adapters.
std::vector<NetworkInterface> listAllowedInterfaces();

// Resolves subnet mask for a configured bindAddress (defaults to 255.0.0.0 for loopback or 255.255.255.0).
uint32_t subnetMaskForBindAddress(const std::string& bindAddress);
