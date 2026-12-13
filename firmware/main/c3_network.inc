// C3 commissioning network adapter; all driver actions in app_main before
// server startup or the serialized HTTP task. No ownership/storage actions.
#include "c3_network_policy.hpp"
static smartusb::c3::NetworkTrial c3_trial;
static smartusb::StaProfile c3_active_network{},c3_candidate_network{};
static bool c3_has_active=false,c3_try_sta=false,c3_ap_off_pending=false;
static uint64_t c3_retry_at=0;
static uint32_t c3_retry_ms=1000;
static const char *c3_net_result="AP_ONLY";
static uint32_t c3_admin_src=0,c3_admin_dst=0;
static bool c3_button_available=false;
static bool c3_recovery_active=false,c3_persistence_uncertain=false;
static std::atomic<uint32_t> c3_assoc_epoch{0},c3_ip_assoc_epoch{0};
static uint32_t c3_trial_assoc_epoch=0;
static uint32_t c3_proof_ip=0,c3_proof_epoch=0;
static void c3_connection_event(void *arg,esp_event_base_t base,int32_t id,void *data){
    // Observe both a new association and subsequent DHCP. The legacy event
    // helper retains its original semantics for c1/c2.
    if(base==WIFI_EVENT&&id==WIFI_EVENT_STA_CONNECTED){
        c3_assoc_epoch.fetch_add(1);c3_ip_assoc_epoch.store(0);network_got_ip.store(false);
    }else if(base==WIFI_EVENT&&(id==WIFI_EVENT_STA_DISCONNECTED||id==WIFI_EVENT_STA_STOP)){
        c3_ip_assoc_epoch.store(0);
    }else if(base==IP_EVENT&&id==IP_EVENT_STA_GOT_IP){
        c3_ip_assoc_epoch.store(c3_assoc_epoch.load());
    }else if(base==IP_EVENT&&id==IP_EVENT_STA_LOST_IP)c3_ip_assoc_epoch.store(0);
    field_network_event(arg,base,id,data);
}
static bool c3_ap_on(){
    wifi_mode_t m{};
    esp_netif_ip_info_t info{};
    return esp_wifi_get_mode(&m)==ESP_OK&&(m==WIFI_MODE_AP||m==WIFI_MODE_APSTA)&&
        field_ap&&esp_netif_is_netif_up(field_ap)&&esp_netif_get_ip_info(field_ap,&info)==ESP_OK&&
        ntohl(info.ip.addr)==smartusb::c3::setup_subnet.ip&&ntohl(info.netmask.addr)==smartusb::c3::setup_subnet.mask;
}
static smartusb::c3::Subnet c3_sta_subnet(){
    esp_netif_ip_info_t info{};
    if(!field_network_connected()||esp_netif_get_ip_info(field_sta,&info)!=ESP_OK)return {};
    return {ntohl(info.ip.addr),ntohl(info.netmask.addr)};
}
static bool c3_matches(const smartusb::StaProfile &p){
    wifi_ap_record_t ap{};
    if(esp_wifi_sta_get_ap_info(&ap)!=ESP_OK)return false;
    return strnlen(reinterpret_cast<const char*>(ap.ssid),sizeof(ap.ssid))==strlen(p.ssid)&&
        memcmp(ap.ssid,p.ssid,strlen(p.ssid))==0;
}
static bool c3_protected_ap(){
    wifi_config_t cfg{};
    if(esp_wifi_get_config(WIFI_IF_AP,&cfg)!=ESP_OK)return false;
    const size_t plen=strlen(c3_factory.ap_password);
    const bool good=plen>=8&&plen<=63&&cfg.ap.authmode==WIFI_AUTH_WPA2_PSK&&
        cfg.ap.ssid_len==strlen(c3_ap_name)&&memcmp(cfg.ap.ssid,c3_ap_name,cfg.ap.ssid_len)==0&&
        strnlen(reinterpret_cast<const char*>(cfg.ap.password),sizeof(cfg.ap.password))==plen&&
        smartusb::equal_secret(reinterpret_cast<const char*>(cfg.ap.password),c3_factory.ap_password,plen);
    smartusb::wipe_secret(&cfg,sizeof(cfg));return good;
}
static void c3_revoke(){
    c3_admin.clear();c3_preauth.clear();c3_admin_src=c3_admin_dst=0;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    c3_operator_tokens.clear();
#endif
}
static bool c3_apply_sta(const smartusb::StaProfile &p,bool keep_ap){
    if(!smartusb::valid_sta(p))return false;
    network_got_ip.store(false);c3_ip_assoc_epoch.store(0);
    esp_wifi_disconnect();
    auto err=esp_wifi_set_mode(keep_ap?WIFI_MODE_APSTA:WIFI_MODE_STA);
    if(err==ESP_OK)err=esp_netif_set_hostname(field_sta,p.hostname);
    wifi_config_t cfg{};
    memcpy(cfg.sta.ssid,p.ssid,strlen(p.ssid));
    memcpy(cfg.sta.password,p.password,strlen(p.password));
    cfg.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;
    if(err==ESP_OK)err=esp_wifi_set_config(WIFI_IF_STA,&cfg);
    smartusb::wipe_secret(&cfg,sizeof(cfg));
    c3_try_sta=err==ESP_OK;
    c3_retry_ms=1000;c3_retry_at=c3_now()+15000;
    if(c3_try_sta)esp_wifi_connect();
    return c3_try_sta;
}
static bool c3_restore_network(){
    c3_trial.clear();smartusb::wipe_secret(&c3_candidate_network,sizeof(c3_candidate_network));
    c3_ap_off_pending=false;c3_admin_recovery.clear();c3_revoke();
    network_got_ip.store(false);esp_wifi_disconnect();
    c3_try_sta=false;
    // Keep protected AP available after unsuccessful trial.
    if(!c3_protected_ap()||esp_wifi_set_mode(WIFI_MODE_AP)!=ESP_OK){
        c3_rf_ready=false;esp_wifi_stop();c3_clear_network_display();c3_net_result="RECOVERY_FAILED";return false;
    }
    const bool good=!c3_has_active||c3_apply_sta(c3_active_network,true);
    c3_net_result=good?"PREVIOUS_RESTORED":"RESTORE_FAILED";
    return good;
}
static bool c3_sta_ready(){
    const auto sta=c3_sta_subnet();
    const auto &p=c3_trial.active()?c3_candidate_network:c3_active_network;
    const auto assoc=c3_assoc_epoch.load();
    return c3_try_sta&&assoc!=0&&c3_ip_assoc_epoch.load()==assoc&&
        (!c3_trial.active()||assoc!=c3_trial_assoc_epoch)&&
        smartusb::c3::sta_subnet_ok(sta)&&c3_matches(p);
}
static void c3_network_tick(){
    const auto now=c3_now();
    if(c3_trial.expired(now)){c3_restore_network();return;}
    const auto sta=c3_sta_subnet();
    if(sta.ip&&!smartusb::c3::sta_subnet_ok(sta)){
        // Reject overlap and keep AP reachable; do not loop into same overlap.
        if(c3_trial.active()){c3_restore_network();return;}
        c3_try_sta=false;network_got_ip.store(false);esp_wifi_disconnect();
        c3_net_result="SUBNET_CONFLICT";c3_ap_off_pending=false;
        return;
    }
    if(c3_sta_ready()){
        c3_retry_ms=1000;c3_retry_at=now+15000;
        if(c3_trial.active())c3_net_result="AWAITING_STA_CONFIRM";
        else if(!c3_ap_on()&&!c3_persistence_uncertain)c3_net_result="CONNECTED";
        if(c3_ap_off_pending&&(sta.ip!=c3_proof_ip||network_ip_epoch.load()!=c3_proof_epoch)){
            c3_ap_off_pending=false;c3_net_result="RECONFIRM_STA";
        }
        if(c3_ap_off_pending&&c3_button_available&&!c3_trial.active()&&!c3_persistence_uncertain&&c3_protected_ap()){
            if(esp_wifi_set_mode(WIFI_MODE_STA)==ESP_OK){
                c3_ap_off_pending=false;c3_recovery_active=false;c3_admin_recovery.clear();c3_preauth.clear();
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
                c3_operator_tokens.clear();
#endif
                c3_net_result="CONNECTED";
            }
        }
        // Recovery AP is closed only after an explicit authenticated STA
        // request; a DHCP lease alone is not proof of browser reachability.
    }else if(c3_try_sta&&now>=c3_retry_at){
        wifi_ap_record_t ap{};
        if(esp_wifi_sta_get_ap_info(&ap)==ESP_OK){
            esp_wifi_disconnect();network_got_ip.store(false);
        }else esp_wifi_connect();
        c3_retry_at=now+15000+c3_retry_ms;
        if(c3_retry_ms<30000)c3_retry_ms=c3_retry_ms>=15000?30000:c3_retry_ms*2;
    }
}
static bool c3_recover_ap(){
    if(!c3_protected_ap())return false;
    wifi_mode_t mode{};
    if(esp_wifi_get_mode(&mode)!=ESP_OK)return false;
    if(mode==WIFI_MODE_STA&&esp_wifi_set_mode(WIFI_MODE_APSTA)!=ESP_OK)return false;
    if(!c3_protected_ap()){
        if(mode==WIFI_MODE_STA)esp_wifi_set_mode(WIFI_MODE_STA);
        else{c3_rf_ready=false;esp_wifi_stop();c3_clear_network_display();}
        return false;
    }
    if(mode!=WIFI_MODE_STA&&mode!=WIFI_MODE_AP&&mode!=WIFI_MODE_APSTA)return false;
    c3_ap_off_pending=false;c3_recovery_active=true;
    if(!c3_persistence_uncertain)c3_net_result="RECOVERY_AP";
    return true;
}
