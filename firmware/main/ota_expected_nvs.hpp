#pragma once
#include "ota_boot_record.hpp"
#include "interlock_nvs.hpp"

namespace smartusb {
class ExpectedImageNvs {
public:
    static ExpectedState read(ExpectedImage &out){
        out={};
        nvs_handle_t h;
        auto err=nvs_open(maintenance_namespace(),NVS_READONLY,&h);
        if(err==ESP_ERR_NVS_NOT_FOUND)return ExpectedState::ABSENT;
        if(err!=ESP_OK)return ExpectedState::INVALID;
        ExpectedBytes bytes{};size_t len=bytes.size();
        err=nvs_get_blob(h,"expected_v1",bytes.data(),&len);
        nvs_close(h);
        if(err==ESP_ERR_NVS_NOT_FOUND)return ExpectedState::ABSENT;
        return err==ESP_OK&&len==bytes.size()&&decode_expected(bytes,out)?ExpectedState::VALID:ExpectedState::INVALID;
    }
    static bool write_new(const ExpectedImage &expected){
        ExpectedImage old;
        if(!expected.valid()||InterlockNvs::read()!=BootInterlock::HOLD||read(old)!=ExpectedState::ABSENT)return false;
        const auto bytes=encode_expected(expected);
        nvs_handle_t h;
        auto err=nvs_open(maintenance_namespace(),NVS_READWRITE,&h);
        if(err!=ESP_OK)return false;
        err=nvs_set_blob(h,"expected_v1",bytes.data(),bytes.size());
        if(err==ESP_OK)err=nvs_commit(h);
        nvs_close(h);
        return err==ESP_OK&&read(old)==ExpectedState::VALID&&old==expected;
    }
    // Call only after explicit reconciliation in HOLD. Does not release storage.
    static bool erase_matching(const ExpectedImage &expected){
        ExpectedImage old;
        if(InterlockNvs::read()!=BootInterlock::HOLD||read(old)!=ExpectedState::VALID||!(old==expected))return false;
        nvs_handle_t h;
        auto err=nvs_open(maintenance_namespace(),NVS_READWRITE,&h);
        if(err!=ESP_OK)return false;
        err=nvs_erase_key(h,"expected_v1");
        if(err==ESP_OK)err=nvs_commit(h);
        nvs_close(h);
        return err==ESP_OK&&read(old)==ExpectedState::ABSENT;
    }
};
}
