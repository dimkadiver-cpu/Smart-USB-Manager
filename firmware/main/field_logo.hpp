#pragma once
#include <cstddef>
#include <cstdint>
namespace smartusb::report_logo {
inline constexpr size_t max_bytes=8192;
inline constexpr size_t max_dimension=256;
// Keep two NVS pages' worth of entries for other configuration/guard writes.
// Conservative admission only: fragmentation, concurrent writes and GC may
// still make nvs_set_blob fail. Never erase unrelated keys or a partition.
inline constexpr size_t reserve_entries=252;
inline bool can_write(size_t available,size_t bytes){
    return bytes&&bytes<=max_bytes&&available>=reserve_entries+(bytes+31)/32+8;
}
// Restrict the stored representation to browser-produced bounded JPEG.
// This is a structural/size check, not a full JPEG decoder.
inline bool valid_jpeg(const uint8_t *p,size_t n){
    if(!p||n<16||n>max_bytes||p[0]!=0xff||p[1]!=0xd8||p[n-2]!=0xff||p[n-1]!=0xd9)return false;
    bool frame=false;size_t i=2;
    while(i+4<=n-2){
        if(p[i++]!=0xff)return false;
        while(i<n-2&&p[i]==0xff)++i;
        if(i+3>n-2)return false;
        const auto marker=p[i++];
        const size_t len=(size_t(p[i])<<8)|p[i+1];
        if(len<2||len>n-2-i)return false;
        if(marker==0xc0||marker==0xc2){
            if(frame||len<8||p[i+2]!=8)return false;
            const size_t height=(size_t(p[i+3])<<8)|p[i+4],width=(size_t(p[i+5])<<8)|p[i+6];
            if(!width||!height||width>max_dimension||height>max_dimension)return false;
            const size_t components=p[i+7];
            if((components!=1&&components!=3)||len!=8+3*components)return false;
            frame=true;
        }else if(marker==0xda){
            return frame&&len>=6&&i+len<n-2;
        }else if(marker==0xd8||marker==0xd9||marker==0x00||(marker>=0xd0&&marker<=0xd7))return false;
        i+=len;
    }
    return false;
}
}
