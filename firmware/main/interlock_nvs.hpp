#pragma once
#include "interlock_record.hpp"
#include "nvs.h"

namespace smartusb {
// No erase, no default-to-released, no secret data. Only used in isolated
// OTA foundation profile. No release writer is exposed in this increment.
class InterlockNvs {
public:
    static BootInterlock read() {
        nvs_handle_t handle;
        auto err=nvs_open("maintenance",NVS_READONLY,&handle);
        if(err==ESP_ERR_NVS_NOT_FOUND)return BootInterlock::ABSENT;
        if(err!=ESP_OK)return BootInterlock::INVALID;
        uint32_t value=0;
        err=nvs_get_u32(handle,"hold_v1",&value);
        nvs_close(handle);
        if(err==ESP_ERR_NVS_NOT_FOUND)return BootInterlock::ABSENT;
        return err==ESP_OK?InterlockRecord::decode(value):BootInterlock::INVALID;
    }
    static bool initialize_hold() {
        // Only bootstrap an absent record. Never silently repair corruption,
        // overwrite RELEASED, or modify an established state.
        if(read()!=BootInterlock::ABSENT)return false;
        nvs_handle_t handle;
        auto err=nvs_open("maintenance",NVS_READWRITE,&handle);
        if(err!=ESP_OK)return false;
        err=nvs_set_u32(handle,"hold_v1",InterlockRecord::hold);
        if(err==ESP_OK)err=nvs_commit(handle);
        nvs_close(handle);
        return err==ESP_OK&&read()==BootInterlock::HOLD;
    }
};
}
