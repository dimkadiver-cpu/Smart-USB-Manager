#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace smartusb {
// Addresses are in network byte order. No socket or ESP-IDF dependency.
inline bool admin_ap_address(const uint8_t *local, size_t length,
                             const uint8_t *ap) {
    if (!local || !ap || !(ap[0] | ap[1] | ap[2] | ap[3])) return false;
    if (length == 4) return std::memcmp(local, ap, 4) == 0;
    if (length != 16) return false;
    constexpr uint8_t mapped[12] = {0,0,0,0,0,0,0,0,0,0,0xff,0xff};
    return std::memcmp(local, mapped, 12) == 0 &&
           std::memcmp(local + 12, ap, 4) == 0;
}
inline bool admin_password(const char *actual, size_t length, const char *expected) {
    if (!actual || !expected || length > 63) return false;
    const size_t n = std::strlen(expected);
    if (n < 8 || n > 63 || length != n) return false;
    unsigned mismatch = 0;
    for (size_t i = 0; i < n; ++i)
        mismatch |= static_cast<unsigned char>(actual[i]) ^
                    static_cast<unsigned char>(expected[i]);
    return mismatch == 0;
}
}
