#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
namespace smartusb {
// Single versioned record, no struct padding/ABI. This record is sensitive;
// its only persistent adapter is the separately encrypted secure_cfg partition.
struct StaProfile {
    char ssid[33]{};
    char password[64]{};
    char hostname[32]{};
};
inline bool bounded_text(const char *s,size_t cap,size_t minimum){
    size_t i=0;
    for(;i<cap&&s[i];++i){
        const auto c=static_cast<unsigned char>(s[i]);
        if(c<32||c==127)return false;
    }
    return i>=minimum&&i<cap;
}
inline bool valid_sta(const StaProfile &p){
    if(!bounded_text(p.ssid,sizeof(p.ssid),1)||
       !bounded_text(p.password,sizeof(p.password),8)||
       !bounded_text(p.hostname,sizeof(p.hostname),1))return false;
    const size_t n=std::strlen(p.hostname);
    if(p.hostname[0]=='-'||p.hostname[n-1]=='-')return false;
    for(size_t i=0;i<n;++i){
        const char c=p.hostname[i];
        if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'))return false;
    }
    return true;
}
inline void wipe_secret(void *p,size_t n){
    volatile uint8_t *b=static_cast<volatile uint8_t*>(p);
    while(n--)*b++=0;
}
inline constexpr size_t STA_RECORD_SIZE=4+33+64+32;
inline bool encode_sta(const StaProfile &p,uint8_t (&out)[STA_RECORD_SIZE]){
    wipe_secret(out,sizeof(out));
    if(!valid_sta(p))return false;
    out[0]='S';out[1]='U';out[2]='N';out[3]=1;
    std::memcpy(out+4,p.ssid,std::strlen(p.ssid));
    std::memcpy(out+37,p.password,std::strlen(p.password));
    std::memcpy(out+101,p.hostname,std::strlen(p.hostname));
    return true;
}
inline bool decode_sta(const uint8_t *in,size_t n,StaProfile &out){
    wipe_secret(&out,sizeof(out));
    if(!in||n!=STA_RECORD_SIZE||in[0]!='S'||in[1]!='U'||in[2]!='N'||in[3]!=1)return false;
    StaProfile p;
    std::memcpy(p.ssid,in+4,33);
    std::memcpy(p.password,in+37,64);
    std::memcpy(p.hostname,in+101,32);
    const bool valid=valid_sta(p);
    if(valid)out=p;
    wipe_secret(&p,sizeof(p));
    return valid;
}
}
