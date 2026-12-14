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
// Explicit fixed-width NVS record. Reserved bits and future versions fail closed.
inline uint64_t encode_device(const DeviceSettings &s) {
    if(!s.valid())return 0;
    return (uint64_t(0x534401)<<40) | uint64_t(s.lcd_normal) |
           (uint64_t(s.lcd_dim)<<7) | (uint64_t(s.led_brightness)<<14) |
           (uint64_t(s.timeout_seconds)<<19) | (uint64_t(s.power_save)<<31) |
           (uint64_t(s.led_enabled)<<32) | (uint64_t(s.rotated)<<33);
}
inline bool decode_device(uint64_t word, DeviceSettings &out) {
    if((word>>40)!=0x534401 || ((word>>34)&0x3f))return false;
    DeviceSettings s;
    s.lcd_normal=word&0x7f; s.lcd_dim=(word>>7)&0x7f;
    s.led_brightness=(word>>14)&0x1f; s.timeout_seconds=(word>>19)&0xfff;
    s.power_save=(word>>31)&1; s.led_enabled=(word>>32)&1;
    s.rotated=(word>>33)&1;
    if(!s.valid())return false;
    out=s;return true;
}
inline uint32_t backlight_duty(uint8_t percent) {
    return (uint32_t(percent>100?100:percent)*256+50)/100;
}
enum class ButtonAction { NONE, WAKE, RETURN_WITHOUT_ARCHIVE, SETUP, RESET_ADMIN };
inline ButtonAction button_action(uint32_t duration_ms) {
    // Measured only on release after debounce; never dispatch while held.
    if (duration_ms < 30) return ButtonAction::NONE;
    if (duration_ms < 3000) return ButtonAction::WAKE;
    if (duration_ms < 10000) return ButtonAction::RETURN_WITHOUT_ARCHIVE;
    return ButtonAction::SETUP;
}
inline ButtonAction c3_setup_button_action(uint32_t duration_ms){
    if(duration_ms<30)return ButtonAction::NONE;
    if(duration_ms<3000)return ButtonAction::WAKE;
    if(duration_ms<5000)return ButtonAction::NONE;
    if(duration_ms<15000)return ButtonAction::SETUP;
    return ButtonAction::RESET_ADMIN;
}
// Sample in a dedicated periodic context. Ignore boot-held and noisy presses;
// a scheduling gap must not turn a short press into a destructive action.
class ButtonDebouncer {
public:
    explicit ButtonDebouncer(bool setup_only=false):setup_only_(setup_only){}
    ButtonAction sample(bool down,uint64_t now) {
        if(!initialized_||now<last_sample_||now-last_sample_>100){
            initialized_=true;armed_=false;stable_down_=down;raw_down_=down;
            raw_since_=last_sample_=now;press_since_=0;
            return ButtonAction::NONE;
        }
        last_sample_=now;
        if(raw_down_!=down){raw_down_=down;raw_since_=now;}
        if(now-raw_since_<30)return ButtonAction::NONE;
        if(!armed_){
            if(!raw_down_){armed_=true;stable_down_=false;}
            return ButtonAction::NONE;
        }
        if(raw_down_==stable_down_)return ButtonAction::NONE;
        stable_down_=raw_down_;
        if(stable_down_){press_since_=raw_since_;return ButtonAction::NONE;}
        const uint64_t duration=raw_since_>=press_since_?raw_since_-press_since_:0;
        const auto ms=duration>UINT32_MAX?UINT32_MAX:static_cast<uint32_t>(duration);
        return setup_only_?c3_setup_button_action(ms):button_action(ms);
    }
private:
    bool setup_only_=false;
    bool initialized_=false,armed_=false,stable_down_=false,raw_down_=false;
    uint64_t last_sample_=0,raw_since_=0,press_since_=0;
};
class DisplayPower {
public:
    void activity(uint64_t now_ms) { last_activity_=now_ms; }
    bool inactive(const DeviceSettings &s, uint64_t now_ms) const {
        return s.valid() && s.power_save && now_ms >= last_activity_ &&
               now_ms-last_activity_ >= uint64_t(s.timeout_seconds)*1000;
    }
    uint8_t brightness(const DeviceSettings &s, uint64_t now_ms) const {
        if (!s.valid()) return 100;
        return inactive(s,now_ms) ? s.lcd_dim : s.lcd_normal;
    }
    bool led_active(const DeviceSettings &s, uint64_t now_ms, bool force=false) const {
        return s.led_enabled && (force || !inactive(s,now_ms));
    }
private:
    uint64_t last_activity_=0;
};
}
