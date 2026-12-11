// Isolated HTTPS maintenance probe: no storage routes, no OTA, no legacy HTTP.
// Not a provisioning endpoint. Inputs must already be authorized in secure_cfg.
#include "esp_https_server.h"
#include "mbedtls/sha256.h"
#include "admin_session.hpp"
#include "secure_admin_page.hpp"
#include "https_identity.hpp"
#if defined(CONFIG_SMART_USB_OTA_INTEGRATED) && !defined(SMARTUSB_MDNS_TEST)
#error "Integrated HTTPS requires the pinned mDNS component"
#endif
#ifdef SMARTUSB_MDNS_TEST
#include "mdns.h"
#endif
static smartusb::AdminSession probe_session;
static uint8_t probe_admin_digest[32]{};
static uint8_t probe_cert[4096]{},probe_key[4096]{};
static size_t probe_cert_len=0,probe_key_len=0;
static smartusb::SecureStaStore *probe_store=nullptr;
static std::atomic<bool> probe_tick_queued{false};
static uint64_t probe_now(){return static_cast<uint64_t>(esp_timer_get_time()/1000);}
static bool probe_header(httpd_req_t *req,const char *key,const char *expected){
    char buf[128]{};
    return httpd_req_get_hdr_value_str(req,key,buf,sizeof(buf))==ESP_OK&&strcmp(buf,expected)==0;
}
// Socket destination and peer, not a client-provided interface label.
// Direct local IPv4 transport (including mapped IPv6); stable DNS Host also accepted.
// Overlapping AP/STA networks
// cannot establish a distinct STA proof in this test profile.
static bool probe_ipv4(const sockaddr_storage &s,socklen_t n,uint32_t &out){
    if(s.ss_family==AF_INET&&n>=sizeof(sockaddr_in)){
        out=reinterpret_cast<const sockaddr_in*>(&s)->sin_addr.s_addr;return true;
    }
#if CONFIG_LWIP_IPV6
    if(s.ss_family==AF_INET6&&n>=sizeof(sockaddr_in6)){
        const auto *v=reinterpret_cast<const sockaddr_in6*>(&s);
        const uint8_t prefix[12]={0,0,0,0,0,0,0,0,0,0,255,255};
        if(memcmp(v->sin6_addr.s6_addr,prefix,12)==0){memcpy(&out,v->sin6_addr.s6_addr+12,4);return true;}
    }
#endif
    return false;
}
static bool probe_socket(httpd_req_t *req,bool require_sta,bool require_origin=true){
    sockaddr_storage local{},peer{};socklen_t n=sizeof(local),pn=sizeof(peer);
    const int fd=httpd_req_to_sockfd(req);
    uint32_t dst=0,src=0;
    if(getsockname(fd,reinterpret_cast<sockaddr*>(&local),&n)!=0||
       getpeername(fd,reinterpret_cast<sockaddr*>(&peer),&pn)!=0||
       !probe_ipv4(local,n,dst)||!probe_ipv4(peer,pn,src))return false;
    esp_netif_ip_info_t ap{},sta{};
    const bool ap_ok=field_ap&&esp_netif_is_netif_up(field_ap)&&esp_netif_get_ip_info(field_ap,&ap)==ESP_OK&&ap.ip.addr;
    const bool sta_ok=field_network_connected()&&esp_netif_get_ip_info(field_sta,&sta)==ESP_OK&&sta.ip.addr;
    const bool via_ap=ap_ok&&dst==ap.ip.addr&&(src&ap.netmask.addr)==(ap.ip.addr&ap.netmask.addr);
    const bool via_sta=sta_ok&&ap_ok&&dst==sta.ip.addr&&dst!=ap.ip.addr&&sta.netmask.addr&&ap.netmask.addr&&
        (src&sta.netmask.addr)==(sta.ip.addr&sta.netmask.addr)&&
        (src&ap.netmask.addr)!=(ap.ip.addr&ap.netmask.addr)&&
        (sta.ip.addr&ap.netmask.addr)!=(ap.ip.addr&ap.netmask.addr)&&
        (ap.ip.addr&sta.netmask.addr)!=(sta.ip.addr&sta.netmask.addr);
    if(require_sta?!via_sta:!(via_ap||via_sta))return false;
    esp_ip4_addr_t ip{};ip.addr=dst;
    char address[16]{},host[64]{},origin[80]{};
    snprintf(address,sizeof(address),IPSTR,IP2STR(&ip));
    if(httpd_req_get_hdr_value_str(req,"Host",host,sizeof(host))!=ESP_OK)return false;
#ifdef CONFIG_SMART_USB_OTA_INTEGRATED
    if(!smartusb::https_host_allowed(host,address,via_sta))return false;
#else
    if(strcmp(host,address)!=0)return false;
#endif
    snprintf(origin,sizeof(origin),"https://%s",host);
    return !require_origin||probe_header(req,"Origin",origin);
}
static bool probe_cookie(httpd_req_t *req,char (&token)[65]){
    // One exact cookie only, never accept a substring or duplicate cookie.
    char buf[96]{};
    if(httpd_req_get_hdr_value_str(req,"Cookie",buf,sizeof(buf))!=ESP_OK)return false;
    constexpr char prefix[]="__Host-smartusb=";
    const size_t n=sizeof(prefix)-1;
    const bool valid=memcmp(buf,prefix,n)==0&&strlen(buf)==n+64&&smartusb::hex_token(buf+n,64);
    if(valid)memcpy(token,buf+n,64);
    smartusb::wipe_secret(buf,sizeof(buf));return valid;
}
static void probe_random_hex(char (&out)[65]){
    uint8_t raw[32];esp_fill_random(raw,sizeof(raw));
    constexpr char digits[]="0123456789abcdef";
    for(unsigned i=0;i<32;++i){out[2*i]=digits[raw[i]>>4];out[2*i+1]=digits[raw[i]&15];}
    out[64]=0;smartusb::wipe_secret(raw,sizeof(raw));
}
static esp_err_t probe_reply(httpd_req_t *req,const char *status,const char *body){
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    httpd_resp_set_hdr(req,"X-Content-Type-Options","nosniff");
    return reply(req,status,body);
}
static esp_err_t probe_reject(httpd_req_t *req,const char *status,const char *body){
    probe_reply(req,status,body);return ESP_FAIL; // close if unread body
}
static esp_err_t probe_login(httpd_req_t *req){
    if(!probe_socket(req,false)||!probe_header(req,"Content-Type","text/plain")||req->content_len!=64)
        return probe_reject(req,"400 Bad Request","Invalid login request");
    const auto now=probe_now();
    if(!probe_session.may_login(now))return probe_reject(req,"429 Too Many Requests","Login temporarily blocked");
    char secret[65]{};
    size_t off=0;const uint64_t deadline=now+5000;
    while(off<64&&probe_now()<deadline){
        int n=httpd_req_recv(req,secret+off,64-off);if(n<=0)break;off+=static_cast<size_t>(n);
    }
    uint8_t digest[32]{};
    const bool valid=off==64&&smartusb::hex_token(secret,64)&&
        mbedtls_sha256(reinterpret_cast<const uint8_t*>(secret),64,digest,0)==0&&
        smartusb::equal_secret(reinterpret_cast<const char*>(digest),reinterpret_cast<const char*>(probe_admin_digest),32);
    smartusb::wipe_secret(secret,sizeof(secret));smartusb::wipe_secret(digest,sizeof(digest));
    if(!valid){probe_session.failed_login(probe_now());return probe_reject(req,"403 Forbidden","Login rejected");}
    char session[65]{},csrf[65]{},cookie[160]{},body[128]{};
    probe_random_hex(session);probe_random_hex(csrf);
    const bool issued=probe_session.issue(session,csrf,probe_now());
    if(issued){
        snprintf(cookie,sizeof(cookie),"__Host-smartusb=%s; Path=/; Secure; HttpOnly; SameSite=Strict; Max-Age=300",session);
        snprintf(body,sizeof(body),"{\"csrf\":\"%s\",\"expires_in\":300}",csrf);
    }
    smartusb::wipe_secret(session,sizeof(session));smartusb::wipe_secret(csrf,sizeof(csrf));
    if(!issued)return probe_reject(req,"503 Service Unavailable","Session unavailable");
    httpd_resp_set_hdr(req,"Set-Cookie",cookie);httpd_resp_set_hdr(req,"Cache-Control","no-store");
    httpd_resp_set_type(req,"application/json");
    auto err=httpd_resp_sendstr(req,body);
    smartusb::wipe_secret(cookie,sizeof(cookie));smartusb::wipe_secret(body,sizeof(body));
    if(err!=ESP_OK)probe_session.clear();
    return err;
}
static bool probe_mutation(httpd_req_t *req,bool sta){
    char token[65]{},csrf[65]{};
    const bool valid=probe_cookie(req,token)&&
        httpd_req_get_hdr_value_str(req,"X-CSRF-Token",csrf,sizeof(csrf))==ESP_OK&&
        probe_session.mutation(token,64,csrf,strlen(csrf),probe_socket(req,sta),probe_now());
    smartusb::wipe_secret(token,sizeof(token));smartusb::wipe_secret(csrf,sizeof(csrf));
    return valid;
}
#ifdef CONFIG_SMART_USB_SIGNED_OTA_PROBE
#include "probe_ota.inc"
#endif
static bool probe_read(nvs_handle_t h,const char *key,uint8_t *buf,size_t cap,size_t &len){
    len=cap;
    return nvs_get_blob(h,key,buf,&len)==ESP_OK&&len>0&&len<=cap;
}
#ifdef CONFIG_SMART_USB_OTA_INTEGRATED
#include "secure_tls_renewal.inc"
static bool secure_field_local(httpd_req_t *req){return probe_socket(req,false,false);}
static bool secure_read_admin(httpd_req_t *req){
    char token[65]{};
    const bool valid=probe_socket(req,false,false)&&probe_cookie(req,token)&&probe_session.authorized(token,64,probe_now());
    smartusb::wipe_secret(token,sizeof(token));return valid;
}
static bool secure_field_admin(httpd_req_t *req){
    return req->method==HTTP_GET?secure_read_admin(req):
        (probe_mutation(req,false)&&probe_ota_network_allowed());
}
static bool secure_button_protected_ap(){
    if(!probe_store||!probe_store->ready()||!field_ap)return false;
    wifi_mode_t mode{};wifi_config_t cfg{};
    if(esp_wifi_get_mode(&mode)!=ESP_OK||esp_wifi_get_config(WIFI_IF_AP,&cfg)!=ESP_OK)return false;
    constexpr char name[]="SmartUSB-Secure-Test";
    const auto len=strnlen(reinterpret_cast<const char*>(cfg.ap.password),sizeof(cfg.ap.password));
    const bool protected_ap=cfg.ap.authmode==WIFI_AUTH_WPA2_PSK&&len>=16&&len<=63&&
        cfg.ap.ssid_len==sizeof(name)-1&&memcmp(cfg.ap.ssid,name,sizeof(name)-1)==0;
    smartusb::wipe_secret(&cfg,sizeof(cfg));
    if(!protected_ap)return false;
    if(mode==WIFI_MODE_STA){
        if(esp_wifi_set_mode(WIFI_MODE_APSTA)!=ESP_OK)return false;
    }else if(mode!=WIFI_MODE_AP&&mode!=WIFI_MODE_APSTA)return false;
    esp_netif_ip_info_t info{};
    return esp_netif_get_ip_info(field_ap,&info)==ESP_OK&&info.ip.addr&&esp_netif_is_netif_up(field_ap);
}
static esp_err_t secure_field_status(httpd_req_t *req){
    if(!secure_field_local(req))return probe_reply(req,"403 Forbidden","Local test address required");
    return status_handler(req);
}
static esp_err_t secure_field_diagnostics(httpd_req_t *req){
    if(!secure_read_admin(req))return probe_reply(req,"403 Forbidden","Authentication required");
    return status_handler(req);
}
#endif
static esp_err_t probe_trial(httpd_req_t *req){
#ifdef CONFIG_SMART_USB_SIGNED_OTA_PROBE
    if(!probe_ota_network_allowed())return probe_reject(req,"409 Conflict","OTA maintenance active");
#endif
    if(!probe_mutation(req,false)||!probe_header(req,"Content-Type","application/json"))
        return probe_reject(req,"403 Forbidden","Authentication or origin rejected");
    if(!probe_store||!probe_store->ready()||network_trial||ownership.busy())
        return probe_reject(req,"409 Conflict","Trial unavailable");
    cJSON *root=field_read_json(req,512);
    smartusb::StaProfile p;
    const bool valid=cJSON_IsObject(root)&&cJSON_GetArraySize(root)==3&&
        field_str(root,"ssid",32,p.ssid,1)&&field_str(root,"password",63,p.password,8)&&
        field_str(root,"hostname",31,p.hostname,1)&&smartusb::valid_sta(p);
#ifdef CONFIG_SMART_USB_OTA_INTEGRATED
    const bool identity_ok=strcmp(p.hostname,smartusb::https_identity_label)==0;
#else
    const bool identity_ok=true;
#endif
    if(root){
        auto *pw=cJSON_GetObjectItemCaseSensitive(root,"password");
        if(cJSON_IsString(pw))smartusb::wipe_secret(pw->valuestring,strlen(pw->valuestring));
        cJSON_Delete(root);
    }
    const bool started=valid&&identity_ok&&field_network_begin(p.ssid,p.password,p.hostname,true);
    smartusb::wipe_secret(&p,sizeof(p));
    if(!started)return probe_reject(req,"409 Conflict","Invalid or unavailable trial");
    return probe_reply(req,"202 Accepted","Trial started; authenticate and confirm via STA within 120 s. AP retained.");
}
static esp_err_t probe_confirm(httpd_req_t *req){
#ifdef CONFIG_SMART_USB_SIGNED_OTA_PROBE
    if(!probe_ota_network_allowed())return probe_reject(req,"409 Conflict","OTA maintenance active");
#endif
    const bool auth=!req->content_len&&probe_mutation(req,true);
    const bool current=field_network_connected()&&network_ip_epoch.load()!=network_trial_epoch;
    if(!smartusb::sta_commit_allowed(auth,auth,network_trial&&network_secure_trial,
            field_trial_matches(),current,probe_now(),network_trial_deadline)||
       !probe_store||!probe_store->ready()||ownership.busy())
        return probe_reject(req,"409 Conflict","Authenticated current STA trial required");
    wifi_config_t cfg{};
    smartusb::StaProfile p;
    const char *host=nullptr;
    bool valid=esp_wifi_get_config(WIFI_IF_STA,&cfg)==ESP_OK&&
        esp_netif_get_hostname(field_sta,&host)==ESP_OK&&host&&strlen(host)<sizeof(p.hostname);
    if(valid){
        memcpy(p.ssid,cfg.sta.ssid,sizeof(cfg.sta.ssid));
        memcpy(p.password,cfg.sta.password,sizeof(cfg.sta.password));
        strcpy(p.hostname,host);
        valid=smartusb::valid_sta(p)&&memcmp(cfg.sta.ssid,network_trial_ssid,32)==0;
    }
    smartusb::wipe_secret(&cfg,sizeof(cfg));
    const auto epoch=network_ip_epoch.load();
    valid=valid&&field_network_connected()&&field_trial_matches()&&probe_socket(req,true)&&
        epoch==network_ip_epoch.load()&&probe_now()<network_trial_deadline;
    const auto err=valid?probe_store->save_confirmed(p,true):ESP_ERR_INVALID_STATE;
    smartusb::wipe_secret(&p,sizeof(p));
    if(err!=ESP_OK){
        // An uncertain flash commit is not claimed to have rolled back.
        // Leave AP on and report failure; inspect protected storage on reboot.
        field_network_restore();network_result="SAVE_UNCERTAIN";
        return probe_reject(req,"503 Service Unavailable","Save not confirmed; inspect protected storage");
    }
    network_trial=false;network_secure_trial=false;
    smartusb::wipe_secret(&network_previous,sizeof(network_previous));
    smartusb::wipe_secret(network_previous_host,sizeof(network_previous_host));
    network_result="PERSISTED";
    return probe_reply(req,"200 OK","STA configuration persisted and read back. AP retained.");
}
static esp_err_t probe_cancel(httpd_req_t *req){
#ifdef CONFIG_SMART_USB_SIGNED_OTA_PROBE
    if(!probe_ota_network_allowed())return probe_reject(req,"409 Conflict","OTA maintenance active");
#endif
    if(req->content_len||!probe_mutation(req,false))return probe_reject(req,"403 Forbidden","Cancel rejected");
    if(!network_trial||!network_secure_trial||ownership.busy())return probe_reject(req,"409 Conflict","No active trial");
    if(!field_network_restore())return probe_reject(req,"503 Service Unavailable","Restore failed; inspect device");
    return probe_reply(req,"200 OK","Trial canceled; previous RAM configuration restored");
}
static esp_err_t probe_status(httpd_req_t *req){
    char token[65]{};
    bool valid=probe_socket(req,false,false)&&probe_cookie(req,token)&&probe_session.authorized(token,64,probe_now());
    smartusb::wipe_secret(token,sizeof(token));
    if(!valid)return probe_reply(req,"403 Forbidden","Authentication required");
    esp_netif_ip_info_t info{};char ip[16]="";
    if(field_network_connected()&&esp_netif_get_ip_info(field_sta,&info)==ESP_OK)
        snprintf(ip,sizeof(ip),IPSTR,IP2STR(&info.ip));
    char body[384]{};
    const auto now=probe_now();
    const unsigned remaining=network_trial&&now<network_trial_deadline?static_cast<unsigned>((network_trial_deadline-now+999)/1000):0;
#ifdef CONFIG_SMART_USB_SIGNED_OTA_PROBE
    constexpr const char *ota_enabled="true";
#else
    constexpr const char *ota_enabled="false";
#endif
#ifdef CONFIG_SMART_USB_OTA_INTEGRATED
    const char *identity=smartusb::https_identity_name;
    const char *certificate_state=tls_state;
#else
    const char *identity="";
    const char *certificate_state="UNAVAILABLE";
#endif
    snprintf(body,sizeof(body),"{\"sta_ip\":\"%s\",\"result\":\"%s\",\"trial\":%s,\"ap_retained\":%s,\"remaining_s\":%u,\"msc\":false,\"ota\":%s,\"via_sta\":%s,\"https_name\":\"%s\",\"tls_state\":\"%s\"}",
        ip,network_result,network_trial?"true":"false",field_ap&&esp_netif_is_netif_up(field_ap)?"true":"false",remaining,ota_enabled,probe_socket(req,true,false)?"true":"false",identity,certificate_state);
    httpd_resp_set_type(req,"application/json");httpd_resp_set_hdr(req,"Cache-Control","no-store");
    return httpd_resp_sendstr(req,body);
}
static esp_err_t probe_logout(httpd_req_t *req){
    char token[65]{},csrf[65]{};
    bool valid=!req->content_len&&probe_cookie(req,token)&&
        httpd_req_get_hdr_value_str(req,"X-CSRF-Token",csrf,sizeof(csrf))==ESP_OK&&
        probe_session.mutation(token,64,csrf,strlen(csrf),probe_socket(req,false),probe_now());
    smartusb::wipe_secret(token,sizeof(token));smartusb::wipe_secret(csrf,sizeof(csrf));
    if(!valid)return probe_reject(req,"403 Forbidden","Logout rejected");
    probe_session.clear();
    httpd_resp_set_hdr(req,"Set-Cookie","__Host-smartusb=; Path=/; Secure; HttpOnly; SameSite=Strict; Max-Age=0");
    return probe_reply(req,"200 OK","Logged out");
}
static esp_err_t probe_root(httpd_req_t *req){
    if(!probe_socket(req,false,false))return probe_reply(req,"403 Forbidden","Local test address required");
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    httpd_resp_set_hdr(req,"X-Content-Type-Options","nosniff");
#ifdef CONFIG_SMART_USB_OTA_INTEGRATED
    httpd_resp_set_hdr(req,"Content-Security-Policy","default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; img-src data: blob:; connect-src 'self'; form-action 'none'; base-uri 'none'; frame-ancestors 'none'");
    httpd_resp_set_hdr(req,"Referrer-Policy","no-referrer");
    return field_page_handler(req);
#else
    httpd_resp_set_hdr(req,"Content-Security-Policy","default-src 'none'; script-src 'self'; style-src 'unsafe-inline'; connect-src 'self'; form-action 'none'; base-uri 'none'; frame-ancestors 'none'");
    httpd_resp_set_hdr(req,"Referrer-Policy","no-referrer");
    httpd_resp_set_type(req,"text/html; charset=utf-8");
    return httpd_resp_sendstr(req,smartusb::secure_admin_html);
#endif
}
[[maybe_unused]] static esp_err_t probe_script(httpd_req_t *req){
    if(!probe_socket(req,false,false))return probe_reply(req,"403 Forbidden","Local test address required");
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    httpd_resp_set_hdr(req,"X-Content-Type-Options","nosniff");
    httpd_resp_set_type(req,"application/javascript; charset=utf-8");
    return httpd_resp_sendstr(req,smartusb::secure_admin_js);
}

static void probe_tick_work(void *){
    field_network_tick();
#ifdef CONFIG_SMART_USB_SIGNED_OTA_PROBE
    probe_ota_tick();
#endif
#ifdef CONFIG_SMART_USB_OTA_INTEGRATED
    refresh_field_led();
#endif
    probe_tick_queued.store(false);
}
static void probe_tick(void *server){
    if(probe_tick_queued.exchange(true))return;
    if(httpd_queue_work(static_cast<httpd_handle_t>(server),probe_tick_work,nullptr)!=ESP_OK)
        probe_tick_queued.store(false);
}
static bool start_https_probe(smartusb::SecureStaStore &store){
    nvs_handle_t h;
    if(nvs_open_from_partition("secure_cfg","https_probe",NVS_READONLY,&h)!=ESP_OK)return false;
    uint8_t ap_password[64]{};size_t ap_len=0,digest_len=0;
    bool valid=probe_read(h,"cert",probe_cert,sizeof(probe_cert),probe_cert_len)&&
        probe_read(h,"key",probe_key,sizeof(probe_key),probe_key_len)&&
        probe_read(h,"admin_sha256",probe_admin_digest,sizeof(probe_admin_digest),digest_len)&&digest_len==32&&
        probe_read(h,"ap_password",ap_password,sizeof(ap_password),ap_len)&&ap_len>=16&&ap_len<=63;
    nvs_close(h);
    uint8_t digest_or=0;for(auto b:probe_admin_digest)digest_or|=b;
    valid=valid&&digest_or&&memchr(ap_password,0,ap_len)==nullptr&&
        probe_cert[probe_cert_len-1]==0&&probe_key[probe_key_len-1]==0;
    if(!valid){smartusb::wipe_secret(ap_password,sizeof(ap_password));smartusb::wipe_secret(probe_key,sizeof(probe_key));smartusb::wipe_secret(probe_admin_digest,sizeof(probe_admin_digest));return false;}
#ifdef CONFIG_SMART_USB_OTA_INTEGRATED
    if(!tls_load_boot()){
        smartusb::wipe_secret(ap_password,sizeof(ap_password));smartusb::wipe_secret(probe_key,sizeof(probe_key));
        smartusb::wipe_secret(probe_admin_digest,sizeof(probe_admin_digest));return false;
    }
#endif
    // Protected AP remains active throughout STA trial and confirmation.
    if(!ok(esp_netif_init(),"Probe netif")||!ok(esp_event_loop_create_default(),"Probe event loop")){
        smartusb::wipe_secret(ap_password,sizeof(ap_password));return false;
    }
    field_ap=esp_netif_create_default_wifi_ap();
    field_sta=esp_netif_create_default_wifi_sta();
    wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();init.nvs_enable=0;
    wifi_config_t cfg{};
    constexpr char name[]="SmartUSB-Secure-Test";
    memcpy(cfg.ap.ssid,name,sizeof(name)-1);cfg.ap.ssid_len=sizeof(name)-1;
    memcpy(cfg.ap.password,ap_password,ap_len);
    cfg.ap.authmode=WIFI_AUTH_WPA2_PSK;cfg.ap.max_connection=1;cfg.ap.channel=1;
    smartusb::wipe_secret(ap_password,sizeof(ap_password));
#ifdef CONFIG_SMART_USB_OTA_INTEGRATED
    const char *default_hostname=smartusb::https_identity_label;
#else
    const char *default_hostname="smartusb-test";
#endif
    bool up=field_ap&&field_sta&&esp_netif_set_hostname(field_sta,default_hostname)==ESP_OK&&esp_wifi_init(&init)==ESP_OK&&esp_wifi_set_storage(WIFI_STORAGE_RAM)==ESP_OK&&
        esp_wifi_set_mode(WIFI_MODE_AP)==ESP_OK&&esp_wifi_set_config(WIFI_IF_AP,&cfg)==ESP_OK;
    smartusb::wipe_secret(&cfg,sizeof(cfg));
    if(!up||esp_event_handler_register(WIFI_EVENT,ESP_EVENT_ANY_ID,field_network_event,nullptr)!=ESP_OK||
       esp_event_handler_register(IP_EVENT,ESP_EVENT_ANY_ID,field_network_event,nullptr)!=ESP_OK||
       esp_wifi_start()!=ESP_OK){esp_wifi_stop();return false;}
    network_event_ready=true;probe_store=&store;
#ifdef SMARTUSB_MDNS_TEST
    // mDNS discovery is convenience only. The AP IP and externally resolved
    // stable name remain available if multicast is prohibited or init fails.
    if(mdns_init()==ESP_OK){
        if(mdns_hostname_set(smartusb::https_identity_label)!=ESP_OK||
           mdns_service_add("Smart USB Manager","_https","_tcp",443,nullptr,0)!=ESP_OK){
            mdns_free();ESP_LOGW(TAG,"mDNS unavailable; use local DNS or hosts mapping");
        }
    }else ESP_LOGW(TAG,"mDNS unavailable; use local DNS or hosts mapping");
#endif
    smartusb::StaProfile saved;
    const auto load=store.load(saved);
    if(load==ESP_OK){
#ifdef CONFIG_SMART_USB_OTA_INTEGRATED
        // Normalize pre-identity saved profiles in RAM; confirm again to persist.
        if(strcmp(saved.hostname,default_hostname)!=0){
            strcpy(saved.hostname,default_hostname);
            network_result="RECONFIRM_HOSTNAME";
        }
#endif
        wifi_config_t sta{};
        memcpy(sta.sta.ssid,saved.ssid,strlen(saved.ssid));
        memcpy(sta.sta.password,saved.password,strlen(saved.password));
        sta.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;
        network_configured=esp_netif_set_hostname(field_sta,saved.hostname)==ESP_OK&&
            esp_wifi_set_mode(WIFI_MODE_APSTA)==ESP_OK&&esp_wifi_set_config(WIFI_IF_STA,&sta)==ESP_OK;
        smartusb::wipe_secret(&sta,sizeof(sta));
        if(network_configured){
            network_attempted=true;network_last_attempt=probe_now();
            esp_wifi_connect();if(strcmp(network_result,"RECONFIRM_HOSTNAME")!=0)network_result="LOADED";
        }else{esp_wifi_set_mode(WIFI_MODE_AP);network_result="LOAD_CONFIG_FAILED";}
    }else if(load!=ESP_ERR_NVS_NOT_FOUND)network_result="LOAD_FAILED";
    smartusb::wipe_secret(&saved,sizeof(saved));
    network_policy.reset(probe_now());
    httpd_ssl_config_t ssl=HTTPD_SSL_CONFIG_DEFAULT();
    ssl.servercert=probe_cert;ssl.servercert_len=probe_cert_len;
    ssl.prvtkey_pem=probe_key;ssl.prvtkey_len=probe_key_len;
    ssl.httpd.max_open_sockets=2;ssl.httpd.max_uri_handlers=36;
    ssl.httpd.recv_wait_timeout=5;ssl.httpd.send_wait_timeout=5;
    ssl.httpd.stack_size=12288;ssl.session_tickets=false;ssl.tls_handshake_timeout_ms=5000;
    httpd_handle_t server=nullptr;
    if(httpd_ssl_start(&server,&ssl)!=ESP_OK){esp_wifi_stop();return false;}
    const struct {const char *path;httpd_method_t method;esp_err_t(*fn)(httpd_req_t*);} routes[]={
        {"/",HTTP_GET,probe_root},
#ifdef CONFIG_SMART_USB_OTA_INTEGRATED
        {"/report",HTTP_GET,probe_root},{"/diagnostics",HTTP_GET,secure_field_diagnostics},
        {"/api/status",HTTP_GET,secure_field_status},
        {"/api/consult",HTTP_POST,consult_handler},{"/api/return",HTTP_POST,return_handler},
        {"/api/field/list",HTTP_GET,field_list_handler},{"/api/field/file",HTTP_GET,field_file_handler},
        {"/api/field/settings",HTTP_GET,field_settings_get},{"/api/field/settings",HTTP_POST,field_settings_post},
        {"/api/field/device-settings",HTTP_GET,field_device_get},{"/api/field/device-settings",HTTP_POST,field_device_post},
        {"/api/field/archive-test",HTTP_POST,field_archive_test_handler},{"/api/field/smb-test",HTTP_POST,field_smb_test_handler},
        {"/api/field/smb-config-test",HTTP_POST,field_smb_config_handler},
#else
        {"/admin.js",HTTP_GET,probe_script},
#endif
        {"/api/admin/login",HTTP_POST,probe_login},
        {"/api/admin/status",HTTP_GET,probe_status},{"/api/admin/logout",HTTP_POST,probe_logout},
        {"/api/admin/network/trial",HTTP_POST,probe_trial},{"/api/admin/network/confirm",HTTP_POST,probe_confirm},
        {"/api/admin/network/cancel",HTTP_POST,probe_cancel},
#ifdef CONFIG_SMART_USB_OTA_INTEGRATED
        {"/api/admin/tls/stage",HTTP_POST,tls_stage_handler},
        {"/api/admin/tls/confirm",HTTP_POST,tls_confirm_handler},
        {"/api/admin/tls/cancel",HTTP_POST,tls_cancel_handler},
#endif
#ifdef CONFIG_SMART_USB_SIGNED_OTA_PROBE
        {"/api/admin/firmware",HTTP_GET,probe_ota_status},
        {"/api/admin/firmware/maintenance",HTTP_POST,probe_ota_enter},
        {"/api/admin/firmware/upload",HTTP_POST,probe_ota_upload},
        {"/api/admin/firmware/cancel",HTTP_POST,probe_ota_cancel},
        {"/api/admin/firmware/reboot",HTTP_POST,probe_ota_reboot},
        {"/api/admin/firmware/confirm",HTTP_POST,probe_ota_confirm},
        {"/api/admin/firmware/acknowledge",HTTP_POST,probe_ota_ack},
#ifdef CONFIG_SMART_USB_OTA_INTEGRATED
        {"/api/admin/firmware/release",HTTP_POST,probe_ota_release},
#endif
#endif
    };
    for(const auto &r:routes){
        httpd_uri_t u{};u.uri=r.path;u.method=r.method;u.handler=r.fn;
        if(httpd_register_uri_handler(server,&u)!=ESP_OK){httpd_ssl_stop(server);esp_wifi_stop();return false;}
    }
    esp_timer_create_args_t tick{};tick.callback=probe_tick;tick.arg=server;tick.name="secure_net";
    esp_timer_handle_t handle=nullptr;
    if(esp_timer_create(&tick,&handle)!=ESP_OK){httpd_ssl_stop(server);esp_wifi_stop();return false;}
    if(esp_timer_start_periodic(handle,500000)!=ESP_OK){esp_timer_delete(handle);httpd_ssl_stop(server);esp_wifi_stop();return false;}
#ifdef CONFIG_SMART_USB_OTA_INTEGRATED
    device_tick_ready=true;field_button_start(server);
    ESP_LOGI(TAG,"Integrated HTTPS PC-test candidate; no HTTP fallback");
#else
    ESP_LOGI(TAG,"Isolated HTTPS probe started; no HTTP fallback, no MSC");
#endif
    return true;
}
