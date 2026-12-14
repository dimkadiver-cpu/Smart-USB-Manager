#include "device_policy.hpp"
#include "panel_policy.hpp"
#include "https_identity.hpp"
#include "tls_trial_record.hpp"
#include <cstring>
#include <initializer_list>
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
    assert(c3_setup_button_action(29)==ButtonAction::NONE);
    assert(c3_setup_button_action(30)==ButtonAction::WAKE);
    assert(c3_setup_button_action(2999)==ButtonAction::WAKE);
    assert(c3_setup_button_action(3000)==ButtonAction::NONE);
    assert(c3_setup_button_action(4999)==ButtonAction::NONE);
    assert(c3_setup_button_action(5000)==ButtonAction::SETUP);
    assert(c3_setup_button_action(10000)==ButtonAction::SETUP);
    assert(c3_setup_button_action(14999)==ButtonAction::SETUP);
    assert(c3_setup_button_action(15000)==ButtonAction::RESET_ADMIN);
    DisplayPower p;
    p.activity(1000);
    assert(p.brightness(s,999999)==100);
    assert(p.led_active(s,999999)&&!p.inactive(s,999999));
    s.power_save=true;
    assert(p.brightness(s,60999)==100);
    assert(p.brightness(s,61000)==20);
    assert(p.led_active(s,60999)&&!p.led_active(s,61000)&&p.led_active(s,61000,true));
    s.lcd_dim=0;assert(p.brightness(s,61000)==0);
    s.led_enabled=false;assert(!p.led_active(s,61000,true));s.led_enabled=true;
    p.activity(62000);
    assert(p.brightness(s,62000)==100&&p.led_active(s,62000));
    assert(p.brightness(s,10)==100);
    s.lcd_dim=101;assert(!s.valid());
    s.lcd_dim=20;s.led_brightness=32;assert(!s.valid());
    s.led_brightness=2;s.timeout_seconds=0;assert(!s.valid());
    s.timeout_seconds=3600;s.lcd_normal=80;s.lcd_dim=0;s.led_brightness=31;s.rotated=true;s.led_enabled=false;
    const auto encoded=encode_device(s);
    DeviceSettings decoded;
    assert(encoded&&decode_device(encoded,decoded));
    assert(encode_device(decoded)==encoded);
    assert(!decode_device(encoded|(1ULL<<34),decoded));
    assert(!decode_device(encoded^(1ULL<<40),decoded));
    assert(!decode_device(0,decoded));
    assert(backlight_duty(0)==0&&backlight_duty(50)==128&&backlight_duty(100)==256);
    // Real sampling including boot-held, bounce, hold, release, and missed ticks.
    auto sample_until=[](ButtonDebouncer &b,bool down,uint64_t from,uint64_t to){
        ButtonAction action=ButtonAction::NONE;
        for(uint64_t t=from;t<=to;t+=10){
            auto a=b.sample(down,t);
            if(a!=ButtonAction::NONE){assert(action==ButtonAction::NONE);action=a;}
        }
        return action;
    };
    ButtonDebouncer boot;
    assert(sample_until(boot,true,0,11000)==ButtonAction::NONE);
    assert(sample_until(boot,false,11010,11070)==ButtonAction::NONE);
    assert(sample_until(boot,true,11080,11110)==ButtonAction::NONE);
    assert(sample_until(boot,false,11120,11160)==ButtonAction::WAKE);
    assert(sample_until(boot,false,11170,11200)==ButtonAction::NONE);
    ButtonDebouncer b;
    assert(sample_until(b,false,0,100)==ButtonAction::NONE);
    assert(sample_until(b,true,110,120)==ButtonAction::NONE);
    assert(sample_until(b,false,130,180)==ButtonAction::NONE);
    assert(sample_until(b,true,190,3180)==ButtonAction::NONE);
    assert(sample_until(b,false,3190,3250)==ButtonAction::RETURN_WITHOUT_ARCHIVE);
    assert(sample_until(b,true,3260,13250)==ButtonAction::NONE);
    assert(sample_until(b,false,13260,13320)==ButtonAction::SETUP);
    assert(sample_until(b,true,13330,13390)==ButtonAction::NONE);
    assert(sample_until(b,false,24000,24100)==ButtonAction::NONE);
    PanelFacts f;f.startup=true;assert(panel_mode(f)==PanelMode::STARTUP);
    f.startup=false;f.owner=Owner::USB_HOST;assert(panel_mode(f)==PanelMode::ACQUISITION);
    f.owner=Owner::FIRMWARE;assert(panel_mode(f)==PanelMode::CONSULTATION);
    f.setup=true;assert(panel_mode(f)==PanelMode::SETUP);
    f.busy=true;assert(panel_mode(f)==PanelMode::SWITCHING);
    f.work=PanelWork::ARCHIVE;assert(panel_mode(f)==PanelMode::ARCHIVING);
    f.work=PanelWork::RECOVERY;assert(panel_mode(f)==PanelMode::RECOVERY);
    f.fault=true;assert(panel_mode(f)==PanelMode::ERROR);
    f={};assert(panel_mode(f)==PanelMode::ERROR);
    assert(!strcmp(panel_style(PanelMode::ACQUISITION).title,"USB PRONTA"));
    PanelRect rect{3,5,7,9};assert(panel_rect(rect,true));assert(rect.x==150&&rect.y==66);
    assert(panel_rect(rect,true));assert(rect.x==3&&rect.y==5);
    PanelRect bad{159,0,2,1};assert(!panel_rect(bad,false));
    // All approved titles fit 160x80 with enlarged 20px glyph height.
    for(const auto m:{PanelMode::STARTUP,PanelMode::ACQUISITION,PanelMode::CONSULTATION,
        PanelMode::SWITCHING,PanelMode::ARCHIVING,PanelMode::SETUP,PanelMode::RECOVERY,PanelMode::ERROR}){
        const auto style=panel_style(m);
        assert(5+panel_text_width(strlen(style.heading),2,1)<=113);
        const auto w=panel_text_width(strlen(style.title),3,2);
        assert(w<=156&&panel_center(strlen(style.title),3,2)+w<=160);
        assert(5+panel_text_width(strlen("SD HOST"),1,1)+4+panel_text_width(strlen(style.title),1,1)<=155);
    }
    // C3 SETUP credentials fit the existing 160x80 display. Header and
    // footer remain the standard approved panel; no ninth PanelMode.
    assert(!strcmp(panel_style(PanelMode::SETUP).heading,"CONFIGURAZIONE"));
    const auto setup=panel_style(PanelMode::SETUP);
    assert(setup.r==180&&setup.g==0&&setup.b==255);
    assert(5+panel_text_width(strlen("WIFI AP"),2,1)<76);
    assert(76+panel_text_width(strlen("192.168.4.1"),2,1)<=160);
    assert(5+panel_text_width(strlen("AP 192.168.4.1"),1,1)<76);
    assert(76+panel_text_width(strlen("STA 255.255.255.255"),1,1)<=160);
    assert(!strcmp(panel_style(PanelMode::RECOVERY).heading,"RIPRISTINO"));
    assert(panel_center(15,2,1)+panel_text_width(15,2,1)<=160);
    assert(5+panel_text_width(3,1,1)<22);
    assert(22+panel_text_width(12,3,1)<=160);
    assert(45+5*3<=61);
    assert(52+5<=61);
    assert(panel_text_width(strlen("255.255.255.255"),3,1)==149);
    assert(panel_text_width(strlen("WI-FI ASSENTE"),3,1)<=160);
    assert(!strcmp(panel_address("OFFLINE"),"OFFLINE"));
    assert(!strcmp(panel_address("192.168.4.1"),"192.168.4.1"));
    for(const char *ip:{"1.1.1.1","192.168.4.1","192.168.1.210","255.255.255.255","OFFLINE"}){
        const auto font=panel_ip_font(strlen(ip));
        const auto w=panel_text_width(strlen(ip),font.sx,font.gap);
        assert(w<=150&&font.sy==5&&panel_center(strlen(ip),font.sx,font.gap)+w<=155);
        assert(font.sx==6||panel_text_width(strlen(ip),font.sx+1,1)>150);
    }
    assert(https_host_allowed("turb-01.local","10.20.5.127",true));
    assert(!https_host_allowed("turb-01.local","192.168.4.1",false));
    assert(https_host_allowed("192.168.4.1","192.168.4.1",false));
    assert(!https_host_allowed("turb-01.local.evil.example","10.20.5.127",true));
    assert(!https_host_allowed("10.20.5.126","10.20.5.127",true));
    assert(!https_host_allowed("turb-01.local:443","10.20.5.127",true));
    const char fake[]="-----BEGIN CERTIFICATE-----\nZg==\n-----END CERTIFICATE-----\n";
    uint8_t record[sizeof(fake)+1]{};
    record[0]=tls_staged;memcpy(record+1,fake,sizeof(fake));
    assert(tls_trial_record(record,sizeof(record)));
    record[0]=tls_running;assert(tls_trial_record(record,sizeof(record)));
    record[0]=3;assert(!tls_trial_record(record,sizeof(record)));
    record[0]=tls_staged;assert(!tls_trial_record(record,sizeof(record)-1));
    record[6]=0;assert(!tls_trial_record(record,sizeof(record)));
    std::puts("device policy PASS");
}
