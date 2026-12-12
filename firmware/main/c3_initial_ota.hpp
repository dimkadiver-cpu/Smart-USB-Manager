#pragma once
#include <cstdint>
#include <cstddef>
namespace smartusb::c3 {
// ESP-IDF 5.5.4 bootloader_utility.c set_actual_ota_seq() initializes
// erased otadata on a no-factory layout BEFORE app_main: seq=1, VALID,
// label=FF, crc over seq, second copy erased. Never interpret any other
// selected/pending/aborted image as a new installation.
inline bool erased_entry(const uint8_t (&entry)[32]){
    for(auto b:entry)if(b!=0xff)return false;
    return true;
}
inline uint32_t read_le32(const uint8_t *p){
    return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);
}
inline bool initial_ota_layout(const uint8_t (&first)[32],const uint8_t (&second)[32],
                               bool native_absent,bool native_valid,uint32_t expected_crc){
    if(!erased_entry(second))return false;
    if(native_absent&&!native_valid)return erased_entry(first);
    if(native_absent||!native_valid||read_le32(first)!=1||
       read_le32(first+24)!=2||read_le32(first+28)!=expected_crc)return false;
    for(size_t i=4;i<24;++i)if(first[i]!=0xff)return false;
    return true;
}
}
