#pragma once
#include "sdkconfig.h"
#include <cstdint>
#include <cstring>
#include <cstdio>
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "device_policy.hpp"
#include "panel_policy.hpp"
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
        ready_=true;drawn_=false;rotated_=false;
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
    bool ready()const{return ready_;}
    void rotate(bool rotated){
#ifdef CONFIG_SMART_USB_POC_LCD
        if(!ready_||rotated_==rotated)return;
        rotated_=rotated;invalidate();
#else
        (void)rotated;
#endif
    }
    void show(PanelMode mode,const char *ip,const char *sd,const char *network){
#ifdef CONFIG_SMART_USB_POC_LCD
        if(!ready_)return;
        if(ota_drawn_){ota_drawn_=false;drawn_=false;}
        const auto style=panel_style(mode);
        char next_ip[sizeof(last_ip_)]{},next_sd[sizeof(last_sd_)]{},next_network[sizeof(last_network_)]{};
        snprintf(next_ip,sizeof(next_ip),"%s",panel_address(ip));
        snprintf(next_sd,sizeof(next_sd),"%s",sd);
        snprintf(next_network,sizeof(next_network),"%s",network);
        const bool changed=!drawn_||ap_credentials_||last_mode_!=mode;
        if(changed){
            fill(0,0,160,14,0);
            text(5,2,style.heading,style.color,2,2,1);
        }
        if(changed||strcmp(last_network_,next_network)){
            fill(113,0,47,14,0);
            fill(0,15,160,15,0);
            const bool connected=strcmp(next_network,"OFF")!=0;
            const uint16_t color=connected?0xffff:0xfb8e;
            wifi_icon(142,2,color,connected);
            char label[12]{};
            snprintf(label,sizeof(label),"WIFI %s",next_network);
            text(5,17,label,color,2,2,1);
        }
        if(changed||strcmp(last_ip_,next_ip)){
            fill(0,31,160,30,0);
            const auto font=panel_ip_font(strlen(next_ip));
            text(panel_center(strlen(next_ip),font.sx,font.gap),33,next_ip,
                strcmp(next_ip,"OFFLINE")==0?0xfb8e:0xffff,font.sx,font.sy,font.gap);
        }
        if(changed||strcmp(last_sd_,next_sd)){
            fill(0,61,160,19,0);
            fill(5,61,150,1,0x39e7);
            text(5,66,next_sd,style.color,1,2,1);
            const auto w=panel_text_width(strlen(style.title),1,1);
            text(155-w,66,style.title,style.color,1,2,1);
        }
        memcpy(last_ip_,next_ip,sizeof(last_ip_));
        memcpy(last_sd_,next_sd,sizeof(last_sd_));
        memcpy(last_network_,next_network,sizeof(last_network_));
        last_mode_=mode;drawn_=true;ap_credentials_=false;
#else
        (void)mode;(void)ip;(void)sd;(void)network;
#endif
    }
    // Dedicated 160x80 OTA view. Only the serialized LCD owner calls this.
    // Unknown/non-transfer phases never draw a fabricated percentage.
    void show_ota(const char *phase,int percent,bool warning=false,bool service=false){
#ifdef CONFIG_SMART_USB_POC_LCD
        if(!ready_||!phase||strlen(phase)>=sizeof(last_ota_phase_)||
           panel_text_width(strlen(phase),2,1)>150||percent < -1||percent>100)return;
        constexpr uint16_t blue=0x653f,white=0xffff,amber=0xfe60,red=0xfb8e;
        const bool full=!ota_drawn_||last_ota_service_!=service;
        if(full){
            fill(0,0,160,80,0);
            text(panel_center(13,2,1),2,"AGGIORNAMENTO",blue,2,2,1);
            const char *footer=service?"VEDI INTERFACCIA":"NON SCOLLEGARE";
            text(panel_center(strlen(footer),1,1),67,footer,amber,1,2,1);
        }
        if(full||strcmp(last_ota_phase_,phase)||last_ota_warning_!=warning){
            fill(0,15,160,19,0);
            text(panel_center(strlen(phase),2,1),17,phase,warning?red:white,2,3,1);
            snprintf(last_ota_phase_,sizeof(last_ota_phase_),"%s",phase);
            last_ota_warning_=warning;
        }
        if(full||last_ota_percent_!=percent){
            fill(0,35,160,29,0);
            if(percent>=0){
                char value[6]{};snprintf(value,sizeof(value),"%d%%",percent);
                text(panel_center(strlen(value),3,2),36,value,white,3,4,2);
                fill(5,58,150,5,0x39e7);
                const unsigned width=150u*unsigned(percent)/100u;
                if(width)fill(5,58,width,5,blue);
            }else{
                text(panel_center(12,1,1),43,"USB IN PAUSA",amber,1,2,1);
            }
            last_ota_percent_=percent;
        }
        last_ota_service_=service;ota_drawn_=true;drawn_=false;ap_credentials_=false;
#else
        (void)phase;(void)percent;(void)warning;(void)service;
#endif
    }
    // New initial password: eight digits, rendered in a single large row.
    // Legacy formats remain supported for compatibility.
    bool show_ap_credentials(PanelMode mode,const char *sd,const char *ssid,const char *password,const char *sta_ip,bool reset_admin=false){
#ifdef CONFIG_SMART_USB_POC_LCD
        if(!ready_||!ssid||!password||strlen(ssid)!=15)return false;
        const size_t n=strlen(password);
        if(n!=8&&n!=12&&n!=24)return false;
        constexpr char alphabet[]="ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
        for(size_t i=0;i<n;++i){
            const char ch=password[i];
            if(n==8?(ch<'0'||ch>'9'):n==12?!strchr(alphabet,ch):
                !((ch>='0'&&ch<='9')||(ch>='a'&&ch<='f')))return false;
        }
        const bool dual=sta_ip&&sta_ip[0];
        const char *ip=dual?sta_ip:"192.168.4.1";
        const char *network=dual?"STA":"AP";
        // PSK and SSID are immutable during this boot; cache only public state.
        if(drawn_&&ap_credentials_&&last_mode_==mode&&!strcmp(last_ip_,ip)&&
           !strcmp(last_sd_,sd)&&!strcmp(last_network_,network)&&last_reset_admin_==reset_admin)return true;
        show(mode,ip,sd,network);
        const auto style=panel_style(mode);
        if(reset_admin){
            fill(0,0,113,14,0);
            text(5,2,"RESET ADMIN",0xffff,2,2,1);
        }
        fill(0,15,160,46,0);
        if(dual){
            char label[20]{};
            snprintf(label,sizeof(label),"STA %s",sta_ip);
            text(5,17,"AP 192.168.4.1",0xffff,1,2,1);
            text(76,17,label,0xffff,1,2,1);
        }else{
            text(5,17,"WIFI AP",0xffff,2,2,1);
            text(76,17,"192.168.4.1",0xffff,2,2,1);
        }
        text(panel_center(strlen(ssid),2,1),31,ssid,0xffff,2,2,1);
        if(n==8){
            text(1,47,"PWD",style.color,1,1,1);
            text(panel_center(n,5,2),45,password,0xffff,5,3,2);
        }else if(n==12){
            text(5,47,"PWD",style.color,1,1,1);
            text(22,45,password,0xffff,3,3,1);
        }else{
            text(5,47,"PWD",style.color,1,1,1);
            char first[13]{},second[13]{};
            memcpy(first,password,12);memcpy(second,password+12,12);
            text(22,42,first,0xffff,3,1,1);
            text(22,52,second,0xffff,3,1,1);
            memset(first,0,sizeof(first));memset(second,0,sizeof(second));
        }
        // Force a complete ordinary-state redraw when AP turns off.
        // Never cache any portion of the password in the LCD snapshot.
        ap_credentials_=true;last_reset_admin_=reset_admin;
        return true;
#else
        (void)mode;(void)sd;(void)ssid;(void)password;(void)sta_ip;(void)reset_admin;return false;
#endif
    }
private:
    bool ready_=false,pwm_=false;
#ifdef CONFIG_SMART_USB_POC_LCD
    char last_ip_[22]{},last_sd_[12]{},last_network_[5]{};
    bool drawn_=false,rotated_=false,ap_credentials_=false,last_reset_admin_=false;
    bool ota_drawn_=false,last_ota_warning_=false,last_ota_service_=false;
    char last_ota_phase_[24]{};
    int last_ota_percent_=-2;
    PanelMode last_mode_=PanelMode::ERROR;
    void invalidate(){drawn_=false;ota_drawn_=false;fill(0,0,160,80,0);}
    uint8_t last_brightness_=100;
    static void pause(unsigned ms){vTaskDelay(pdMS_TO_TICKS(ms));}
    static void send(uint8_t v){
        for(int i=7;i>=0;--i){gpio_set_level(GPIO_NUM_3,(v>>i)&1);gpio_set_level(GPIO_NUM_5,1);gpio_set_level(GPIO_NUM_5,0);}
    }
    static void cmd(uint8_t v,const uint8_t *p=nullptr,unsigned n=0){
        gpio_set_level(GPIO_NUM_4,0);gpio_set_level(GPIO_NUM_2,0);send(v);
        gpio_set_level(GPIO_NUM_2,1);for(unsigned i=0;i<n;++i)send(p[i]);gpio_set_level(GPIO_NUM_4,1);
    }
    void fill(unsigned x,unsigned y,unsigned w,unsigned h,uint16_t color){
        PanelRect rect{x,y,w,h};
        if(!panel_rect(rect,rotated_))return;
        x=rect.x;y=rect.y;w=rect.w;h=rect.h;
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
        static constexpr uint8_t blank[]={0,0,0,0,0},dot[]={0,0,0,0,2},dash[]={0,0,7,0,0},question[]={7,1,3,0,2},percent[]={5,1,2,4,5};
        // Exact lowercase letters needed by SmartUSB- and generated hex PSK.
        static constexpr uint8_t lower_a[]={0,6,1,7,7},lower_b[]={4,4,6,5,6},
            lower_c[]={0,0,3,4,3},lower_d[]={1,1,3,5,3},
            lower_e[]={0,2,5,6,3},lower_f[]={3,4,6,4,4},
            lower_m[]={0,0,7,7,5},lower_r[]={0,0,6,4,4},lower_t[]={2,7,2,2,1};
        switch(c){case 'a':return lower_a;case 'b':return lower_b;case 'c':return lower_c;
            case 'd':return lower_d;case 'e':return lower_e;case 'f':return lower_f;
            case 'm':return lower_m;case 'r':return lower_r;case 't':return lower_t;default:break;}
        if(c>='0'&&c<='9')return digits[c-'0'];
        if(c>='A'&&c<='Z')return letters[c-'A'];
        return c=='.'?dot:c=='-'?dash:c=='?'?question:c=='%'?percent:blank;
    }
    void text(unsigned x,unsigned y,const char *s,uint16_t color,unsigned sx,unsigned sy,unsigned gap){
        for(;*s&&x+3*sx<=160;++s,x+=3*sx+gap){const auto *g=glyph(*s);
            // Draw contiguous horizontal runs to reduce controller commands.
            for(unsigned row=0;row<5;++row){
                unsigned col=0;
                while(col<3){
                    if(!(g[row]&(4>>col))){++col;continue;}
                    const unsigned first=col;
                    do{++col;}while(col<3&&(g[row]&(4>>col)));
                    fill(x+first*sx,y+row*sy,(col-first)*sx,sy,color);
                }
            }
        }
    }
    void wifi_icon(unsigned x,unsigned y,uint16_t color,bool connected){
        // 13 x 10 bitmap, mirrored by the same rotation as text.
        constexpr uint16_t rows[10]={0x000,0x1fc,0x603,0x800,0x0f8,0x306,0x000,0x070,0x088,0x020};
        for(unsigned row=0;row<10;++row)
            for(unsigned col=0;col<13;++col)
                if(rows[row]&(1u<<(12-col)))fill(x+col,y+row,1,1,color);
        if(!connected)for(unsigned i=0;i<10;++i)fill(x+i+1,y+i,2,1,color);
    }
#endif
};
}
