#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include "secure_sta_record.hpp"

namespace smartusb::c3 {
// Canonical, versioned factory record. No ABI padding or implicit defaults.
// NVS is deliberately not encrypted in c3. No eFuse or secure_cfg access.
constexpr size_t ap_random_bytes=12;
constexpr size_t ap_password_chars=8;
inline constexpr char ap_alphabet[]="0123456789";
constexpr size_t admin_salt_bytes=16, admin_digest_bytes=32;
constexpr uint32_t admin_kdf_rounds=120000; // candidate; measure on target
struct FactoryRecord {
    char ap_password[64]{};
    bool admin_configured=false;
    uint8_t salt[admin_salt_bytes]{};
    uint8_t digest[admin_digest_bytes]{};
};
inline bool nonzero(const uint8_t *p,size_t n){
    uint8_t v=0;for(size_t i=0;i<n;++i)v|=p[i];return v!=0;
}
inline bool valid_ap_password(const char (&p)[64]){
    if(!bounded_text(p,sizeof(p),8))return false;
    for(size_t i=0;p[i];++i)
        if(static_cast<unsigned char>(p[i])>126)return false;
    return true;
}
inline bool valid_factory(const FactoryRecord &r){
    return valid_ap_password(r.ap_password)&&
        (r.admin_configured?(nonzero(r.salt,sizeof(r.salt))&&nonzero(r.digest,sizeof(r.digest))):
          (!nonzero(r.salt,sizeof(r.salt))&&!nonzero(r.digest,sizeof(r.digest))));
}
inline constexpr char hex_digit(unsigned v){return "0123456789abcdef"[v&15];}
inline bool numeric_setup_password(const char (&p)[64]){
    for(size_t i=0;i<ap_password_chars;++i)if(p[i]<'0'||p[i]>'9')return false;
    return p[ap_password_chars]==0;
}
inline bool factory_from_random(const uint8_t (&random)[ap_random_bytes],FactoryRecord &out){
    wipe_secret(&out,sizeof(out));
    if(!nonzero(random,sizeof(random)))return false;
    // Three independent 32-bit candidates. Reject the upper tail instead
    // of introducing modulo bias. Preserve leading zeroes.
    constexpr uint32_t range=100000000u,limit=4200000000u;
    for(size_t j=0;j<ap_random_bytes;j+=4){
        uint32_t v=uint32_t(random[j])|(uint32_t(random[j+1])<<8)|
            (uint32_t(random[j+2])<<16)|(uint32_t(random[j+3])<<24);
        if(v>=limit)continue;
        v%=range;
        for(size_t i=ap_password_chars;i>0;--i){out.ap_password[i-1]=ap_alphabet[v%10];v/=10;}
        return valid_factory(out);
    }
    return false;
}
// Use the last three MAC bytes for a shorter visible name. Not globally
// collision-free; check duplicate SSIDs at deployment.
inline bool ap_ssid(const uint8_t (&mac)[6],char (&out)[22]){
    std::memset(out,0,sizeof(out));
    if(!nonzero(mac,sizeof(mac))||(mac[0]&1))return false;
    constexpr char prefix[]="SmartUSB-";
    std::memcpy(out,prefix,sizeof(prefix)-1);
    for(size_t i=0;i<3;++i){
        out[9+2*i]=hex_digit(mac[3+i]>>4);
        out[10+2*i]=hex_digit(mac[3+i]);
    }
    return true;
}
constexpr size_t factory_size=4+1+64+admin_salt_bytes+admin_digest_bytes;
inline bool encode_factory(const FactoryRecord &r,uint8_t (&out)[factory_size]){
    wipe_secret(out,sizeof(out));
    if(!valid_factory(r))return false;
    out[0]='C';out[1]='3';out[2]='F';out[3]=1;out[4]=r.admin_configured?1:0;
    std::memcpy(out+5,r.ap_password,std::strlen(r.ap_password));
    std::memcpy(out+69,r.salt,sizeof(r.salt));
    std::memcpy(out+85,r.digest,sizeof(r.digest));
    return true;
}
inline bool decode_factory(const uint8_t *p,size_t n,FactoryRecord &out){
    wipe_secret(&out,sizeof(out));
    if(!p||n!=factory_size||p[0]!='C'||p[1]!='3'||p[2]!='F'||p[3]!=1||p[4]>1)return false;
    FactoryRecord tmp;
    tmp.admin_configured=p[4]!=0;
    std::memcpy(tmp.ap_password,p+5,64);
    std::memcpy(tmp.salt,p+69,sizeof(tmp.salt));
    std::memcpy(tmp.digest,p+85,sizeof(tmp.digest));
    uint8_t canonical[factory_size]{};
    const bool good=encode_factory(tmp,canonical)&&std::memcmp(p,canonical,n)==0;
    if(good)out=tmp;
    wipe_secret(canonical,sizeof(canonical));wipe_secret(&tmp,sizeof(tmp));
    return good;
}
// Supplemental v2 fast verifier bound to the exact legacy admin record.
// Keep factory_v1 readable by the previous OTA slot; a stale v2 record
// cannot authenticate after a legacy password change.
constexpr size_t admin_fast_size=4+admin_salt_bytes+2*admin_digest_bytes;
inline bool encode_admin_fast(const FactoryRecord &f,const uint8_t (&digest)[admin_digest_bytes],
                              uint8_t (&out)[admin_fast_size]){
    wipe_secret(out,sizeof(out));
    if(!valid_factory(f)||!f.admin_configured||!nonzero(digest,sizeof(digest)))return false;
    out[0]='C';out[1]='3';out[2]='A';out[3]=2;
    std::memcpy(out+4,f.salt,sizeof(f.salt));
    std::memcpy(out+4+admin_salt_bytes,f.digest,sizeof(f.digest));
    std::memcpy(out+4+admin_salt_bytes+admin_digest_bytes,digest,sizeof(digest));
    return true;
}
inline bool decode_admin_fast(const uint8_t *p,size_t n,const FactoryRecord &f,
                              uint8_t (&out)[admin_digest_bytes]){
    wipe_secret(out,sizeof(out));
    if(!p||n!=admin_fast_size||p[0]!='C'||p[1]!='3'||p[2]!='A'||p[3]!=2||
       !valid_factory(f)||!f.admin_configured||
       std::memcmp(p+4,f.salt,sizeof(f.salt))||
       std::memcmp(p+4+admin_salt_bytes,f.digest,sizeof(f.digest)))return false;
    const auto *digest=p+4+admin_salt_bytes+admin_digest_bytes;
    if(!nonzero(digest,sizeof(out)))return false;
    std::memcpy(out,digest,sizeof(out));return true;
}
// STA c3 uses a separate NVS key and distinct magic from c2.
constexpr size_t sta_size=STA_RECORD_SIZE;
inline bool encode_network(const StaProfile &p,uint8_t (&out)[sta_size]){
    if(!encode_sta(p,out))return false;
    out[0]='C';out[1]='3';out[2]='N';return true;
}
inline bool decode_network(const uint8_t *p,size_t n,StaProfile &out){
    wipe_secret(&out,sizeof(out));
    if(!p||n!=sta_size||p[0]!='C'||p[1]!='3'||p[2]!='N'||p[3]!=1)return false;
    uint8_t tmp[sta_size]{};std::memcpy(tmp,p,n);tmp[0]='S';tmp[1]='U';
    StaProfile v;
    bool ok=decode_sta(tmp,n,v);
    if(ok)ok=encode_network(v,tmp)&&std::memcmp(tmp,p,n)==0;
    if(ok)out=v;
    wipe_secret(tmp,sizeof(tmp));wipe_secret(&v,sizeof(v));return ok;
}
enum class LoadState { ABSENT, VALID, INVALID };
}
