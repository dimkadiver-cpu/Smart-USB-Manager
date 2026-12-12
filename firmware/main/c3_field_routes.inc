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
    return allows(c3_route_access(req),f);
}
static bool c3_field_admin(httpd_req_t *req){
    using A=smartusb::c3::Access;
    const auto a=c3_route_access(req);
    return (a==A::ADMIN_READ||a==A::ADMIN_WRITE||a==A::ADMIN_AP_WRITE||
        a==A::FIELD_TEST_WRITE||a==A::FIELD_TEST_AP_WRITE)&&c3_field_allowed(req);
}
static esp_err_t c3_operator_page(httpd_req_t *req){
    if(!c3_field_allowed(req)||!c3_factory.admin_configured)
        return c3_reject(req,"403 Forbidden","Complete protected commissioning first");
    httpd_resp_set_hdr(req,"X-Frame-Options","DENY");
    httpd_resp_set_hdr(req,"X-Content-Type-Options","nosniff");
    httpd_resp_set_hdr(req,"Referrer-Policy","no-referrer");
    return field_page_handler(req);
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
    char body[720]{};
    snprintf(body,sizeof(body),"{\"owner\":\"%s\",\"busy\":%s,\"error\":%s,\"ip\":\"%s\",\"sta_connected\":%s,\"ap_active\":%s,\"network_trial\":%s,\"network_result\":\"%s\",\"experimental_handoff\":%s,\"archive_test\":%s,\"smb_test\":%s,\"secure_admin\":true,\"c3_http\":true,\"maintenance_hold\":%s,\"button_ready\":%s,\"revision\":\"%08lx\",\"consultation_interrupted\":%s}",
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
        !runtime_storage_allowed&&StorageGuardNvs::read()==StorageGuard::CONSULTING?"true":"false");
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
// temporarily inspect the marked disposable volume while both USB and
// normal FAT routes are disabled. Never clear an unresolved archive job.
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
    std::string marker;
    const bool safe=smartusb::archive_test::small("/sd/FieldTest/ENABLE-TEST.txt",marker,64)&&
        marker=="SMARTUSB-FIELD-TEST\n"&&smartusb::archive_test::safe_to_return("/sd/FieldTest/work");
    if(esp_vfs_fat_sdcard_unmount(MOUNT,card)!=ESP_OK){
        fat_card=card;ownership.fault();
        return c3_reject(req,"503 Service Unavailable","Unmount failed; no USB or guard release");
    }
    if(!safe)return c3_reject(req,"409 Conflict","Missing test marker or unfinished archive; inspect offline");
    if(!StorageGuardNvs::finish()){
        ownership.fault();return c3_reject(req,"503 Service Unavailable","Guard commit uncertain; HOLD retained");
    }
    field_revision=esp_random();
    return c3_response(req,"200 OK","Test SD inspected and unmounted; guard clean. HOLD remains until explicit STA release.");
}
