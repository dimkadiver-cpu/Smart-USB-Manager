#pragma once
#include "c3_storage_guard.hpp"
#include "nvs.h"
namespace smartusb::c3 {
// Persist the unsafe window before host detach. A reset during FAT ownership
// must never expose an unresolved work directory to the USB host.
class StorageGuardNvs {
public:
    static StorageGuard read(){
        nvs_handle_t h;
        auto e=nvs_open("c3_maintenance",NVS_READONLY,&h);
        if(e==ESP_ERR_NVS_NOT_FOUND)return StorageGuard::ABSENT;
        if(e!=ESP_OK)return StorageGuard::INVALID;
        uint32_t v=0;e=nvs_get_u32(h,"consult_v1",&v);nvs_close(h);
        if(e==ESP_ERR_NVS_NOT_FOUND)return StorageGuard::ABSENT;
        return e==ESP_OK?decode_storage_guard(v):StorageGuard::INVALID;
    }
    static bool initialize(){return change(StorageGuard::ABSENT,storage_clean,StorageGuard::CLEAN);}
    static bool begin(){return change(StorageGuard::CLEAN,storage_consulting,StorageGuard::CONSULTING);}
    static bool finish(){return change(StorageGuard::CONSULTING,storage_clean,StorageGuard::CLEAN);}
private:
    static bool change(StorageGuard old,uint32_t value,StorageGuard next){
        if(read()!=old)return false;
        nvs_handle_t h;auto e=nvs_open("c3_maintenance",NVS_READWRITE,&h);
        if(e!=ESP_OK)return false;
        e=nvs_set_u32(h,"consult_v1",value);
        if(e==ESP_OK)e=nvs_commit(h);
        nvs_close(h);return e==ESP_OK&&read()==next;
    }
};
}
