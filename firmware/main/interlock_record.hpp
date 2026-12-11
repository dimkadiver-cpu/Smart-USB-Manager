#pragma once
#include <cstddef>
#include <cstdint>
#include "maintenance.hpp"

namespace smartusb {
// Versioned non-secret record; explicit bytes avoid ABI/padding dependence.
// This is an interlock, not an authentication or integrity signature.
struct InterlockRecord {
    static constexpr uint32_t hold = 0x534D0101u;
    static constexpr uint32_t released = 0x534D0102u;
    static BootInterlock decode(uint32_t value) {
        if (value == hold) return BootInterlock::HOLD;
        if (value == released) return BootInterlock::RELEASED;
        return BootInterlock::INVALID;
    }
    static bool valid_hold_readback(uint32_t written, uint32_t readback) {
        return written == hold && readback == hold;
    }
};
}
