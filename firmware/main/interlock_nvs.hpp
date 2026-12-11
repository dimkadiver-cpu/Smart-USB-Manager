#pragma once
#include "interlock_record.hpp"
#include "runtime_profile.hpp"
#include "nvs.h"

namespace smartusb {
// No erase, no default-to-released, no secret data. Only used in isolated
// OTA foundation profile. No release writer is exposed in this increment.
class InterlockNvs {
public:
    static BootInterlock read() {
        nvs_handle_t handle;
        auto err=nvs_open(maintenance_namespace(),NVS_READONLY,&handle);
        if(err==ESP_ERR_NVS_NOT_FOUND)return BootInterlock::ABSENT;
        if(err!=ESP_OK)return BootInterlock::INVALID;
        uint32_t value=0;
        err=nvs_get_u32(handle,"hold_v1",&value);
        nvs_close(handle);
        if(err==ESP_ERR_NVS_NOT_FOUND)return BootInterlock::ABSENT;
        return err==ESP_OK?InterlockRecord::decode(value):BootInterlock::INVALID;
    }
    static bool initialize_hold() {
        return transition(BootInterlock::ABSENT,InterlockRecord::hold,BootInterlock::HOLD);
    }
#ifdef SMARTUSB_STORAGE_COORDINATOR
    // Only the serialized integrated coordinator may call these, after
    // native boot/expected-record and physical ownership checks.
    static bool enter_hold_from_released(){
        return transition(BootInterlock::RELEASED,InterlockRecord::hold,BootInterlock::HOLD);
    }
    static bool release_from_hold(){
        return transition(BootInterlock::HOLD,InterlockRecord::released,BootInterlock::RELEASED);
    }
#endif
private:
    static bool transition(BootInterlock from,uint32_t value,BootInterlock to){
        if(read()!=from)return false;
        nvs_handle_t handle;
        auto err=nvs_open(maintenance_namespace(),NVS_READWRITE,&handle);
        if(err!=ESP_OK)return false;
        err=nvs_set_u32(handle,"hold_v1",value);
        if(err==ESP_OK)err=nvs_commit(handle);
        nvs_close(handle);
        return err==ESP_OK&&read()==to;
    }
};
}
