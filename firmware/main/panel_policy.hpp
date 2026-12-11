#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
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
        case PanelMode::STARTUP:return {"AVVIO","INIZIALIZZA",0xce9b,32,32,32};
        case PanelMode::ACQUISITION:return {"ACQUISIZIONE","USB PRONTA",0x47d0,0,255,0};
        case PanelMode::CONSULTATION:return {"CONSULTAZIONE","USB IN PAUSA",0x653f,0,0,255};
        case PanelMode::SWITCHING:return {"COMMUTAZIONE","ATTENDERE",0xfe60,255,110,0};
        case PanelMode::ARCHIVING:return {"ARCHIVIAZIONE","IN CORSO",0xfe60,255,110,0};
        case PanelMode::SETUP:return {"CONFIGURAZIONE","SETUP",0xc41f,180,0,255};
        case PanelMode::RECOVERY:return {"RIPRISTINO","USB BLOCCATA",0xfe60,255,110,0};
        default:return {"ERRORE","USB NON PRONTA",0xfb8e,255,0,0};
    }
}
struct PanelRect { unsigned x,y,w,h; };
inline bool panel_rect(PanelRect &r,bool rotated){
    if(!r.w||!r.h||r.x>=160||r.y>=80||r.w>160-r.x||r.h>80-r.y)return false;
    if(rotated){r.x=160-r.x-r.w;r.y=80-r.y-r.h;}
    return true;
}
// Exact glyph bounds: 3 columns, 5 rows, explicit horizontal gap.
inline unsigned panel_text_width(size_t n,unsigned sx,unsigned gap){
    return n?static_cast<unsigned>(n)*(3*sx+gap)-gap:0;
}
inline unsigned panel_center(size_t n,unsigned sx,unsigned gap){
    const auto w=panel_text_width(n,sx,gap);
    return w<=160?(160-w)/2:0;
}
struct PanelIpFont { unsigned sx,sy,gap; };
inline PanelIpFont panel_ip_font(size_t n){
    // Fill the central 150x28 safe area with the largest integer glyph scale.
    for(unsigned sx=6;sx>1;--sx){
        if(panel_text_width(n,sx,1)<=150)return {sx,5,1};
    }
    return {1,5,1};
}
inline const char *panel_address(const char *ip){
    return !ip||!ip[0]||!std::strcmp(ip,"OFFLINE")?"OFFLINE":ip;
}
}
