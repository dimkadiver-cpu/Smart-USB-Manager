// Included from main.cpp: same serialized HTTP context, no storage mutation.
#include <dirent.h>
#include <sys/stat.h>
#include <cerrno>
#include "cJSON.h"
#include "field_paths.hpp"
#include "field_report_generated.h"

static constexpr long FIELD_FILE_MAX=1024*1024;
static constexpr unsigned FIELD_ENTRY_MAX=128, FIELD_SCAN_MAX=1024;
static bool field_revision_matches(httpd_req_t *req) {
    char actual[16]{},expected[16]{};
    snprintf(expected,sizeof(expected),"%08lx",static_cast<unsigned long>(field_revision));
    return httpd_req_get_hdr_value_str(req,"X-Field-Revision",actual,sizeof(actual))==ESP_OK && strcmp(actual,expected)==0;
}
static bool field_request(httpd_req_t *req) {
    // No CORS; non-simple header required for all storage reads.
#if defined(CONFIG_SMART_USB_C3_INTEGRATED)
    if(!c3_field_allowed(req))return false;
#elif defined(CONFIG_SMART_USB_OTA_INTEGRATED)
    if(!secure_field_local(req))return false;
#endif
    return header_is(req,"X-Field-Read","yes");
}
struct FieldScan {
    cJSON *entries;
    unsigned count=0,visited=0,limit=FIELD_ENTRY_MAX;
    int64_t deadline=esp_timer_get_time()+5000000;
    bool tick(){return ++visited<=FIELD_SCAN_MAX && esp_timer_get_time()<deadline;}
};
static bool field_absolute(const char *relative,char (&out)[smartusb::FIELD_PATH_MAX+5]) {
    const int n=snprintf(out,sizeof(out),"/sd/%s",relative);
    return n>0 && static_cast<size_t>(n)<sizeof(out);
}
static bool field_add(FieldScan &s,const char *path) {
    if(!smartusb::field_path(path) || s.count>=s.limit)return false;
    char absolute[smartusb::FIELD_PATH_MAX+5];
    struct stat st{};
    if(!field_absolute(path,absolute)||stat(absolute,&st)!=0||!S_ISREG(st.st_mode))return false;
    cJSON *item=cJSON_CreateObject();
    if(!item)return false;
    if(!cJSON_AddStringToObject(item,"path",path)||!cJSON_AddNumberToObject(item,"size",static_cast<double>(st.st_size))||!cJSON_AddItemToArray(s.entries,item)){cJSON_Delete(item);return false;}
    ++s.count;
    return true;
}
static bool field_scan_csv(FieldScan &s,const char *folder,bool optional) {
    char absolute[smartusb::FIELD_PATH_MAX+5];
    if(!field_absolute(folder,absolute))return false;
    DIR *dir=opendir(absolute);
    if(!dir)return optional && errno==ENOENT;
    bool good=true;
    while(good){
        errno=0;
        dirent *e=readdir(dir);
        if(!e){good=errno==0;break;}
        if(!s.tick()){good=false;break;}
        if(!smartusb::csv_suffix(e->d_name))continue;
        char path[smartusb::FIELD_PATH_MAX];
        int n=snprintf(path,sizeof(path),"%s/%s",folder,e->d_name);
        if(n<0||static_cast<size_t>(n)>=sizeof(path)||!field_add(s,path))good=false;
    }
    return closedir(dir)==0 && good;
}
static bool field_scan_months(FieldScan &s,const char *year) {
    char folder[32],absolute[smartusb::FIELD_PATH_MAX+5];
    snprintf(folder,sizeof(folder),"Backup/%s",year);
    if(!field_absolute(folder,absolute))return false;
    DIR *dir=opendir(absolute);
    if(!dir)return false;
    bool good=true;
    while(good){
        errno=0;
        dirent *e=readdir(dir);
        if(!e){good=errno==0;break;}
        if(!s.tick()){good=false;break;}
        if(!smartusb::month_name(e->d_name))continue;
        char month[32],originals[48];
        snprintf(month,sizeof(month),"Backup/%.4s/%.2s",year,e->d_name);
        snprintf(originals,sizeof(originals),"%s/Originali",month);
        good=field_scan_csv(s,month,false)&&field_scan_csv(s,originals,true);
    }
    return closedir(dir)==0 && good;
}
static bool field_scan_archive(FieldScan &s) {
    DIR *dir=opendir("/sd/Backup");
    if(!dir)return errno==ENOENT;
    bool good=true;
    while(good){
        errno=0;
        dirent *e=readdir(dir);
        if(!e){good=errno==0;break;}
        if(!s.tick()){good=false;break;}
        if(smartusb::year_name(e->d_name))good=field_scan_months(s,e->d_name);
    }
    return closedir(dir)==0 && good;
}
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
// List month directories, not every original, then read one bounded month at
// a time. This avoids the legacy global 128-entry limit across the archive.
static bool field_month_index(FieldScan &s){
    DIR *years=opendir("/sd/Backup");
    if(!years)return errno==ENOENT;
    bool good=true;
    while(good){
        errno=0;dirent *y=readdir(years);if(!y){good=errno==0;break;}
        if(!s.tick()){good=false;break;}
        if(!smartusb::year_name(y->d_name))continue;
        char path[32];snprintf(path,sizeof(path),"/sd/Backup/%.4s",y->d_name);
        DIR *months=opendir(path);if(!months){good=false;break;}
        for(;;){
            errno=0;dirent *mo=readdir(months);
            if(!mo){if(errno)good=false;break;}
            if(!s.tick()){good=false;break;}
            if(!smartusb::month_name(mo->d_name))continue;
            if(s.count>=s.limit){good=false;break;}
            char month[8];snprintf(month,sizeof(month),"%.4s-%.2s",y->d_name,mo->d_name);
            cJSON *item=cJSON_CreateString(month);
            if(!item||!cJSON_AddItemToArray(s.entries,item)){if(item)cJSON_Delete(item);good=false;break;}
            ++s.count;
        }
        if(closedir(months)!=0)good=false;
    }
    return closedir(years)==0&&good;
}
static bool field_one_month(FieldScan &s,const char *month){
    if(!smartusb::archive_test::valid_month(month))return false;
    char folder[32],originals[48];
    snprintf(folder,sizeof(folder),"Backup/%.4s/%.2s",month,month+5);
    snprintf(originals,sizeof(originals),"%s/Originali",folder);
    s.limit=smartusb::archive_test::MAX_MONTH_ORIGINALS+1;
    return field_scan_csv(s,folder,false)&&field_scan_csv(s,originals,true);
}
#endif
static esp_err_t field_list_handler(httpd_req_t *req) {
    if(!field_request(req))return reply(req,"403 Forbidden","Explicit field read required");
    char query[32]{};
    if(httpd_req_get_url_query_str(req,query,sizeof(query))!=ESP_OK)return reply(req,"400 Bad Request","Invalid scope");
    const bool logger=strcmp(query,"scope=logger")==0,archive=strcmp(query,"scope=archive")==0;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    const bool month_index=strcmp(query,"scope=archive-months")==0;
    const bool one_month=strncmp(query,"scope=archive&month=",20)==0&&smartusb::archive_test::valid_month(query+20);
    if(!logger&&!archive&&!month_index&&!one_month)return reply(req,"400 Bad Request","Invalid scope");
#else
    if(!logger&&!archive)return reply(req,"400 Bad Request","Invalid scope");
#endif
    if(!ownership.begin_io())return reply(req,"409 Conflict","FAT unavailable");
    cJSON *root=cJSON_CreateObject();
    cJSON *entries=root?cJSON_AddArrayToObject(root,"entries"):nullptr;
    char rev[16];
    snprintf(rev,sizeof(rev),"%08lx",static_cast<unsigned long>(field_revision));
    FieldScan s{entries};
    bool good=entries&&cJSON_AddStringToObject(root,"revision",rev);
    if(good){
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
        if(month_index){s.limit=512;good=field_month_index(s);}
        else if(one_month){
            good=field_one_month(s,query+20);
            if(good){char path[80];snprintf(path,sizeof(path),"/sd/Backup/%.4s/%.2s/%s.csv",query+20,query+25,query+20);
                using namespace smartusb::archive_test;
                const unsigned kind=cumulative_file_kind(path);
                good=cJSON_AddStringToObject(root,"cumulative_schema",absent(path)?"none":kind==1?"legacy":kind==2?"v2":"invalid")!=nullptr;}
        }
        else
#endif
        good=logger?field_scan_csv(s,"logger",true):field_scan_archive(s);
    }
    char *data=good?cJSON_PrintUnformatted(root):nullptr;
    if(root)cJSON_Delete(root);
    ownership.end_io();
    if(!data)return reply(req,"503 Service Unavailable","Listing failed, unsupported filename or test limit exceeded");
    httpd_resp_set_type(req,"application/json");
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    const auto result=httpd_resp_sendstr(req,data);cJSON_free(data);return result;
}
static esp_err_t field_file_handler(httpd_req_t *req) {
    if(!field_request(req))return reply(req,"403 Forbidden","Explicit field read required");
    char query[smartusb::FIELD_PATH_MAX*2+4]{},relative[smartusb::FIELD_PATH_MAX]{},absolute[smartusb::FIELD_PATH_MAX+5]{};
    if(httpd_req_get_url_query_str(req,query,sizeof(query))!=ESP_OK||strncmp(query,"id=",3)!=0||
       !smartusb::decode_field_id(query+3,relative)||!field_absolute(relative,absolute))return reply(req,"400 Bad Request","Invalid file identifier");
    if(!field_revision_matches(req)||!ownership.begin_io())return reply(req,"409 Conflict","FAT unavailable or stale revision");
    struct stat st{};
    if(stat(absolute,&st)!=0||!S_ISREG(st.st_mode)){ownership.end_io();return reply(req,"404 Not Found","File unavailable");}
    if(st.st_size<0||st.st_size>FIELD_FILE_MAX){ownership.end_io();return reply(req,"413 Content Too Large","File exceeds PoC 1 MiB limit");}
    FILE *f=fopen(absolute,"rb");
    if(!f){ownership.end_io();return reply(req,"404 Not Found","File unavailable");}
    httpd_resp_set_type(req,"text/csv");
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    // Heap buffer avoids deep HTTP task stack on this new route.
    char *buffer=static_cast<char*>(malloc(4096));
    if(!buffer){if(fclose(f)!=0)ownership.fault();ownership.end_io();return reply(req,"503 Service Unavailable","Out of memory");}
    const int64_t deadline=esp_timer_get_time()+15000000;
    esp_err_t result=ESP_OK;
    size_t total=0;
    while(true){
        if(esp_timer_get_time()>=deadline){result=ESP_FAIL;break;}
        const size_t count=fread(buffer,1,4096,f);
        total+=count;
        if(total>static_cast<size_t>(st.st_size)||(count&&httpd_resp_send_chunk(req,buffer,count)!=ESP_OK)){result=ESP_FAIL;break;}
        if(ferror(f)){result=ESP_FAIL;break;}
        if(feof(f))break;
    }
    free(buffer);
    if(total!=static_cast<size_t>(st.st_size))result=ESP_FAIL;
    if(fclose(f)!=0){ownership.fault();result=ESP_FAIL;}
    ownership.end_io();
    if(result==ESP_OK)return httpd_resp_send_chunk(req,nullptr,0);
    return result;
}
static esp_err_t field_page_handler(httpd_req_t *req) {
    httpd_resp_set_type(req,"text/html; charset=utf-8");
    httpd_resp_set_hdr(req,"Content-Encoding","gzip");
    httpd_resp_set_hdr(req,"Cache-Control","no-store");
    return httpd_resp_send(req,reinterpret_cast<const char*>(field_report_gzip),sizeof(field_report_gzip));
}
