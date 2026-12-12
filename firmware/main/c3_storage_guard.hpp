#pragma once
#include <cstdint>
namespace smartusb::c3 {
enum class StorageGuard { ABSENT, CLEAN, CONSULTING, INVALID };
constexpr uint32_t storage_clean=0x43335301u,storage_consulting=0x43335302u;
inline StorageGuard decode_storage_guard(uint32_t v){
    return v==storage_clean?StorageGuard::CLEAN:v==storage_consulting?StorageGuard::CONSULTING:StorageGuard::INVALID;
}
inline bool storage_boot_allowed(StorageGuard s){return s==StorageGuard::CLEAN;}
}
