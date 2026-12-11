// Isolated HTTPS maintenance probe: no storage routes, no OTA, no legacy HTTP.
// Not a provisioning endpoint. Inputs must already be authorized in secure_cfg.
#include "esp_https_server.h"
#include "mbedtls/sha256.h"
#include "admin_session.hpp"
static smartusb::AdminSession probe_session;
static uint8_t probe_admin_digest[32]{};
static uint8_t probe_cert[4096]{},probe_key[4096]{};
static size_t probe_cert_len=0,probe_key_len=0;
static constexpr const char *PROBE_ORIGIN="https://192.168.4.1";
static uint64_t probe_now(){return static_cast<uint64_t>(esp_timer_get_time()/1000);}
static bool probe_header(httpd_req_t *req,const char *key,const char *expected){
    char buf[128]{};
    return httpd_req_get_hdr_value_str(req,key,buf,sizeof(buf))==ESP_OK&&strcmp(buf,expected)==0;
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
    if(!probe_header(req,"Origin",PROBE_ORIGIN)||!probe_header(req,"Content-Type","text/plain")||req->content_len!=64)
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
static esp_err_t probe_status(httpd_req_t *req){
    char token[65]{};
    bool valid=probe_cookie(req,token)&&probe_session.authorized(token,64,probe_now());
    smartusb::wipe_secret(token,sizeof(token));
    if(!valid)return probe_reply(req,"403 Forbidden","Authentication required");
    return probe_reply(req,"200 OK","HTTPS maintenance probe; MSC disabled; no OTA");
}
static esp_err_t probe_logout(httpd_req_t *req){
    char token[65]{},csrf[65]{};
    bool valid=!req->content_len&&probe_cookie(req,token)&&
        httpd_req_get_hdr_value_str(req,"X-CSRF-Token",csrf,sizeof(csrf))==ESP_OK&&
        probe_session.mutation(token,64,csrf,strlen(csrf),probe_header(req,"Origin",PROBE_ORIGIN),probe_now());
    smartusb::wipe_secret(token,sizeof(token));smartusb::wipe_secret(csrf,sizeof(csrf));
    if(!valid)return probe_reject(req,"403 Forbidden","Logout rejected");
    probe_session.clear();
    httpd_resp_set_hdr(req,"Set-Cookie","__Host-smartusb=; Path=/; Secure; HttpOnly; SameSite=Strict; Max-Age=0");
    return probe_reply(req,"200 OK","Logged out");
}
static esp_err_t probe_root(httpd_req_t *req){
    // No browser script, no open CORS, no provisioning, no unprotected secrets.
    return probe_reply(req,"200 OK","Smart USB Manager HTTPS maintenance probe. Authenticated status only.");
}
static bool probe_read(nvs_handle_t h,const char *key,uint8_t *buf,size_t cap,size_t &len){
    len=cap;
    return nvs_get_blob(h,key,buf,&len)==ESP_OK&&len>0&&len<=cap;
}
static bool start_https_probe(){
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
    // Open only the isolated AP, using a previously provisioned secret, no STA.
    if(!ok(esp_netif_init(),"Probe netif")||!ok(esp_event_loop_create_default(),"Probe event loop")){
        smartusb::wipe_secret(ap_password,sizeof(ap_password));return false;
    }
    field_ap=esp_netif_create_default_wifi_ap();
    wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();
    wifi_config_t cfg{};
    constexpr char name[]="SmartUSB-Secure-Test";
    memcpy(cfg.ap.ssid,name,sizeof(name)-1);cfg.ap.ssid_len=sizeof(name)-1;
    memcpy(cfg.ap.password,ap_password,ap_len);
    cfg.ap.authmode=WIFI_AUTH_WPA2_PSK;cfg.ap.max_connection=1;cfg.ap.channel=1;
    smartusb::wipe_secret(ap_password,sizeof(ap_password));
    bool up=field_ap&&esp_wifi_init(&init)==ESP_OK&&esp_wifi_set_storage(WIFI_STORAGE_RAM)==ESP_OK&&
        esp_wifi_set_mode(WIFI_MODE_AP)==ESP_OK&&esp_wifi_set_config(WIFI_IF_AP,&cfg)==ESP_OK;
    smartusb::wipe_secret(&cfg,sizeof(cfg));
    if(!up||esp_wifi_start()!=ESP_OK){esp_wifi_stop();return false;}
    httpd_ssl_config_t ssl=HTTPD_SSL_CONFIG_DEFAULT();
    ssl.servercert=probe_cert;ssl.servercert_len=probe_cert_len;
    ssl.prvtkey_pem=probe_key;ssl.prvtkey_len=probe_key_len;
    ssl.httpd.max_open_sockets=2;ssl.httpd.max_uri_handlers=5;
    ssl.httpd.stack_size=12288;ssl.session_tickets=false;ssl.tls_handshake_timeout_ms=5000;
    httpd_handle_t server=nullptr;
    if(httpd_ssl_start(&server,&ssl)!=ESP_OK){esp_wifi_stop();return false;}
    const struct {const char *path;httpd_method_t method;esp_err_t(*fn)(httpd_req_t*);} routes[]={
        {"/",HTTP_GET,probe_root},{"/api/admin/login",HTTP_POST,probe_login},
        {"/api/admin/status",HTTP_GET,probe_status},{"/api/admin/logout",HTTP_POST,probe_logout}
    };
    for(const auto &r:routes){
        httpd_uri_t u{};u.uri=r.path;u.method=r.method;u.handler=r.fn;
        if(httpd_register_uri_handler(server,&u)!=ESP_OK){httpd_ssl_stop(server);esp_wifi_stop();return false;}
    }
    ESP_LOGI(TAG,"Isolated HTTPS probe started; no HTTP fallback, no MSC");
    return true;
}
