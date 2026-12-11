// Deliberately separate from production archive and logger.
#ifdef CONFIG_SMART_USB_POC_ARCHIVE_TEST
#include "field_archive.hpp"
#endif
static esp_err_t field_archive_test_handler(httpd_req_t *req){
#ifndef CONFIG_SMART_USB_POC_ARCHIVE_TEST
    return reply(req,"403 Forbidden","Archive test disabled");
#else
    if(!field_request(req)||!field_admin(req)||!header_is(req,"X-Field-Write","archive-test")||
       !field_revision_matches(req))return reply(req,"409 Conflict","Explicit test confirmation and current revision required");
    if(req->content_len==0||req->content_len>18000)return reply(req,"400 Bad Request","Invalid test payload");
    if(!ownership.begin_io())return reply(req,"409 Conflict","FAT unavailable");
    auto *buf=new(std::nothrow) char[req->content_len+1]{};
    if(!buf){ownership.end_io();return reply(req,"503 Service Unavailable","Out of memory");}
    size_t off=0;const int64_t deadline=esp_timer_get_time()+5000000;
    while(off<req->content_len&&esp_timer_get_time()<deadline){
        int n=httpd_req_recv(req,buf+off,req->content_len-off);if(n<=0)break;off+=static_cast<size_t>(n);
    }
    cJSON *root=off==req->content_len&&!memchr(buf,0,off)&&!strstr(buf,"\\u0000")?cJSON_ParseWithLengthOpts(buf,off+1,nullptr,true):nullptr;
    delete[] buf;
    const cJSON *job=root?cJSON_GetObjectItemCaseSensitive(root,"job"):nullptr,
        *month=root?cJSON_GetObjectItemCaseSensitive(root,"month"):nullptr,
        *payload=root?cJSON_GetObjectItemCaseSensitive(root,"payload"):nullptr;
    const char *result="INVALID_REQUEST";
    if(cJSON_IsObject(root)&&cJSON_GetArraySize(root)==3&&cJSON_IsString(job)&&cJSON_IsString(month)&&cJSON_IsString(payload)){
        // Display recovery only when retrying a prepared, unfinished job.
        panel_work=smartusb::archive_test::valid_job(job->valuestring)&&
            smartusb::archive_test::regular(std::string("/sd/FieldTest/work/")+job->valuestring+"/ready")&&
            smartusb::archive_test::absent(std::string("/sd/FieldTest/work/")+job->valuestring+"/done")?
            smartusb::PanelWork::RECOVERY:smartusb::PanelWork::ARCHIVE;
        refresh_field_led();
        result=smartusb::archive_test::run("/sd/FieldTest",job->valuestring,month->valuestring,payload->valuestring);
        panel_work=smartusb::PanelWork::NONE;
    }
    if(root)cJSON_Delete(root);
    ownership.end_io();refresh_field_led();
    if(off!=req->content_len)return ESP_FAIL;
    return reply(req,(!strcmp(result,"DONE")||!strcmp(result,"ALREADY_DONE"))?"200 OK":"409 Conflict",result);
#endif
}
