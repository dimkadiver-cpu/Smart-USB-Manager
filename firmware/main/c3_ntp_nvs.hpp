#pragma once
#include "c3_ntp_policy.hpp"
#include "nvs.h"
namespace smartusb::c3 {
class NtpNvs {
public:
    static bool read(char (&out)[ntp_host_capacity]){
        memset(out,0,sizeof(out));
        nvs_handle_t h;
        auto e=nvs_open("c3_config",NVS_READONLY,&h);
        if(e==ESP_ERR_NVS_NOT_FOUND)return true;
        if(e!=ESP_OK)return false;
        size_t n=sizeof(out);
        e=nvs_get_str(h,"ntp_host_v1",out,&n);nvs_close(h);
        if(e==ESP_ERR_NVS_NOT_FOUND){out[0]=0;return true;}
        if(e!=ESP_OK||n<1||n>sizeof(out)||out[n-1]||strlen(out)+1!=n||!valid_ntp_host(out)){
            out[0]=0;return false;
        }
        return true;
    }
    static bool save(const char *host){
        if(!valid_ntp_host(host))return false;
        nvs_handle_t h;
        auto e=nvs_open("c3_config",NVS_READWRITE,&h);
        if(e!=ESP_OK)return false;
        e=nvs_set_str(h,"ntp_host_v1",host);
        if(e==ESP_OK)e=nvs_commit(h);
        nvs_close(h);
        char check[ntp_host_capacity]{};
        return e==ESP_OK&&read(check)&&strcmp(check,host)==0;
    }
};
}
