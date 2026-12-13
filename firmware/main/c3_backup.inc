// Monthly backup candidate: only marked PC volumes, never interrupts MSC.
// DHCP by default; optional admin-configured NTP, no implicit public fallback.
#include "esp_netif_sntp.h"
#include "esp_sntp.h"
#include "c3_ntp_nvs.hpp"
#include "c3_backup_policy.hpp"
#include "c3_backup_receipt_nvs.hpp"
#include <ctime>
static smartusb::c3::BackupSchedule c3_backup_schedule;
static bool c3_backup_config_valid=true,c3_sntp_initialized=false,c3_clock_active=false;
static uint32_t c3_clock_epoch=0;
static char c3_ntp_host[smartusb::c3::ntp_host_capacity]{};
static bool c3_ntp_config_valid=true,c3_ntp_wait_dhcp=false;
static uint32_t c3_ntp_dhcp_epoch=0;
static uint64_t c3_ntp_last_start=0;
static std::atomic<bool> c3_clock_accept{false};
static std::atomic<uint32_t> c3_sync_second{0};
static const char *c3_backup_result="DISABLED";
static char c3_backup_month[8]{};
static uint64_t c3_backup_next=0;
static std::vector<std::string> c3_backup_attempted;
static bool c3_backup_window=false;
static void c3_time_synced(struct timeval *tv){
    if(tv&&c3_clock_accept.load())c3_sync_second.store(static_cast<uint32_t>(esp_timer_get_time()/1000000)+1);
}
static void c3_clock_stop(){
    c3_clock_accept=false;c3_sync_second=0;c3_clock_active=false;
    if(c3_sntp_initialized)esp_sntp_stop();
}
static void c3_clock_deinit(){
    c3_clock_stop();
    if(c3_sntp_initialized)esp_netif_sntp_deinit();
    c3_sntp_initialized=false;
}
static bool c3_clock_init(){
    // ESP-IDF 5.5.4 only enables DHCP server mode during init, it does
    // not disable it on deinit. Explicitly clear former source on change.
    esp_sntp_servermode_dhcp(!c3_ntp_host[0]);
    ip_addr_t empty{};
    for(unsigned i=0;i<CONFIG_LWIP_SNTP_MAX_SERVERS;++i)esp_sntp_setserver(i,&empty);
    if(!c3_ntp_config_valid)return false;
    esp_sntp_config_t cfg=ESP_NETIF_SNTP_DEFAULT_CONFIG_MULTIPLE(0,{});
    cfg.start=false;cfg.server_from_dhcp=!c3_ntp_host[0];
    cfg.wait_for_sync=false;cfg.sync_cb=c3_time_synced;
    if(c3_ntp_host[0]){cfg.num_of_servers=1;cfg.servers[0]=c3_ntp_host;}
    c3_sntp_initialized=esp_netif_sntp_init(&cfg)==ESP_OK;
    return c3_sntp_initialized;
}
static void c3_backup_init(){
    uint32_t word=0;nvs_handle_t h;
    auto e=nvs_open("c3_config",NVS_READONLY,&h);
    if(e==ESP_OK){e=nvs_get_u32(h,"backup_sched_v1",&word);nvs_close(h);}
    if(e!=ESP_ERR_NVS_NOT_FOUND)c3_backup_config_valid=e==ESP_OK&&smartusb::c3::decode_schedule(word,c3_backup_schedule);
    if(!c3_backup_config_valid)c3_backup_result="CONFIG_INVALID";
    else c3_backup_result=c3_backup_schedule.enabled?"WAITING":"DISABLED";
    // Managed C3 never deletes smb_v1. An absent profile AND absent
    // receipt establish no legacy C3 PC publication under this lifecycle.
    // Unknown/corrupt previously configured history needs admin review.
    using namespace smartusb::c3;
    BackupBoundary bound;BackupReceipt receipt;SmbProfile previous;
    if(BoundaryNvs::read(bound)==BoundaryState::UNKNOWN&&
       c3_setup_store.smb(previous)==LoadState::ABSENT&&
       ReceiptNvs::read(receipt)==ReceiptState::ABSENT)
        BoundaryNvs::reconcile({-1});
    smartusb::wipe_secret(&previous,sizeof(previous));
    setenv("TZ","CET-1CEST,M3.5.0,M10.5.0/3",1);tzset();
    c3_ntp_config_valid=NtpNvs::read(c3_ntp_host);
    c3_clock_init();
}
static void c3_clock_tick(){
    const bool ready=c3_sntp_initialized&&c3_has_active&&!c3_trial.active()&&
        !c3_persistence_uncertain&&c3_sta_ready();
    if(!ready){if(c3_clock_active)c3_clock_stop();return;}
    const auto epoch=c3_assoc_epoch.load();
    if(c3_ntp_wait_dhcp){
        if(epoch==c3_ntp_dhcp_epoch)return;
        c3_ntp_wait_dhcp=false;
    }
    if(!c3_clock_active||epoch!=c3_clock_epoch){
        c3_clock_stop();c3_clock_epoch=epoch;
        c3_clock_accept=true;
        c3_ntp_last_start=c3_now();
        c3_clock_active=esp_netif_sntp_start()==ESP_OK;
        if(!c3_clock_active)c3_clock_accept=false;
    }
}
static bool c3_local_date(char (&out)[11]){
    out[0]=0;
    const uint32_t sync=c3_sync_second.load();
    const auto now=static_cast<uint32_t>(esp_timer_get_time()/1000000)+1;
    if(!c3_clock_active||!c3_sta_ready()||c3_trial.active()||
       c3_clock_epoch!=c3_assoc_epoch.load()||!sync||now-sync>21600u)return false;
    const time_t stamp=time(nullptr);struct tm t{};
    if(!localtime_r(&stamp,&t)||t.tm_year<120||t.tm_year>199||
       t.tm_mon<0||t.tm_mon>11||t.tm_mday<1||t.tm_mday>31)return false;
    return strftime(out,sizeof(out),"%Y-%m-%d",&t)==10&&smartusb::c3::valid_civil_date(out);
}
static esp_err_t c3_ntp_status(httpd_req_t *req){
    if(!c3_field_admin(req))return c3_reject(req,"403 Forbidden","Admin required");
    char date[11]{},now[20]{};
    bool synced=c3_local_date(date);
    if(synced){
        const time_t stamp=time(nullptr);struct tm t{};
        synced=localtime_r(&stamp,&t)&&strftime(now,sizeof(now),"%Y-%m-%d %H:%M:%S",&t)==19;
    }
    const char *state=!c3_ntp_config_valid?"CONFIG_INVALID":!c3_sntp_initialized?"INIT_FAILED":
        c3_ntp_wait_dhcp?"WAIT_DHCP_LEASE":!c3_sta_ready()?"OFFLINE":synced?"SYNCED":"WAITING";
    char body[512]{};
    snprintf(body,sizeof(body),"{\"mode\":\"%s\",\"server\":\"%s\",\"state\":\"%s\",\"now\":\"%s\"}",
        c3_ntp_host[0]?"manual":"dhcp",c3_ntp_host,state,synced?now:"");
    return c3_response(req,"200 OK",body,"application/json");
}
static esp_err_t c3_ntp_save(httpd_req_t *req){
    using namespace smartusb::c3;
    if(!c3_field_admin(req)||!c3_header(req,"Content-Type","application/json"))
        return c3_reject(req,"403 Forbidden","Admin required");
    cJSON *root=field_read_json(req,512);
    const auto *mode=cJSON_GetObjectItemCaseSensitive(root,"mode");
    const auto *server=cJSON_GetObjectItemCaseSensitive(root,"server");
    char next[ntp_host_capacity]{};
    bool valid=cJSON_IsObject(root)&&cJSON_GetArraySize(root)==2&&cJSON_IsString(mode)&&
        cJSON_IsString(server)&&valid_ntp_host(server->valuestring);
    if(valid){
        if(!strcmp(mode->valuestring,"manual")&&*server->valuestring)
            strcpy(next,server->valuestring);
        else if(strcmp(mode->valuestring,"dhcp")||*server->valuestring)valid=false;
    }
    if(root)cJSON_Delete(root);
    if(!valid)return c3_reject(req,"400 Bad Request","Invalid NTP server");
    if(c3_ntp_config_valid&&c3_sntp_initialized&&!strcmp(next,c3_ntp_host))
        return c3_ntp_status(req);
    // Stop old source before modifying the stable hostname buffer. Failed
    // persistence or init leaves clock invalid, never silently falls back.
    c3_clock_deinit();
    if(!NtpNvs::save(next)){
        c3_ntp_config_valid=false;
        return c3_reject(req,"503 Service Unavailable","NTP persistence uncertain");
    }
    strcpy(c3_ntp_host,next);c3_ntp_config_valid=true;
    c3_ntp_wait_dhcp=!next[0]&&c3_sta_ready();
    c3_ntp_dhcp_epoch=c3_assoc_epoch.load();
    if(!c3_clock_init())return c3_reject(req,"503 Service Unavailable","NTP initialization failed");
    c3_clock_tick();
    return c3_ntp_status(req);
}
static esp_err_t c3_ntp_sync(httpd_req_t *req){
    if(req->content_len||!c3_field_admin(req))return c3_reject(req,"403 Forbidden","Admin required");
    if(!c3_ntp_config_valid||!c3_sntp_initialized||!c3_sta_ready()||c3_trial.active()||c3_ntp_wait_dhcp)
        return c3_reject(req,"409 Conflict","NTP configuration, network or new DHCP lease required");
    if(c3_ntp_last_start&&c3_now()-c3_ntp_last_start<15000)
        return c3_reject(req,"429 Too Many Requests","NTP retry after 15 seconds");
    c3_clock_stop();c3_clock_tick();
    return c3_ntp_status(req);
}
static bool c3_local_month(char (&out)[8],unsigned &day){
    out[0]=0;day=0;char date[11]{};
    if(!c3_local_date(date))return false;
    memcpy(out,date,7);out[7]=0;
    day=unsigned(date[8]-'0')*10+unsigned(date[9]-'0');return true;
}
// Only called after SMB readback success. The record is descriptive and is
// never used to bypass re-verification of files or authorize local removal.
static bool c3_record_backup(const char *month){
    char current[8]{};unsigned day=0;
    uint32_t stamp=0;
    if(c3_local_month(current,day)){
        const auto now=time(nullptr);
        if(now>0&&static_cast<uint64_t>(now)<=UINT32_MAX)stamp=static_cast<uint32_t>(now);
    }
    return smartusb::c3::ReceiptNvs::save({smartusb::c3::month_index(month),stamp});
}
static void c3_reset_backup_window(){
    c3_backup_attempted.clear();c3_backup_window=false;c3_backup_next=0;
}
static void c3_backup_destination_changed(){
    c3_backup_month[0]=0;
    c3_backup_result=c3_backup_schedule.enabled?"WAITING":"DISABLED";
    c3_reset_backup_window();
}
static bool c3_due_months(const char *current,unsigned day,std::vector<std::string> &out){
    using namespace smartusb::archive_test;
    DIR *years=opendir("/sd/Backup");if(!years)return errno==ENOENT;
    unsigned visited=0;bool ok=true;
    for(;;){
        errno=0;dirent *y=readdir(years);if(!y){if(errno)ok=false;break;}
        if(++visited>512){ok=false;break;}
        if(!smartusb::year_name(y->d_name))continue;
        const std::string year=y->d_name;
        DIR *months=opendir(("/sd/Backup/"+year).c_str());
        if(!months){ok=false;break;}
        for(;;){
            errno=0;dirent *mo=readdir(months);if(!mo){if(errno)ok=false;break;}
            if(++visited>512){ok=false;break;}
            if(!smartusb::month_name(mo->d_name))continue;
            const std::string month=year+"-"+mo->d_name;
            if(smartusb::c3::backup_due(month.c_str(),current,day,c3_backup_schedule)){
                if(out.size()>=128){ok=false;break;}
                out.push_back(month);
            }
        }
        if(closedir(months)!=0)ok=false;
        if(!ok)break;
    }
    if(closedir(years)!=0)ok=false;
    std::sort(out.begin(),out.end());return ok;
}
static void c3_backup_tick(){
    if(!runtime_storage_allowed||ownership.owner()!=Owner::FIRMWARE){
        c3_reset_backup_window();return;
    }
    if(!c3_backup_config_valid||!c3_backup_schedule.enabled)return;
    const auto now=c3_now();
    if(!c3_backup_window){c3_backup_window=true;c3_backup_next=now+30000;return;}
    if(now<c3_backup_next||ownership.busy()||!probe_ota_network_allowed())return;
    c3_backup_next=now+30000;
    char current[8];unsigned day=0;
    if(!c3_local_month(current,day)){c3_backup_result="CLOCK_REQUIRED";return;}
#ifdef SMARTUSB_SMB_TEST
    if(!ownership.begin_io())return;
    using namespace smartusb::archive_test;
    if(!test_marker("/sd",Mode::PC_WORKFLOW)||!all_work_safe("/sd")){
        c3_backup_result="TEST_MARKER_OR_WORK_REQUIRED";ownership.end_io();return;
    }
    std::vector<std::string> months;
    if(!c3_due_months(current,day,months)){
        c3_backup_result="SCAN_ERROR";ownership.end_io();return;
    }
    const auto next=std::find_if(months.begin(),months.end(),[](const std::string &x){
        return std::find(c3_backup_attempted.begin(),c3_backup_attempted.end(),x)==c3_backup_attempted.end();
    });
    if(next==months.end()){if(c3_backup_attempted.empty())c3_backup_result="NO_DUE_MONTH";ownership.end_io();return;}
    if(c3_backup_attempted.size()>=128){ownership.end_io();return;}
    c3_backup_attempted.push_back(*next);
    snprintf(c3_backup_month,sizeof(c3_backup_month),"%s",next->c_str());
    c3_backup_result=field_smb::run(*next,Mode::PC_WORKFLOW);
    if(!strcmp(c3_backup_result,"VERIFIED_TEST_COPY")&&!c3_record_backup(c3_backup_month))
        c3_backup_result="COPY_VERIFIED_RECEIPT_UNCERTAIN";
    ownership.end_io();
    c3_backup_next=c3_now()+30000;
#else
    c3_backup_result="SMB_NOT_LINKED";
#endif
}
static esp_err_t c3_backup_settings_get(httpd_req_t *req){
    if(!c3_field_admin(req))return c3_reject(req,"403 Forbidden","Admin required");
    char body[160];
    snprintf(body,sizeof(body),"{\"enabled\":%s,\"day\":%u,\"valid\":%s}",
        c3_backup_schedule.enabled?"true":"false",unsigned(c3_backup_schedule.day),c3_backup_config_valid?"true":"false");
    return c3_response(req,"200 OK",body,"application/json");
}
static esp_err_t c3_backup_settings_post(httpd_req_t *req){
    if(!c3_field_admin(req)||!c3_header(req,"Content-Type","application/json"))
        return c3_reject(req,"403 Forbidden","Admin required");
    cJSON *root=field_read_json(req,160);
    // Exceptional one-time reconciliation, same protected settings route.
    // Administrator must inspect ALL former destinations, not merely receipt.
    const auto *history=cJSON_GetObjectItemCaseSensitive(root,"history_through");
    const auto *confirmed=cJSON_GetObjectItemCaseSensitive(root,"history_confirmed");
    if(history||confirmed){
        using namespace smartusb::c3;
        const bool valid=cJSON_IsObject(root)&&cJSON_GetArraySize(root)==2&&
            cJSON_IsString(history)&&cJSON_IsTrue(confirmed)&&
            (!*history->valuestring||month_index(history->valuestring)>=12);
        const int through=valid&&*history->valuestring?month_index(history->valuestring):-1;
        if(root)cJSON_Delete(root);
        if(!valid||ownership.busy()||ownership.failed())
            return c3_reject(req,"409 Conflict","Explicit inspected backup history required");
        if(!BoundaryNvs::reconcile({through}))
            return c3_reject(req,"409 Conflict","Backup history conflicts or NVS uncertain");
        return c3_response(req,"200 OK","Backup history reconciled; boundary cannot decrease");
    }
    const auto *enabled=cJSON_GetObjectItemCaseSensitive(root,"enabled");
    const auto *day=cJSON_GetObjectItemCaseSensitive(root,"day");
    const bool valid=cJSON_IsObject(root)&&cJSON_GetArraySize(root)==2&&cJSON_IsBool(enabled)&&
        cJSON_IsNumber(day)&&day->valuedouble==day->valueint&&day->valueint>=1&&day->valueint<=28;
    smartusb::c3::BackupSchedule next{valid&&cJSON_IsTrue(enabled),static_cast<uint8_t>(valid?day->valueint:5)};
    if(root)cJSON_Delete(root);
    if(!valid||!c3_backup_config_valid)return c3_reject(req,"400 Bad Request","Invalid or corrupt backup schedule");
    const auto word=smartusb::c3::encode_schedule(next);
    nvs_handle_t h;auto e=nvs_open("c3_config",NVS_READWRITE,&h);
    uint32_t checked=0;
    if(e==ESP_OK){
        e=nvs_set_u32(h,"backup_sched_v1",word);
        if(e==ESP_OK)e=nvs_commit(h);
        if(e==ESP_OK)e=nvs_get_u32(h,"backup_sched_v1",&checked);
        nvs_close(h);
    }
    if(e!=ESP_OK||checked!=word){
        c3_backup_config_valid=false;c3_backup_result="CONFIG_INVALID";
        return c3_reject(req,"503 Service Unavailable","Schedule persistence uncertain");
    }
    c3_backup_schedule=next;c3_backup_result=next.enabled?"WAITING":"DISABLED";c3_reset_backup_window();
    // The response uses the newly verified in-memory record; no secret values.
    char body[160];
    snprintf(body,sizeof(body),"{\"enabled\":%s,\"day\":%u,\"valid\":true}",next.enabled?"true":"false",unsigned(next.day));
    return c3_response(req,"200 OK",body,"application/json");
}
static esp_err_t c3_backup_now_test(httpd_req_t *req){
#ifndef SMARTUSB_SMB_TEST
    return c3_reject(req,"403 Forbidden","SMB not linked");
#else
    using namespace smartusb::archive_test;
    if(req->content_len||!c3_field_admin(req)||!field_request(req)||!field_revision_matches(req)||
       !c3_header(req,"X-Field-Write","backup-test"))
        return c3_reject(req,"403 Forbidden","Current authorized PC consultation required");
    char query[32]{};
    if(httpd_req_get_url_query_str(req,query,sizeof(query))!=ESP_OK||strncmp(query,"month=",6)||!valid_month(query+6))
        return c3_reject(req,"400 Bad Request","Test month required");
    if(!ownership.begin_io())return c3_reject(req,"409 Conflict","FAT unavailable");
    memcpy(c3_backup_month,query+6,7);c3_backup_month[7]=0;
    c3_backup_result=field_smb::run(query+6,Mode::PC_WORKFLOW);
    if(!strcmp(c3_backup_result,"VERIFIED_TEST_COPY")&&!c3_record_backup(c3_backup_month))
        c3_backup_result="COPY_VERIFIED_RECEIPT_UNCERTAIN";
    ownership.end_io();
    return c3_response(req,!strcmp(c3_backup_result,"VERIFIED_TEST_COPY")?"200 OK":"409 Conflict",c3_backup_result);
#endif
}
