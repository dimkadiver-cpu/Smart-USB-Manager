// Isolated AP-only commissioning adapter. No STA, USB/FAT, report, SMB I/O,
// firmware routes or release. All mutable state belongs to HTTP server task.
#include "c3_access_policy.hpp"
#include "c3_http_session.hpp"
#include "bootloader_random.h"
#include "esp_mac.h"

static smartusb::c3::ConfigStore c3_setup_store;
static smartusb::c3::FactoryRecord c3_factory;
static smartusb::c3::PreAuth c3_preauth;
static smartusb::AdminSession c3_admin;
static char c3_ap_name[22]{};
static std::atomic<bool> c3_rf_ready{false};
static bool c3_show_secret=false;
static uint64_t c3_display_until=0;
static std::atomic<bool> c3_tick_pending{false};
static uint64_t c3_now(){return static_cast<uint64_t>(esp_timer_get_time()/1000);}
static bool c3_random_hex(char (&out)[65]){
    if(!c3_rf_ready)return false;
    uint8_t bytes[32]{};
    esp_fill_random(bytes,sizeof(bytes));
    const bool good=smartusb::c3::nonzero(bytes,sizeof(bytes));
    if(good)for(size_t i=0;i<sizeof(bytes);++i){
        out[2*i]=smartusb::c3::hex_digit(bytes[i]>>4);
        out[2*i+1]=smartusb::c3::hex_digit(bytes[i]);
    }
    out[64]=0;smartusb::wipe_secret(bytes,sizeof(bytes));return good;
}
static bool c3_header(httpd_req_t *req,const char *name,const char *value){
    char buf[96]{};
    return httpd_req_get_hdr_value_str(req,name,buf,sizeof(buf))==ESP_OK&&strcmp(buf,value)==0;
}
static bool c3_ipv4(const sockaddr_storage &s,socklen_t n,uint32_t &out){
    if(s.ss_family==AF_INET&&n>=sizeof(sockaddr_in)){
        out=reinterpret_cast<const sockaddr_in*>(&s)->sin_addr.s_addr;return true;
    }
#if CONFIG_LWIP_IPV6
    if(s.ss_family==AF_INET6&&n>=sizeof(sockaddr_in6)){
        const auto *v=reinterpret_cast<const sockaddr_in6*>(&s);
        constexpr uint8_t prefix[12]={0,0,0,0,0,0,0,0,0,0,255,255};
        if(memcmp(v->sin6_addr.s6_addr,prefix,12)==0){
            memcpy(&out,v->sin6_addr.s6_addr+12,4);return true;
        }
    }
#endif
    return false;
}
static smartusb::c3::Facts c3_request(httpd_req_t *req,uint32_t &src,uint32_t &dst){
    using namespace smartusb::c3;
    Facts f;
    sockaddr_storage a{},b{};socklen_t an=sizeof(a),bn=sizeof(b);
    const int fd=httpd_req_to_sockfd(req);
    esp_netif_ip_info_t info{};wifi_mode_t mode{};wifi_config_t cfg{};
    if(!c3_rf_ready||!field_ap||!esp_netif_is_netif_up(field_ap)||
       esp_wifi_get_mode(&mode)!=ESP_OK||mode!=WIFI_MODE_AP||
       esp_netif_get_ip_info(field_ap,&info)!=ESP_OK||!info.ip.addr||!info.netmask.addr||
       getsockname(fd,reinterpret_cast<sockaddr*>(&a),&an)!=0||
       getpeername(fd,reinterpret_cast<sockaddr*>(&b),&bn)!=0||
       !c3_ipv4(a,an,dst)||!c3_ipv4(b,bn,src)||!src||src==dst||dst!=info.ip.addr||
       (src&info.netmask.addr)!=(dst&info.netmask.addr)||
       esp_wifi_get_config(WIFI_IF_AP,&cfg)!=ESP_OK)return f;
    const size_t plen=strlen(c3_factory.ap_password);
    const bool protected_ap=plen>=8&&plen<=63&&cfg.ap.authmode==WIFI_AUTH_WPA2_PSK&&
        cfg.ap.ssid_len==strlen(c3_ap_name)&&memcmp(cfg.ap.ssid,c3_ap_name,cfg.ap.ssid_len)==0&&
        strnlen(reinterpret_cast<const char*>(cfg.ap.password),sizeof(cfg.ap.password))==plen&&
        smartusb::equal_secret(reinterpret_cast<const char*>(cfg.ap.password),c3_factory.ap_password,plen);
    smartusb::wipe_secret(&cfg,sizeof(cfg));
    if(!protected_ap)return f;
    f.interface=Interface::AP;f.local_verified=true;f.protected_ap=true;
    char address[16]{},origin[32]{};
    snprintf(address,sizeof(address),IPSTR,IP2STR(&info.ip));
    snprintf(origin,sizeof(origin),"http://%s",address);
    f.host_valid=c3_header(req,"Host",address);
    f.origin_valid=c3_header(req,"Origin",origin);
    f.configured=c3_factory.admin_configured;f.factory_setup=!f.configured;
    return f;
}
static esp_err_t c3_response(httpd_req_t *req,const char *status,const char *body,const char *type="text/plain"){
    httpd_resp_set_status(req,status);httpd_resp_set_type(req,type);
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    httpd_resp_set_hdr(req,"X-Content-Type-Options","nosniff");
    httpd_resp_set_hdr(req,"Referrer-Policy","no-referrer");
    httpd_resp_set_hdr(req,"X-Frame-Options","DENY");
    return httpd_resp_sendstr(req,body);
}
static esp_err_t c3_reject(httpd_req_t *req,const char *status,const char *body){
    c3_response(req,status,body);return ESP_FAIL; // close if unread request body
}
static bool c3_session_facts(httpd_req_t *req,smartusb::c3::Facts &f){
    char cookie[128]{},token[65]{},csrf[65]{};
    const bool parsed=httpd_req_get_hdr_value_str(req,"Cookie",cookie,sizeof(cookie))==ESP_OK&&
        smartusb::c3::c3_cookie(cookie,token);
    f.admin_session=parsed&&c3_admin.authorized(token,64,c3_now());
    f.csrf_valid=f.admin_session&&httpd_req_get_hdr_value_str(req,"X-CSRF-Token",csrf,sizeof(csrf))==ESP_OK&&
        c3_admin.mutation(token,64,csrf,strlen(csrf),f.origin_valid,c3_now());
    smartusb::wipe_secret(cookie,sizeof(cookie));smartusb::wipe_secret(token,sizeof(token));
    smartusb::wipe_secret(csrf,sizeof(csrf));return f.admin_session;
}
static bool c3_pre_facts(httpd_req_t *req,smartusb::c3::Facts &f,uint32_t src,uint32_t dst){
    char token[65]{};
    f.csrf_valid=f.local_verified&&f.host_valid&&f.origin_valid&&
        httpd_req_get_hdr_value_str(req,"X-C3-Challenge",token,sizeof(token))==ESP_OK&&
        c3_preauth.consume(token,strlen(token),src,dst,c3_now());
    smartusb::wipe_secret(token,sizeof(token));return f.csrf_valid;
}
static bool c3_read_password(httpd_req_t *req,char (&password)[64],size_t &n){
    n=req->content_len;
    if(n<8||n>63||!c3_header(req,"Content-Type","text/plain")||
       httpd_req_get_hdr_value_len(req,"Transfer-Encoding"))return false;
    size_t off=0;const uint64_t deadline=c3_now()+5000;
    while(off<n&&c3_now()<deadline){
        int count=httpd_req_recv(req,password+off,n-off);if(count<=0)break;
        off+=static_cast<size_t>(count);
    }
    return off==n&&smartusb::c3::valid_admin_password(password,n);
}
static void c3_hide_setup(){
    // Also transition from ordinary SETUP to HOLD/RECOVERY if admin
    // completes setup after the credential display has already expired.
    c3_show_secret=false;
    const auto mode=c3_factory.admin_configured?smartusb::PanelMode::RECOVERY:smartusb::PanelMode::SETUP;
    field_lcd.show(mode,"192.168.4.1","SD ?","AP");
    const auto style=smartusb::panel_style(mode);
    field_led.color(style.r,style.g,style.b);
}
static esp_err_t c3_root(httpd_req_t *req){
    uint32_t src=0,dst=0;auto f=c3_request(req,src,dst);
    if(!smartusb::c3::allows(smartusb::c3::Access::LOCAL_PAGE,f))return c3_reject(req,"403 Forbidden","Local AP required");
    // Minimal commissioning UI only; the approved operator mockup is untouched.
    static constexpr char page[]=R"HTML(<!doctype html><html lang="it"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Smart USB - Configurazione di prova</title><h1>Configurazione Smart USB</h1>
<p>Collaudo AP isolato. USB, rete aziendale e aggiornamenti disabilitati.</p>
<p id="state"></p><form id="form"><label>Password amministratore (8-63 byte) <input id="pw" type="password" autocomplete="off" required minlength="8" maxlength="63"></label>
<button>Conferma</button></form><button id="logout" hidden>Esci</button><p id="result" role="status"></p>
<script>
const state=document.getElementById('state'),result=document.getElementById('result'),pw=document.getElementById('pw'),form=document.getElementById('form'),logout=document.getElementById('logout');let csrf='',configured=false,pending=null;
async function challenge(){const r=await fetch('/api/c3/challenge',{headers:{'X-C3-Request':'yes'},cache:'no-store'});if(!r.ok)throw Error('Richiesta non disponibile');return r.json()}
async function refresh(){try{const j=await challenge();pending=j;configured=j.configured;state.textContent=configured?'Accesso amministratore':'Imposta la password amministratore';return j}catch(e){result.textContent=e.message;throw e}}
form.onsubmit=async e=>{e.preventDefault();let password=pw.value;pw.value='';try{const j=pending||await refresh();pending=null;const r=await fetch(configured?'/api/admin/login':'/api/admin/setup',{method:'POST',headers:{'Content-Type':'text/plain','X-C3-Challenge':j.challenge},body:password});password='';if(!r.ok){result.textContent='Operazione rifiutata ('+r.status+'). Riprova.';return}if(!configured){result.textContent='Password impostata. Accedi con la nuova password.';configured=true;state.textContent='Accesso amministratore';return}const v=await r.json();csrf=v.csrf;logout.hidden=false;result.textContent='Accesso effettuato'}catch(e){result.textContent='Esito non verificato'}finally{password=''}};
logout.onclick=async()=>{try{const r=await fetch('/api/admin/logout',{method:'POST',headers:{'X-CSRF-Token':csrf}});result.textContent=r.ok?'Sessione terminata':'Esito non verificato'}catch(e){result.textContent='Esito non verificato'}csrf='';logout.hidden=true};
refresh().catch(()=>{});
</script></html>)HTML";
    // No persistent browser storage or third party resources.
    httpd_resp_set_hdr(req,"Content-Security-Policy","default-src 'none'; script-src 'unsafe-inline'; connect-src 'self'; form-action 'none'; frame-ancestors 'none'");
    return c3_response(req,"200 OK",page,"text/html; charset=utf-8");
}
static esp_err_t c3_challenge(httpd_req_t *req){
    uint32_t src=0,dst=0;auto f=c3_request(req,src,dst);
    if(!smartusb::c3::allows(smartusb::c3::Access::LOCAL_PAGE,f)||
       !c3_header(req,"X-C3-Request","yes")||req->content_len)
        return c3_reject(req,"403 Forbidden","Local request required");
    char token[65]{},body[128]{};
    if(!c3_random_hex(token)||!c3_preauth.issue(token,src,dst,c3_now())){
        smartusb::wipe_secret(token,sizeof(token));return c3_reject(req,"429 Too Many Requests","Retry after challenge expiry");
    }
    snprintf(body,sizeof(body),"{\"challenge\":\"%s\",\"configured\":%s}",token,f.configured?"true":"false");
    smartusb::wipe_secret(token,sizeof(token));
    auto err=c3_response(req,"200 OK",body,"application/json");
    smartusb::wipe_secret(body,sizeof(body));return err;
}
static esp_err_t c3_setup(httpd_req_t *req){
    uint32_t src=0,dst=0;auto f=c3_request(req,src,dst);c3_pre_facts(req,f,src,dst);
    if(!smartusb::c3::allows(smartusb::c3::Access::SETUP,f))
        return c3_reject(req,"403 Forbidden","Protected setup required");
    char password[64]{};size_t n=0;uint8_t salt[smartusb::c3::admin_salt_bytes]{};
    auto next=c3_factory;
    bool valid=c3_read_password(req,password,n);
    if(valid){esp_fill_random(salt,sizeof(salt));valid=smartusb::c3::set_admin_digest(next,password,n,salt);}
    smartusb::wipe_secret(password,sizeof(password));smartusb::wipe_secret(salt,sizeof(salt));
    if(!valid){smartusb::wipe_secret(&next,sizeof(next));return c3_reject(req,"400 Bad Request","Invalid password");}
    if(!c3_setup_store.configure_admin(next,true)){
        smartusb::wipe_secret(&next,sizeof(next));c3_rf_ready=false;esp_wifi_stop();
        return c3_reject(req,"503 Service Unavailable","Storage result uncertain; restart for recovery");
    }
    c3_factory=next;smartusb::wipe_secret(&next,sizeof(next));
    c3_admin.clear();c3_preauth.clear();c3_hide_setup();
    return c3_response(req,"200 OK","Admin configured; login required");
}
static esp_err_t c3_login(httpd_req_t *req){
    uint32_t src=0,dst=0;auto f=c3_request(req,src,dst);c3_pre_facts(req,f,src,dst);
    if(!smartusb::c3::allows(smartusb::c3::Access::ADMIN_LOGIN,f))
        return c3_reject(req,"403 Forbidden","Login rejected");
    if(!c3_admin.may_login(c3_now()))return c3_reject(req,"429 Too Many Requests","Login temporarily blocked");
    char password[64]{};size_t n=0;
    const bool valid=c3_read_password(req,password,n)&&smartusb::c3::verify_admin(c3_factory,password,n);
    smartusb::wipe_secret(password,sizeof(password));
    if(!valid){c3_admin.failed_login(c3_now());return c3_reject(req,"403 Forbidden","Login rejected");}
    char session[65]{},csrf[65]{},cookie[160]{},body[128]{};
    const bool issued=c3_random_hex(session)&&c3_random_hex(csrf)&&c3_admin.issue(session,csrf,c3_now());
    if(issued){
        snprintf(cookie,sizeof(cookie),"smartusb_c3=%s; Path=/; HttpOnly; SameSite=Strict; Max-Age=300",session);
        snprintf(body,sizeof(body),"{\"csrf\":\"%s\",\"expires_in\":300}",csrf);
    }
    smartusb::wipe_secret(session,sizeof(session));smartusb::wipe_secret(csrf,sizeof(csrf));
    if(!issued)return c3_reject(req,"503 Service Unavailable","Session unavailable");
    httpd_resp_set_hdr(req,"Set-Cookie",cookie);
    auto err=c3_response(req,"200 OK",body,"application/json");
    smartusb::wipe_secret(cookie,sizeof(cookie));smartusb::wipe_secret(body,sizeof(body));
    if(err!=ESP_OK)c3_admin.clear();
    return err;
}
static esp_err_t c3_logout(httpd_req_t *req){
    uint32_t src=0,dst=0;auto f=c3_request(req,src,dst);c3_session_facts(req,f);
    if(req->content_len||!smartusb::c3::allows(smartusb::c3::Access::ADMIN_WRITE,f))
        return c3_reject(req,"403 Forbidden","Session rejected");
    c3_admin.clear();
    httpd_resp_set_hdr(req,"Set-Cookie","smartusb_c3=; Path=/; HttpOnly; SameSite=Strict; Max-Age=0");
    return c3_response(req,"200 OK","Logged out");
}
static esp_err_t c3_admin_status(httpd_req_t *req){
    uint32_t src=0,dst=0;auto f=c3_request(req,src,dst);c3_session_facts(req,f);
    if(!smartusb::c3::allows(smartusb::c3::Access::ADMIN_READ,f))return c3_reject(req,"403 Forbidden","Session required");
    return c3_response(req,"200 OK","{\"configured\":true,\"profile\":\"c3f-setup\",\"storage_enabled\":false}","application/json");
}
static void c3_tick_work(void *){
    if(c3_show_secret&&c3_now()>=c3_display_until)c3_hide_setup();
    c3_tick_pending.store(false);
}
static void c3_tick(void *arg){
    if(c3_tick_pending.exchange(true))return;
    if(httpd_queue_work(static_cast<httpd_handle_t>(arg),c3_tick_work,nullptr)!=ESP_OK)
        c3_tick_pending.store(false);
}
static bool c3_start_setup(){
    using namespace smartusb::c3;
    if(!field_lcd.ready())return false;
    const auto state=ensure_factory(c3_setup_store,c3_factory,[](uint8_t *p,size_t n){
        // ESP-IDF 5.5: RF is not initialized; temporarily enable SAR entropy.
        bootloader_random_enable();esp_fill_random(p,n);bootloader_random_disable();return true;
    });
    if(state==SetupState::RECOVERY)return false;
    uint8_t mac[6]{};
    if(esp_read_mac(mac,ESP_MAC_WIFI_SOFTAP)!=ESP_OK||!ap_ssid(mac,c3_ap_name))return false;
    if(esp_netif_init()!=ESP_OK||esp_event_loop_create_default()!=ESP_OK)return false;
    field_ap=esp_netif_create_default_wifi_ap();if(!field_ap)return false;
    esp_netif_ip_info_t ap_info{};
    if(esp_netif_get_ip_info(field_ap,&ap_info)!=ESP_OK||
       ap_info.ip.addr!=inet_addr("192.168.4.1"))return false;
    wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();init.nvs_enable=0;
    if(esp_wifi_init(&init)!=ESP_OK||esp_wifi_set_storage(WIFI_STORAGE_RAM)!=ESP_OK||
       esp_wifi_set_mode(WIFI_MODE_AP)!=ESP_OK)return false;
    wifi_config_t cfg{};
    memcpy(cfg.ap.ssid,c3_ap_name,strlen(c3_ap_name));cfg.ap.ssid_len=strlen(c3_ap_name);
    memcpy(cfg.ap.password,c3_factory.ap_password,strlen(c3_factory.ap_password));
    cfg.ap.channel=1;cfg.ap.max_connection=4;cfg.ap.authmode=WIFI_AUTH_WPA2_PSK;
    const bool applied=esp_wifi_set_config(WIFI_IF_AP,&cfg)==ESP_OK;
    smartusb::wipe_secret(&cfg,sizeof(cfg));
    if(!applied||esp_wifi_start()!=ESP_OK)return false;
    c3_rf_ready=true;
    httpd_config_t config=HTTPD_DEFAULT_CONFIG();config.stack_size=12288;config.max_uri_handlers=8;
    config.recv_wait_timeout=5;config.send_wait_timeout=5;
    httpd_handle_t server=nullptr;
    if(httpd_start(&server,&config)!=ESP_OK){c3_rf_ready=false;esp_wifi_stop();return false;}
    esp_timer_handle_t setup_timer=nullptr;
    if(state==SetupState::NEED_ADMIN){
        // Arm hiding before rendering. If it cannot be scheduled, fail closed.
        esp_timer_create_args_t args{};args.callback=c3_tick;args.arg=server;args.name="c3_setup_lcd";
        esp_timer_handle_t &handle=setup_timer;
        if(esp_timer_create(&args,&handle)!=ESP_OK){
            httpd_stop(server);c3_rf_ready=false;esp_wifi_stop();return false;
        }
        c3_display_until=c3_now()+120000;
        c3_show_secret=true;
        const auto setup_style=smartusb::panel_style(smartusb::PanelMode::SETUP);
        field_led.color(setup_style.r,setup_style.g,setup_style.b);
        if(!field_lcd.show_factory_setup(c3_ap_name,c3_factory.ap_password)){
            c3_hide_setup();esp_timer_delete(handle);httpd_stop(server);c3_rf_ready=false;esp_wifi_stop();return false;
        }
    }else{
        field_lcd.show(smartusb::PanelMode::RECOVERY,"192.168.4.1","SD ?","AP");
        const auto style=smartusb::panel_style(smartusb::PanelMode::RECOVERY);
        field_led.color(style.r,style.g,style.b);
    }
    const struct {const char *path;httpd_method_t method;esp_err_t (*fn)(httpd_req_t *);} routes[]={
        {"/",HTTP_GET,c3_root},{"/api/c3/challenge",HTTP_GET,c3_challenge},
        {"/api/admin/setup",HTTP_POST,c3_setup},{"/api/admin/login",HTTP_POST,c3_login},
        {"/api/admin/status",HTTP_GET,c3_admin_status},{"/api/admin/logout",HTTP_POST,c3_logout}
    };
    for(const auto &r:routes){
        httpd_uri_t u{};u.uri=r.path;u.method=r.method;u.handler=r.fn;
        if(httpd_register_uri_handler(server,&u)!=ESP_OK){
            if(setup_timer)esp_timer_delete(setup_timer);
            c3_rf_ready=false;httpd_stop(server);c3_hide_setup();esp_wifi_stop();return false;
        }
    }
    if(setup_timer&&esp_timer_start_periodic(setup_timer,500000)!=ESP_OK){
        // No periodic work was armed; block all requests and hide the secret.
        c3_rf_ready=false;httpd_stop(server);c3_hide_setup();
        esp_timer_delete(setup_timer);esp_wifi_stop();return false;
    }
    ESP_LOGI(TAG,"C3 isolated commissioning AP started; no storage or OTA");
    return true;
}
