#pragma once
// Host-only NVS mock: committed state survives simulated power cycles;
// failure flags deliberately do not model real flash/NVS atomicity.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>
using esp_err_t=int;
using nvs_handle_t=unsigned;
enum nvs_open_mode_t { NVS_READONLY, NVS_READWRITE };
inline constexpr esp_err_t ESP_OK=0, ESP_ERR_NVS_NOT_FOUND=1,
    ESP_ERR_NVS_INVALID_LENGTH=2, ESP_FAIL=3;
namespace fake_nvs {
inline std::map<std::string,std::vector<uint8_t>> values;
inline std::map<std::string,std::vector<uint8_t>> pending;
inline bool fail_open=false, fail_write=false, fail_commit=false, fail_read=false, fail_read_after_commit=false;
inline unsigned writes=0,commits=0;
inline std::map<std::string,bool> erased;
inline void reset(){values.clear();pending.clear();erased.clear();fail_open=fail_write=fail_commit=fail_read=fail_read_after_commit=false;writes=commits=0;}
}
inline esp_err_t nvs_open(const char *ns,nvs_open_mode_t mode,nvs_handle_t *h){
    if(fake_nvs::fail_open)return ESP_FAIL;
    if(std::strcmp(ns,"c3_config")==0)*h=1;
    else if(std::strcmp(ns,"c3_maintenance")==0)*h=2;
    else return ESP_FAIL;
    if(mode==NVS_READONLY&&fake_nvs::values.empty())return ESP_ERR_NVS_NOT_FOUND;
    return ESP_OK;
}
inline void nvs_close(nvs_handle_t){fake_nvs::pending.clear();fake_nvs::erased.clear();}
inline std::string fake_key(nvs_handle_t h,const char *key){return h==2?std::string("c3_maintenance/")+key:key;}
inline esp_err_t nvs_get_blob(nvs_handle_t h,const char *key,void *out,size_t *n){
    if(fake_nvs::fail_read)return ESP_FAIL;
    auto i=fake_nvs::values.find(fake_key(h,key));
    if(i==fake_nvs::values.end())return ESP_ERR_NVS_NOT_FOUND;
    if(*n<i->second.size())return ESP_ERR_NVS_INVALID_LENGTH;
    *n=i->second.size();std::memcpy(out,i->second.data(),*n);return ESP_OK;
}
inline esp_err_t nvs_set_blob(nvs_handle_t h,const char *key,const void *data,size_t n){
    if(fake_nvs::fail_write)return ESP_FAIL;
    const auto *p=static_cast<const uint8_t*>(data);
    fake_nvs::pending[fake_key(h,key)]=std::vector<uint8_t>(p,p+n);++fake_nvs::writes;return ESP_OK;
}
inline esp_err_t nvs_get_u32(nvs_handle_t h,const char *key,uint32_t *value){
    size_t n=sizeof(*value);auto e=nvs_get_blob(h,key,value,&n);
    return e==ESP_OK&&n!=sizeof(*value)?ESP_ERR_NVS_INVALID_LENGTH:e;
}
inline esp_err_t nvs_set_u32(nvs_handle_t h,const char *key,uint32_t value){
    return nvs_set_blob(h,key,&value,sizeof(value));
}
inline esp_err_t nvs_get_u64(nvs_handle_t h,const char *key,uint64_t *value){
    size_t n=sizeof(*value);auto e=nvs_get_blob(h,key,value,&n);
    return e==ESP_OK&&n!=sizeof(*value)?ESP_ERR_NVS_INVALID_LENGTH:e;
}
inline esp_err_t nvs_set_u64(nvs_handle_t h,const char *key,uint64_t value){
    return nvs_set_blob(h,key,&value,sizeof(value));
}
inline esp_err_t nvs_erase_key(nvs_handle_t h,const char *key){
    if(fake_nvs::fail_write)return ESP_FAIL;
    const auto k=fake_key(h,key);
    if(!fake_nvs::values.count(k))return ESP_ERR_NVS_NOT_FOUND;
    fake_nvs::erased[k]=true;++fake_nvs::writes;return ESP_OK;
}
inline esp_err_t nvs_commit(nvs_handle_t){
    if(fake_nvs::fail_commit)return ESP_FAIL;
    for(const auto &p:fake_nvs::erased)fake_nvs::values.erase(p.first);
    fake_nvs::erased.clear();
    for(const auto &p:fake_nvs::pending)fake_nvs::values[p.first]=p.second;
    fake_nvs::pending.clear();++fake_nvs::commits;
    if(fake_nvs::fail_read_after_commit){fake_nvs::fail_read_after_commit=false;fake_nvs::fail_read=true;}
    return ESP_OK;
}
