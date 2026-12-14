// Isolated AP/STA commissioning adapter. No USB/FAT, report, SMB I/O,
// firmware routes or release. All mutable state belongs to HTTP server task.
#include "c3_access_policy.hpp"
#include "c3_http_session.hpp"
#include "bootloader_random.h"
#include "esp_mac.h"

static smartusb::c3::ConfigStore c3_setup_store;
static smartusb::c3::FactoryRecord c3_factory;
static smartusb::c3::PreAuth c3_preauth;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
static smartusb::c3::PreAuth c3_operator_tokens;
#endif
static smartusb::AdminSession c3_admin,c3_recovery_rate;
static smartusb::c3::AdminRecovery c3_admin_recovery;
static char c3_ap_name[22]{};
static std::atomic<bool> c3_rf_ready{false};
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
static void c3_clear_network_display(){
    // Network setup/RF failure must not imply a storage fault or expose
    // credentials on a stale LCD. Keep the actual storage mode visible.
    auto mode=smartusb::PanelMode::ERROR;
    const char *sd="SD ?";
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    if(!ownership.failed()){
        if(runtime_storage_allowed&&ownership.owner()==Owner::USB_HOST){mode=smartusb::PanelMode::ACQUISITION;sd="SD HOST";}
        else if(runtime_storage_allowed&&ownership.owner()==Owner::FIRMWARE){mode=smartusb::PanelMode::CONSULTATION;sd="SD FAT";}
        else mode=smartusb::PanelMode::RECOVERY;
    }
#endif
    field_lcd.show(mode,"OFFLINE",sd,"OFF");
    const auto style=smartusb::panel_style(mode);
    field_led.color(style.r,style.g,style.b);
}
#include "c3_network.inc"
static smartusb::c3::Facts c3_request(httpd_req_t *req,uint32_t &src,uint32_t &dst){
    using namespace smartusb::c3;
    Facts f;
    sockaddr_storage a{},b{};socklen_t an=sizeof(a),bn=sizeof(b);
    const int fd=httpd_req_to_sockfd(req);
    if(!c3_rf_ready||getsockname(fd,reinterpret_cast<sockaddr*>(&a),&an)!=0||
       getpeername(fd,reinterpret_cast<sockaddr*>(&b),&bn)!=0||
       !c3_ipv4(a,an,dst)||!c3_ipv4(b,bn,src))return f;
    const auto sta=c3_sta_subnet();
    const auto link=socket_link(ntohl(src),ntohl(dst),c3_ap_on(),
                                field_network_connected(),sta);
    if(link==Link::AP&&c3_protected_ap()){
        f.interface=Interface::AP;f.protected_ap=true;
    }else if(link==Link::STA&&c3_sta_ready()){
        f.interface=Interface::STA;
    }else return f;
    f.local_verified=true;
    esp_ip4_addr_t ip{};ip.addr=dst;
    char address[16]{},origin[32]{};
    snprintf(address,sizeof(address),IPSTR,IP2STR(&ip));
    snprintf(origin,sizeof(origin),"http://%s",address);
    f.host_valid=c3_header(req,"Host",address);
    f.origin_valid=c3_header(req,"Origin",origin);
    f.configured=c3_factory.admin_configured;f.factory_setup=!f.configured;
    f.admin_recovery=f.protected_ap&&c3_admin_recovery.active(c3_now());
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
static bool c3_session_facts(httpd_req_t *req,smartusb::c3::Facts &f,uint32_t src,uint32_t dst){
    char cookie[128]{},token[65]{},csrf[65]{};
    const bool parsed=httpd_req_get_hdr_value_str(req,"Cookie",cookie,sizeof(cookie))==ESP_OK&&
        smartusb::c3::c3_cookie(cookie,token);
    f.admin_session=parsed&&src==c3_admin_src&&dst==c3_admin_dst&&c3_admin.authorized(token,64,c3_now());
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
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
#include "c3_ota_transport.inc"
#include "c3_backup.inc"
#include "c3_release_ota.inc"
#include "c3_ota_monitor.inc"
#include "c3_field_routes.inc"
#endif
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
static void c3_render_network(){
    if(!c3_rf_ready){c3_clear_network_display();return;}
    const bool ready=c3_sta_ready();
    const bool ap_active=c3_ap_on();
    const bool show_ap=ap_active&&c3_protected_ap();
    const bool reset_admin=show_ap&&c3_admin_recovery.active(c3_now());
    const auto subnet=c3_sta_subnet();
    char ip[16]="OFFLINE";
    const char *network="OFF";
    if(ready){
        esp_ip4_addr_t addr{};addr.addr=htonl(subnet.ip);
        snprintf(ip,sizeof(ip),IPSTR,IP2STR(&addr));network="STA";
    }else if(ap_active){strcpy(ip,"192.168.4.1");network="AP";}
    auto mode=(!c3_factory.admin_configured||c3_trial.active())?smartusb::PanelMode::SETUP:smartusb::PanelMode::RECOVERY;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    if(c3_monitor::render_lcd(show_ap,ready))return;
    const bool setup=!c3_factory.admin_configured||c3_trial.active()||c3_recovery_active;
    if(ownership.failed())mode=smartusb::PanelMode::ERROR;
    else if(runtime_storage_allowed)mode=smartusb::panel_mode({ownership.owner(),false,ownership.busy(),device_starting,setup,panel_work});
    const auto now=c3_now();
    static auto previous=smartusb::PanelMode::STARTUP;
    static char previous_ip[16]{};
    static bool previous_ap=false;
    if(previous!=mode||strcmp(previous_ip,ip)||previous_ap!=show_ap){previous=mode;strcpy(previous_ip,ip);previous_ap=show_ap;display_power.activity(now);}
    field_lcd.rotate(device_settings.rotated);
    smartusb::c3::TrialRecord trial;
    const bool trial_open=smartusb::c3::TrialNvs::read(trial)==smartusb::c3::TrialLoad::VALID&&trial.open();
    const char *sd=ownership.failed()?"SD ERR":
        ownership.owner()==Owner::USB_HOST?(trial_open?"PROVA USB":"SD HOST"):
        ownership.owner()==Owner::FIRMWARE?(trial_open?"PROVA FAT":"SD FAT"):
        trial_open?"PROVA HOLD":"SD ?";
    if(!show_ap||!field_lcd.show_ap_credentials(mode,sd,c3_ap_name,c3_factory.ap_password,ready?ip:nullptr,reset_admin))
        field_lcd.show(mode,ip,sd,network);
    consume_usb_write_activity(now);
    const bool force=setup||show_ap||ownership.failed();
    if(field_lcd.pwm_ready())field_lcd.brightness(force?device_settings.lcd_normal:display_power.brightness(device_settings,now));
    field_led.configure(display_power.led_active(device_settings,now,force),device_settings.led_brightness);
#else
    if(!show_ap||!field_lcd.show_ap_credentials(mode,"SD ?",c3_ap_name,c3_factory.ap_password,ready?ip:nullptr,reset_admin))
        field_lcd.show(mode,ip,"SD ?",network);
#endif
    const auto style=smartusb::panel_style(mode);
    field_led.color(style.r,style.g,style.b);
}
static esp_err_t c3_root(httpd_req_t *req){
    uint32_t src=0,dst=0;auto f=c3_request(req,src,dst);
    if(!smartusb::c3::allows(smartusb::c3::Access::LOCAL_PAGE,f))return c3_reject(req,"403 Forbidden","Local interface required");
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    if(f.configured&&!f.admin_recovery&&strcmp(req->uri,"/setup")!=0)return c3_operator_page(req);
#endif
    // Minimal initial commissioning UI only.
    static constexpr char page[]=R"HTML(<!doctype html><html lang="it"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Smart USB - Configurazione di prova</title><h1>Configurazione Smart USB</h1>
<p>Configurazione iniziale. USB non disponibile durante HOLD.</p><p><a href="/report">Apri Smart USB Manager (profilo integrato)</a></p>
<p id="state"></p><form id="form"><label>Password amministratore (8-63 byte) <input id="pw" type="password" autocomplete="off" required minlength="8" maxlength="63"></label>
<button>Conferma</button></form><form id="resetForm" hidden autocomplete="off"><h2>RESET ADMIN</h2><p>Recupero autorizzato dal pulsante fisico. <span id="resetTime"></span></p><label>Nuova password <input id="resetPw" type="password" minlength="8" maxlength="63" required></label><label>Conferma nuova password <input id="resetAgain" type="password" minlength="8" maxlength="63" required></label><button>Imposta nuova password</button><button type="button" id="resetCancel">Annulla recupero</button></form><button id="logout" hidden>Esci</button>
<section id="network" hidden><h2>Rete Wi-Fi</h2><p id="networkState" role="status"></p>
<form id="networkForm" hidden>
<label>SSID <input id="ssid" required maxlength="32"></label>
<label>Password Wi-Fi <input id="wifiPassword" type="password" autocomplete="off" required minlength="8" maxlength="63"></label>
<label>Hostname <input id="hostname" required maxlength="31" pattern="[A-Za-z0-9-]+" placeholder="Nome univoco nella sede"></label>
<button>Prova connessione (300 s)</button></form>
<button id="cancelTrial" hidden>Annulla prova</button><button id="confirmSta" hidden>Conferma rete e chiudi AP</button><button id="apOff" hidden>Disattiva Access Point</button>
<p><a id="staLink" hidden rel="noreferrer">Apri indirizzo IP aziendale e accedi nuovamente</a></p>
</section><p id="result" role="status"></p>
<script>
const $=id=>document.getElementById(id);
const state=$('state'),result=$('result'),pw=$('pw'),form=$('form'),logout=$('logout');
let csrf='',configured=false,pending=null,pendingAt=0,pollBusy=false,commandBusy=false,resetUntil=0;
async function challenge(){
 const r=await fetch('/api/c3/challenge',{headers:{'X-C3-Request':'yes'},cache:'no-store'});
 if(!r.ok)throw Error('Richiesta non disponibile');return r.json()
}
async function refresh(){try{const j=await challenge();pending=j;pendingAt=Date.now();configured=j.configured;if(!$('hostname').value)$('hostname').value=j.hostname;state.textContent=j.recovery?'Recupero password amministratore':configured?'Accesso amministratore':'Imposta la password amministratore';form.hidden=!!j.recovery;$('resetForm').hidden=!j.recovery;resetUntil=j.recovery?Date.now()+j.recovery_remaining_ms:0;resetCountdown();return j}catch(e){result.textContent=e.message;throw e}}
function resetCountdown(){if(!resetUntil)return;const left=Math.max(0,Math.ceil((resetUntil-Date.now())/1000));$('resetTime').textContent=left+' s rimanenti';if(!left){resetUntil=0;$('resetForm').hidden=true;form.hidden=false;pending=null;state.textContent='Finestra scaduta. Accesso amministratore.';}} 
function clearSession(){csrf='';logout.hidden=true;$('network').hidden=true}
async function status(){
 if(!csrf||pollBusy||commandBusy)return;
 pollBusy=true;
 try{
  const r=await fetch('/api/admin/status',{cache:'no-store'});
  if(!r.ok){clearSession();result.textContent='Sessione terminata. Accedi nuovamente.';return}
  const j=await r.json();$('network').hidden=false;
  $('networkState').textContent=j.result+(j.sta_ip?' · IP '+j.sta_ip:'')+(j.trial?' · '+Math.ceil(j.remaining_ms/1000)+' s rimanenti':'');
  $('networkForm').hidden=j.via_sta||j.trial;
  $('cancelTrial').hidden=j.via_sta||!j.trial;
  $('confirmSta').hidden=!j.via_sta||!j.trial;$('apOff').hidden=!j.via_sta||j.trial||!j.ap_active;
  const link=$('staLink');link.hidden=j.via_sta||!j.sta_ip;
  if(!link.hidden&&/^(\d{1,3}\.){3}\d{1,3}$/.test(j.sta_ip))link.href='http://'+j.sta_ip+'/';
  else link.removeAttribute('href');
 }catch(e){$('networkState').textContent='Connessione non verificata'}finally{pollBusy=false}
}
form.onsubmit=async e=>{
 e.preventDefault();if(commandBusy)return;commandBusy=true;let password=pw.value;pw.value='';
 try{const j=pending&&Date.now()-pendingAt<50000?pending:await refresh();pending=null;configured=j.configured;
  const r=await fetch(configured?'/api/admin/login':'/api/admin/setup',{method:'POST',headers:{'Content-Type':'text/plain','X-C3-Challenge':j.challenge},body:password});password='';
  if(!r.ok){result.textContent='Operazione rifiutata ('+r.status+'). Riprova.';return}
  if(!configured){result.textContent='Password impostata. Accedi con la nuova password.';configured=true;state.textContent='Accesso amministratore';return}
  const v=await r.json();csrf=v.csrf;logout.hidden=false;result.textContent='Accesso effettuato';
 }catch(e){result.textContent='Esito non verificato'}finally{password='';commandBusy=false;status()}
};
$('resetForm').onsubmit=async e=>{
 e.preventDefault();if(commandBusy)return;
 let password=$('resetPw').value,again=$('resetAgain').value;
 $('resetPw').value='';$('resetAgain').value='';
 if(password!==again){result.textContent='Password non coincidenti';return}
 commandBusy=true;
 try{
  const j=await refresh();pending=null;
  if(!j.recovery){result.textContent='Finestra scaduta. Ripetere il gesto fisico.';return}
  const r=await fetch('/api/admin/password/recover',{method:'POST',headers:{'Content-Type':'text/plain','X-C3-Challenge':j.challenge},body:password+'\n'+again});
  clearSession();result.textContent=r.ok?'Password modificata. Accedi nuovamente.':'Recupero non confermato ('+r.status+').';
  await refresh();
 }catch(e){result.textContent='Esito non verificato. Controllare prima di ripetere.'}finally{password='';again='';commandBusy=false}
};
$('resetCancel').onclick=async()=>{
 if(commandBusy)return;commandBusy=true;
 try{
  const j=await refresh();pending=null;
  if(j.recovery){
   const r=await fetch('/api/admin/password/recovery-cancel',{method:'POST',headers:{'X-C3-Challenge':j.challenge}});
   result.textContent=r.ok?'Recupero annullato. Password invariata.':'Annullamento non confermato.';
  }
  await refresh();
 }catch(e){result.textContent='Esito non verificato'}finally{commandBusy=false}
};
async function networkCommand(path,body){
 if(commandBusy||!csrf)return;commandBusy=true;
 try{const headers={'X-CSRF-Token':csrf};if(body!==undefined)headers['Content-Type']='application/json';
  const r=await fetch('/api/admin/network/'+path,{method:'POST',headers,body});
  result.textContent=r.ok?await r.text():'Operazione rifiutata ('+r.status+')';
 }catch(e){result.textContent='Esito non verificato: controlla lo stato o accedi nuovamente'}finally{commandBusy=false;status()}
}
$('networkForm').onsubmit=e=>{
 e.preventDefault();const p=$('wifiPassword');const data=JSON.stringify({ssid:$('ssid').value,password:p.value,hostname:$('hostname').value});p.value='';networkCommand('trial',data)
};
$('cancelTrial').onclick=()=>networkCommand('cancel');
$('confirmSta').onclick=()=>networkCommand('confirm');
$('apOff').onclick=()=>networkCommand('ap-off');
logout.onclick=async()=>{try{const r=await fetch('/api/admin/logout',{method:'POST',headers:{'X-CSRF-Token':csrf}});result.textContent=r.ok?'Sessione terminata':'Esito non verificato'}catch(e){result.textContent='Esito non verificato'}clearSession()};
refresh().catch(()=>{});setInterval(status,2000);setInterval(resetCountdown,1000);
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
    char token[65]{},body[256]{};
    if(!c3_random_hex(token)||!c3_preauth.issue(token,src,dst,c3_now())){
        smartusb::wipe_secret(token,sizeof(token));return c3_reject(req,"429 Too Many Requests","Retry after challenge expiry");
    }
    snprintf(body,sizeof(body),"{\"challenge\":\"%s\",\"configured\":%s,\"hostname\":\"smartusb-%s\",\"recovery\":%s,\"recovery_remaining_ms\":%llu}",token,f.configured?"true":"false",c3_ap_name+9,f.admin_recovery?"true":"false",
        static_cast<unsigned long long>(f.admin_recovery?c3_admin_recovery.remaining(c3_now()):0));
    smartusb::wipe_secret(token,sizeof(token));
    auto err=c3_response(req,"200 OK",body,"application/json");
    smartusb::wipe_secret(body,sizeof(body));return err;
}
static void c3_cache_admin_fast(const smartusb::c3::FactoryRecord &f,const char *p,size_t n){
    uint8_t digest[smartusb::c3::admin_digest_bytes]{};
    if(!smartusb::c3::derive_admin_fast(p,n,f.salt,digest)||
       !c3_setup_store.save_admin_fast(f,digest,true))
        ESP_LOGW(TAG,"C3 fast admin verifier unavailable; legacy login retained");
    smartusb::wipe_secret(digest,sizeof(digest));
}
static bool c3_verify_admin_login(const char *p,size_t n){
    using namespace smartusb::c3;
    uint8_t digest[admin_digest_bytes]{};
    const auto state=c3_setup_store.admin_fast(c3_factory,digest);
    if(state==LoadState::VALID){
        const bool ok=verify_admin_fast(c3_factory,digest,p,n);
        smartusb::wipe_secret(digest,sizeof(digest));
        return ok; // never retry PBKDF2 for an incorrect fast password
    }
    smartusb::wipe_secret(digest,sizeof(digest));
    if(!verify_admin(c3_factory,p,n))return false;
    // Legacy record stays intact, including after a failed migration write.
    c3_cache_admin_fast(c3_factory,p,n);
    return true;
}
static esp_err_t c3_setup(httpd_req_t *req){
    uint32_t src=0,dst=0;auto f=c3_request(req,src,dst);c3_pre_facts(req,f,src,dst);
    if(!smartusb::c3::allows(smartusb::c3::Access::SETUP,f))
        return c3_reject(req,"403 Forbidden","Protected setup required");
    char password[64]{};size_t n=0;uint8_t salt[smartusb::c3::admin_salt_bytes]{};
    auto next=c3_factory;
    bool valid=c3_read_password(req,password,n);
    if(valid){esp_fill_random(salt,sizeof(salt));valid=smartusb::c3::set_admin_digest(next,password,n,salt);}
    smartusb::wipe_secret(salt,sizeof(salt));
    if(!valid){smartusb::wipe_secret(password,sizeof(password));smartusb::wipe_secret(&next,sizeof(next));return c3_reject(req,"400 Bad Request","Invalid password");}
    if(!c3_setup_store.configure_admin(next,true)){
        smartusb::wipe_secret(password,sizeof(password));smartusb::wipe_secret(&next,sizeof(next));c3_rf_ready=false;esp_wifi_stop();c3_clear_network_display();
        return c3_reject(req,"503 Service Unavailable","Storage result uncertain; restart for recovery");
    }
    c3_factory=next;smartusb::wipe_secret(&next,sizeof(next));
    c3_cache_admin_fast(c3_factory,password,n);
    smartusb::wipe_secret(password,sizeof(password));
    c3_admin.clear();c3_preauth.clear();c3_render_network();
    return c3_response(req,"200 OK","Admin configured; login required");
}
static esp_err_t c3_login(httpd_req_t *req){
    uint32_t src=0,dst=0;auto f=c3_request(req,src,dst);c3_pre_facts(req,f,src,dst);
    if(!smartusb::c3::allows(smartusb::c3::Access::ADMIN_LOGIN,f))
        return c3_reject(req,"403 Forbidden","Login rejected");
    if(!c3_admin.may_login(c3_now()))return c3_reject(req,"429 Too Many Requests","Login temporarily blocked");
    char password[64]{};size_t n=0;
    const bool valid=c3_read_password(req,password,n)&&c3_verify_admin_login(password,n);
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
    c3_admin_src=src;c3_admin_dst=dst;
    httpd_resp_set_hdr(req,"Set-Cookie",cookie);
    auto err=c3_response(req,"200 OK",body,"application/json");
    smartusb::wipe_secret(cookie,sizeof(cookie));smartusb::wipe_secret(body,sizeof(body));
    if(err!=ESP_OK)c3_revoke();
    return err;
}
static esp_err_t c3_password_update(httpd_req_t *req){
    using namespace smartusb::c3;
    const bool recovery=strcmp(req->uri,"/api/admin/password/recover")==0;
    uint32_t src=0,dst=0;auto f=c3_request(req,src,dst);
    if(recovery)c3_pre_facts(req,f,src,dst);else c3_session_facts(req,f,src,dst);
    if(!allows(recovery?Access::ADMIN_RECOVERY:Access::ADMIN_AP_WRITE,f)||
       !c3_header(req,"Content-Type","text/plain")||httpd_req_get_hdr_value_len(req,"Transfer-Encoding"))
        return c3_reject(req,"403 Forbidden","Protected password change required");
    if(ownership.busy()||ownership.failed()||c3_trial.active()||c3_persistence_uncertain)
        return c3_reject(req,"409 Conflict","Operation unavailable");
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    if(!probe_ota_network_allowed())return c3_reject(req,"409 Conflict","Maintenance or storage operation active");
#endif
    auto &rate=recovery?c3_recovery_rate:c3_admin;
    if(!rate.may_login(c3_now()))return c3_reject(req,"429 Too Many Requests","Retry later");
    char body[192]{};char *fields[3]{};size_t lengths[3]{};
    const size_t n=req->content_len;
    size_t off=0;const auto deadline=c3_now()+5000;
    if(n>0&&n<sizeof(body))while(off<n&&c3_now()<deadline){
        const int got=httpd_req_recv(req,body+off,n-off);if(got<=0)break;
        off+=static_cast<size_t>(got);
    }
    if(!n||n>=sizeof(body)||off!=n||!password_fields(body,n,recovery,fields,lengths)){
        smartusb::wipe_secret(body,sizeof(body));rate.failed_login(c3_now());
        return c3_reject(req,"400 Bad Request","Invalid password or confirmation");
    }
    if(!recovery&&!c3_verify_admin_login(fields[0],lengths[0])){
        smartusb::wipe_secret(body,sizeof(body));rate.failed_login(c3_now());
        return c3_reject(req,"403 Forbidden","Current password rejected");
    }
    auto next=c3_factory;uint8_t salt[admin_salt_bytes]{};
    const unsigned i=recovery?0:1;
    esp_fill_random(salt,sizeof(salt));
    const bool derived=set_admin_digest(next,fields[i],lengths[i],salt);
    smartusb::wipe_secret(salt,sizeof(salt));
    if(!derived||!c3_rf_ready||!c3_ap_on()||!c3_protected_ap()||
       (recovery&&!c3_admin_recovery.active(c3_now()))||
       (!recovery&&(!c3_session_facts(req,f,src,dst)||!allows(Access::ADMIN_AP_WRITE,f)))){
        smartusb::wipe_secret(body,sizeof(body));smartusb::wipe_secret(&next,sizeof(next));
        return c3_reject(req,"409 Conflict","Password authorization expired or unavailable");
    }
    if(!c3_setup_store.change_admin(next,true)){
        smartusb::wipe_secret(body,sizeof(body));smartusb::wipe_secret(&next,sizeof(next));
        c3_admin_recovery.clear();c3_revoke();
        c3_rf_ready=false;esp_wifi_stop();c3_clear_network_display();
        return c3_reject(req,"503 Service Unavailable","Storage result uncertain; restart for recovery");
    }
    c3_factory=next;smartusb::wipe_secret(&next,sizeof(next));
    c3_cache_admin_fast(c3_factory,fields[i],lengths[i]);
    smartusb::wipe_secret(body,sizeof(body));c3_admin_recovery.clear();c3_revoke();
    c3_render_network();
    httpd_resp_set_hdr(req,"Set-Cookie","smartusb_c3=; Path=/; HttpOnly; SameSite=Strict; Max-Age=0");
    return c3_response(req,"200 OK","Password changed; login required");
}
static esp_err_t c3_password_recovery_cancel(httpd_req_t *req){
    using namespace smartusb::c3;
    uint32_t src=0,dst=0;auto f=c3_request(req,src,dst);c3_pre_facts(req,f,src,dst);
    if(req->content_len||!allows(Access::ADMIN_RECOVERY,f))
        return c3_reject(req,"403 Forbidden","Protected recovery required");
    c3_admin_recovery.clear();c3_preauth.clear();c3_render_network();
    return c3_response(req,"200 OK","Recovery cancelled; password unchanged");
}
static esp_err_t c3_logout(httpd_req_t *req){
    uint32_t src=0,dst=0;auto f=c3_request(req,src,dst);c3_session_facts(req,f,src,dst);
    if(req->content_len||!smartusb::c3::allows(smartusb::c3::Access::ADMIN_WRITE,f))
        return c3_reject(req,"403 Forbidden","Session rejected");
    c3_revoke();
    httpd_resp_set_hdr(req,"Set-Cookie","smartusb_c3=; Path=/; HttpOnly; SameSite=Strict; Max-Age=0");
    return c3_response(req,"200 OK","Logged out");
}
static esp_err_t c3_admin_status(httpd_req_t *req){
    uint32_t src=0,dst=0;auto f=c3_request(req,src,dst);c3_session_facts(req,f,src,dst);
    if(!smartusb::c3::allows(smartusb::c3::Access::ADMIN_READ,f))return c3_reject(req,"403 Forbidden","Session required");
    char ip[16]="";
    if(c3_sta_ready()){
        esp_ip4_addr_t addr{};addr.addr=htonl(c3_sta_subnet().ip);
        snprintf(ip,sizeof(ip),IPSTR,IP2STR(&addr));
    }
    char body[512]{};
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    constexpr const char *profile="c3-integrated",*ota="true";
#else
    constexpr const char *profile="c3f-setup",*ota="false";
#endif
    const auto remaining=c3_trial.remaining(c3_now());
    snprintf(body,sizeof(body),"{\"configured\":true,\"profile\":\"%s\",\"ota\":%s,\"storage_enabled\":false,\"via_sta\":%s,\"sta_ip\":\"%s\",\"trial\":%s,\"remaining_ms\":%llu,\"remaining_s\":%llu,\"ap_active\":%s,\"ap_retained\":%s,\"result\":\"%s\"}",
        profile,ota,f.interface==smartusb::c3::Interface::STA?"true":"false",ip,c3_trial.active()?"true":"false",
        static_cast<unsigned long long>(remaining),static_cast<unsigned long long>((remaining+999)/1000),
        c3_ap_on()?"true":"false",c3_ap_on()?"true":"false",c3_net_result);
    return c3_response(req,"200 OK",body,"application/json");
}
static esp_err_t c3_network_start(httpd_req_t *req){
    using namespace smartusb::c3;
    uint32_t src=0,dst=0;auto f=c3_request(req,src,dst);c3_session_facts(req,f,src,dst);
    if(!allows(Access::ADMIN_AP_WRITE,f)||!c3_header(req,"Content-Type","application/json")||httpd_req_get_hdr_value_len(req,"Transfer-Encoding"))
        return c3_reject(req,"403 Forbidden","Protected AP administration required");
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    if(!probe_ota_network_allowed())return c3_reject(req,"409 Conflict","Maintenance or storage operation active");
#endif
    if(c3_trial.active())return c3_reject(req,"409 Conflict","Trial active");
    if(c3_persistence_uncertain||strcmp(c3_net_result,"CONFIG_INVALID")==0)
        return c3_reject(req,"409 Conflict","Network configuration needs recovery");
    cJSON *root=field_read_json(req,512);
    smartusb::StaProfile candidate;
    const bool valid=cJSON_IsObject(root)&&cJSON_GetArraySize(root)==3&&
        field_str(root,"ssid",32,candidate.ssid,1)&&field_str(root,"password",63,candidate.password,8)&&
        field_str(root,"hostname",31,candidate.hostname,1)&&smartusb::valid_sta(candidate);
    if(root){
        const cJSON *p=cJSON_GetObjectItemCaseSensitive(root,"password");
        if(cJSON_IsString(p)&&p->valuestring)smartusb::wipe_secret(p->valuestring,strlen(p->valuestring));
        cJSON_Delete(root);
    }
    if(!valid){smartusb::wipe_secret(&candidate,sizeof(candidate));return c3_reject(req,"400 Bad Request","Invalid WPA2 configuration");}
    if(!c3_trial.begin(c3_now(),network_ip_epoch.load())){
        smartusb::wipe_secret(&candidate,sizeof(candidate));return c3_reject(req,"409 Conflict","Trial unavailable");
    }
    c3_trial_assoc_epoch=c3_assoc_epoch.load();
    c3_candidate_network=candidate;smartusb::wipe_secret(&candidate,sizeof(candidate));
    c3_ap_off_pending=false;c3_recovery_active=false;c3_admin_recovery.clear();
    if(!c3_apply_sta(c3_candidate_network,true)){c3_restore_network();return c3_reject(req,"503 Service Unavailable","Trial failed; previous restored if available");}
    c3_net_result="CONNECTING";
    return c3_response(req,"202 Accepted","300 s trial; confirm from STA IP with new login");
}
static esp_err_t c3_network_confirm(httpd_req_t *req){
    using namespace smartusb::c3;
    uint32_t src=0,dst=0;auto f=c3_request(req,src,dst);c3_session_facts(req,f,src,dst);
    if(req->content_len||!allows(Access::ADMIN_STA_WRITE,f))
        return c3_reject(req,"403 Forbidden","Authenticated STA required");
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    if(!probe_ota_network_allowed())return c3_reject(req,"409 Conflict","Maintenance or storage operation active");
#endif
    const auto proof_ip=c3_sta_subnet().ip,proof_epoch=network_ip_epoch.load();
    if(proof_ip!=ntohl(dst))return c3_reject(req,"409 Conflict","STA address changed");
    if(c3_persistence_uncertain)return c3_reject(req,"409 Conflict","Persistence uncertain; restart for recovery");
    if(!c3_trial.active()&&c3_has_active&&c3_ap_on()&&c3_sta_ready()){
        const auto err=c3_response(req,"200 OK","STA verified; protected AP can close");
        if(err==ESP_OK){c3_proof_ip=proof_ip;c3_proof_epoch=proof_epoch;c3_ap_off_pending=true;}
        return err;
    }
    if(!c3_trial.can_confirm(c3_now(),proof_epoch,c3_sta_ready(),c3_sta_subnet(),true)||
       c3_sta_subnet().ip!=proof_ip||network_ip_epoch.load()!=proof_epoch)
        return c3_reject(req,"409 Conflict","No fresh confirmed trial");
    if(!c3_setup_store.save_network(c3_candidate_network,true)){
        // A failed commit/readback can be ambiguous. Do not retry or turn off AP.
        c3_restore_network();c3_persistence_uncertain=true;c3_net_result="PERSISTENCE_UNCERTAIN";
        return c3_reject(req,"503 Service Unavailable","Persistence uncertain; inspect after restart");
    }
    c3_active_network=c3_candidate_network;c3_has_active=true;
    smartusb::wipe_secret(&c3_candidate_network,sizeof(c3_candidate_network));c3_trial.clear();
    c3_net_result="CONFIRMED";
    const auto err=c3_response(req,"200 OK","Network saved; AP closes when STA and recovery are ready");
    if(err==ESP_OK){c3_proof_ip=proof_ip;c3_proof_epoch=proof_epoch;c3_ap_off_pending=true;}
    return err;
}
static esp_err_t c3_network_ap_off(httpd_req_t *req){
    using namespace smartusb::c3;
    uint32_t src=0,dst=0;auto f=c3_request(req,src,dst);c3_session_facts(req,f,src,dst);
    if(req->content_len||!allows(Access::ADMIN_STA_WRITE,f))
        return c3_reject(req,"403 Forbidden","Authenticated STA required");
    if(c3_trial.active()||!c3_has_active||!c3_ap_on()||!c3_sta_ready()||
       c3_persistence_uncertain||!c3_button_available||!c3_protected_ap())
        return c3_reject(req,"409 Conflict","AP shutdown unavailable");
    return c3_network_confirm(req);
}
static esp_err_t c3_network_cancel(httpd_req_t *req){
    using namespace smartusb::c3;
    uint32_t src=0,dst=0;auto f=c3_request(req,src,dst);c3_session_facts(req,f,src,dst);
    if(req->content_len||!allows(Access::ADMIN_AP_WRITE,f))
        return c3_reject(req,"403 Forbidden","Protected AP administration required");
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    if(!probe_ota_network_allowed())return c3_reject(req,"409 Conflict","Maintenance or storage operation active");
#endif
    if(!c3_trial.active())return c3_reject(req,"409 Conflict","No active trial");
    const bool ok=c3_restore_network();
    return c3_response(req,ok?"200 OK":"503 Service Unavailable",ok?"Previous restored":"Restore failed");
}
static smartusb::ButtonDebouncer c3_button_debounce(true);
static std::atomic<bool> c3_button_queued{false};
static std::atomic<uint32_t> c3_button_release{0};
static std::atomic<smartusb::ButtonAction> c3_button_action{smartusb::ButtonAction::NONE};
static void c3_button_work(void *){
    const auto now=static_cast<uint32_t>(c3_now()),at=c3_button_release.load();
    if(c3_rf_ready&&uint32_t(now-at)<=250&&c3_button_action.load()==smartusb::ButtonAction::WAKE){
        display_power.activity(c3_now());c3_render_network();c3_button_queued.store(false);return;
    }
    if(c3_rf_ready&&uint32_t(now-at)<=250&&!ownership.busy()&&!ownership.failed()){
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
        if(c3_monitor::active()||!probe_ota_network_allowed()){c3_button_queued.store(false);return;}
#endif
        const auto action=c3_button_action.load();
        if(c3_recover_ap()){
            if(action==smartusb::ButtonAction::RESET_ADMIN&&c3_factory.admin_configured&&
               !c3_trial.active()&&!c3_persistence_uncertain){
                c3_preauth.clear();c3_admin_recovery.open(c3_now());
            }
            display_power.activity(c3_now());
            c3_render_network();
        }
    }
    c3_button_queued.store(false);
}
static void c3_button_sample(void *server){
    if(!c3_rf_ready)return;
    const auto now=c3_now();
    const auto action=c3_button_debounce.sample(gpio_get_level(GPIO_NUM_0)==0,now);
    if((action!=smartusb::ButtonAction::SETUP&&action!=smartusb::ButtonAction::RESET_ADMIN&&action!=smartusb::ButtonAction::WAKE)||c3_button_queued.exchange(true))return;
    c3_button_action.store(action);
    c3_button_release.store(static_cast<uint32_t>(now));
    if(httpd_queue_work(static_cast<httpd_handle_t>(server),c3_button_work,nullptr)!=ESP_OK)
        c3_button_queued.store(false);
}
static bool c3_start_button(httpd_handle_t server){
    gpio_config_t c{};c.pin_bit_mask=1ULL<<0;c.mode=GPIO_MODE_INPUT;
    c.pull_up_en=GPIO_PULLUP_ENABLE;c.pull_down_en=GPIO_PULLDOWN_DISABLE;c.intr_type=GPIO_INTR_DISABLE;
    if(gpio_config(&c)!=ESP_OK)return false;
    esp_timer_create_args_t args{};args.callback=c3_button_sample;args.arg=server;args.name="c3_button";
    esp_timer_handle_t h=nullptr;
    if(esp_timer_create(&args,&h)!=ESP_OK)return false;
    if(esp_timer_start_periodic(h,10000)!=ESP_OK){esp_timer_delete(h);return false;}
    return true;
}
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
static bool c3_technical_local_check(){
    using namespace smartusb::c3;
    if(!c3_rf_ready||!device_tick_ready||!field_lcd.ready()||!c3_button_available||
       !device_config_valid||!c3_backup_config_valid||!c3_ntp_config_valid||
       !c3_consult_config_valid||c3_persistence_uncertain||c3_trial.active())return false;
    FactoryRecord factory;
    const bool factory_ok=c3_setup_store.factory(factory)==LoadState::VALID&&
        factory.admin_configured&&c3_factory.admin_configured&&
        !strcmp(factory.ap_password,c3_factory.ap_password)&&
        !memcmp(factory.salt,c3_factory.salt,sizeof(factory.salt))&&
        !memcmp(factory.digest,c3_factory.digest,sizeof(factory.digest));
    smartusb::wipe_secret(&factory,sizeof(factory));
    smartusb::StaProfile saved;
    const auto network=c3_setup_store.network(saved);
    const bool network_ok=(network==LoadState::ABSENT&&!c3_has_active)||
        (network==LoadState::VALID&&c3_has_active&&
         !strcmp(saved.ssid,c3_active_network.ssid)&&!strcmp(saved.password,c3_active_network.password)&&
         !strcmp(saved.hostname,c3_active_network.hostname));
    smartusb::wipe_secret(&saved,sizeof(saved));
    SmbProfile smb;const bool smb_ok=c3_setup_store.smb(smb)!=LoadState::INVALID;
    smartusb::wipe_secret(&smb,sizeof(smb));
    // Credential/configuration readability, not remote network availability.
    return factory_ok&&network_ok&&smb_ok;
}
#endif
static void c3_tick_work(void *){
    if(!c3_rf_ready){c3_tick_pending.store(false);return;}
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    c3_monitor::finish_if_ready();
    if(c3_monitor::active()){
        c3_render_network();
        c3_tick_pending.store(false);return;
    }
#endif
    c3_network_tick();
    if(!c3_admin_recovery.active(c3_now())||!c3_ap_on()||!c3_protected_ap())c3_admin_recovery.clear();
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    c3_clock_tick();
    probe_ota_tick();
    c3_ota_technical_tick(c3_technical_local_check);
    c3_backup_tick();
    c3_consult_tick();
#endif
    c3_render_network();
    c3_tick_pending.store(false);
}
static void c3_tick(void *arg){
    if(!c3_rf_ready||c3_tick_pending.exchange(true))return;
    if(httpd_queue_work(static_cast<httpd_handle_t>(arg),c3_tick_work,nullptr)!=ESP_OK)
        c3_tick_pending.store(false);
}
struct C3RouteEntry {const char *path;httpd_method_t method;esp_err_t (*fn)(httpd_req_t *);};
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
static esp_err_t c3_monitor_dispatch(httpd_req_t *req){
    using namespace smartusb::c3;
    using namespace smartusb::c3::ota_monitor;
    const auto *route=static_cast<const C3RouteEntry*>(req->user_ctx);
    if(!route)return c3_reject(req,"503 Service Unavailable","Route unavailable");
    c3_monitor::finish_if_ready();
    if(c3_monitor::active()){
        const auto access=busy_route(route->method==HTTP_GET?Method::GET:Method::POST,route->path);
        if(access==BusyRoute::FAST_READ){
            if(!strcmp(route->path,"/api/admin/firmware"))return c3_monitor::active_status(req);
            // No SD/NVS/SMB IO while staging. Only public operational facts.
            uint32_t src=0,dst=0;auto f=c3_request(req,src,dst);
            if(!allows(Access::OPERATOR_READ,f))return c3_reject(req,"403 Forbidden","Local operator required");
            char ip[16]="OFFLINE",body[512]{};
            const bool sta=c3_sta_ready(),ap=c3_ap_on();
            if(sta){esp_ip4_addr_t a{};a.addr=htonl(c3_sta_subnet().ip);snprintf(ip,sizeof(ip),IPSTR,IP2STR(&a));}
            else if(ap)strcpy(ip,"192.168.4.1");
            snprintf(body,sizeof(body),"{\"owner\":\"NONE\",\"busy\":true,\"error\":false,\"ip\":\"%s\",\"sta_connected\":%s,\"ap_active\":%s,\"secure_admin\":true,\"c3_http\":true,\"maintenance_hold\":true,\"ota_active\":true,\"experimental_handoff\":false,\"archive_test\":false,\"smb_test\":false}",
                ip,sta?"true":"false",ap?"true":"false");
            return c3_response(req,"200 OK",body,"application/json");
        }
        if(access==BusyRoute::CANCEL)return c3_monitor::cancel_active(req);
        // Keep the original single admin session: no new login/PBKDF2 while
        // a job is active. Explicit logout still revokes the existing lease.
        if(!strcmp(route->path,"/api/admin/login"))
            return c3_reject(req,"409 Conflict","OTA active; wait before login");
        if(access!=BusyRoute::READ&&access!=BusyRoute::SESSION)
            return c3_reject(req,"409 Conflict","OTA active; operation blocked");
    }
    return route->fn(req);
}
#endif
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
    field_sta=esp_netif_create_default_wifi_sta();if(!field_sta)return false;
    wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();init.nvs_enable=0;
    if(esp_wifi_init(&init)!=ESP_OK||esp_wifi_set_storage(WIFI_STORAGE_RAM)!=ESP_OK||
       esp_wifi_set_mode(WIFI_MODE_AP)!=ESP_OK)return false;
    wifi_config_t cfg{};
    memcpy(cfg.ap.ssid,c3_ap_name,strlen(c3_ap_name));cfg.ap.ssid_len=strlen(c3_ap_name);
    memcpy(cfg.ap.password,c3_factory.ap_password,strlen(c3_factory.ap_password));
    cfg.ap.channel=1;cfg.ap.max_connection=4;cfg.ap.authmode=WIFI_AUTH_WPA2_PSK;
    const bool applied=esp_wifi_set_config(WIFI_IF_AP,&cfg)==ESP_OK;
    smartusb::wipe_secret(&cfg,sizeof(cfg));
    if(!applied||esp_event_handler_register(WIFI_EVENT,ESP_EVENT_ANY_ID,c3_connection_event,nullptr)!=ESP_OK||
       esp_event_handler_register(IP_EVENT,ESP_EVENT_ANY_ID,c3_connection_event,nullptr)!=ESP_OK)return false;
    network_event_ready=true;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    c3_backup_init();
    c3_consult_config_load();
#endif
    if(esp_wifi_start()!=ESP_OK)return false;
    static const C3RouteEntry routes[]={
        {"/",HTTP_GET,c3_root},{"/api/c3/challenge",HTTP_GET,c3_challenge},
        {"/api/admin/setup",HTTP_POST,c3_setup},{"/api/admin/login",HTTP_POST,c3_login},
        {"/api/admin/status",HTTP_GET,c3_admin_status},{"/api/admin/logout",HTTP_POST,c3_logout},
        {"/api/admin/password/change",HTTP_POST,c3_password_update},
        {"/api/admin/password/recover",HTTP_POST,c3_password_update},
        {"/api/admin/password/recovery-cancel",HTTP_POST,c3_password_recovery_cancel},
        {"/api/admin/network/ap-off",HTTP_POST,c3_network_ap_off},
        {"/api/admin/network/trial",HTTP_POST,c3_network_start},
        {"/api/admin/network/confirm",HTTP_POST,c3_network_confirm},
        {"/api/admin/network/cancel",HTTP_POST,c3_network_cancel}
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
        ,{"/setup",HTTP_GET,c3_root},{"/report",HTTP_GET,c3_operator_page},
        {"/api/status",HTTP_GET,c3_operator_status},{"/diagnostics",HTTP_GET,c3_diagnostics},
        {"/api/admin/storage/recover-test",HTTP_POST,c3_storage_recover_test},
        {"/api/field/settings",HTTP_GET,c3_report_settings_get},
        {"/api/field/settings",HTTP_POST,c3_report_settings_post},
        {"/api/field/device-settings",HTTP_GET,c3_device_get},
        {"/api/field/device-settings",HTTP_POST,c3_device_post},
        {"/api/admin/firmware",HTTP_GET,probe_ota_status},
        {"/api/admin/firmware/maintenance",HTTP_POST,probe_ota_enter},
        {"/api/admin/firmware/upload",HTTP_POST,c3_monitor_upload},
        {"/api/admin/firmware/release-check",HTTP_POST,c3_release_ota_check},
        {"/api/admin/firmware/release-download",HTTP_POST,c3_release_ota_download},
        {"/api/admin/firmware/cancel",HTTP_POST,probe_ota_cancel},
        {"/api/admin/firmware/reboot",HTTP_POST,probe_ota_reboot},
        {"/api/admin/firmware/confirm",HTTP_POST,probe_ota_confirm},
        {"/api/admin/firmware/acknowledge",HTTP_POST,probe_ota_ack},
        {"/api/admin/firmware/accept",HTTP_POST,c3_ota_accept},
        {"/api/admin/firmware/restore",HTTP_POST,c3_ota_restore},
        {"/api/admin/firmware/release",HTTP_POST,probe_ota_release},
        {"/api/consult",HTTP_POST,consult_handler},{"/api/return",HTTP_POST,return_handler},
        {"/api/operator/challenge",HTTP_GET,c3_operator_challenge},
        {"/api/operator/consult",HTTP_POST,c3_operator_dispatch},
        {"/api/operator/return",HTTP_POST,c3_operator_dispatch},
        {"/api/operator/close",HTTP_POST,c3_operator_dispatch},
        {"/api/operator/activity",HTTP_POST,c3_operator_dispatch},
        {"/api/admin/storage/timeout",HTTP_POST,c3_consult_config_save},
        {"/api/field/list",HTTP_GET,field_list_handler},{"/api/field/file",HTTP_GET,field_file_handler},
        {"/api/field/archive-test",HTTP_POST,field_archive_test_handler},
        {"/api/field/close-test",HTTP_POST,c3_pc_close},
        {"/api/admin/ntp/settings",HTTP_GET,c3_ntp_status},
        {"/api/admin/ntp/settings",HTTP_POST,c3_ntp_save},
        {"/api/admin/ntp/sync",HTTP_POST,c3_ntp_sync},
        {"/api/admin/backup/settings",HTTP_GET,c3_backup_settings_get},
        {"/api/admin/backup/settings",HTTP_POST,c3_backup_settings_post},
        {"/api/field/backup-test",HTTP_POST,c3_backup_now_test},
        {"/api/field/smb-test",HTTP_POST,field_smb_test_handler},
        {"/api/field/smb-config-test",HTTP_POST,field_smb_config_handler}
        // Experimental PC tests only. Real Hach handoff remains unvalidated.
#endif
    };
    // Derive capacity from the actual registered table, including conditional
    // profile routes. A fixed limit of 40 rejected integrated route #41.
    constexpr size_t route_count=sizeof(routes)/sizeof(routes[0]);
    static_assert(route_count>0&&route_count<=UINT16_MAX,"HTTP route capacity");
    httpd_config_t config=HTTPD_DEFAULT_CONFIG();config.stack_size=12288;
    config.max_uri_handlers=static_cast<uint16_t>(route_count);
    ESP_LOGI(TAG,"C3 HTTP registering %u routes",unsigned(route_count));
    config.recv_wait_timeout=5;config.send_wait_timeout=5;
    httpd_handle_t server=nullptr;
    if(httpd_start(&server,&config)!=ESP_OK){c3_rf_ready=false;esp_wifi_stop();return false;}
    esp_timer_handle_t setup_timer=nullptr;
    esp_timer_create_args_t args{};args.callback=c3_tick;args.arg=server;args.name="c3_setup_lcd";
    if(esp_timer_create(&args,&setup_timer)!=ESP_OK){
        c3_rf_ready=false;httpd_stop(server);esp_wifi_stop();return false;
    }
    for(const auto &r:routes){
        httpd_uri_t u{};u.uri=r.path;u.method=r.method;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
        u.handler=c3_monitor_dispatch;u.user_ctx=const_cast<C3RouteEntry*>(&r);
#else
        u.handler=r.fn;
#endif
        const auto err=httpd_register_uri_handler(server,&u);
        if(err!=ESP_OK){
            ESP_LOGE(TAG,"C3 HTTP registration failed: %s method=%d: %s",r.path,int(r.method),esp_err_to_name(err));
            if(setup_timer)esp_timer_delete(setup_timer);
            c3_rf_ready=false;httpd_stop(server);esp_wifi_stop();c3_clear_network_display();return false;
        }
    }
    // Credentials rendered by serialized tick only after RF is ready.
    if(esp_timer_start_periodic(setup_timer,500000)!=ESP_OK){
        // No periodic work was armed; block all requests and hide the secret.
        c3_rf_ready=false;httpd_stop(server);c3_clear_network_display();
        esp_timer_delete(setup_timer);esp_wifi_stop();return false;
    }
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    device_tick_ready=true;
#endif
    c3_button_available=c3_start_button(server);
    const auto saved=c3_setup_store.network(c3_active_network);
    c3_has_active=saved==LoadState::VALID;
    if(saved==LoadState::INVALID){
        // Keep the protected AP available for diagnosis, but do not use
        // corrupt credentials or permit another network commit.
        c3_persistence_uncertain=true;c3_net_result="CONFIG_INVALID";
    }else if(c3_has_active){
        // AP off on configured boot only after recovery input initialized.
        if(!c3_apply_sta(c3_active_network,!c3_button_available)){
            if(!c3_restore_network()&&!c3_ap_on())return false;
        }else c3_net_result="RECONNECTING";
    }
    c3_rf_ready=true;
    ESP_LOGI(TAG,"C3 local network ready; storage remains governed by durable interlock");
    return true;
}
