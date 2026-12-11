#pragma once
#include "secure_sta_record.hpp"
#include "nvs.h"
#include "nvs_flash.h"
#include "nvs_sec_provider.h"
#include "esp_efuse.h"
#include "esp_efuse_chip.h"
#include "esp_partition.h"

#ifdef CONFIG_NVS_ENCRYPTION
#error "Global NVS encryption forbidden: legacy partition must remain unchanged"
#endif

namespace smartusb {
// The firmware never provisions an eFuse. Only an externally authorized,
// already provisioned and locked HMAC_UP key is accepted. No fallback.
class SecureStaStore {
public:
    esp_err_t open(unsigned key_id){
        if(ready_)return ESP_ERR_INVALID_STATE;
        if(key_id>=static_cast<unsigned>(HMAC_KEY_MAX))return ESP_ERR_INVALID_ARG;
        const auto *partition=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_NVS,"secure_cfg");
        if(!partition||partition->address!=0x612000||partition->size!=0x10000)return ESP_ERR_NOT_FOUND;
        auto block=static_cast<esp_efuse_block_t>(EFUSE_BLK_KEY0+key_id);
        if(esp_efuse_get_key_purpose(block)!=ESP_EFUSE_KEY_PURPOSE_HMAC_UP||
           !esp_efuse_get_key_dis_read(block)||!esp_efuse_get_key_dis_write(block)||
           !esp_efuse_get_keypurpose_dis_write(block))return ESP_ERR_INVALID_STATE;
        nvs_sec_config_hmac_t scheme{};
        scheme.hmac_key_id=static_cast<hmac_key_id_t>(key_id);
        nvs_sec_scheme_t *handle=nullptr;
        auto err=nvs_sec_provider_register_hmac(&scheme,&handle);
        if(err!=ESP_OK)return err;
        nvs_sec_cfg_t keys{};
        // Read/derive only. Never invoke nvs_flash_generate_keys_v2.
        err=nvs_flash_read_security_cfg_v2(handle,&keys);
        if(err==ESP_OK)err=nvs_flash_secure_init_partition("secure_cfg",&keys);
        wipe_secret(&keys,sizeof(keys));
        // Retain provider handle for process lifetime. Its registration may
        // be referenced by IDF; no default NVS re-initialization after this.
        ready_=err==ESP_OK;
        return err;
    }
    bool ready()const{return ready_;}
    esp_err_t load(StaProfile &out)const{
        wipe_secret(&out,sizeof(out));
        if(!ready_)return ESP_ERR_INVALID_STATE;
        nvs_handle_t h;
        auto err=nvs_open_from_partition("secure_cfg","network",NVS_READONLY,&h);
        if(err!=ESP_OK)return err;
        uint8_t record[STA_RECORD_SIZE]{};
        size_t n=sizeof(record);
        err=nvs_get_blob(h,"sta_v1",record,&n);
        nvs_close(h);
        if(err==ESP_OK&&!decode_sta(record,n,out))err=ESP_ERR_INVALID_RESPONSE;
        wipe_secret(record,sizeof(record));
        return err;
    }
    // Caller must confirm authenticated STA reachability before commit.
    // No HTTP caller in foundation; no auto-save on DHCP success.
    esp_err_t save_confirmed(const StaProfile &p,bool authenticated_sta_proof){
        if(!ready_||!authenticated_sta_proof)return ESP_ERR_INVALID_STATE;
        uint8_t record[STA_RECORD_SIZE]{};
        if(!encode_sta(p,record))return ESP_ERR_INVALID_ARG;
        nvs_handle_t h;
        auto err=nvs_open_from_partition("secure_cfg","network",NVS_READWRITE,&h);
        if(err==ESP_OK){
            err=nvs_set_blob(h,"sta_v1",record,sizeof(record));
            if(err==ESP_OK)err=nvs_commit(h);
            nvs_close(h);
        }
        if(err==ESP_OK){
            StaProfile check;
            err=load(check);
            if(err==ESP_OK&&(std::strcmp(check.ssid,p.ssid)||std::strcmp(check.password,p.password)||std::strcmp(check.hostname,p.hostname)))
                err=ESP_ERR_INVALID_RESPONSE;
            wipe_secret(&check,sizeof(check));
        }
        wipe_secret(record,sizeof(record));
        if(err!=ESP_OK)ready_=false;
        return err;
    }
private:
    bool ready_=false;
};
}
