// Optional linked libsmb2 adapter. Explicit isolated test only; never cleans local or remote data.
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
#include "c3_backup_receipt_nvs.hpp"
#include "c3_backup_boundary_nvs.hpp"
static void c3_backup_destination_changed();
#endif
#ifdef SMARTUSB_SMB_TEST
#include "field_archive.hpp"
extern "C" {
#include "smb2/smb2.h"
#include "smb2/libsmb2.h"
}
namespace field_smb {
using std::string;
constexpr size_t CHUNK=2048;
static bool ipv4(const char *s){
    unsigned a,b,c,d;char extra;
    return sscanf(s,"%u.%u.%u.%u%c",&a,&b,&c,&d,&extra)==4&&a>0&&a<224&&a!=127&&b<256&&c<256&&d<256;
}
static bool safe_share(const char *s){
    size_t n=strlen(s);if(!n||n>64||s[0]=='.')return false;
    for(size_t i=0;i<n;++i){char c=s[i];if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'))return false;}
    return true;
}
struct Credentials{
    char server[16],share[65],user[65],password[128],domain[65];
};
// Initial values from local test build only, otherwise set via direct AP.
static Credentials credentials{};
static bool credentials_initialized=false;
static void init_credentials(){
    if(credentials_initialized)return;
    snprintf(credentials.server,sizeof(credentials.server),"%s",CONFIG_SMART_USB_POC_SMB_SERVER);
    snprintf(credentials.share,sizeof(credentials.share),"%s",CONFIG_SMART_USB_POC_SMB_SHARE);
    snprintf(credentials.user,sizeof(credentials.user),"%s",CONFIG_SMART_USB_POC_SMB_USER);
    snprintf(credentials.password,sizeof(credentials.password),"%s",CONFIG_SMART_USB_POC_SMB_PASSWORD);
    snprintf(credentials.domain,sizeof(credentials.domain),"%s",CONFIG_SMART_USB_POC_SMB_DOMAIN);
    credentials_initialized=true;
}
struct Connection{
    smb2_context *ctx=smb2_init_context();
    bool connected=false;
    ~Connection(){if(ctx){if(connected)smb2_disconnect_share(ctx);smb2_destroy_context(ctx);}}
};
static bool dir(smb2_context *ctx,const string &path){
    smb2_stat_64 st{};
    int rc=smb2_stat(ctx,path.c_str(),&st);
    if(rc==-ENOENT){if(smb2_mkdir(ctx,path.c_str())!=0)return false;rc=smb2_stat(ctx,path.c_str(),&st);}
    return rc==0&&st.smb2_type==SMB2_TYPE_DIRECTORY;
}
static bool remote_equal(smb2_context *ctx,const string &local,const string &remote,int64_t deadline){
    struct stat lst{};smb2_stat_64 rst{};
    if(stat(local.c_str(),&lst)!=0||!S_ISREG(lst.st_mode)||lst.st_size<0||
       static_cast<uint64_t>(lst.st_size)>smartusb::archive_test::MAX_FILE||
       smb2_stat(ctx,remote.c_str(),&rst)!=0||rst.smb2_type!=SMB2_TYPE_FILE||rst.smb2_size!=static_cast<uint64_t>(lst.st_size))return false;
    FILE *f=fopen(local.c_str(),"rb");if(!f)return false;
    smb2fh *fh=smb2_open(ctx,remote.c_str(),O_RDONLY);
    if(!fh){fclose(f);return false;}
    auto *buf=new(std::nothrow) uint8_t[2*CHUNK];
    bool good=buf!=nullptr;
    uint64_t total=0;
    while(good&&total<rst.smb2_size){
        if(esp_timer_get_time()>=deadline){good=false;break;}
        size_t n=fread(buf,1,CHUNK,f);
        if(!n||ferror(f)||total+n>rst.smb2_size){good=false;break;}
        size_t at=0;
        while(at<n){
            if(esp_timer_get_time()>=deadline){good=false;break;}
            int m=smb2_read(ctx,fh,buf+CHUNK+at,static_cast<uint32_t>(n-at));
            if(m<=0||static_cast<size_t>(m)>n-at){good=false;break;}at+=m;
        }
        if(!good||memcmp(buf,buf+CHUNK,n)!=0){good=false;break;}total+=n;
    }
    if(good&&(total!=rst.smb2_size||fgetc(f)!=EOF||ferror(f)))good=false;
    if(fclose(f)!=0)good=false;
    if(smb2_close(ctx,fh)!=0)good=false;
    delete[] buf;return good;
}
static bool publish(smb2_context *ctx,const string &local,const string &remote,int64_t deadline){
    using namespace smartusb::archive_test;
    if(esp_timer_get_time()>=deadline)return false;
    struct stat lst{};if(stat(local.c_str(),&lst)!=0||!S_ISREG(lst.st_mode)||lst.st_size<0||static_cast<uint64_t>(lst.st_size)>MAX_FILE)return false;
    smb2_stat_64 st{};int rc=smb2_stat(ctx,remote.c_str(),&st);
    if(rc==0)return remote_equal(ctx,local,remote,deadline); // different bytes = stop
    if(rc!=-ENOENT)return false;
    const string temp=remote+".smartusb-part";
    rc=smb2_stat(ctx,temp.c_str(),&st);
    if(rc==-ENOENT){
        FILE *f=fopen(local.c_str(),"rb");if(!f)return false;
        smb2fh *fh=smb2_open(ctx,temp.c_str(),O_WRONLY|O_CREAT|O_EXCL);
        if(!fh){fclose(f);return false;}
        auto *buf=new(std::nothrow) uint8_t[CHUNK];bool good=buf!=nullptr;size_t total=0;
        while(good){
            if(esp_timer_get_time()>=deadline){good=false;break;}
            size_t n=fread(buf,1,CHUNK,f);total+=n;
            if(total>MAX_FILE||ferror(f)){good=false;break;}
            size_t at=0;
            while(at<n){
                if(esp_timer_get_time()>=deadline){good=false;break;}
                int m=smb2_write(ctx,fh,buf+at,static_cast<uint32_t>(n-at));
                if(m<=0||static_cast<size_t>(m)>n-at){good=false;break;}at+=m;
            }
            if(n<CHUNK)break;
        }
        if(good&&total!=static_cast<size_t>(lst.st_size))good=false;
        if(good&&smb2_fsync(ctx,fh)!=0)good=false;
        if(smb2_close(ctx,fh)!=0)good=false;
        if(fclose(f)!=0)good=false;
        delete[] buf;
        if(!good)return false; // retain partial file for manual reconciliation
    }else if(rc!=0)return false;
    if(!remote_equal(ctx,local,temp,deadline))return false;
    // Pinned libsmb2 rename uses replace_if_exist=0 (verified upstream).
    if(smb2_rename(ctx,temp.c_str(),remote.c_str())!=0)return false;
    return remote_equal(ctx,local,remote,deadline);
}
static const char *run(const string &month,smartusb::archive_test::Mode mode=smartusb::archive_test::Mode::FIELD_TEST){
    using namespace smartusb::archive_test;
    if(!valid_month(month))return "INVALID_MONTH";
    const string root=mode==Mode::PC_WORKFLOW?"/sd":"/sd/FieldTest";
    if(!test_marker(root,mode))return "TEST_MARKER_REQUIRED";
    if(!all_work_safe("/sd")||(mode==Mode::PC_WORKFLOW&&!pc_work_reconciled("/sd")))return "ARCHIVE_JOB_PENDING";
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    struct ScopedProfile {
        smartusb::c3::SmbProfile value;
        ~ScopedProfile(){smartusb::wipe_secret(&value,sizeof(value));}
    } profile;
    smartusb::c3::ConfigStore store;
    if(store.smb(profile.value)!=smartusb::c3::LoadState::VALID)return "TEST_SHARE_NOT_CONFIGURED";
    const auto &credentials=profile.value;
    const string suffix=mode==Mode::PC_WORKFLOW?"SmartUSB-C3-PC-Test":"SmartUSB-FieldTest";
    const string base=credentials.path[0]?string(credentials.path)+"/"+suffix:suffix;
#else
    init_credentials();
    if(!ipv4(credentials.server)||!safe_share(credentials.share)||!strlen(credentials.user))return "TEST_SHARE_NOT_CONFIGURED";
    const string base="SmartUSB-FieldTest";
#endif
    esp_netif_ip_info_t info{};
    if(!field_network_connected()||esp_netif_get_ip_info(field_sta,&info)!=ESP_OK||!info.ip.addr)return "STA_NOT_CONNECTED";
    const string year=month.substr(0,4),mon=month.substr(5);
    const string local=root+"/Backup/"+year+"/"+mon,remote=base+"/"+year+"/"+mon;
    std::vector<string> originals;
    if(!names(local+"/Originali",originals,MAX_MONTH_ORIGINALS)||originals.empty()||!header_ok(local+"/"+month+".csv"))return "INVALID_TEST_ARCHIVE";
    const int64_t deadline=esp_timer_get_time()+60000000;
    Connection conn;if(!conn.ctx)return "CONTEXT_ERROR";
    smb2_set_timeout(conn.ctx,5);
    smb2_set_version(conn.ctx,SMB2_VERSION_ANY3);
    smb2_set_sign(conn.ctx,1);
    smb2_set_seal(conn.ctx,1);
    smb2_set_password(conn.ctx,credentials.password);
    if(strlen(credentials.domain))smb2_set_domain(conn.ctx,credentials.domain);
    if(smb2_connect_share(conn.ctx,credentials.server,credentials.share,credentials.user)!=0)return "CONNECT_ERROR";
    conn.connected=true;
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    if(mode==Mode::PC_WORKFLOW&&!smartusb::c3::BoundaryNvs::begin_publication(month.c_str()))
        return "BACKUP_HISTORY_OR_BOUNDARY_REQUIRED";
#endif
    if(!dir(conn.ctx,base)||!dir(conn.ctx,base+"/"+year)||!dir(conn.ctx,remote)||!dir(conn.ctx,remote+"/Originali"))return "REMOTE_DIRECTORY_ERROR";
    for(const auto &name:originals)if(!publish(conn.ctx,local+"/Originali/"+name,remote+"/Originali/"+name,deadline))return "COPY_OR_CONFLICT";
    if(!publish(conn.ctx,local+"/"+month+".csv",remote+"/"+month+".csv",deadline))return "COPY_OR_CONFLICT";
    return "VERIFIED_TEST_COPY";
}
}
#endif
static esp_err_t field_smb_test_handler(httpd_req_t *req){
#ifndef SMARTUSB_SMB_TEST
    return reply(req,"403 Forbidden","SMB test not linked in this build");
#else
    if(req->content_len||!field_request(req)||!field_admin(req)||!header_is(req,"X-Field-Write","smb-test")||!field_revision_matches(req))return reply(req,"409 Conflict","Explicit test confirmation and current revision required");
    char query[32]{};
    if(httpd_req_get_url_query_str(req,query,sizeof(query))!=ESP_OK||strncmp(query,"month=",6)!=0)return reply(req,"400 Bad Request","Month required");
    if(!ownership.begin_io())return reply(req,"409 Conflict","FAT unavailable");
    const char *result=field_smb::run(query+6);
    ownership.end_io();
    return reply(req,!strcmp(result,"VERIFIED_TEST_COPY")?"200 OK":"409 Conflict",result);
#endif
}

static esp_err_t field_smb_config_handler(httpd_req_t *req){
#ifndef SMARTUSB_SMB_TEST
    return reply(req,"403 Forbidden","SMB test not linked in this build");
#else
    if(!field_request(req)||!field_admin(req))return reply(req,"403 Forbidden","Test administration requires direct AP and its password");
    if(ownership.busy())return reply(req,"409 Conflict","Storage operation active");
#ifdef CONFIG_SMART_USB_C3_INTEGRATED
    cJSON *root=field_read_json(req,2048);
    smartusb::c3::SmbProfile next{};
    const bool good=cJSON_IsObject(root)&&cJSON_GetArraySize(root)==6&&
        field_str(root,"server",253,next.server,1)&&field_str(root,"share",64,next.share,1)&&
        field_str(root,"path",255,next.path)&&field_str(root,"user",64,next.user,1)&&
        field_str(root,"password",127,next.password)&&field_str(root,"domain",64,next.domain)&&
        smartusb::c3::valid_smb(next);
    if(root){
        const auto *pw=cJSON_GetObjectItemCaseSensitive(root,"password");
        if(cJSON_IsString(pw)&&pw->valuestring)smartusb::wipe_secret(pw->valuestring,strlen(pw->valuestring));
        cJSON_Delete(root);
    }
    smartusb::c3::ConfigStore store;
    // A verified copy for the previous destination is historical only.
    // Invalidate before changing credentials; fail closed on uncertain NVS.
    const bool invalidated=good&&smartusb::c3::ReceiptNvs::invalidate();
    if(invalidated)c3_backup_destination_changed();
    const bool saved=invalidated&&store.save_smb(next,true);
    smartusb::wipe_secret(&next,sizeof(next));
    if(!good)return reply(req,"400 Bad Request","Invalid dedicated test destination");
    return reply(req,saved?"200 OK":"503 Service Unavailable",
        saved?"Test destination saved and verified; no connection or write yet":"NVS save uncertain; inspect after restart");
#else
    cJSON *root=field_read_json(req,1536);
    field_smb::Credentials next{};
    bool good=cJSON_IsObject(root)&&cJSON_GetArraySize(root)==5&&
      field_str(root,"server",15,next.server,1)&&field_smb::ipv4(next.server)&&
      field_str(root,"share",64,next.share,1)&&field_smb::safe_share(next.share)&&
      field_str(root,"user",64,next.user,1)&&field_str(root,"password",127,next.password)&&
      field_str(root,"domain",64,next.domain);
    if(root)cJSON_Delete(root);
    if(!good){memset(&next,0,sizeof(next));return reply(req,"400 Bad Request","Invalid test share credentials");}
    field_smb::credentials=next;field_smb::credentials_initialized=true;memset(&next,0,sizeof(next));
    return reply(req,"200 OK","Test share configured in RAM only; no connection or write yet");
#endif
#endif
}
