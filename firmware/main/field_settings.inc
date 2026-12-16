// Field-test settings only: nonsecret report draft, not production administration.
#include "nvs.h"
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
#include "field_logo.hpp"
#endif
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
static void field_settings_revision(const char *text,bool present,char (&out)[16]){
    if(!present){strcpy(out,"none");return;}
    uint32_t hash=2166136261u;
    for(const unsigned char *p=reinterpret_cast<const unsigned char*>(text);*p;++p)hash=(hash^*p)*16777619u;
    snprintf(out,sizeof(out),"%08lx",static_cast<unsigned long>(hash));
}
static esp_err_t field_settings_read_key(const char *key,char *buffer,size_t capacity,bool &present){
    present=false;
    nvs_handle_t handle;
    auto err=nvs_open(FIELD_SETTINGS_NAMESPACE,NVS_READONLY,&handle);
    if(err==ESP_ERR_NVS_NOT_FOUND)return ESP_OK;
    if(err!=ESP_OK)return err;
    size_t size=capacity;
    err=nvs_get_str(handle,key,buffer,&size);
    nvs_close(handle);
    if(err==ESP_ERR_NVS_NOT_FOUND)return ESP_OK;
    if(err==ESP_OK)present=true;
    return err;
}
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
// One atomic v2 NVS value: revision of the untouched legacy record, then
// newline, then the complete report JSON. The HTTP contract remains JSON.
// If a rollback to old firmware changed v1, preserve that newer common
// configuration on re-upgrade and recover the operator map from v2.
static constexpr size_t FIELD_SETTINGS_V2_CAP=FIELD_SETTINGS_MAX+17;
static bool field_settings_legacy_rev_valid(const char *s){
    if(!strcmp(s,"none"))return true;
    if(strlen(s)!=8)return false;
    for(;*s;++s)if(!((*s>='0'&&*s<='9')||(*s>='a'&&*s<='f')))return false;
    return true;
}
#endif
static esp_err_t field_settings_read(char *buffer,bool &present) {
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    present=false;
    auto *stored=new(std::nothrow) char[FIELD_SETTINGS_V2_CAP]{};
    if(!stored)return ESP_FAIL;
    bool v2_present=false;
    auto err=field_settings_read_key(FIELD_SETTINGS_KEY_V2,stored,FIELD_SETTINGS_V2_CAP,v2_present);
    if(err!=ESP_OK){delete[] stored;return err;}
    if(!v2_present){
        delete[] stored;
        return field_settings_read_key(FIELD_SETTINGS_KEY,buffer,FIELD_SETTINGS_MAX+1,present);
    }
    auto *separator=strchr(stored,'\n');
    if(!separator){delete[] stored;return ESP_FAIL;}
    *separator=0;
    const char *json=separator+1;
    auto *v2=cJSON_ParseWithOpts(json,nullptr,true);
    const auto *operators=cJSON_GetObjectItemCaseSensitive(v2,"operators");
    if(!field_settings_legacy_rev_valid(stored)||strlen(json)>FIELD_SETTINGS_MAX||
       !field_settings_valid(v2)||!operators){
        if(v2)cJSON_Delete(v2);
        delete[] stored;return ESP_FAIL;
    }
    bool legacy_present=false;
    err=field_settings_read_key(FIELD_SETTINGS_KEY,buffer,FIELD_SETTINGS_MAX+1,legacy_present);
    char legacy_rev[16];field_settings_revision(buffer,legacy_present,legacy_rev);
    if(err==ESP_OK&&!strcmp(legacy_rev,stored)){
        strcpy(buffer,json);present=true;
    }else if(err==ESP_OK&&legacy_present){
        auto *legacy=cJSON_ParseWithOpts(buffer,nullptr,true);
        // Old firmware cannot manage the map. Only a valid legacy report
        // configuration can supersede the common fields of v2.
        if(!field_settings_valid(legacy)||cJSON_GetObjectItemCaseSensitive(legacy,"operators"))err=ESP_FAIL;
        else{
            auto *copy=cJSON_Duplicate(operators,true);
            if(!copy)err=ESP_FAIL;
            else if(!cJSON_AddItemToObject(legacy,"operators",copy)){cJSON_Delete(copy);err=ESP_FAIL;}
            else{
                char *merged=cJSON_PrintUnformatted(legacy);
                if(!merged||strlen(merged)>FIELD_SETTINGS_MAX)err=ESP_FAIL;
                else{strcpy(buffer,merged);present=true;}
                if(merged)cJSON_free(merged);
            }
        }
        if(legacy)cJSON_Delete(legacy);
    }else if(err==ESP_OK)err=ESP_FAIL; // legacy record disappeared, not a normal rollback edit
    cJSON_Delete(v2);delete[] stored;return err;
#else
    return field_settings_read_key(FIELD_SETTINGS_KEY,buffer,FIELD_SETTINGS_MAX+1,present);
#endif
}
static esp_err_t field_settings_write(const char *normalized){
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    auto *stored=new(std::nothrow) char[FIELD_SETTINGS_V2_CAP]{};
    if(!stored)return ESP_FAIL;
    bool legacy_present=false;
    auto err=field_settings_read_key(FIELD_SETTINGS_KEY,stored,FIELD_SETTINGS_MAX+1,legacy_present);
    char legacy_rev[16];field_settings_revision(stored,legacy_present,legacy_rev);
    if(err!=ESP_OK){delete[] stored;return err;}
    const int n=snprintf(stored,FIELD_SETTINGS_V2_CAP,"%s\n%s",legacy_rev,normalized);
    if(n<0||size_t(n)>=FIELD_SETTINGS_V2_CAP){delete[] stored;return ESP_FAIL;}
    const char *key=FIELD_SETTINGS_KEY_V2,*value=stored;
#else
    esp_err_t err=ESP_OK;
    const char *key=FIELD_SETTINGS_KEY,*value=normalized;
#endif
    nvs_handle_t handle;
    err=nvs_open(FIELD_SETTINGS_NAMESPACE,NVS_READWRITE,&handle);
    if(err==ESP_OK){
        err=nvs_set_str(handle,key,value);
        if(err==ESP_OK)err=nvs_commit(handle);
        nvs_close(handle);
    }
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    delete[] stored;
#endif
    return err;
}
static esp_err_t field_settings_response(httpd_req_t *req,const char *saved,bool present){
    char revision[16];
    field_settings_revision(saved,present,revision);
    httpd_resp_set_type(req,"application/json");
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    httpd_resp_set_hdr(req,"X-Config-Revision",revision);
    return httpd_resp_sendstr(req,present?saved:"null");
}
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
// Logo is an independent non-secret blob; legacy report JSON/revision and
// partition layout stay unchanged. Same operator GET/admin POST policy.
static constexpr const char *FIELD_LOGO_KEY="logo_v1";
static esp_err_t field_logo_read(uint8_t *data,size_t &size){
    size=0;nvs_handle_t handle;
    auto err=nvs_open(FIELD_SETTINGS_NAMESPACE,NVS_READONLY,&handle);
    if(err==ESP_ERR_NVS_NOT_FOUND)return ESP_OK;
    if(err!=ESP_OK)return err;
    size=smartusb::report_logo::max_bytes;
    err=nvs_get_blob(handle,FIELD_LOGO_KEY,data,&size);nvs_close(handle);
    if(err==ESP_ERR_NVS_NOT_FOUND){size=0;return ESP_OK;}
    if(err!=ESP_OK){size=0;return err;}
    if(!smartusb::report_logo::valid_jpeg(data,size)){size=0;return ESP_FAIL;}
    return ESP_OK;
}
static void field_logo_revision(const uint8_t *data,size_t size,char (&rev)[16]){
    if(!size){strcpy(rev,"none");return;}
    uint32_t hash=2166136261u;
    for(size_t i=0;i<size;++i)hash=(hash^data[i])*16777619u;
    snprintf(rev,sizeof(rev),"%08lx",static_cast<unsigned long>(hash));
}
static esp_err_t field_logo_response(httpd_req_t *req,const uint8_t *data,size_t size){
    char rev[16];field_logo_revision(data,size,rev);
    httpd_resp_set_type(req,"image/jpeg");
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    httpd_resp_set_hdr(req,"X-Content-Type-Options","nosniff");
    httpd_resp_set_hdr(req,"X-Config-Revision",rev);
    return httpd_resp_send(req,reinterpret_cast<const char*>(data),size);
}
static esp_err_t field_logo_get(httpd_req_t *req){
    auto *data=new(std::nothrow) uint8_t[smartusb::report_logo::max_bytes];
    if(!data)return reply(req,"503 Service Unavailable","Logo memory unavailable");
    size_t size=0;const auto err=field_logo_read(data,size);
    const auto result=err==ESP_OK?field_logo_response(req,data,size):reply(req,"503 Service Unavailable","Logo NVS read failed");
    delete[] data;return result;
}
static esp_err_t field_logo_post(httpd_req_t *req){
    using namespace smartusb::report_logo;
    if(!field_admin(req)||!header_is(req,"X-Field-Write","report-logo")){
        reply(req,"403 Forbidden","Explicit logo save required");return ESP_FAIL;
    }
    const bool remove=header_is(req,"X-Field-Logo-Action","remove");
    const bool save=header_is(req,"X-Field-Logo-Action","save");
    if((!remove&&!save)||(remove&&req->content_len!=0)||(save&&(!req->content_len||req->content_len>max_bytes))||
       !header_is(req,"Content-Type","image/jpeg")){
        reply(req,"400 Bad Request","Invalid logo action or size");return ESP_FAIL;
    }
    char expected[16]{};
    if(httpd_req_get_hdr_value_str(req,"X-Config-Revision",expected,sizeof(expected))!=ESP_OK){
        reply(req,"409 Conflict","Load current logo first");return ESP_FAIL;
    }
    auto *old=new(std::nothrow) uint8_t[max_bytes];
    auto *data=new(std::nothrow) uint8_t[max_bytes];
    if(!old||!data){delete[] old;delete[] data;reply(req,"503 Service Unavailable","Logo memory unavailable");return ESP_FAIL;}
    size_t old_size=0;auto err=field_logo_read(old,old_size);
    char rev[16];field_logo_revision(old,old_size,rev);
    if(err!=ESP_OK||strcmp(expected,rev)){
        delete[] old;delete[] data;
        reply(req,err==ESP_OK?"409 Conflict":"503 Service Unavailable",err==ESP_OK?"Logo changed; reload":"Logo NVS read failed");return ESP_FAIL;
    }
    const size_t size=req->content_len;size_t offset=0;
    const int64_t deadline=esp_timer_get_time()+5000000;
    while(offset<size){
        if(esp_timer_get_time()>deadline){delete[] old;delete[] data;return ESP_FAIL;}
        const int n=httpd_req_recv(req,reinterpret_cast<char*>(data+offset),size-offset);
        if(n<=0){delete[] old;delete[] data;return ESP_FAIL;}offset+=size_t(n);
    }
    if(save&&!valid_jpeg(data,size)){delete[] old;delete[] data;return reply(req,"400 Bad Request","Bounded JPEG required");}
    if(old_size==size&&(!size||!memcmp(old,data,size))){
        const auto result=field_logo_response(req,old,old_size);delete[] old;delete[] data;return result;
    }
    nvs_stats_t stats{};
    if(save&&(nvs_get_stats(nullptr,&stats)!=ESP_OK||!can_write(stats.free_entries,size))){
        delete[] old;delete[] data;return reply(req,"507 Insufficient Storage","Insufficient NVS space; previous logo retained");
    }
    nvs_handle_t handle;
    err=nvs_open(FIELD_SETTINGS_NAMESPACE,NVS_READWRITE,&handle);
    if(err==ESP_OK){
        err=remove?nvs_erase_key(handle,FIELD_LOGO_KEY):nvs_set_blob(handle,FIELD_LOGO_KEY,data,size);
        if(remove&&err==ESP_ERR_NVS_NOT_FOUND)err=ESP_OK;
        if(err==ESP_OK)err=nvs_commit(handle);
        nvs_close(handle);
    }
    size_t checked=0;
    if(err==ESP_OK&&(field_logo_read(old,checked)!=ESP_OK||checked!=size||(size&&memcmp(old,data,size))))err=ESP_FAIL;
    const auto result=err==ESP_OK?field_logo_response(req,old,checked):reply(req,"503 Service Unavailable","Logo write/commit/readback not confirmed");
    delete[] old;delete[] data;return result;
}
// Independent versioned header config: old report_v2 records remain readable after rollback.
static constexpr const char *FIELD_HEADER_KEY="header_v1";
static constexpr size_t FIELD_HEADER_MAX=1536;
static bool field_header_valid(const cJSON *root){
    if(!cJSON_IsObject(root)||cJSON_GetArraySize(root)!=6)return false;
    static constexpr const char *keys[]={"header-org","header-title","header-method","header-code","header-issued","header-effective"};
    bool seen[6]{};const cJSON *item=nullptr;
    cJSON_ArrayForEach(item,root){
        size_t i=0;for(;i<6;++i)if(item->string&&!strcmp(item->string,keys[i]))break;
        if(i==6||seen[i]||!cJSON_IsString(item)||!item->valuestring||strlen(item->valuestring)>160)return false;
        seen[i]=true;
        for(const unsigned char *p=reinterpret_cast<const unsigned char*>(item->valuestring);*p;++p)if(*p<32||*p==127)return false;
    }
    return true;
}
static esp_err_t field_header_read(char *buffer,bool &present){
    auto err=field_settings_read_key(FIELD_HEADER_KEY,buffer,FIELD_HEADER_MAX+1,present);
    if(err!=ESP_OK||!present)return err;
    auto *root=cJSON_ParseWithOpts(buffer,nullptr,true);
    const bool valid=field_header_valid(root);
    if(root)cJSON_Delete(root);
    return valid?ESP_OK:ESP_FAIL;
}
static esp_err_t field_header_get(httpd_req_t *req){
    auto *buffer=new(std::nothrow) char[FIELD_HEADER_MAX+1]{};
    if(!buffer)return reply(req,"503 Service Unavailable","Header memory unavailable");
    bool present=false;const auto err=field_header_read(buffer,present);
    const auto result=err==ESP_OK?field_settings_response(req,buffer,present):reply(req,"503 Service Unavailable","Header NVS read failed");
    delete[] buffer;return result;
}
static esp_err_t field_header_post(httpd_req_t *req){
    if(!field_admin(req)||!header_is(req,"X-Field-Write","report-header")){reply(req,"403 Forbidden","Explicit header save required");return ESP_FAIL;}
    if(!req->content_len||req->content_len>FIELD_HEADER_MAX||!header_is(req,"Content-Type","application/json")){reply(req,"400 Bad Request","Invalid header size or type");return ESP_FAIL;}
    char expected[16]{};
    if(httpd_req_get_hdr_value_str(req,"X-Config-Revision",expected,sizeof(expected))!=ESP_OK){reply(req,"409 Conflict","Load header first");return ESP_FAIL;}
    auto *buffer=new(std::nothrow) char[FIELD_HEADER_MAX+1]{};
    if(!buffer){reply(req,"503 Service Unavailable","Header memory unavailable");return ESP_FAIL;}
    bool present=false;auto err=field_header_read(buffer,present);char revision[16];field_settings_revision(buffer,present,revision);
    if(err!=ESP_OK||strcmp(expected,revision)){delete[] buffer;reply(req,err==ESP_OK?"409 Conflict":"503 Service Unavailable","Header changed or unreadable");return ESP_FAIL;}
    size_t offset=0;const int64_t deadline=esp_timer_get_time()+5000000;
    while(offset<req->content_len){if(esp_timer_get_time()>deadline){delete[] buffer;return ESP_FAIL;}
        const int n=httpd_req_recv(req,buffer+offset,req->content_len-offset);if(n<=0){delete[] buffer;return ESP_FAIL;}offset+=size_t(n);}
    buffer[offset]=0;
    if(memchr(buffer,0,offset)||strstr(buffer,"\\u0000")){delete[] buffer;return reply(req,"400 Bad Request","Invalid header text");}
    auto *root=cJSON_ParseWithLengthOpts(buffer,offset+1,nullptr,true);
    char *normalized=field_header_valid(root)?cJSON_PrintUnformatted(root):nullptr;
    if(root)cJSON_Delete(root);
    if(!normalized||strlen(normalized)>FIELD_HEADER_MAX){if(normalized)cJSON_free(normalized);delete[] buffer;return reply(req,"400 Bad Request","Invalid header fields");}
    nvs_handle_t handle;
    err=nvs_open(FIELD_SETTINGS_NAMESPACE,NVS_READWRITE,&handle);
    if(err==ESP_OK){err=nvs_set_str(handle,FIELD_HEADER_KEY,normalized);if(err==ESP_OK)err=nvs_commit(handle);nvs_close(handle);}
    if(err==ESP_OK&&(field_header_read(buffer,present)!=ESP_OK||!present||strcmp(buffer,normalized)))err=ESP_FAIL;
    const auto result=err==ESP_OK?field_settings_response(req,buffer,true):reply(req,"503 Service Unavailable","Header write/commit/readback not confirmed");
    cJSON_free(normalized);delete[] buffer;return result;
}
#endif
static esp_err_t field_settings_get(httpd_req_t *req){
    if(!field_request(req))return reply(req,"403 Forbidden","Explicit field request required");
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    if(header_is(req,"X-Field-Logo","yes"))return field_logo_get(req);
    if(header_is(req,"X-Field-Header","yes"))return field_header_get(req);
#endif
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
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    if(header_is(req,"X-Field-Header","yes")){if(!field_request(req)){reply(req,"403 Forbidden","Explicit field request required");return ESP_FAIL;}return field_header_post(req);}
    if(header_is(req,"X-Field-Logo","yes")){
        if(!field_request(req)){reply(req,"403 Forbidden","Explicit field request required");return ESP_FAIL;}
        return field_logo_post(req);
    }
#endif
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
    err=field_settings_write(normalized);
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
