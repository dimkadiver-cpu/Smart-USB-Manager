#pragma once
#include <cstddef>
#include <cstdint>
#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif

namespace smartusb {
// P4.2 contract for the signed 3 MiB app slots. Never selects a boot slot.
constexpr size_t ota_slot_bytes = 0x300000;
constexpr size_t ota_sector_bytes = 4096;
constexpr size_t ota_chunk_bytes = 4096;
constexpr uint64_t ota_idle_ms = 10000;
constexpr uint64_t ota_total_ms = 180000;
constexpr bool valid_ota_size(size_t n) {
    // At least one data sector and one signature sector.
    return n >= 2 * ota_sector_bytes && n <= ota_slot_bytes && n % ota_sector_bytes == 0;
}
inline bool ota_version_prefix(const char *version,size_t capacity,const char *prefix,size_t prefix_len) {
    if (!version || capacity < prefix_len+8) return false;
    for(size_t i=0;i<prefix_len;++i) if(version[i]!=prefix[i]) return false;
    size_t i=prefix_len;
    for(;i<capacity && version[i];++i) {
        const char ch=version[i];
        if(!((ch>='0'&&ch<='9')||(ch>='a'&&ch<='f')))return false;
    }
    return i<capacity && i-prefix_len>=7 && i-prefix_len<=16;
}
inline bool ota_version_contract_for(const char *version,size_t capacity,bool integrated){
    return ota_version_prefix(version,capacity,integrated?"ota-l1-c2-":"ota-l1-c1-",10);
}
inline bool ota_version_c3_foundation(const char *version,size_t capacity){
    return ota_version_prefix(version,capacity,"ota-l1-c3f-",11);
}
inline bool ota_version_c3_integrated(const char *version,size_t capacity){
    return ota_version_prefix(version,capacity,"ota-l1-c3-",10);
}
inline bool ota_version_contract(const char *version,size_t capacity){
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    return ota_version_c3_integrated(version,capacity);
#elif defined(CONFIG_SMART_USB_C3_FOUNDATION)
    return ota_version_c3_foundation(version,capacity);
#elif defined(CONFIG_SMART_USB_OTA_INTEGRATED)
    return ota_version_contract_for(version,capacity,true);
#else
    return ota_version_contract_for(version,capacity,false);
#endif
}
class UploadBudget {
public:
    bool begin(size_t length, uint64_t now) {
        if(active_ || !valid_ota_size(length)) return false;
        length_=length;received_=0;started_=last_=now;active_=true;
        return true;
    }
    bool alive(uint64_t now) const {
        return active_ && now>=last_ && now>=started_ &&
            now-last_<ota_idle_ms && now-started_<ota_total_ms;
    }
    bool accepts(size_t n,uint64_t now) const {
        return alive(now)&&n>0&&n<=ota_chunk_bytes&&n<=length_-received_;
    }
    bool record(size_t n,uint64_t now) {
        if(!accepts(n,now)){reset();return false;}
        received_+=n;last_=now;return true;
    }
    bool complete(uint64_t now) const {return alive(now)&&received_==length_;}
    size_t length() const{return length_;}
    size_t received() const{return received_;}
    bool active() const{return active_;}
    void reset(){active_=false;length_=received_=0;started_=last_=0;}
private:
    size_t length_=0,received_=0;
    uint64_t started_=0,last_=0;
    bool active_=false;
};
}
