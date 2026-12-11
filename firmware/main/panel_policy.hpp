#pragma once
#include <cstdint>
#include <cstddef>
#include "ownership.hpp"

namespace smartusb {
enum class PanelMode { STARTUP, ACQUISITION, CONSULTATION, SWITCHING, ARCHIVING, SETUP, RECOVERY, ERROR };
enum class PanelWork { NONE, ARCHIVE, RECOVERY };
struct PanelFacts {
    Owner owner=Owner::NONE;
    bool fault=false,busy=false,startup=false,setup=false;
    PanelWork work=PanelWork::NONE;
};
inline PanelMode panel_mode(const PanelFacts &f){
    if(f.fault)return PanelMode::ERROR;
    if(f.busy){
        if(f.work==PanelWork::ARCHIVE)return PanelMode::ARCHIVING;
        if(f.work==PanelWork::RECOVERY)return PanelMode::RECOVERY;
        return PanelMode::SWITCHING;
    }
    if(f.startup)return PanelMode::STARTUP;
    if(f.setup)return PanelMode::SETUP;
    if(f.owner==Owner::USB_HOST)return PanelMode::ACQUISITION;
    if(f.owner==Owner::FIRMWARE)return PanelMode::CONSULTATION;
    return PanelMode::ERROR;
}
struct PanelStyle { const char *heading,*title; uint16_t color; uint8_t r,g,b; };
inline PanelStyle panel_style(PanelMode mode){
    switch(mode){
        case PanelMode::STARTUP:return {"AVVIO","AVVIO",0xce9b,32,32,32};
        case PanelMode::ACQUISITION:return {"ACQUISIZIONE","USB PRONTA",0x47d0,0,255,0};
        case PanelMode::CONSULTATION:return {"CONSULTAZIONE","USB IN PAUSA",0x653f,0,0,255};
        case PanelMode::SWITCHING:return {"COMMUTAZIONE","ATTENDERE",0xfe60,255,110,0};
        case PanelMode::ARCHIVING:return {"ARCHIVIAZIONE","ARCHIVIAZIONE",0xfe60,255,110,0};
        case PanelMode::SETUP:return {"CONFIGURAZIONE","SETUP",0xc41f,180,0,255};
        case PanelMode::RECOVERY:return {"RIPRISTINO","RIPRISTINO",0xfe60,255,110,0};
        default:return {"ERRORE","USB NON PRONTA",0xfb8e,255,0,0};
    }
}
struct PanelRect { unsigned x,y,w,h; };
inline bool panel_rect(PanelRect &r,bool rotated){
    if(!r.w||!r.h||r.x>=160||r.y>=80||r.w>160-r.x||r.h>80-r.y)return false;
    if(rotated){r.x=160-r.x-r.w;r.y=80-r.y-r.h;}
    return true;
}
// Fixed display font: uppercase ASCII; unknown glyphs become '?'.
// Do not copy raw UTF-8 bytes onto the display or alter source settings.
inline void panel_brand(const char *s,char (&out)[16]){
    size_t i=0;
    for(;s&&*s&&i<15;++s){
        unsigned char c=static_cast<unsigned char>(*s);
        if((c&0xc0)==0x80)continue;
        if(c>='a'&&c<='z')c=static_cast<unsigned char>(c-32);
        out[i++]=(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c==' '||c=='.'||c=='-'?static_cast<char>(c):'?';
    }
    out[i]=0;
}
}
