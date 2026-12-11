#pragma once
#include <cstdint>

namespace smartusb {
// Device policy independent of GPIO, storage, network and HTTP.
// Values are candidate defaults, not measured energy savings.
struct DeviceSettings {
    uint8_t lcd_normal = 100;
    uint8_t lcd_dim = 20;
    uint8_t led_brightness = 2;  // APA102 0..31, existing default
    uint16_t timeout_seconds = 60;
    bool power_save = false;
    bool led_enabled = true;
    bool rotated = false;
    bool valid() const {
        return lcd_normal >= 1 && lcd_normal <= 100 &&
               lcd_dim <= lcd_normal && led_brightness <= 31 &&
               timeout_seconds >= 1 && timeout_seconds <= 3600;
    }
};
enum class ButtonAction { NONE, WAKE, RETURN_WITHOUT_ARCHIVE, SETUP };
inline ButtonAction button_action(uint32_t duration_ms) {
    // Measured only on release after debounce; never dispatch while held.
    if (duration_ms < 30) return ButtonAction::NONE;
    if (duration_ms < 3000) return ButtonAction::WAKE;
    if (duration_ms < 10000) return ButtonAction::RETURN_WITHOUT_ARCHIVE;
    return ButtonAction::SETUP;
}
class DisplayPower {
public:
    void activity(uint64_t now_ms) { last_activity_=now_ms; }
    uint8_t brightness(const DeviceSettings &s, uint64_t now_ms) const {
        if (!s.valid()) return 100;
        if (!s.power_save || now_ms < last_activity_) return s.lcd_normal;
        return now_ms-last_activity_ >= uint64_t(s.timeout_seconds)*1000 ?
               s.lcd_dim : s.lcd_normal;
    }
private:
    uint64_t last_activity_=0;
};
}
