#pragma once
#include "c3_backup_policy.hpp"
#include "nvs.h"
namespace smartusb::c3 {
enum class ReceiptState { ABSENT, VALID, INVALID };
class ReceiptNvs {
public:
    static ReceiptState read(BackupReceipt &out){
        out={};nvs_handle_t h;
        auto e=nvs_open("c3_config",NVS_READONLY,&h);
        if(e==ESP_ERR_NVS_NOT_FOUND)return ReceiptState::ABSENT;
        if(e!=ESP_OK)return ReceiptState::INVALID;
        uint64_t word=0;e=nvs_get_u64(h,"backup_last_v1",&word);nvs_close(h);
        if(e==ESP_ERR_NVS_NOT_FOUND||(e==ESP_OK&&!word))return ReceiptState::ABSENT;
        return e==ESP_OK&&decode_receipt(word,out)?ReceiptState::VALID:ReceiptState::INVALID;
    }
    static bool save(BackupReceipt r){const auto word=encode_receipt(r);return word&&write(word);}
    static bool invalidate(){return write(0);}
private:
    static bool write(uint64_t word){
        nvs_handle_t h;auto e=nvs_open("c3_config",NVS_READWRITE,&h);
        if(e!=ESP_OK)return false;
        e=nvs_set_u64(h,"backup_last_v1",word);
        if(e==ESP_OK)e=nvs_commit(h);
        nvs_close(h);
        if(e!=ESP_OK)return false;
        BackupReceipt check;auto s=read(check);
        return word?s==ReceiptState::VALID&&encode_receipt(check)==word:s==ReceiptState::ABSENT;
    }
};
}
