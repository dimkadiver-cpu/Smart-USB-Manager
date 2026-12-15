// Field-test settings only: nonsecret report draft, not production administration.
#include "nvs.h"
static constexpr size_t FIELD_SETTINGS_MAX=3072;
static const char *FIELD_SETTINGS_NAMESPACE="fieldtest";
static const char *FIELD_SETTINGS_KEY="report_v1";
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
static const char *FIELD_SETTINGS_KEY_V2="report_v2";
static bool field_operator_text(const cJSON *item,size_t max){
    if(!cJSON_IsString(item)||!item->valuestring)return false;
    const auto *s=item->valuestring;const size_t n=strlen(s);
    if(!n||n>max||s[0]==' '||s[n-1]==' ')return false;
    for(const unsigned char *p=reinterpret_cast<const unsigned char*>(s);*p;++p)
        if(*p<32||*p==127)return false;
    return true;
}
static bool field_operators_valid(const cJSON *list){
    if(!cJSON_IsArray(list)||cJSON_GetArraySize(list)>32)return false;
    const cJSON *row=nullptr;
    cJSON_ArrayForEach(row,list){
        const auto *code=cJSON_GetObjectItemCaseSensitive(row,"code");
        const auto *name=cJSON_GetObjectItemCaseSensitive(row,"name");
        if(!cJSON_IsObject(row)||cJSON_GetArraySize(row)!=2||
           !field_operator_text(code,32)||!field_operator_text(name,120))return false;
        for(const cJSON *prior=list->child;prior!=row;prior=prior->next){
            const auto *prev=cJSON_GetObjectItemCaseSensitive(prior,"code");
            if(!strcmp(prev->valuestring,code->valuestring))return false;
        }
    }
    return true;
}
#endif

static bool field_settings_valid(const cJSON *root) {
    if(!cJSON_IsObject(root))return false;
    static constexpr const char *keys[]={
        "qc10","target","q10min","q10max","qc02","q02min","q02max",
        "decimals","loq","high","report-order","print-company","print-site","print-instrument","print-asset",
        "print-logo-layout","loq-on","high-on","print-signature"
    };
    bool seen[sizeof(keys)/sizeof(keys[0])]{};
    const cJSON *item=nullptr;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    bool operators_seen=false;
#endif
    cJSON_ArrayForEach(item,root) {
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
        if(item->string&&!strcmp(item->string,"operators")){
            if(operators_seen||!field_operators_valid(item))return false;
            operators_seen=true;continue;
        }
#endif
        size_t i=0;
        for(;i<sizeof(keys)/sizeof(keys[0]);++i)if(item->string&&strcmp(item->string,keys[i])==0)break;
        if(i==sizeof(keys)/sizeof(keys[0])||seen[i])return false;
        seen[i]=true;
        if(i>=16){if(!cJSON_IsBool(item))return false;}
        else {
            if(!cJSON_IsString(item)||!item->valuestring||strlen(item->valuestring)>160)return false;
            for(const unsigned char *p=reinterpret_cast<const unsigned char*>(item->valuestring);*p;++p)
                if(*p<32||*p==127)return false;
            if(i==10&&strcmp(item->valuestring,"original")&&strcmp(item->valuestring,"id"))return false;
            if(i==15&&strcmp(item->valuestring,"above")&&strcmp(item->valuestring,"side"))return false;
        }
    }
    for(bool value:seen)if(!value)return false;
    return true;
}
static esp_err_t field_settings_read(char *buffer,bool &present) {
    present=false;
    nvs_handle_t handle;
    auto err=nvs_open(FIELD_SETTINGS_NAMESPACE,NVS_READONLY,&handle);
    if(err==ESP_ERR_NVS_NOT_FOUND)return ESP_OK;
    if(err!=ESP_OK)return err;
    size_t size=FIELD_SETTINGS_MAX+1;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    err=nvs_get_str(handle,FIELD_SETTINGS_KEY_V2,buffer,&size);
    if(err==ESP_ERR_NVS_NOT_FOUND){
        size=FIELD_SETTINGS_MAX+1;
        err=nvs_get_str(handle,FIELD_SETTINGS_KEY,buffer,&size);
    }
#else
    err=nvs_get_str(handle,FIELD_SETTINGS_KEY,buffer,&size);
#endif
    nvs_close(handle);
    if(err==ESP_ERR_NVS_NOT_FOUND)return ESP_OK;
    if(err==ESP_OK)present=true;
    return err;
}
static void field_settings_revision(const char *text,bool present,char (&out)[16]){
    if(!present){strcpy(out,"none");return;}
    uint32_t hash=2166136261u;
    for(const unsigned char *p=reinterpret_cast<const unsigned char*>(text);*p;++p)hash=(hash^*p)*16777619u;
    snprintf(out,sizeof(out),"%08lx",static_cast<unsigned long>(hash));
}
static esp_err_t field_settings_response(httpd_req_t *req,const char *saved,bool present){
    char revision[16];
    field_settings_revision(saved,present,revision);
    httpd_resp_set_type(req,"application/json");
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    httpd_resp_set_hdr(req,"X-Config-Revision",revision);
    return httpd_resp_sendstr(req,present?saved:"null");
}
static esp_err_t field_settings_get(httpd_req_t *req){
    if(!field_request(req))return reply(req,"403 Forbidden","Explicit field request required");
// C3 non-secret analytical settings are needed by local operators. The
    // field_request route policy still validates the configured local socket.
#if defined(CONFIG_SMART_USB_OTA_INTEGRATED) && !defined(CONFIG_SMART_USB_C3_INTEGRATED)
    if(!field_admin(req))return reply(req,"403 Forbidden","Authenticated admin required");
#endif
    // Heap allocation keeps the HTTP stack independent of configuration limit.
    auto *buffer=new(std::nothrow) char[FIELD_SETTINGS_MAX+1]{};
    if(!buffer)return reply(req,"503 Service Unavailable","Out of memory");
    char *saved=buffer;
    bool present=false;
    const auto err=field_settings_read(saved,present);
    const auto result=err==ESP_OK?field_settings_response(req,saved,present):reply(req,"503 Service Unavailable","NVS read failed");
    delete[] buffer;
    return result;
}
static esp_err_t field_settings_post(httpd_req_t *req){
    if(!field_request(req)||!field_admin(req)||!header_is(req,"X-Field-Write","report-draft"))return reply(req,"403 Forbidden","Explicit draft save required");
    if(req->content_len==0||req->content_len>FIELD_SETTINGS_MAX)return reply(req,"400 Bad Request","Invalid draft size");
    char content_type[64]{};
    if(httpd_req_get_hdr_value_str(req,"Content-Type",content_type,sizeof(content_type))!=ESP_OK||
       strcmp(content_type,"application/json")!=0)return reply(req,"415 Unsupported Media Type","JSON required");
    char expected[16]{};
    if(httpd_req_get_hdr_value_str(req,"X-Config-Revision",expected,sizeof(expected))!=ESP_OK)return reply(req,"409 Conflict","Load current draft first");
    auto *buffer=new(std::nothrow) char[FIELD_SETTINGS_MAX+1]{};
    if(!buffer)return reply(req,"503 Service Unavailable","Out of memory");
    char *saved=buffer;
    bool present=false;
    auto err=field_settings_read(saved,present);
    char revision[16];field_settings_revision(saved,present,revision);
    if(err!=ESP_OK||strcmp(expected,revision)!=0){
        delete[] buffer;
        // Body remains unread: close rather than reuse this HTTP connection.
        reply(req,err==ESP_OK?"409 Conflict":"503 Service Unavailable",err==ESP_OK?"Draft changed; reload":"NVS read failed");
        return ESP_FAIL;
    }
    size_t offset=0;
    const int64_t deadline=esp_timer_get_time()+5000000;
    while(offset<req->content_len){
        if(esp_timer_get_time()>deadline){delete[] buffer;return ESP_FAIL;}
        const int n=httpd_req_recv(req,buffer+offset,req->content_len-offset);
        if(n<=0){delete[] buffer;return ESP_FAIL;}
        offset+=static_cast<size_t>(n);
    }
    buffer[offset]=0;
    if(memchr(buffer,0,offset)||strstr(buffer,"\\u0000")){
        delete[] buffer;
        return reply(req,"400 Bad Request","Invalid NUL in draft");
    }
    cJSON *root=cJSON_ParseWithLengthOpts(buffer,offset+1,nullptr,true);
    const bool valid=field_settings_valid(root)
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
        &&cJSON_GetObjectItemCaseSensitive(root,"operators")!=nullptr
#endif
        ;
    char *normalized=valid?cJSON_PrintUnformatted(root):nullptr;
    if(root)cJSON_Delete(root);
    delete[] buffer;
    if(!normalized)return reply(req,"400 Bad Request","Invalid or unsupported draft fields");
    if(strlen(normalized)>FIELD_SETTINGS_MAX){cJSON_free(normalized);return reply(req,"400 Bad Request","Draft too large");}
    nvs_handle_t handle;
    err=nvs_open(FIELD_SETTINGS_NAMESPACE,NVS_READWRITE,&handle);
    if(err==ESP_OK){
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
        err=nvs_set_str(handle,FIELD_SETTINGS_KEY_V2,normalized);
#else
        err=nvs_set_str(handle,FIELD_SETTINGS_KEY,normalized);
#endif
        if(err==ESP_OK)err=nvs_commit(handle);
        nvs_close(handle);
    }
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    if(err==ESP_OK){
        auto *check=new(std::nothrow) char[FIELD_SETTINGS_MAX+1]{};
        bool present=false;
        if(!check||field_settings_read(check,present)!=ESP_OK||!present||strcmp(check,normalized))err=ESP_FAIL;
        delete[] check;
    }
#endif
    const auto result=err==ESP_OK?field_settings_response(req,normalized,true):reply(req,"503 Service Unavailable","NVS write/commit/readback failed");
    cJSON_free(normalized);
    return result;
}
