#pragma once
#include "c3_config_record.hpp"
#include "c3_smb_record.hpp"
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
    LoadState admin_fast(const FactoryRecord &f,uint8_t (&out)[admin_digest_bytes])const{
        wipe_secret(out,sizeof(out));
        uint8_t raw[admin_fast_size]{};
        auto s=read("admin_fast_v2",raw);
        if(s==LoadState::VALID&&!decode_admin_fast(raw,sizeof(raw),f,out))s=LoadState::INVALID;
        wipe_secret(raw,sizeof(raw));return s;
    }
    // Only after initial protected setup or successful legacy verification.
    // Never replace factory_v1, even if the supplemental write fails.
    bool save_admin_fast(const FactoryRecord &f,const uint8_t (&digest)[admin_digest_bytes],bool password_proof){
        if(!password_proof)return false;
        FactoryRecord current;
        const bool same=factory(current)==LoadState::VALID&&current.admin_configured&&
            !std::strcmp(current.ap_password,f.ap_password)&&
            !std::memcmp(current.salt,f.salt,sizeof(f.salt))&&
            !std::memcmp(current.digest,f.digest,sizeof(f.digest));
        wipe_secret(&current,sizeof(current));
        uint8_t raw[admin_fast_size]{};
        const bool ok=same&&encode_admin_fast(f,digest,raw)&&write_checked("admin_fast_v2",raw);
        wipe_secret(raw,sizeof(raw));return ok;
    }
    LoadState network(StaProfile &out)const{
        wipe_secret(&out,sizeof(out));
        uint8_t raw[sta_size]{};
        auto s=read("network_v1",raw);
        if(s==LoadState::VALID&&!decode_network(raw,sizeof(raw),out))s=LoadState::INVALID;
        wipe_secret(raw,sizeof(raw));return s;
    }
    LoadState smb(SmbProfile &out)const{
        wipe_secret(&out,sizeof(out));
        uint8_t raw[smb_size]{};
        auto s=read("smb_v1",raw);
        if(s==LoadState::VALID&&!decode_smb(raw,sizeof(raw),out))s=LoadState::INVALID;
        wipe_secret(raw,sizeof(raw));return s;
    }
    bool initialize_factory(const FactoryRecord &candidate){
        FactoryRecord old;StaProfile net;SmbProfile backup;
        const bool absent=factory(old)==LoadState::ABSENT&&network(net)==LoadState::ABSENT&&
            smb(backup)==LoadState::ABSENT;
        wipe_secret(&old,sizeof(old));wipe_secret(&net,sizeof(net));wipe_secret(&backup,sizeof(backup));
        if(!absent||candidate.admin_configured)return false;
        return write_factory(candidate);
    }
    // One-time migration of uncommissioned legacy setup credentials only.
    // No reset of configured units, network, SMB, maintenance or storage.
    bool migrate_unconfigured_ap(const FactoryRecord &candidate){
        FactoryRecord old;StaProfile net;SmbProfile backup;
        const bool allowed=factory(old)==LoadState::VALID&&!old.admin_configured&&
            !numeric_setup_password(old.ap_password)&&network(net)==LoadState::ABSENT&&
            smb(backup)==LoadState::ABSENT&&!candidate.admin_configured&&
            numeric_setup_password(candidate.ap_password);
        wipe_secret(&old,sizeof(old));wipe_secret(&net,sizeof(net));wipe_secret(&backup,sizeof(backup));
        return allowed&&write_factory(candidate);
    }
    bool configure_admin(const FactoryRecord &candidate,bool protected_setup_proof){
        if(!protected_setup_proof||!candidate.admin_configured)return false;
        FactoryRecord old;
        const bool allowed=factory(old)==LoadState::VALID&&!old.admin_configured&&
            std::strcmp(old.ap_password,candidate.ap_password)==0;
        wipe_secret(&old,sizeof(old));
        return allowed&&write_factory(candidate);
    }
    // Only the authenticated direct-AP adapter may set this proof. A change
    // of AP PSK is separate from changing admin credentials.
    bool change_admin(const FactoryRecord &candidate,bool authenticated_ap_proof){
        if(!authenticated_ap_proof||!candidate.admin_configured)return false;
        FactoryRecord old;
        const bool allowed=factory(old)==LoadState::VALID&&old.admin_configured&&
            std::strcmp(old.ap_password,candidate.ap_password)==0&&
            std::memcmp(old.salt,candidate.salt,sizeof(old.salt))!=0;
        wipe_secret(&old,sizeof(old));
        return allowed&&write_factory(candidate);
    }
    bool change_ap(const FactoryRecord &candidate,bool authenticated_ap_proof){
        if(!authenticated_ap_proof||!candidate.admin_configured)return false;
        FactoryRecord old;
        const bool allowed=factory(old)==LoadState::VALID&&old.admin_configured&&
            std::memcmp(old.salt,candidate.salt,sizeof(old.salt))==0&&
            std::memcmp(old.digest,candidate.digest,sizeof(old.digest))==0;
        wipe_secret(&old,sizeof(old));
        return allowed&&write_factory(candidate);
    }
    bool save_smb(const SmbProfile &candidate,bool authenticated_ap_proof){
        if(!authenticated_ap_proof)return false;
        FactoryRecord f;SmbProfile previous;
        const bool ready=factory(f)==LoadState::VALID&&f.admin_configured&&smb(previous)!=LoadState::INVALID;
        wipe_secret(&f,sizeof(f));wipe_secret(&previous,sizeof(previous));
        if(!ready)return false;
        uint8_t raw[smb_size]{};
        const bool ok=encode_smb(candidate,raw)&&write_checked("smb_v1",raw);
        wipe_secret(raw,sizeof(raw));return ok;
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
