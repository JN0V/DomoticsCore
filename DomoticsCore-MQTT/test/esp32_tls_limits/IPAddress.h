#pragma once

// Fake of the Arduino core's IPAddress, for esp32_fakes.h's suites: an IPv4
// address, and fromString() as cores 3 and later read a literal (four dotted
// numbers, each up to 255; "127.1" is not one).

#include <cstdint>
#include <cstdio>
#include <string>

class IPAddress {
public:
    IPAddress() = default;
    explicit IPAddress(uint32_t networkOrder) : addr_(networkOrder) {}

    bool fromString(const char* s) {
        uint32_t bytes[4] = {0, 0, 0, 0};
        int part = 0;
        int digits = 0;
        for (; *s; ++s) {
            if (*s >= '0' && *s <= '9') {
                bytes[part] = bytes[part] * 10 + static_cast<uint32_t>(*s - '0');
                if (bytes[part] > 255) return false;
                ++digits;
            } else if (*s == '.' && digits > 0 && part < 3) {
                ++part;
                digits = 0;
            } else {
                return false;
            }
        }
        if (part != 3 || digits == 0) return false;
        addr_ = bytes[0] | (bytes[1] << 8) | (bytes[2] << 16) | (bytes[3] << 24);
        return true;
    }

    std::string toString() const {
        char buf[16];
        snprintf(buf, sizeof(buf), "%u.%u.%u.%u", addr_ & 0xff, (addr_ >> 8) & 0xff,
                 (addr_ >> 16) & 0xff, (addr_ >> 24) & 0xff);
        return buf;
    }

private:
    uint32_t addr_ = 0;  // network order, as lwIP's
};
