#pragma once
#include "c3_config_record.hpp"
#include "nvs.h"

namespace smartusb::c3 {
// Only default NVS namespace c3_config. Never initialize/erase a partition,
// read c2 credentials, generate entropy, or call any eFuse API here.
// All calls must run in a single serialized coordinator.
class ConfigStore {
public:
    LoadState factory(FactoryRecord &out)const{
        wipe_secret(&out,sizeof(out));
        uint8_t raw[factory_size]{};
        auto s=read("factory_v1",raw);
        if(s==LoadState::VALID&&!decode_factory(raw,sizeof(raw),out))s=LoadState::INVALID;
        wipe_secret(raw,sizeof(raw));return s;
    }
    LoadState network(StaProfile &out)const{
        wipe_secret(&out,sizeof(out));
        uint8_t raw[sta_size]{};
        auto s=read("network_v1",raw);
        if(s==LoadState::VALID&&!decode_network(raw,sizeof(raw),out))s=LoadState::INVALID;
        wipe_secret(raw,sizeof(raw));return s;
    }
    bool initialize_factory(const FactoryRecord &candidate){
        FactoryRecord old;StaProfile net;
        const bool absent=factory(old)==LoadState::ABSENT&&network(net)==LoadState::ABSENT;
        wipe_secret(&old,sizeof(old));wipe_secret(&net,sizeof(net));
        if(!absent||candidate.admin_configured)return false;
        return write_factory(candidate);
    }
    bool configure_admin(const FactoryRecord &candidate,bool protected_setup_proof){
        if(!protected_setup_proof||!candidate.admin_configured)return false;
        FactoryRecord old;
        const bool allowed=factory(old)==LoadState::VALID&&!old.admin_configured&&
            std::strcmp(old.ap_password,candidate.ap_password)==0;
        wipe_secret(&old,sizeof(old));
        return allowed&&write_factory(candidate);
    }
    bool save_network(const StaProfile &candidate,bool authenticated_sta_proof){
        if(!authenticated_sta_proof)return false;
        FactoryRecord f;StaProfile previous;
        const bool ready=factory(f)==LoadState::VALID&&f.admin_configured&&
            network(previous)!=LoadState::INVALID;
        wipe_secret(&f,sizeof(f));wipe_secret(&previous,sizeof(previous));
        if(!ready)return false;
        uint8_t raw[sta_size]{};
        const bool ok=encode_network(candidate,raw)&&write_checked("network_v1",raw);
        wipe_secret(raw,sizeof(raw));return ok;
    }
private:
    static constexpr const char *ns="c3_config";
    template<size_t N> static LoadState read(const char *key,uint8_t (&raw)[N]){
        wipe_secret(raw,N);
        nvs_handle_t h;
        auto err=nvs_open(ns,NVS_READONLY,&h);
        if(err==ESP_ERR_NVS_NOT_FOUND)return LoadState::ABSENT;
        if(err!=ESP_OK)return LoadState::INVALID;
        size_t n=N;err=nvs_get_blob(h,key,raw,&n);nvs_close(h);
        if(err==ESP_ERR_NVS_NOT_FOUND)return LoadState::ABSENT;
        return err==ESP_OK&&n==N?LoadState::VALID:LoadState::INVALID;
    }
    template<size_t N> static bool write_checked(const char *key,const uint8_t (&raw)[N]){
        nvs_handle_t h;
        auto err=nvs_open(ns,NVS_READWRITE,&h);
        if(err!=ESP_OK)return false;
        err=nvs_set_blob(h,key,raw,N);
        if(err==ESP_OK)err=nvs_commit(h);
        nvs_close(h);
        if(err!=ESP_OK)return false;
        uint8_t check[N]{};
        const bool ok=read(key,check)==LoadState::VALID&&std::memcmp(raw,check,N)==0;
        wipe_secret(check,N);return ok;
    }
    static bool write_factory(const FactoryRecord &r){
        uint8_t raw[factory_size]{};
        const bool ok=encode_factory(r,raw)&&write_checked("factory_v1",raw);
        wipe_secret(raw,sizeof(raw));return ok;
    }
};
}
