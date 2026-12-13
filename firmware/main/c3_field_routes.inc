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
static bool c3_pc_operator_ready(){
    return c3_pc_qualified&&runtime_storage_allowed&&!ownership.failed()&&
        (ownership.owner()==Owner::USB_HOST?c3_same_card(c3_pc_cid,usb_card.cid):
         ownership.owner()==Owner::FIRMWARE&&fat_card&&c3_same_card(c3_pc_cid,fat_card->cid));
}
static bool c3_field_allowed(httpd_req_t *req){
    using namespace smartusb::c3;
    uint32_t src=0,dst=0;auto f=c3_request(req,src,dst);
    c3_session_facts(req,f,src,dst);
    // PC/SD test only; never infer Hach release from the request.
    f.field_test=runtime_storage_allowed;
#ifdef SMARTUSB_SMB_TEST
    if(strcmp(req->uri,"/api/field/smb-config-test")==0)f.field_test=true;
#endif
    if(req->method==HTTP_POST&&(!probe_ota_network_allowed()||
       httpd_req_get_hdr_value_len(req,"Transfer-Encoding")))return false;
    if(c3_route_access(req)==Access::OPERATOR_WRITE){
        f.csrf_valid=c3_operator_command(req)&&c3_pc_operator_ready();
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
    if(!allows(Access::OPERATOR_READ,f)||!c3_pc_operator_ready()||
       req->content_len||!c3_header(req,"X-C3-Request","yes"))
        return c3_reject(req,"403 Forbidden","Qualified local PC workflow required");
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
    char body[1500]{};
    snprintf(body,sizeof(body),"{\"owner\":\"%s\",\"busy\":%s,\"error\":%s,\"ip\":\"%s\",\"sta_connected\":%s,\"ap_active\":%s,\"network_trial\":%s,\"network_result\":\"%s\",\"experimental_handoff\":%s,\"archive_test\":%s,\"smb_test\":%s,\"secure_admin\":true,\"c3_http\":true,\"maintenance_hold\":%s,\"button_ready\":%s,\"revision\":\"%08lx\",\"consultation_interrupted\":%s,\"pc_workflow\":%s,\"operator_pc_ready\":%s,\"clock_ready\":%s,\"local_month\":\"%s\",\"local_date\":\"%s\",\"backup_history_known\":%s,\"backup_through\":\"%s\",\"backup_result\":\"%s\",\"backup_month\":\"%s\",\"backup_last_verified\":\"%s\",\"backup_last_epoch\":%lu,\"backup_receipt_invalid\":%s,\"close_stage\":\"%s\",\"close_result\":\"%s\",\"close_attempts\":%u,\"reset_reason\":%d,\"http_stack_hwm\":%u,\"heap_free\":%u}",
        owner_name(),ownership.busy()?"true":"false",ownership.failed()?"true":"false",
        ip,sta?"true":"false",ap?"true":"false",c3_trial.active()?"true":"false",
        c3_net_result,runtime_storage_allowed?"true":"false",
        runtime_storage_allowed?"true":"false",
#ifdef SMARTUSB_SMB_TEST
        runtime_storage_allowed?"true":"false",
#else
        "false",
#endif
        runtime_storage_allowed?"false":"true",c3_button_available?"true":"false",
        static_cast<unsigned long>(field_revision),
        !runtime_storage_allowed&&StorageGuardNvs::read()==StorageGuard::CONSULTING?"true":"false",pc_workflow?"true":"false",
        c3_pc_operator_ready()?"true":"false",clock?"true":"false",current,today,history_known?"true":"false",backup_through,c3_backup_result,c3_backup_month,last_verified,
        static_cast<unsigned long>(receipt.epoch),receipt_state==ReceiptState::INVALID?"true":"false",
        c3_close_stage,c3_close_result,c3_close_attempts,int(esp_reset_reason()),
        unsigned(uxTaskGetStackHighWaterMark(nullptr)),unsigned(esp_get_free_heap_size()));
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

// PC-only recovery after reboot during consultation. No ownership grant:
// replay only a fully prepared durable job on the marked disposable volume.
// USB and normal FAT routes remain disabled; ambiguous work stays blocked.
static esp_err_t c3_storage_recover_test(httpd_req_t *req){
    using namespace smartusb::c3;
    using D=smartusb::BootDisposition;
    if(req->content_len||!c3_field_admin(req)||!c3_header(req,"X-C3-Recovery","inspected-test-sd"))
        return c3_reject(req,"403 Forbidden","Protected AP admin and explicit test SD inspection required");
    if(runtime_storage_allowed||runtime_host_exposed||storage||fat_card||
       ownership.owner()!=Owner::NONE||ownership.busy()||ownership.failed()||
       smartusb::InterlockNvs::read()!=smartusb::BootInterlock::HOLD||
       StorageGuardNvs::read()!=StorageGuard::CONSULTING||
       smartusb::ota_boot_snapshot().disposition!=D::READY)
        return c3_reject(req,"409 Conflict","Not an interrupted PC consultation in reconciled HOLD");
    sdmmc_host_t host=SDMMC_HOST_DEFAULT();
    auto slot=slot_config();
    esp_vfs_fat_sdmmc_mount_config_t mount{};
    mount.format_if_mount_failed=false;mount.max_files=4;
    sdmmc_card_t *card=nullptr;
    if(esp_vfs_fat_sdmmc_mount(MOUNT,&host,&slot,&mount,&card)!=ESP_OK||!card)
        return c3_reject(req,"503 Service Unavailable","Inspection mount failed; guard retained");
    using namespace smartusb::archive_test;
    PcCardRecord expected;
    const auto record=PcCardNvs::read(expected);
    const bool identity_ok=pc_manual_recovery_identity_allowed(record,expected,
        c3_pc_image(),c3_card_identity(card->cid),test_marker("/sd",Mode::PC_WORKFLOW));
    const char *recovered=identity_ok?recover_pc_work("/sd"):"PC_IDENTITY_OR_RECORD_MISMATCH";
    const bool safe=(!strcmp(recovered,"RECOVERED")||!strcmp(recovered,"NO_PENDING_WORK"))&&all_work_safe("/sd");
    if(esp_vfs_fat_sdcard_unmount(MOUNT,card)!=ESP_OK){
        fat_card=card;ownership.fault();
        return c3_reject(req,"503 Service Unavailable","Unmount failed; no USB or guard release");
    }
    if(!safe)return c3_reject(req,"409 Conflict",recovered);
    if(!c3_unqualify_pc()||!StorageGuardNvs::finish()){
        ownership.fault();return c3_reject(req,"503 Service Unavailable","Guard commit uncertain; HOLD retained");
    }
    field_revision=esp_random();
    return c3_response(req,"200 OK","Test SD reconciled and unmounted; guard clean. HOLD remains until explicit STA release.");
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
static esp_err_t c3_pc_close(httpd_req_t *req){
    using namespace smartusb::archive_test;
    ++c3_close_attempts;c3_close_result="NONE";c3_close_trace("REQUEST_RECEIVED");
    if(!c3_storage_command_allowed(req)||!field_request(req)||!field_revision_matches(req)||
       !c3_header(req,"X-Field-Write","close-test")||!c3_header(req,"Content-Type","application/json"))
        {c3_close_result="ACCESS_OR_REVISION_REJECTED";return c3_reject(req,"403 Forbidden","Authorized current PC-test consultation required");}
    if(!ownership.begin_io()){c3_close_result="FAT_UNAVAILABLE";return c3_reject(req,"409 Conflict","FAT unavailable");}
    if(!test_marker("/sd",Mode::PC_WORKFLOW)||!safe_to_return("/sd/FieldTest/work")){
        c3_close_result="MARKER_OR_PENDING_WORK";ownership.end_io();return c3_reject(req,"409 Conflict","PC workflow marker or isolated work reconciliation required");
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
    const bool existing_job=cJSON_IsString(job)&&valid_job(job->valuestring)&&
        !absent(work_root("/sd",Mode::PC_WORKFLOW)+"/"+job->valuestring);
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
    }else{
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
    else if(!cJSON_IsString(job)||!valid_job(job->valuestring))result="INVALID_JOB";
    else if(date_error)result=date_error;
    else if(!cJSON_IsString(payload)||!cumulative_payload_ok(payload->valuestring))result="INVALID_CUMULATIVE_PAYLOAD";
    else if(!c3_pc_sources(cJSON_GetObjectItemCaseSensitive(root,"sources"),job->valuestring,month->valuestring))result="INVALID_SOURCE_LIST";
    else if(!c3_pc_edits(cJSON_GetObjectItemCaseSensitive(root,"corrections"),corrections))result="INVALID_ID_CORRECTIONS";
    else{
        panel_work=smartusb::PanelWork::ARCHIVE;
        refresh_field_led();
        result=run("/sd",job->valuestring,month->valuestring,payload->valuestring,nullptr,Mode::PC_WORKFLOW,corrections,c3_close_trace,persist_date);
        panel_work=smartusb::PanelWork::NONE;
    }
    const bool archived=!strcmp(result,"DONE")||!strcmp(result,"ALREADY_DONE");
    bool cleaned=false;
    if(archived){
        // No stale retry may create a new job after the completed temporary
        // directory has been deleted. Keep HOLD on interrupted cleanup.
        c3_close_trace("CLEANING_TRANSACTION");
        field_revision=esp_random();
        cleaned=cleanup_completed_pc("/sd",job->valuestring,month->valuestring,payload->valuestring,corrections);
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

// Separate operator routes exercise the production role boundary on a qualified
// disposable PC card only. The legacy experimental/admin routes remain admin.
static esp_err_t c3_operator_dispatch(httpd_req_t *req){
    using namespace smartusb::c3;
    using namespace smartusb::archive_test;
    uint32_t src=0,dst=0;auto f=c3_request(req,src,dst);
    if(c3_route_access(req)!=Access::OPERATOR_WRITE||!c3_pc_operator_ready()||
       !f.local_verified||!f.host_valid||!f.origin_valid||!f.configured||
       !probe_ota_network_allowed()||!field_revision_matches(req)||
       httpd_req_get_hdr_value_len(req,"Transfer-Encoding"))
        return c3_reject(req,"403 Forbidden","Qualified current PC workflow required");
    char token[65]{};
    f.csrf_valid=httpd_req_get_hdr_value_str(req,"X-C3-Operator",token,sizeof(token))==ESP_OK&&
        c3_operator_tokens.consume(token,strlen(token),src,dst,c3_now());
    smartusb::wipe_secret(token,sizeof(token));
    if(!allows(Access::OPERATOR_WRITE,f)||c3_active_operator_request)
        return c3_reject(req,"403 Forbidden","Operator challenge rejected");
    if(ownership.owner()==Owner::FIRMWARE){
        if(!ownership.begin_io())return c3_reject(req,"409 Conflict","FAT unavailable");
        const bool marked=test_marker("/sd",Mode::PC_WORKFLOW);
        ownership.end_io();
        if(!marked){if(!c3_unqualify_pc())ownership.fault();return c3_reject(req,"409 Conflict","PC marker changed");}
    }
    struct Scope {
        explicit Scope(httpd_req_t *r){c3_active_operator_request=r;}
        ~Scope(){c3_active_operator_request=nullptr;}
    } scope(req);
    if(!strcmp(req->uri,"/api/operator/consult"))return consult_handler(req);
    if(!strcmp(req->uri,"/api/operator/return"))return return_handler(req);
    if(!strcmp(req->uri,"/api/operator/close"))return c3_pc_close(req);
    return c3_reject(req,"403 Forbidden","Unknown operator command");
}
