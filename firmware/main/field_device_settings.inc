// Nonsecret device settings, isolated AP administration. Same HTTP control context.
#include "nvs.h"
static constexpr const char *DEVICE_NS="device";
static constexpr const char *DEVICE_KEY="display_v1";
static void field_device_load(){
    nvs_handle_t h;auto e=nvs_open(DEVICE_NS,NVS_READONLY,&h);
    uint64_t word=0;
    if(e==ESP_OK){e=nvs_get_u64(h,DEVICE_KEY,&word);nvs_close(h);}
    if(e==ESP_ERR_NVS_NOT_FOUND)return; // defaults, no flash write
    device_config_valid=e==ESP_OK&&smartusb::decode_device(word,device_settings);
    if(!device_config_valid){device_settings=smartusb::DeviceSettings{};ESP_LOGW(TAG,"Invalid device settings; defaults active; writes blocked");}
    display_power.activity(static_cast<uint64_t>(esp_timer_get_time()/1000));
}
static void field_device_work(void *){
    field_network_tick();
    refresh_field_led();
    device_work_queued.store(false);
}
static void field_device_tick(void *server){
    if(device_work_queued.exchange(true))return;
    if(httpd_queue_work(static_cast<httpd_handle_t>(server),field_device_work,nullptr)!=ESP_OK)
        device_work_queued.store(false);
}
static esp_err_t field_device_get(httpd_req_t *req){
    if(!field_request(req)||!field_admin(req))return reply(req,"403 Forbidden","Direct test AP and its password required");
    char json[320]{};
    const auto &s=device_settings;
    snprintf(json,sizeof(json),"{\"lcd_normal\":%u,\"lcd_dim\":%u,\"timeout_seconds\":%u,\"power_save\":%s,\"led_enabled\":%s,\"led_brightness\":%u,\"lcd_pwm\":%s,\"auto_refresh\":%s,\"led_ready\":%s,\"lcd_ready\":%s,\"rotated\":%s,\"valid\":%s,\"revision\":\"%016llx\"}",
        unsigned(s.lcd_normal),unsigned(s.lcd_dim),unsigned(s.timeout_seconds),s.power_save?"true":"false",
        s.led_enabled?"true":"false",unsigned(s.led_brightness),field_lcd.pwm_ready()?"true":"false",
        device_tick_ready.load()?"true":"false",field_led.ready()?"true":"false",field_lcd.ready()?"true":"false",s.rotated?"true":"false",device_config_valid?"true":"false",
        static_cast<unsigned long long>(smartusb::encode_device(s)));
    httpd_resp_set_type(req,"application/json");httpd_resp_set_hdr(req,"Cache-Control","no-store");
    return httpd_resp_sendstr(req,json);
}
static bool field_device_int(const cJSON *root,const char *key,int low,int high,int &out){
    const cJSON *item=cJSON_GetObjectItemCaseSensitive(root,key);
    if(!cJSON_IsNumber(item)||item->valuedouble<low||item->valuedouble>high||
       item->valuedouble!=item->valueint)return false;
    out=item->valueint;return true;
}
static esp_err_t field_device_post(httpd_req_t *req){
    if(!field_request(req)||!field_admin(req)||!header_is(req,"X-Field-Write","device-settings")){
        reply(req,"403 Forbidden","Explicit device save required");return ESP_FAIL;
    }
    if(!device_config_valid||ownership.busy()){
        reply(req,"409 Conflict","Invalid saved configuration or storage busy");return ESP_FAIL;
    }
    char revision[24]{},expected[24]{};
    snprintf(expected,sizeof(expected),"%016llx",static_cast<unsigned long long>(smartusb::encode_device(device_settings)));
    if(httpd_req_get_hdr_value_str(req,"X-Config-Revision",revision,sizeof(revision))!=ESP_OK||strcmp(revision,expected)){
        reply(req,"409 Conflict","Reload current device settings");return ESP_FAIL;
    }
    char content_type[64]{};
    if(httpd_req_get_hdr_value_str(req,"Content-Type",content_type,sizeof(content_type))!=ESP_OK||strcmp(content_type,"application/json")){
        reply(req,"415 Unsupported Media Type","JSON required");return ESP_FAIL;
    }
    cJSON *root=field_read_json(req,512);
    smartusb::DeviceSettings s;
    int normal=0,dim=0,timeout=0,led=0;
    bool valid=cJSON_IsObject(root)&&(cJSON_GetArraySize(root)==6||cJSON_GetArraySize(root)==7)&&
        field_device_int(root,"lcd_normal",1,100,normal)&&field_device_int(root,"lcd_dim",0,100,dim)&&
        field_device_int(root,"timeout_seconds",1,3600,timeout)&&field_device_int(root,"led_brightness",0,31,led)&&
        cJSON_IsBool(cJSON_GetObjectItemCaseSensitive(root,"power_save"))&&
        cJSON_IsBool(cJSON_GetObjectItemCaseSensitive(root,"led_enabled"));
    if(valid){
        s.lcd_normal=normal;s.lcd_dim=dim;s.timeout_seconds=timeout;s.led_brightness=led;
        s.power_save=cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root,"power_save"));
        s.led_enabled=cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root,"led_enabled"));
        const auto *rotation=cJSON_GetObjectItemCaseSensitive(root,"rotated");
        s.rotated=rotation?cJSON_IsTrue(rotation):device_settings.rotated;
        valid=s.valid()&&(!rotation||cJSON_IsBool(rotation))&&cJSON_GetArraySize(root)==(rotation?7:6);
    }
    if(root)cJSON_Delete(root);
    if(!valid){reply(req,"400 Bad Request","Invalid settings");return ESP_FAIL;}
    const bool lcd_changed=s.lcd_normal!=device_settings.lcd_normal||s.lcd_dim!=device_settings.lcd_dim||
        s.timeout_seconds!=device_settings.timeout_seconds||s.power_save!=device_settings.power_save;
    const bool led_changed=s.led_enabled!=device_settings.led_enabled||s.led_brightness!=device_settings.led_brightness;
    const bool rotation_changed=s.rotated!=device_settings.rotated;
    if((rotation_changed&&!field_lcd.ready())||(lcd_changed&&(!field_lcd.pwm_ready()||!device_tick_ready.load()))||(led_changed&&!field_led.ready()))
        return reply(req,"503 Service Unavailable","Requested device feature unavailable");
    const uint64_t word=smartusb::encode_device(s);
    if(word!=smartusb::encode_device(device_settings)){
        nvs_handle_t h;auto e=nvs_open(DEVICE_NS,NVS_READWRITE,&h);
        uint64_t readback=0;
        if(e==ESP_OK){
            e=nvs_set_u64(h,DEVICE_KEY,word);
            if(e==ESP_OK)e=nvs_commit(h);
            nvs_close(h);
            if(e==ESP_OK){
                e=nvs_open(DEVICE_NS,NVS_READONLY,&h);
                if(e==ESP_OK){e=nvs_get_u64(h,DEVICE_KEY,&readback);nvs_close(h);}
            }
        }
        if(e!=ESP_OK||readback!=word){device_config_valid=false;return reply(req,"503 Service Unavailable","NVS save uncertain; reboot and inspect");}
        device_settings=s;
    }
    display_power.activity(static_cast<uint64_t>(esp_timer_get_time()/1000));
    refresh_field_led();
    if(lcd_changed&&!field_lcd.pwm_ready())return reply(req,"503 Service Unavailable","Saved, but PWM failed; inspect device");
    return field_device_get(req);
}
