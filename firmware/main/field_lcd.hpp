#pragma once
#include "sdkconfig.h"
#include <cstdint>
#include <cstring>
#include <cstdio>
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "device_policy.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// Candidate standard T-Dongle-S3 LCD pinout: CS4, MOSI3, CLK5, DC2,
// RST1, BL38 (active low). Panel offsets/orientation need physical test.
// No framebuffer or storage access.
namespace smartusb {
class FieldLcd {
public:
    bool init(){
#ifdef CONFIG_SMART_USB_POC_LCD
        gpio_config_t c{};
        c.pin_bit_mask=(1ULL<<1)|(1ULL<<2)|(1ULL<<3)|(1ULL<<4)|(1ULL<<5)|(1ULL<<38);
        c.mode=GPIO_MODE_OUTPUT;
        if(gpio_config(&c)!=ESP_OK)return false;
        gpio_set_level(GPIO_NUM_4,1);gpio_set_level(GPIO_NUM_5,0);
        gpio_set_level(GPIO_NUM_38,1);gpio_set_level(GPIO_NUM_1,0);pause(20);
        gpio_set_level(GPIO_NUM_1,1);pause(120);
        cmd(0x01);pause(150);cmd(0x11);pause(120);
        const uint8_t format=0x05,orientation=0x68;
        cmd(0x3a,&format,1);cmd(0x36,&orientation,1);cmd(0x21);cmd(0x13);cmd(0x29);pause(20);
        ready_=true;header_drawn_=false;last_state_[0]=last_ip_[0]=0;
        fill(0,0,160,80,0);
        gpio_set_level(GPIO_NUM_38,0); // Active-low backlight: keep illuminated after init.
#endif
        return ready_;
    }
    bool init_pwm(){
#ifdef CONFIG_SMART_USB_POC_LCD
        if(!ready_)return false;
        ledc_timer_config_t timer{};
        timer.speed_mode=LEDC_LOW_SPEED_MODE;timer.duty_resolution=LEDC_TIMER_8_BIT;
        timer.timer_num=LEDC_TIMER_0;timer.freq_hz=5000;timer.clk_cfg=LEDC_AUTO_CLK;
        if(ledc_timer_config(&timer)!=ESP_OK)return false;
        ledc_channel_config_t channel{};
        channel.gpio_num=38;channel.speed_mode=LEDC_LOW_SPEED_MODE;channel.channel=LEDC_CHANNEL_0;
        channel.intr_type=LEDC_INTR_DISABLE;channel.timer_sel=LEDC_TIMER_0;
        channel.duty=backlight_duty(100);channel.flags.output_invert=1; // active-low
        if(ledc_channel_config(&channel)!=ESP_OK){
            gpio_reset_pin(GPIO_NUM_38);gpio_set_direction(GPIO_NUM_38,GPIO_MODE_OUTPUT);
            gpio_set_level(GPIO_NUM_38,0);return false;
        }
        pwm_=true;last_brightness_=100;
#endif
        return pwm_;
    }
    bool brightness(uint8_t value){
#ifdef CONFIG_SMART_USB_POC_LCD
        if(!pwm_||value>100)return false;
        if(value==last_brightness_)return true;
        if(ledc_set_duty(LEDC_LOW_SPEED_MODE,LEDC_CHANNEL_0,backlight_duty(value))!=ESP_OK||
           ledc_update_duty(LEDC_LOW_SPEED_MODE,LEDC_CHANNEL_0)!=ESP_OK){
            pwm_=false;gpio_reset_pin(GPIO_NUM_38);gpio_set_direction(GPIO_NUM_38,GPIO_MODE_OUTPUT);
            gpio_set_level(GPIO_NUM_38,0);return false;
        }
        last_brightness_=value;return true;
#else
        (void)value;return false;
#endif
    }
    bool pwm_ready()const{return pwm_;}
    void show(const char *state,const char *ip){
#ifdef CONFIG_SMART_USB_POC_LCD
        if(!ready_)return;
        char next_state[sizeof(last_state_)]{},next_ip[sizeof(last_ip_)]{};
        snprintf(next_state,sizeof(next_state),"%s",state);
        snprintf(next_ip,sizeof(next_ip),"%s",ip);
        // Keep the approved base panel intact; redraw only changed fields.
        if(!header_drawn_){text(4,4,"SMART USB",0xffff);header_drawn_=true;}
        if(strcmp(last_state_,next_state)!=0){
            fill(0,24,160,14,0);
            memcpy(last_state_,next_state,sizeof(last_state_));
            text(4,26,last_state_,0x07ff);
        }
        if(strcmp(last_ip_,next_ip)!=0){
            fill(0,48,160,14,0);
            memcpy(last_ip_,next_ip,sizeof(last_ip_));
            text(4,50,last_ip_,0xffff);
        }
#else
        (void)state;(void)ip;
#endif
    }
private:
    bool ready_=false,pwm_=false;
#ifdef CONFIG_SMART_USB_POC_LCD
    char last_state_[22]{},last_ip_[22]{};
    bool header_drawn_=false;
    uint8_t last_brightness_=100;
    static void pause(unsigned ms){vTaskDelay(pdMS_TO_TICKS(ms));}
    static void send(uint8_t v){
        for(int i=7;i>=0;--i){gpio_set_level(GPIO_NUM_3,(v>>i)&1);gpio_set_level(GPIO_NUM_5,1);gpio_set_level(GPIO_NUM_5,0);}
    }
    static void cmd(uint8_t v,const uint8_t *p=nullptr,unsigned n=0){
        gpio_set_level(GPIO_NUM_4,0);gpio_set_level(GPIO_NUM_2,0);send(v);
        gpio_set_level(GPIO_NUM_2,1);for(unsigned i=0;i<n;++i)send(p[i]);gpio_set_level(GPIO_NUM_4,1);
    }
    static void fill(unsigned x,unsigned y,unsigned w,unsigned h,uint16_t color){
        if(!w||!h||x+w>160||y+h>80)return;
        // Candidate landscape offsets for 80x160 ST7735S mini panel.
        unsigned x0=x+1,x1=x0+w-1,y0=y+26,y1=y0+h-1;
        const uint8_t a[]={static_cast<uint8_t>(x0>>8),static_cast<uint8_t>(x0),static_cast<uint8_t>(x1>>8),static_cast<uint8_t>(x1)};
        const uint8_t b[]={static_cast<uint8_t>(y0>>8),static_cast<uint8_t>(y0),static_cast<uint8_t>(y1>>8),static_cast<uint8_t>(y1)};
        cmd(0x2a,a,4);cmd(0x2b,b,4);cmd(0x2c);
        gpio_set_level(GPIO_NUM_4,0);gpio_set_level(GPIO_NUM_2,1);
        for(unsigned row=0;row<h;row++){
            for(unsigned col=0;col<w;col++){send(color>>8);send(color&255);}
            if(row%8==7)vTaskDelay(1);
        }
        gpio_set_level(GPIO_NUM_4,1);
    }
    static const uint8_t *glyph(char c){
        // Original 3x5 glyphs, each row a 3-bit mask; ASCII digits/uppercase.
        static constexpr uint8_t digits[10][5]={{7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},{7,4,7,1,7},{7,4,7,5,7},{7,1,2,2,2},{7,5,7,5,7},{7,5,7,1,7}};
        static constexpr uint8_t letters[26][5]={{2,5,7,5,5},{6,5,6,5,6},{7,4,4,4,7},{6,5,5,5,6},{7,4,6,4,7},{7,4,6,4,4},{7,4,5,5,7},{5,5,7,5,5},{7,2,2,2,7},{1,1,1,5,7},{5,5,6,5,5},{4,4,4,4,7},{5,7,7,5,5},{5,7,7,7,5},{7,5,5,5,7},{6,5,6,4,4},{7,5,5,7,1},{6,5,6,5,5},{7,4,7,1,7},{7,2,2,2,2},{5,5,5,5,7},{5,5,5,5,2},{5,5,7,7,5},{5,5,2,5,5},{5,5,2,2,2},{7,1,2,4,7}};
        static constexpr uint8_t blank[]={0,0,0,0,0},dot[]={0,0,0,0,2},dash[]={0,0,7,0,0};
        if(c>='0'&&c<='9')return digits[c-'0'];
        if(c>='A'&&c<='Z')return letters[c-'A'];
        return c=='.'?dot:c=='-'?dash:blank;
    }
    static void text(unsigned x,unsigned y,const char *s,uint16_t color){
        for(;*s&&x+6<=160;++s,x+=8){const auto *g=glyph(*s);
            for(unsigned row=0;row<5;++row)for(unsigned col=0;col<3;++col)
                if(g[row]&(4>>col))fill(x+col*2,y+row*2,2,2,color);
        }
    }
#endif
};
}
