// P3: RAM-only laboratory Wi-Fi. All driver commands execute in the
// existing serialized HTTP context (or app_main before server startup).
// AP shutdown remains gated until protected admin and STA proof exist.
#include "network_policy.hpp"
static smartusb::NetworkPolicy network_policy;
static bool network_configured=false;
static bool network_trial=false;
static bool network_secure_trial=false;
static bool network_previous_configured=false;
static wifi_config_t network_previous{};
static char network_previous_host[32]{};
static uint64_t network_trial_deadline=0;
static const char *network_result="IDLE";
static uint64_t network_last_attempt=0;
static bool network_attempted=false;
static bool network_event_ready=false;
static std::atomic<bool> network_got_ip{false};
static std::atomic<uint32_t> network_ip_epoch{0};

static void field_network_event(void *,esp_event_base_t base,int32_t id,void *){
    // No Wi-Fi commands or ownership changes from callback.
    if(base==WIFI_EVENT&&(id==WIFI_EVENT_STA_DISCONNECTED||id==WIFI_EVENT_STA_STOP)){
        network_got_ip.store(false);
    }else if(base==IP_EVENT&&id==IP_EVENT_STA_GOT_IP){
        network_ip_epoch.fetch_add(1);network_got_ip.store(true);
    }else if(base==IP_EVENT&&id==IP_EVENT_STA_LOST_IP){
        network_got_ip.store(false);
    }
}
static bool field_network_connected(){
    return network_event_ready&&network_got_ip.load()&&field_sta_connected();
}
static bool field_network_restore(){
    network_trial=false;network_secure_trial=false;
    network_got_ip.store(false);
    esp_wifi_disconnect();
    esp_err_t err=esp_netif_set_hostname(field_sta,network_previous_host);
    if(err==ESP_OK&&network_previous_configured){
        err=esp_wifi_set_mode(WIFI_MODE_APSTA);
        if(err==ESP_OK)err=esp_wifi_set_config(WIFI_IF_STA,&network_previous);
    }else if(err==ESP_OK)err=esp_wifi_set_mode(WIFI_MODE_AP);
    network_configured=err==ESP_OK&&network_previous_configured;
    memset(&network_previous,0,sizeof(network_previous));
    memset(network_previous_host,0,sizeof(network_previous_host));
    network_policy.reset(static_cast<uint64_t>(esp_timer_get_time()/1000));
    network_attempted=false;
    network_result=err==ESP_OK?"PREVIOUS_RESTORED":"RESTORE_FAILED";
    return err==ESP_OK;
}
static uint32_t network_trial_epoch=0;
static uint8_t network_trial_ssid[32]{};
static uint64_t network_no_ip_since=0;
static bool field_trial_matches(){
    wifi_ap_record_t associated{};
    return esp_wifi_sta_get_ap_info(&associated)==ESP_OK&&
        memcmp(associated.ssid,network_trial_ssid,sizeof(network_trial_ssid))==0;
}
static void field_network_tick(){
    if(!network_event_ready||ownership.busy())return;
    const uint64_t now=static_cast<uint64_t>(esp_timer_get_time()/1000);
    const bool ready=field_network_connected();
    if(network_trial){
        // A fresh DHCP event is mandatory, not a stale IP from previous STA.
        if(now>=network_trial_deadline){
            field_network_restore();return;
        }
        if(ready&&field_trial_matches()&&network_ip_epoch.load()!=network_trial_epoch){
            if(network_secure_trial)network_result="AWAITING_STA_CONFIRM";
            else{
                network_trial=false;network_result="CONNECTED_RAM";
                memset(&network_previous,0,sizeof(network_previous));
                memset(network_previous_host,0,sizeof(network_previous_host));
            }
        }else if(network_secure_trial)network_result="CONNECTING";
    }
    smartusb::NetworkFacts facts;
    facts.configured=network_configured;facts.sta_ready=ready;
    facts.ap_active=field_ap&&esp_netif_is_netif_up(field_ap);
    // The existing AP stays enabled in this increment. No remote admin
    // proof, so auto_off/admin_ready/proof remain false.
    if(!facts.ap_active)return; // don't guess an unverified AP recovery path
    if(ready){network_attempted=false;network_no_ip_since=0;}
    else if(facts.configured){
        wifi_ap_record_t associated{};
        if(esp_wifi_sta_get_ap_info(&associated)==ESP_OK){
            // Associated but DHCP unavailable: give DHCP time before a controlled retry.
            if(!network_no_ip_since)network_no_ip_since=now;
            if(now-network_no_ip_since<30000)return;
            if(esp_wifi_disconnect()!=ESP_OK)return;
            network_got_ip.store(false);network_no_ip_since=0;
            network_attempted=true;network_last_attempt=now;return;
        }
        network_no_ip_since=0;
    }
    // A connect attempt can last several seconds; do not restart an active scan.
    if(!ready&&network_attempted&&now-network_last_attempt<15000)return;
    const auto action=network_policy.tick(facts,now);
    if(action==smartusb::NetworkAction::CONNECT){
        network_attempted=true;network_last_attempt=now;
        if(esp_wifi_connect()!=ESP_OK&&!network_trial)network_result="RETRY";
    }
}
static bool field_network_begin(const char *ssid,const char *password,const char *hostname,bool secure=false){
    if(!network_event_ready||network_trial||!field_ap||!esp_netif_is_netif_up(field_ap))return false;
    const char *prior=nullptr;
    if(esp_netif_get_hostname(field_sta,&prior)!=ESP_OK||!prior||strlen(prior)>=sizeof(network_previous_host))return false;
    strcpy(network_previous_host,prior);
    network_previous_configured=network_configured;
    if(network_configured&&esp_wifi_get_config(WIFI_IF_STA,&network_previous)!=ESP_OK){
        memset(&network_previous,0,sizeof(network_previous));return false;
    }
    network_got_ip.store(false);
    network_trial_epoch=network_ip_epoch.load();
    esp_wifi_disconnect();
    esp_err_t err=esp_netif_set_hostname(field_sta,hostname);
    if(err==ESP_OK)err=esp_wifi_set_mode(WIFI_MODE_APSTA);
    wifi_config_t sta{};
    memcpy(sta.sta.ssid,ssid,strlen(ssid));memcpy(sta.sta.password,password,strlen(password));
    sta.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;
    if(err==ESP_OK)err=esp_wifi_set_config(WIFI_IF_STA,&sta);
    memset(&sta,0,sizeof(sta));
    if(err!=ESP_OK){field_network_restore();return false;}
    const uint64_t now=static_cast<uint64_t>(esp_timer_get_time()/1000);
    memset(network_trial_ssid,0,sizeof(network_trial_ssid));
    memcpy(network_trial_ssid,ssid,strlen(ssid));
    network_no_ip_since=0;
    network_trial=true;network_configured=true;
    network_secure_trial=secure;
    network_trial_deadline=now+(secure?120000:60000);
    network_policy.reset(now);
    network_attempted=true;network_last_attempt=now;
    network_result="CONNECTING";
    if(esp_wifi_connect()!=ESP_OK){field_network_restore();return false;}
    return true;
}
