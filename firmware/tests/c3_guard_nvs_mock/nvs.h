#pragma once
#include <cstdint>
#include <cstring>
using esp_err_t=int;
using nvs_handle_t=unsigned;
enum nvs_open_mode_t{NVS_READONLY,NVS_READWRITE};
constexpr esp_err_t ESP_OK=0,ESP_ERR_NVS_NOT_FOUND=1,ESP_FAIL=2;
namespace fake_guard {
inline bool present=false,pending=false,fail_open=false,fail_read=false,fail_write=false,fail_commit=false;
inline uint32_t value=0,next=0;
}
inline esp_err_t nvs_open(const char *ns,nvs_open_mode_t mode,nvs_handle_t *h){
    if(fake_guard::fail_open||std::strcmp(ns,"c3_maintenance"))return ESP_FAIL;
    if(mode==NVS_READONLY&&!fake_guard::present)return ESP_ERR_NVS_NOT_FOUND;
    *h=1;return ESP_OK;
}
inline void nvs_close(nvs_handle_t){fake_guard::pending=false;}
inline esp_err_t nvs_get_u32(nvs_handle_t,const char *key,uint32_t *value){
    if(fake_guard::fail_read||std::strcmp(key,"consult_v1"))return ESP_FAIL;
    if(!fake_guard::present)return ESP_ERR_NVS_NOT_FOUND;
    *value=fake_guard::value;return ESP_OK;
}
inline esp_err_t nvs_set_u32(nvs_handle_t,const char *key,uint32_t value){
    if(fake_guard::fail_write||std::strcmp(key,"consult_v1"))return ESP_FAIL;
    fake_guard::next=value;fake_guard::pending=true;return ESP_OK;
}
inline esp_err_t nvs_commit(nvs_handle_t){
    if(fake_guard::fail_commit)return ESP_FAIL;
    if(fake_guard::pending){fake_guard::value=fake_guard::next;fake_guard::present=true;fake_guard::pending=false;}
    return ESP_OK;
}
