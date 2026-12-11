#include "device_policy.hpp"
#include <cassert>
#include <cstdio>
using namespace smartusb;
int main(){
    DeviceSettings s;
    assert(s.valid());
    assert(button_action(29)==ButtonAction::NONE);
    assert(button_action(30)==ButtonAction::WAKE);
    assert(button_action(2999)==ButtonAction::WAKE);
    assert(button_action(3000)==ButtonAction::RETURN_WITHOUT_ARCHIVE);
    assert(button_action(9999)==ButtonAction::RETURN_WITHOUT_ARCHIVE);
    assert(button_action(10000)==ButtonAction::SETUP);
    DisplayPower p;
    p.activity(1000);
    assert(p.brightness(s,999999)==100);
    s.power_save=true;
    assert(p.brightness(s,60999)==100);
    assert(p.brightness(s,61000)==20);
    p.activity(62000);
    assert(p.brightness(s,62000)==100);
    assert(p.brightness(s,10)==100);
    s.lcd_dim=101;assert(!s.valid());
    s.lcd_dim=20;s.led_brightness=32;assert(!s.valid());
    s.led_brightness=2;s.timeout_seconds=0;assert(!s.valid());
    std::puts("device policy PASS");
}
