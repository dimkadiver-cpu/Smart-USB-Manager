// Isolated AP administration only. Not a substitute for production HTTPS/encrypted NVS.
#include "lwip/sockets.h"
#include "field_admin_policy.hpp"
static bool field_admin(httpd_req_t *req){
#if defined(CONFIG_SMART_USB_C3_INTEGRATED)
    return c3_field_admin(req);
#elif defined(CONFIG_SMART_USB_OTA_INTEGRATED)
    return secure_field_admin(req);
#else
    if(!field_ap||!esp_netif_is_netif_up(field_ap))return false;
    // ESP-IDF HTTPD uses a dual-stack listener when LWIP_IPV6 is enabled.
    // Accept only the AP's IPv4 destination, including its IPv4-mapped representation.
    sockaddr_storage local{};socklen_t size=sizeof(local);
    esp_netif_ip_info_t info{};
    if(getsockname(httpd_req_to_sockfd(req),reinterpret_cast<sockaddr*>(&local),&size)!=0||
       esp_netif_get_ip_info(field_ap,&info)!=ESP_OK||!info.ip.addr)return false;
    bool ap_address=false;
    const auto *ap=reinterpret_cast<const uint8_t*>(&info.ip.addr);
    // A destination-address check, not an independent proof of ingress interface.
    if(local.ss_family==AF_INET&&size>=sizeof(sockaddr_in)){
        const auto *v4=reinterpret_cast<const sockaddr_in*>(&local);
        ap_address=smartusb::admin_ap_address(
            reinterpret_cast<const uint8_t*>(&v4->sin_addr.s_addr),4,ap);
    }
#if CONFIG_LWIP_IPV6
    else if(local.ss_family==AF_INET6&&size>=sizeof(sockaddr_in6)){
        const auto *v6=reinterpret_cast<const sockaddr_in6*>(&local);
        ap_address=smartusb::admin_ap_address(v6->sin6_addr.s6_addr,16,ap);
    }
#endif
    if(!ap_address)return false;
    char actual[64]{};
    const size_t length=httpd_req_get_hdr_value_len(req,"X-Test-Admin");
    if(length<8||length>=sizeof(actual)||
       httpd_req_get_hdr_value_str(req,"X-Test-Admin",actual,sizeof(actual))!=ESP_OK||
       strlen(actual)!=length)return false;
    return smartusb::admin_password(actual,length,CONFIG_SMART_USB_POC_AP_PASSWORD);
#endif
}
static cJSON *field_read_json(httpd_req_t *req,size_t limit){
    if(req->content_len==0||req->content_len>limit)return nullptr;
    auto *buf=new(std::nothrow) char[req->content_len+1]{};
    if(!buf)return nullptr;
    size_t off=0;const int64_t deadline=esp_timer_get_time()+5000000;
    while(off<req->content_len&&esp_timer_get_time()<deadline){
        int n=httpd_req_recv(req,buf+off,req->content_len-off);
        if(n<=0)break;
        off+=static_cast<size_t>(n);
    }
    cJSON *root=off==req->content_len&&!memchr(buf,0,off)&&!strstr(buf,"\\u0000")?cJSON_ParseWithLengthOpts(buf,off+1,nullptr,true):nullptr;
    memset(buf,0,req->content_len+1);delete[] buf;
    return root;
}
static bool field_str(const cJSON *root,const char *key,size_t max,char *out,size_t min=0){
    const cJSON *item=cJSON_GetObjectItemCaseSensitive(root,key);
    if(!cJSON_IsString(item)||!item->valuestring)return false;
    size_t n=strlen(item->valuestring);if(n<min||n>max)return false;
    for(size_t i=0;i<n;++i){const unsigned char c=item->valuestring[i];if(c<32||c==127)return false;}
    memcpy(out,item->valuestring,n+1);return true;
}
static bool field_hostname(const char *s){
    size_t n=strlen(s);if(!n||n>31||s[0]=='-'||s[n-1]=='-')return false;
    for(size_t i=0;i<n;++i){char c=s[i];if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'))return false;}
    return true;
}
static esp_err_t field_network_setup(httpd_req_t *req){
    if(!field_request(req)||!field_admin(req))return reply(req,"403 Forbidden","Test administration requires direct AP and its password");
    if(ownership.busy())return reply(req,"409 Conflict","Storage operation active");
    cJSON *root=field_read_json(req,1024);
    char ssid[33]{},password[64]{},hostname[32]{};
    bool valid=cJSON_IsObject(root)&&cJSON_GetArraySize(root)==3&&field_str(root,"ssid",32,ssid,1)&&field_str(root,"password",63,password,8)&&field_str(root,"hostname",31,hostname,1)&&field_hostname(hostname);
    if(root)cJSON_Delete(root);
    if(!valid){memset(password,0,sizeof(password));return reply(req,"400 Bad Request","Invalid test network configuration");}
    if(!field_sta){memset(password,0,sizeof(password));return reply(req,"503 Service Unavailable","STA unavailable");}
    const bool started=field_network_begin(ssid,password,hostname);
    memset(password,0,sizeof(password));
    if(!started)return reply(req,"409 Conflict","Trial unavailable or failed; AP retained");
    return reply(req,"202 Accepted","STA trial requested (60 s); previous RAM configuration restored on timeout. Check status. RAM only.");
}
