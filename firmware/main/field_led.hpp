#pragma once
#include <cstdint>
#include "sdkconfig.h"
#include "driver/gpio.h"
#include "esp_log.h"

// Standard board only: LILYGO APA102 BGR, GPIO40 DIN, GPIO39 CLK.
// Synchronous short diagnostic update. Not part of storage state machine.
namespace smartusb {
class FieldLed {
public:
    bool init(){
#ifdef CONFIG_SMART_USB_POC_LED
        gpio_config_t c{};
        c.pin_bit_mask=(1ULL<<40)|(1ULL<<39);
        c.mode=GPIO_MODE_OUTPUT;
        c.pull_up_en=GPIO_PULLUP_DISABLE;
        c.pull_down_en=GPIO_PULLDOWN_DISABLE;
        c.intr_type=GPIO_INTR_DISABLE;
        ready_=gpio_config(&c)==ESP_OK;
        if(!ready_)ESP_LOGW("field_led","GPIO init failed");
        sent_=false;
        if(ready_)gpio_set_level(GPIO_NUM_39,0);
#endif
        return ready_;
    }
    void configure(bool enabled,uint8_t brightness){
        if(brightness>31)return;
        enabled_=enabled;brightness_=brightness;
    }
    void color(uint8_t r,uint8_t g,uint8_t b){
#ifdef CONFIG_SMART_USB_POC_LED
        if(!ready_)return;
        if(!enabled_||brightness_==0)r=g=b=0;
        if(sent_&&r==last_r_&&g==last_g_&&b==last_b_&&brightness_==last_brightness_)return;
        for(int i=0;i<4;i++)send(0);
        send(static_cast<uint8_t>(0xe0|brightness_));
        send(b);send(g);send(r);
        for(int i=0;i<4;i++)send(0xff);
        last_r_=r;last_g_=g;last_b_=b;last_brightness_=brightness_;sent_=true;
#else
        (void)r;(void)g;(void)b;
#endif
    }
    bool ready()const{return ready_;}
private:
    bool ready_=false;
    bool enabled_=true;
    uint8_t brightness_=2;
#ifdef CONFIG_SMART_USB_POC_LED
    bool sent_=false;
    uint8_t last_r_=0,last_g_=0,last_b_=0,last_brightness_=0;
    static void send(uint8_t v){
        for(int bit=7;bit>=0;--bit){
            gpio_set_level(GPIO_NUM_40,(v>>bit)&1);
            gpio_set_level(GPIO_NUM_39,1);
            gpio_set_level(GPIO_NUM_39,0);
        }
    }
#endif
};
}
