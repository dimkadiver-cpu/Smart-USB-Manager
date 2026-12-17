// Shared V9 handlers retain their existing storage and revision checks.
// This adapter adds transport/access checks; it never grants ownership.
static smartusb::c3::Access c3_route_access(httpd_req_t *req){
    using namespace smartusb::c3;
    if(req->method!=HTTP_GET&&req->method!=HTTP_POST)return Access::DENY;
    char path[96]{};
    const size_t n=strcspn(req->uri,"?");
    if(n==0||n>=sizeof(path))return Access::DENY;
    memcpy(path,req->uri,n);
    return classify(req->method==HTTP_GET?Method::GET:Method::POST,path);
}
// One-use CSRF is consumed at the dispatcher, not again in nested shared
// handlers. HTTP task serialization and exact request scope prevent reuse.
static httpd_req_t *c3_active_operator_request=nullptr;
static bool c3_operator_command(httpd_req_t *req){return req&&c3_active_operator_request==req;}
static bool c3_operator_ready(){
    return runtime_storage_allowed&&!ownership.failed()&&
        (ownership.owner()==Owner::USB_HOST?(!c3_trial_pc_only()||c3_trial_marker):
         ownership.owner()==Owner::FIRMWARE&&fat_card&&runtime_consult_released);
}
static bool c3_field_allowed(httpd_req_t *req){
    using namespace smartusb::c3;
    uint32_t src=0,dst=0;auto f=c3_request(req,src,dst);
    c3_session_facts(req,f,src,dst);
    // Legacy isolated test endpoints retain their admin access policy.
    f.field_test=runtime_storage_allowed;
#ifdef SMARTUSB_SMB_TEST
    if(strcmp(req->uri,"/api/field/smb-config-test")==0)f.field_test=true;
#endif
    if(req->method==HTTP_POST&&(!probe_ota_network_allowed()||
       httpd_req_get_hdr_value_len(req,"Transfer-Encoding")))return false;
    if(c3_route_access(req)==Access::OPERATOR_WRITE){
        f.csrf_valid=c3_operator_command(req)&&c3_operator_ready();
    }
    return allows(c3_route_access(req),f);
}
static bool c3_field_admin(httpd_req_t *req){
    using A=smartusb::c3::Access;
    const auto a=c3_route_access(req);
    return (a==A::ADMIN_READ||a==A::ADMIN_WRITE||a==A::ADMIN_AP_WRITE||
        a==A::FIELD_TEST_WRITE||a==A::FIELD_TEST_AP_WRITE)&&c3_field_allowed(req);
}
static bool c3_storage_command_allowed(httpd_req_t *req){
    using A=smartusb::c3::Access;
    if(c3_route_access(req)==A::OPERATOR_WRITE)
        return c3_operator_command(req)&&c3_field_allowed(req);
    return c3_field_admin(req);
}
static esp_err_t c3_operator_challenge(httpd_req_t *req){
    using namespace smartusb::c3;
    uint32_t src=0,dst=0;auto f=c3_request(req,src,dst);
    if(!allows(Access::OPERATOR_READ,f)||!c3_operator_ready()||
       req->content_len||!c3_header(req,"X-C3-Request","yes"))
        return c3_reject(req,"403 Forbidden","Current local operator workflow required");
    char token[65]{},body[96]{};
    if(!c3_random_hex(token)||!c3_operator_tokens.issue(token,src,dst,c3_now())){
        smartusb::wipe_secret(token,sizeof(token));
        return c3_reject(req,"429 Too Many Requests","Retry after challenge expiry");
    }
    snprintf(body,sizeof(body),"{\"challenge\":\"%s\"}",token);
    smartusb::wipe_secret(token,sizeof(token));
    const auto rc=c3_response(req,"200 OK",body,"application/json");
    smartusb::wipe_secret(body,sizeof(body));return rc;
}
static esp_err_t c3_operator_page(httpd_req_t *req){
    if(!c3_field_allowed(req)||!c3_factory.admin_configured)
        return c3_reject(req,"403 Forbidden","Complete protected commissioning first");
    httpd_resp_set_hdr(req,"X-Frame-Options","DENY");
    httpd_resp_set_hdr(req,"X-Content-Type-Options","nosniff");
    httpd_resp_set_hdr(req,"Referrer-Policy","no-referrer");
    return field_page_handler(req);
}
#include "c3_next_storage_policy.hpp"
// Only the serialized C3 controller touches these timer facts. No FAT task
// or network heartbeat can prolong consultation.
static smartusb::c3::next::ConsultationTimer c3_consult_timer;
static unsigned c3_consult_minutes=15;
static bool c3_consult_config_valid=true,c3_consult_active=false;
static uint32_t c3_consult_revision=0;
static uint64_t c3_consult_activity_at=0,c3_consult_retry_at=0;
static const char *c3_consult_result="IDLE";
static void c3_consult_config_load(){
    nvs_handle_t h;uint32_t value=0;auto e=nvs_open("c3_config",NVS_READONLY,&h);
    if(e==ESP_OK){e=nvs_get_u32(h,"consult_timeout",&value);nvs_close(h);}
    if(e==ESP_ERR_NVS_NOT_FOUND)return;
    c3_consult_config_valid=e==ESP_OK&&smartusb::c3::next::valid_timeout(value);
    if(c3_consult_config_valid)c3_consult_minutes=value;
    else c3_consult_minutes=0;
}
static void c3_consult_sync(){
    const bool active=runtime_storage_allowed&&!ownership.failed()&&
        ownership.owner()==Owner::FIRMWARE&&fat_card&&runtime_consult_released&&
        (!c3_trial_pc_only()||c3_trial_marker);
    if(!active){
        c3_consult_timer.stop();c3_consult_active=false;return;
    }
    if(!c3_consult_active){
        c3_consult_active=true;c3_consult_revision=field_revision;
        c3_consult_activity_at=0;c3_consult_retry_at=0;c3_consult_result="ACTIVE";
        c3_consult_timer.start(field_revision?field_revision:1,c3_now(),c3_consult_minutes);
    }
}
static void c3_consult_tick(){
    using T=smartusb::c3::next::Timeout;
    c3_consult_sync();
    if(!c3_consult_active||!c3_consult_config_valid)return;
    const auto now=c3_now();
    const auto d=c3_consult_timer.decision(now,true,ownership.busy(),true,
        smartusb::InterlockNvs::read()!=smartusb::BootInterlock::RELEASED||
        !probe_ota_network_allowed());
    if(d==T::WARN){c3_consult_result="WARNING";return;}
    if(d==T::DEFER){c3_consult_result="DEFERRED";return;}
    if(d!=T::RETURN||now<c3_consult_retry_at)return;
    c3_consult_retry_at=now+5000;
    // The existing return path checks unresolved work and exclusively
    // unmounts. No archiving, no deletion, no forced OTA release.
    const auto returned=field_return_command();
    c3_consult_result=returned==FieldReturn::OK?"RETURNED":
        returned==FieldReturn::FAILED?"RETURN_FAILED":"WORK_BLOCKED";
    c3_consult_sync();
}
static esp_err_t c3_consult_activity(httpd_req_t *req){
    if(req->content_len||!c3_header(req,"X-C3-Activity","operator"))
        return c3_reject(req,"400 Bad Request","Explicit operator activity required");
    c3_consult_sync();
    if(!c3_consult_active)
        return c3_reject(req,"409 Conflict","Reload current consultation");
    const auto now=c3_now();
    if(c3_consult_activity_at&&now-c3_consult_activity_at<10000)
        return c3_response(req,"200 OK","RATE_LIMITED");
    if(!c3_consult_timer.activity(c3_consult_revision?c3_consult_revision:1,now,true))
        return c3_reject(req,"409 Conflict","Consultation timer unavailable");
    c3_consult_activity_at=now;c3_consult_retry_at=0;c3_consult_result="ACTIVE";
    return c3_response(req,"200 OK","ACTIVITY_ACCEPTED");
}
static esp_err_t c3_consult_config_save(httpd_req_t *req){
    if(!c3_field_admin(req)||!c3_header(req,"Content-Type","application/json"))
        return c3_reject(req,"403 Forbidden","Admin required");
    if(ownership.busy()||!c3_consult_config_valid)
        return c3_reject(req,"409 Conflict","Configuration invalid or storage busy");
    cJSON *root=field_read_json(req,128);
    const auto *v=cJSON_GetObjectItemCaseSensitive(root,"minutes");
    const bool valid=cJSON_IsObject(root)&&cJSON_GetArraySize(root)==1&&cJSON_IsNumber(v)&&
        v->valuedouble==v->valueint&&v->valueint>=0&&smartusb::c3::next::valid_timeout(unsigned(v->valueint));
    const unsigned next=valid?unsigned(v->valueint):0;
    if(root)cJSON_Delete(root);
    if(!valid)return c3_reject(req,"400 Bad Request","Invalid timeout");
    if(next!=c3_consult_minutes){
        nvs_handle_t h;auto e=nvs_open("c3_config",NVS_READWRITE,&h);uint32_t back=UINT32_MAX;
        if(e==ESP_OK){
            e=nvs_set_u32(h,"consult_timeout",next);
            if(e==ESP_OK)e=nvs_commit(h);
            if(e==ESP_OK)e=nvs_get_u32(h,"consult_timeout",&back);
            nvs_close(h);
        }
        if(e!=ESP_OK||back!=next){c3_consult_config_valid=false;c3_consult_timer.stop();
            return c3_reject(req,"503 Service Unavailable","Timeout persistence uncertain");}
        c3_consult_minutes=next;c3_consult_active=false;c3_consult_sync();
    }
    return c3_response(req,"200 OK","TIMEOUT_SAVED");
}
// Last close checkpoint/result only: no payload, filenames or credentials.
static const char *c3_close_stage="IDLE",*c3_close_result="NONE";
static unsigned c3_close_attempts=0;
static void c3_close_trace(const char *stage){
    c3_close_stage=stage;
    ESP_LOGI(TAG,"PC close: %s stack=%u heap=%u",stage,
        unsigned(uxTaskGetStackHighWaterMark(nullptr)),unsigned(esp_get_free_heap_size()));
}
static esp_err_t c3_operator_status(httpd_req_t *req){
    using namespace smartusb::c3;
    if(!c3_field_allowed(req))return c3_reject(req,"403 Forbidden","Local operator required");
    char ip[16]="OFFLINE";
    const bool sta=c3_sta_ready(),ap=c3_ap_on();
    if(sta){
        esp_ip4_addr_t addr{};addr.addr=htonl(c3_sta_subnet().ip);
        snprintf(ip,sizeof(ip),IPSTR,IP2STR(&addr));
    }else if(ap)strcpy(ip,"192.168.4.1");
    // Legacy test-only marker: used by optional SMB diagnostics, not by normal close.
    bool pc_workflow=false;
    if(runtime_storage_allowed&&ownership.begin_io()){
        pc_workflow=smartusb::archive_test::test_marker("/sd",smartusb::archive_test::Mode::PC_WORKFLOW);
        ownership.end_io();
    }
    char current[8]{},today[11]{};
    const bool clock=c3_local_date(today);
    if(clock)memcpy(current,today,7);
    BackupBoundary boundary;
    const bool history_known=BoundaryNvs::consistent(boundary);
    char backup_through[8]{};
    if(history_known&&boundary.through>=12){
        const unsigned y=unsigned(boundary.through/12),m=unsigned(boundary.through%12+1);
        backup_through[0]=char('0'+y/1000);backup_through[1]=char('0'+y/100%10);
        backup_through[2]=char('0'+y/10%10);backup_through[3]=char('0'+y%10);
        backup_through[4]='-';backup_through[5]=char('0'+m/10);backup_through[6]=char('0'+m%10);
    }
    char last_verified[8]{};
    BackupReceipt receipt;
    const auto receipt_state=ReceiptNvs::read(receipt);
    if(receipt_state==ReceiptState::VALID){
        const unsigned year=static_cast<unsigned>(receipt.month/12);
        const unsigned month=static_cast<unsigned>(receipt.month%12+1);
        // Decoder bounds year to four digits, month to two.
        last_verified[0]=char('0'+year/1000);
        last_verified[1]=char('0'+year/100%10);
        last_verified[2]=char('0'+year/10%10);
        last_verified[3]=char('0'+year%10);
        last_verified[4]='-';last_verified[5]=char('0'+month/10);
        last_verified[6]=char('0'+month%10);
    }
    const auto &outcome=c3_close_snapshot;
    const bool outcome_valid=outcome.valid;
    const bool outcome_matches=outcome_valid&&!ownership.failed()&&
        (ownership.owner()==Owner::USB_HOST||ownership.owner()==Owner::FIRMWARE);
    const auto &gh=c3_release_pull::last_check;
    // CONSULTING is also the normal persisted guard while the live firmware owns FAT.
    // Only expose recovery when that live session no longer exists; retain the guard itself.
    const bool live_consultation=runtime_storage_allowed&&ownership.owner()==Owner::FIRMWARE&&
        fat_card&&runtime_consult_released&&!ownership.failed();
    const bool recovery_required=(c3_split_storage_pending()||c3_can_recover_pending_handback())&&!live_consultation;
    c3_consult_sync();
    const auto remaining=c3_consult_timer.remaining(c3_now());
    char body[2600]{};
    const int body_len=snprintf(body,sizeof(body),"{\"owner\":\"%s\",\"busy\":%s,\"error\":%s,\"ip\":\"%s\",\"sta_connected\":%s,\"ap_active\":%s,\"network_trial\":%s,\"network_result\":\"%s\",\"experimental_handoff\":%s,\"archive_test\":%s,\"smb_test\":%s,\"secure_admin\":true,\"c3_http\":true,\"maintenance_hold\":%s,\"storage_recovery_required\":%s,\"storage_recovery_result\":\"%s\",\"fat_audit_reads\":%u,\"fat_audit_ms\":%u,\"button_ready\":%s,\"revision\":\"%08lx\",\"consultation_interrupted\":%s,\"pc_workflow\":%s,\"operator_pc_ready\":%s,\"pc_trial_only\":%s,\"consult_timeout_minutes\":%u,\"consult_remaining_seconds\":%u,\"consult_timer_valid\":%s,\"consult_timer_result\":\"%s\",\"clock_ready\":%s,\"local_month\":\"%s\",\"local_date\":\"%s\",\"backup_history_known\":%s,\"backup_through\":\"%s\",\"backup_result\":\"%s\",\"backup_month\":\"%s\",\"backup_last_verified\":\"%s\",\"backup_last_epoch\":%lu,\"backup_receipt_invalid\":%s,\"last_close_job\":\"%s\",\"last_close_month\":\"%s\",\"last_close_phase\":\"%s\",\"last_close_matches_card\":%s,\"last_close_uncertain\":%s,\"close_stage\":\"%s\",\"close_result\":\"%s\",\"close_attempts\":%u,\"close_nvs_reason\":\"%s\",\"close_nvs_error\":%d,\"reset_reason\":%d,\"http_stack_hwm\":%u,\"heap_free\":%u,\"github_check\":{\"reason\":\"%s\",\"host\":\"%s\",\"redirects\":%u,\"http\":%d,\"length\":%lld,\"received\":%u,\"api_error\":%d,\"tls_error\":%d,\"tls_code\":%d,\"tls_flags\":%d,\"errno\":%d,\"heap_min\":%u,\"largest_min\":%u,\"elapsed_ms\":%u}}",
        owner_name(),ownership.busy()?"true":"false",ownership.failed()?"true":"false",
        ip,sta?"true":"false",ap?"true":"false",c3_trial.active()?"true":"false",
        c3_net_result,runtime_storage_allowed?"true":"false",
        runtime_storage_allowed?"true":"false",
#ifdef SMARTUSB_SMB_TEST
        runtime_storage_allowed?"true":"false",
#else
        "false",
#endif
        smartusb::InterlockNvs::read()==smartusb::BootInterlock::HOLD?"true":"false",
        recovery_required?"true":"false",c3_storage_recovery_result,c3_fat_audit_reads,c3_fat_audit_ms,c3_button_available?"true":"false",
        static_cast<unsigned long>(field_revision),
        !runtime_storage_allowed&&StorageGuardNvs::read()==StorageGuard::CONSULTING?"true":"false",pc_workflow?"true":"false",
        c3_operator_ready()?"true":"false",c3_trial_pc_only()?"true":"false",c3_consult_minutes,unsigned((remaining+999)/1000),
        c3_consult_config_valid?"true":"false",c3_consult_result,clock?"true":"false",current,today,history_known?"true":"false",backup_through,c3_backup_result,c3_backup_month,last_verified,
        static_cast<unsigned long>(receipt.epoch),receipt_state==ReceiptState::INVALID?"true":"false",
        outcome_valid?outcome.job.c_str():"",outcome_valid?outcome.month.c_str():"",
        outcome_valid?close_phase_name(outcome.phase):"NONE",outcome_matches?"true":"false",
        c3_close_outcome_warning?"true":"false",
        c3_close_stage,c3_close_result,c3_close_attempts,"LOCAL_RECEIPT",0,int(esp_reset_reason()),
        unsigned(uxTaskGetStackHighWaterMark(nullptr)),unsigned(esp_get_free_heap_size()),
        gh.reason,gh.host,gh.redirects,gh.status,static_cast<long long>(gh.length),gh.received,
        gh.api_error,gh.tls_error,gh.tls_code,gh.tls_flags,gh.sys_errno,gh.heap_min,gh.largest_min,gh.elapsed_ms);
    if(body_len<0||size_t(body_len)>=sizeof(body))return c3_reject(req,"500 Internal Server Error","STATUS_TOO_LONG");
    return c3_response(req,"200 OK",body,"application/json");
}
static esp_err_t c3_diagnostics(httpd_req_t *req){
    if(!c3_field_admin(req))return c3_reject(req,"403 Forbidden","Admin required");
    return status_handler(req);
}
static esp_err_t c3_report_settings_get(httpd_req_t *req){
    if(!c3_field_allowed(req))return c3_reject(req,"403 Forbidden","Operator required");
    return field_settings_get(req);
}
static esp_err_t c3_report_settings_post(httpd_req_t *req){
    if(!c3_field_admin(req))return c3_reject(req,"403 Forbidden","Admin required");
    return field_settings_post(req);
}
static esp_err_t c3_device_get(httpd_req_t *req){
    if(!c3_field_admin(req))return c3_reject(req,"403 Forbidden","Admin required");
    return field_device_get(req);
}
static esp_err_t c3_device_post(httpd_req_t *req){
    if(!c3_field_admin(req))return c3_reject(req,"403 Forbidden","Admin required");
    return field_device_post(req);
}

// One guided path for separately blocked storage. A verified pending OTA
// handback may recover offline work on authenticated STA but retains HOLD;
// the normal handback tick re-audits before release. Historical HOLD remains AP-only.
static esp_err_t c3_storage_recover_test(httpd_req_t *req){
    using namespace smartusb::c3;
    using M=smartusb::MaintenanceState;
    if(req->content_len||!c3_field_admin(req)||!c3_header(req,"X-C3-Recovery","inspected-test-sd"))
        return c3_reject(req,"403 Forbidden","Admin and explicit offline test SD inspection required");
    uint32_t src=0,dst=0;const auto f=c3_request(req,src,dst);
    ProbeOtaLock lock;
    if(!lock)return c3_reject(req,"503 Service Unavailable","OTA busy");
    const bool resume=c3_split_storage_pending();
    const bool ota_recovery=c3_can_recover_pending_handback();
    if(!resume&&!ota_recovery&&(f.interface!=Interface::AP||!f.protected_ap))
        return c3_reject(req,"403 Forbidden","Legacy HOLD recovery requires protected AP");
    if(probe_ota_token[0]||probe_ota_stage.verified()||
       probe_ota_maintenance.state()!=(resume?M::IDLE:M::HOLD))
        return c3_reject(req,"409 Conflict","Maintenance state does not permit storage recovery");
    const char *result=c3_reconcile_inspected_storage(resume);
    if(ownership.failed())probe_ota_maintenance.fault();
    const bool good=!strcmp(result,"RECOVERED_USB_RESTORED")||!strcmp(result,"RECOVERED_HOLD_RETAINED");
    return c3_response(req,good?"200 OK":"409 Conflict",result);
}

// Full local closure of a disposable PC volume with the real logger/Backup
// layout. The physical marker is mandatory; no production Hach endpoint.
static bool c3_pc_sources(const cJSON *sources,const std::string &job,const std::string &month){
    using namespace smartusb::archive_test;
    if(!cJSON_IsArray(sources)||cJSON_GetArraySize(sources)<1||
       cJSON_GetArraySize(sources)>static_cast<int>(MAX_FILES)||!valid_job(job)||!valid_month(month))return false;
    const string work=work_root("/sd",Mode::PC_WORKFLOW)+"/"+job;
    const bool retry=!absent(work);
    vector<string> expected;
    if(retry){
        vector<Item> plan;bool had_old=false;
        if(!load_plan(work,month,plan,had_old))return false;
        for(const auto &item:plan)expected.push_back(item.source);
        std::sort(expected.begin(),expected.end());
    }else if(!names("/sd/logger",expected,MAX_FILES,true))return false;
    if(expected.size()!=static_cast<size_t>(cJSON_GetArraySize(sources)))return false;
    for(size_t i=0;i<expected.size();++i){
        const auto *item=cJSON_GetArrayItem(sources,static_cast<int>(i));
        const auto *name=cJSON_GetObjectItemCaseSensitive(item,"name");
        const auto *size=cJSON_GetObjectItemCaseSensitive(item,"size");
        if(!cJSON_IsObject(item)||cJSON_GetArraySize(item)!=2||!cJSON_IsString(name)||
           !cJSON_IsNumber(size)||size->valuedouble<0||size->valuedouble>smartusb::c3::raw_file_limit||
           size->valuedouble!=size->valueint||expected[i]!=name->valuestring)return false;
        struct stat st{};
        const string path=(retry?work+"/raw/":"/sd/logger/")+expected[i];
        if(stat(path.c_str(),&st)!=0||!S_ISREG(st.st_mode)||st.st_size!=size->valueint)return false;
    }
    return true;
}
static bool c3_pc_edits(const cJSON *array,smartusb::archive_test::Corrections &out){
    using namespace smartusb::archive_test;
    if(!cJSON_IsArray(array)||cJSON_GetArraySize(array)>static_cast<int>(MAX_FILES))return false;
    size_t total=0;
    for(const cJSON *file=array->child;file;file=file->next){
        const auto *name=cJSON_GetObjectItemCaseSensitive(file,"name");
        const auto *edits=cJSON_GetObjectItemCaseSensitive(file,"edits");
        if(!cJSON_IsObject(file)||cJSON_GetArraySize(file)!=2||!cJSON_IsString(name)||!smartusb::csv_name(name->valuestring)||
           !cJSON_IsArray(edits)||cJSON_GetArraySize(edits)<1)return false;
        FileEdits item;item.name=name->valuestring;
        for(const cJSON *edit=edits->child;edit;edit=edit->next){
            const auto *index=cJSON_GetObjectItemCaseSensitive(edit,"recordIndex");
            const auto *before=cJSON_GetObjectItemCaseSensitive(edit,"expectedComment");
            const auto *after=cJSON_GetObjectItemCaseSensitive(edit,"newComment");
            if(++total>smartusb::c3::raw_edit_limit||!cJSON_IsObject(edit)||cJSON_GetArraySize(edit)!=3||
               !cJSON_IsNumber(index)||index->valuedouble<1||index->valuedouble!=index->valueint||
               !cJSON_IsString(before)||!cJSON_IsString(after))return false;
            item.edits.push_back({static_cast<size_t>(index->valueint),before->valuestring,after->valuestring});
        }
        out.push_back(std::move(item));
    }
    std::string manifest;
    return corrections_manifest(out,manifest);
}
static bool c3_accept_close_checkpoint(void *context){
    // run() has positively re-read the immutable READY staging before this
    // callback. The SD, not this descriptive RAM snapshot, is authoritative.
    if(!context)return false;
    const auto &snapshot=*static_cast<const C3CloseSnapshot *>(context);
    c3_note_close(snapshot.job,snapshot.month,smartusb::c3::ClosePhase::READY);
    return true;
}
static bool c3_receipt_request_matches(const smartusb::archive_test::local_receipt::Receipt &r,
    const cJSON *month,const cJSON *date,const cJSON *confirmed,const cJSON *payload,
    const cJSON *sources,const smartusb::archive_test::Corrections &corrections){
    using namespace smartusb::archive_test;
    namespace lr=smartusb::archive_test::local_receipt;
    if(!cJSON_IsString(month)||r.month!=month->valuestring||!cJSON_IsString(payload)||
       !cJSON_IsArray(sources)||size_t(cJSON_GetArraySize(sources))!=r.originals.size())return false;
    if(r.origin=='L'){if(date||confirmed)return false;}
    else if(!cJSON_IsString(date)||!cJSON_IsTrue(confirmed)||r.date!=date->valuestring)return false;
    lr::Stamp p,e;string manifest;
    if(!lr::sha256_text(payload->valuestring,p)||!(p==r.payload)||
       !corrections_manifest(corrections,manifest)||!lr::sha256_text(manifest,e)||!(e==r.edits))return false;
    for(size_t i=0;i<r.originals.size();++i){
        const auto *item=cJSON_GetArrayItem(sources,int(i));
        const auto *name=cJSON_GetObjectItemCaseSensitive(item,"name");
        const auto *size=cJSON_GetObjectItemCaseSensitive(item,"size");
        if(!cJSON_IsObject(item)||cJSON_GetArraySize(item)!=2||!cJSON_IsString(name)||
           !cJSON_IsNumber(size)||size->valuedouble!=double(r.originals[i].before.bytes)||
           r.originals[i].source!=name->valuestring)return false;
    }
    return true;
}
static esp_err_t c3_pc_close(httpd_req_t *req){
    using namespace smartusb::archive_test;
    ++c3_close_attempts;c3_close_result="NONE";c3_close_trace("REQUEST_RECEIVED");
    if(!c3_storage_command_allowed(req)||!field_request(req)||!field_revision_matches(req)||
       !c3_header(req,"X-Field-Write","close-test")||!c3_header(req,"Content-Type","application/json"))
        {c3_close_result="ACCESS_OR_REVISION_REJECTED";return c3_reject(req,"403 Forbidden","Authorized current consultation required");}
    if(!runtime_consult_released||!fat_card||!ownership.begin_io()){c3_close_result="FAT_UNAVAILABLE";return c3_reject(req,"409 Conflict","FAT unavailable");}
    if((c3_trial_pc_only()&&!test_marker("/sd",Mode::PC_WORKFLOW))||!safe_to_return("/sd/FieldTest/work")){
        c3_close_result="MARKER_OR_PENDING_WORK";ownership.end_io();return c3_reject(req,"409 Conflict","Restricted trial or isolated work reconciliation required");
    }
    c3_close_trace("READING_JSON");
    cJSON *root=field_read_json(req,49152);
    const auto *job=cJSON_GetObjectItemCaseSensitive(root,"job");
    const auto *month=cJSON_GetObjectItemCaseSensitive(root,"month");
    const auto *payload=cJSON_GetObjectItemCaseSensitive(root,"payload");
    Corrections corrections;
    const char *result="INVALID_REQUEST";
    using namespace smartusb::c3;
    const auto *date=cJSON_GetObjectItemCaseSensitive(root,"closureDate");
    const auto *confirmed=cJSON_GetObjectItemCaseSensitive(root,"dateConfirmed");
    const bool dated=cJSON_IsString(date)&&cJSON_IsTrue(confirmed);
    namespace lr=smartusb::archive_test::local_receipt;
    const bool job_valid=cJSON_IsString(job)&&lr::canonical_job(job->valuestring);
    const bool existing_job=job_valid&&!absent(work_root("/sd",Mode::PC_WORKFLOW)+"/"+job->valuestring);
    lr::Receipt prior;
    const auto prior_state=job_valid?lr::load("/sd",job->valuestring,prior):lr::Load::INVALID;
    const bool completed_job=!existing_job&&prior_state==lr::Load::VALID;
    ClosureDate accepted;
    const ClosureDate *persist_date=nullptr;
    const char *date_error=nullptr;
    if(!cJSON_IsString(month)||month_index(month->valuestring)<0)date_error="INVALID_MONTH";
    else if(existing_job){
        // Retry accepts only the original plan, independent of current NTP.
        vector<Item> plan;bool old=false;
        if(!load_plan(work_root("/sd",Mode::PC_WORKFLOW)+"/"+job->valuestring,
                      month->valuestring,plan,old,&accepted))date_error="CLOSURE_PLAN_CONFLICT";
        else if(accepted.source==ClosureDateSource::LEGACY){
            if(date||confirmed)date_error="CLOSURE_DATE_CONFLICT";
        }else if(!dated||strcmp(date->valuestring,accepted.date))date_error="CLOSURE_DATE_CONFLICT";
        else persist_date=&accepted;
    }else if(!completed_job){
        char trusted[11]{};c3_local_date(trusted);
        BackupBoundary boundary;
        if(!dated||!resolve_closure_date(trusted,date->valuestring,accepted)||
           !valid_closure_date(accepted,month->valuestring)||
           strcmp(date->valuestring,accepted.date))date_error="CLOSURE_DATE_REQUIRED_OR_CHANGED";
        else if(!BoundaryNvs::consistent(boundary))date_error="BACKUP_HISTORY_REQUIRED";
        else if(!new_closure_after_boundary(month->valuestring,boundary))date_error="BACKUP_MONTH_CONFLICT";
        else persist_date=&accepted;
    }
    c3_close_trace("VALIDATING_JSON");
    if(!cJSON_IsObject(root)||cJSON_GetArraySize(root)!=(date||confirmed?7:5))result="INVALID_JSON_BODY";
    else if(!job_valid)result="INVALID_JOB";
    else if(prior_state==lr::Load::INVALID)result="LOCAL_RECEIPT_INVALID";
    else if(date_error)result=date_error;
    else if(!cJSON_IsString(payload)||!cumulative_payload_ok(payload->valuestring))result="INVALID_CUMULATIVE_PAYLOAD";
    else if(!c3_pc_edits(cJSON_GetObjectItemCaseSensitive(root,"corrections"),corrections))result="INVALID_ID_CORRECTIONS";
    else if(completed_job){
        // No mutation or new append for a completed ID, even after cleanup.
        const bool same=c3_receipt_request_matches(prior,month,date,confirmed,payload,
            cJSON_GetObjectItemCaseSensitive(root,"sources"),corrections);
        result=same?"JOB_ALREADY_ARCHIVED":"JOB_RECEIPT_CONFLICT";
        if(same)c3_note_close(prior.job,prior.month,ClosePhase::ARCHIVED);
    }
    else if(!c3_pc_sources(cJSON_GetObjectItemCaseSensitive(root,"sources"),job->valuestring,month->valuestring))result="INVALID_SOURCE_LIST";
    else{
        // A legacy record can conservatively reject reuse of its exact job
        // ID, but never authorizes or blocks unrelated work by card identity.
        CloseOutcome legacy;
        const auto legacy_state=CloseOutcomeNvs::read(legacy);
        if(!existing_job&&legacy_state==CloseLoad::VALID&&!strcmp(legacy.job,job->valuestring))
            result="LEGACY_JOB_ID_RESERVED";
        else if(!existing_job&&!pc_work_reconciled("/sd"))result="OTHER_JOB_PENDING";
        else if(!mkdir_ok(lr::receipt_dir("/sd")))result="LOCAL_RECEIPT_DIRECTORY_ERROR";
        else if(existing_job&&prior_state==lr::Load::VALID&&
                !lr::cleanup_verified("/sd",job->valuestring,lr::sha256_file))result="LOCAL_RECEIPT_CONFLICT";
        else{
            c3_close_outcome_warning=false;
            C3CloseSnapshot pending{true,ClosePhase::PREPARING,job->valuestring,month->valuestring};
            c3_note_close(pending.job,pending.month,pending.phase);
            panel_work=smartusb::PanelWork::ARCHIVE;
            refresh_field_led();
            result=run("/sd",job->valuestring,month->valuestring,payload->valuestring,nullptr,Mode::PC_WORKFLOW,
                corrections,c3_close_trace,persist_date,c3_accept_close_checkpoint,&pending);
            panel_work=smartusb::PanelWork::NONE;
            if(strcmp(result,"DONE")&&strcmp(result,"ALREADY_DONE"))c3_close_outcome_warning=true;
        }
    }
    const bool archived=!strcmp(result,"DONE")||!strcmp(result,"ALREADY_DONE");
    bool cleaned=false;
    if(archived){
        c3_close_trace("VERIFYING_LOCAL_RECEIPT");
        field_revision=esp_random();
        // Keep verified staging if the receipt cannot be persisted and
        // re-read. Cleanup never depends on CID or an NVS write.
        const bool recorded=lr::persist_verified("/sd",job->valuestring,month->valuestring,payload->valuestring,
            corrections,lr::sha256_file);
        c3_close_outcome_warning=!recorded;
        if(recorded){
            c3_note_close(job->valuestring,month->valuestring,ClosePhase::ARCHIVED);
            c3_close_trace("CLEANING_TRANSACTION");
            cleaned=cleanup_completed_pc("/sd",job->valuestring,month->valuestring,payload->valuestring,corrections);
            c3_close_outcome_warning=!cleaned;
        }
    }
    if(root)cJSON_Delete(root);
    ownership.end_io();refresh_field_led();
    c3_close_result=result;
    if(!archived)return c3_reject(req,"409 Conflict",result);
    if(!cleaned){c3_close_result="ARCHIVE_DONE_CLEANUP_PENDING";return c3_reject(req,"409 Conflict",c3_close_result);}
    c3_close_trace("RESTORING_USB");
    const auto returned=field_return_command();
    if(returned!=FieldReturn::OK){
        c3_close_result="ARCHIVE_DONE_USB_NOT_RESTORED";return c3_reject(req,"409 Conflict",c3_close_result);
    }
    c3_close_trace("COMPLETED");c3_close_result="ARCHIVE_DONE_USB_RESTORED";
    return c3_response(req,"200 OK",c3_close_result);
}

// Ordinary operator routes require local origin, one-use token, actual owner and
// current revision. Legacy isolated diagnostic endpoints remain admin.
static esp_err_t c3_operator_dispatch(httpd_req_t *req){
    using namespace smartusb::c3;
    using namespace smartusb::archive_test;
    uint32_t src=0,dst=0;auto f=c3_request(req,src,dst);
    if(c3_route_access(req)!=Access::OPERATOR_WRITE||!c3_operator_ready()||
       !f.local_verified||!f.host_valid||!f.origin_valid||!f.configured||
       !probe_ota_network_allowed()||!field_revision_matches(req)||
       httpd_req_get_hdr_value_len(req,"Transfer-Encoding"))
        return c3_reject(req,"403 Forbidden","Current local operator workflow required");
    char token[65]{};
    f.csrf_valid=httpd_req_get_hdr_value_str(req,"X-C3-Operator",token,sizeof(token))==ESP_OK&&
        c3_operator_tokens.consume(token,strlen(token),src,dst,c3_now());
    smartusb::wipe_secret(token,sizeof(token));
    if(!allows(Access::OPERATOR_WRITE,f)||c3_active_operator_request)
        return c3_reject(req,"403 Forbidden","Operator challenge rejected");
    if(c3_trial_pc_only()&&ownership.owner()==Owner::FIRMWARE&&strcmp(req->uri,"/api/operator/return")){
        if(!ownership.begin_io())return c3_reject(req,"409 Conflict","FAT unavailable");
        const bool marked=test_marker("/sd",Mode::PC_WORKFLOW);
        ownership.end_io();
        if(!marked){c3_clear_trial_marker();return c3_reject(req,"409 Conflict","Restricted trial marker changed");}
    }
    struct Scope {
        explicit Scope(httpd_req_t *r){c3_active_operator_request=r;}
        ~Scope(){c3_active_operator_request=nullptr;}
    } scope(req);
    if(!strcmp(req->uri,"/api/operator/consult"))return consult_handler(req);
    if(!strcmp(req->uri,"/api/operator/return"))return return_handler(req);
    if(!strcmp(req->uri,"/api/operator/close"))return c3_pc_close(req);
    if(!strcmp(req->uri,"/api/operator/activity"))return c3_consult_activity(req);
    return c3_reject(req,"403 Forbidden","Unknown operator command");
}
