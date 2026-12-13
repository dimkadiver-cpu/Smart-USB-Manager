// SPEC 06: device-initiated HTTPS pull, same signed-image coordinator.
// Included after c3_backup.inc (fresh DHCP NTP available) and probe_ota.inc.
// No arbitrary URL, PAT, key, background install or storage mutation on check.
#include "c3_release_ota_policy.hpp"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include <memory>
namespace c3_release_pull {
using namespace smartusb::c3::release_ota;
struct Headers {
    char redirect[url_limit]{};
    bool bad=false,seen_location=false;
};
static esp_err_t event(esp_http_client_event_t *e){
    if(e->event_id==HTTP_EVENT_ON_HEADER&&e->user_data&&e->header_key&&e->header_value){
        auto &h=*static_cast<Headers *>(e->user_data);
        if(!strcasecmp(e->header_key,"Location")){
            const size_t n=strnlen(e->header_value,sizeof(h.redirect));
            if(h.seen_location||n>=sizeof(h.redirect)){h.bad=true;return ESP_OK;}
            h.seen_location=true;memcpy(h.redirect,e->header_value,n+1);
        }else if(!strcasecmp(e->header_key,"Content-Encoding")&&strcasecmp(e->header_value,"identity")){
            h.bad=true;
        }
    }
    return ESP_OK;
}
struct Response {
    esp_http_client_handle_t client=nullptr;
    std::unique_ptr<Headers> headers;
    std::unique_ptr<char[]> url;
    int64_t length=0;
    ~Response(){close();}
    void close(){if(client){esp_http_client_close(client);esp_http_client_cleanup(client);client=nullptr;}}
    Response()=default;
    Response(const Response&)=delete;
};
static bool open(const char *initial,Response &r,uint64_t deadline){
    r.headers.reset(new(std::nothrow) Headers);
    r.url.reset(new(std::nothrow) char[url_limit]);
    auto &h=r.headers;auto &url=r.url;
    if(!h||!url||!allowed_url(initial))return false;
    strcpy(url.get(),initial);
    for(unsigned hop=0;hop<=4&&probe_now()<deadline;++hop){
        if(!allowed_url(url.get())||!probe_ota_sta_ready())return false;
        h->redirect[0]=0;h->bad=false;h->seen_location=false;
        esp_http_client_config_t cfg{};
        cfg.url=url.get();cfg.method=HTTP_METHOD_GET;cfg.timeout_ms=5000;
        cfg.transport_type=HTTP_TRANSPORT_OVER_SSL;
        cfg.crt_bundle_attach=esp_crt_bundle_attach;
        cfg.disable_auto_redirect=true;cfg.event_handler=event;cfg.user_data=h.get();
        cfg.buffer_size=2048;cfg.buffer_size_tx=1024;
        r.client=esp_http_client_init(&cfg);
        if(!r.client)return false;
        if(esp_http_client_set_header(r.client,"Accept-Encoding","identity")!=ESP_OK||
           esp_http_client_set_header(r.client,"User-Agent","SmartUSB-C3-OTA")!=ESP_OK||
           esp_http_client_open(r.client,0)!=ESP_OK){r.close();return false;}
        const int64_t length=esp_http_client_fetch_headers(r.client);
        const int status=esp_http_client_get_status_code(r.client);
        if(h->bad||length<0||probe_now()>=deadline){r.close();return false;}
        if(status==301||status==302||status==303||status==307||status==308){
            if(!h->seen_location||!allowed_url(h->redirect)){r.close();return false;}
            strcpy(url.get(),h->redirect);r.close();continue;
        }
        // Response owns callback userdata and URL until cleanup.
        if(status!=200||length<=0||esp_http_client_is_chunked_response(r.client)){r.close();return false;}
        r.length=length;return true;
    }
    return false;
}
static bool manifest(const char *url,Manifest &m){
    char date[11]{};
    // TLS trust needs current clock; never relax hostname/date verification.
    if(!c3_local_date(date))return false;
    const auto deadline=probe_now()+20000;
    Response r;
    if(!open(url,r,deadline)||r.length>int64_t(manifest_limit))return false;
    char data[manifest_limit+1]{};size_t off=0;
    while(off<size_t(r.length)&&probe_now()<deadline&&probe_ota_sta_ready()){
        const int n=esp_http_client_read(r.client,data+off,int(size_t(r.length)-off));
        if(n<=0||size_t(n)>size_t(r.length)-off||r.headers->bad)return false;
        off+=size_t(n);
    }
    return off==size_t(r.length)&&esp_http_client_is_complete_data_received(r.client)&&parse(data,off,m);
}
static bool header_manifest(httpd_req_t *req,Manifest &m){
    char bytes[16]{};
    if(httpd_req_get_hdr_value_str(req,"X-OTA-Release-Version",m.version,sizeof(m.version))!=ESP_OK||
       httpd_req_get_hdr_value_str(req,"X-OTA-Release-SHA256",m.sha256,sizeof(m.sha256))!=ESP_OK||
       httpd_req_get_hdr_value_str(req,"X-OTA-Release-Bytes",bytes,sizeof(bytes))!=ESP_OK||bytes[0]<'1'||bytes[0]>'9')return false;
    for(const char *p=bytes;*p;++p){
        if(*p<'0'||*p>'9'||m.bytes>smartusb::ota_slot_bytes/10)return false;
        m.bytes=m.bytes*10+size_t(*p-'0');
    }
    return valid_manifest(m);
}
}
static esp_err_t c3_release_ota_check(httpd_req_t *req){
    using namespace c3_release_pull;
    ProbeOtaLock lock;if(!lock)return probe_reject(req,"503 Service Unavailable","OTA busy");
    probe_ota_expire();
    if(req->content_len||httpd_req_get_hdr_value_len(req,"Transfer-Encoding")||!probe_ota_auth(req,false))return probe_reject(req,"403 Forbidden","STA administration required");
    if(probe_ota_token[0]||ownership.busy()||ownership.failed()||probe_ota_boot.disposition!=smartusb::BootDisposition::READY)
        return probe_reject(req,"409 Conflict","UPDATE_STATE_BLOCKED");
    char date[11]{};if(!c3_local_date(date))return probe_reject(req,"409 Conflict","TLS_CLOCK_REQUIRED");
    Manifest m;
    if(!manifest(latest_url,m))return probe_reject(req,"502 Bad Gateway","RELEASE_UNAVAILABLE_OR_INVALID");
    const auto *app=esp_app_get_description();
    char body[256]{};
    snprintf(body,sizeof(body),"{\"version\":\"%s\",\"bytes\":%u,\"sha256\":\"%s\",\"different\":%s}",
        m.version,unsigned(m.bytes),m.sha256,app&&strcmp(app->version,m.version)?"true":"false");
    return c3_response(req,"200 OK",body,"application/json");
}
static esp_err_t c3_release_ota_download(httpd_req_t *req){
    using namespace c3_release_pull;
    using M=smartusb::MaintenanceState;using D=smartusb::BootDisposition;
    ProbeOtaLock lock;if(!lock)return probe_reject(req,"503 Service Unavailable","OTA busy");
    probe_ota_expire();
    if(req->content_len||httpd_req_get_hdr_value_len(req,"Transfer-Encoding")||!probe_ota_auth(req,true))return probe_reject(req,"403 Forbidden","Maintenance authentication required");
    if(probe_ota_boot.disposition!=D::READY||probe_ota_maintenance.state()!=M::HOLD)
        return probe_reject(req,"409 Conflict","UPDATE_STATE_BLOCKED");
    Manifest expected,actual;
    char date[11]{},url[256]{};
    const auto *running=esp_app_get_description();
    if(!header_manifest(req,expected)||!running||!strcmp(running->version,expected.version))
        return probe_reject(req,"400 Bad Request","INVALID_OR_CURRENT_RELEASE");
    // Pin the tag and manifest shown to the admin. A changed release fails.
    if(!c3_local_date(date)||!asset_url(expected,false,url,sizeof(url))||
       !manifest(url,actual)||!same(expected,actual)||!probe_ota_lease_alive())
        return probe_reject(req,"409 Conflict","RELEASE_CHANGED_OR_UNAVAILABLE");
    const auto start=probe_now();
    Response r;
    if(!asset_url(expected,true,url,sizeof(url))||!open(url,r,start+20000)||
       r.length!=int64_t(expected.bytes)||!probe_ota_lease_alive())
        return probe_reject(req,"409 Conflict","RELEASE_DOWNLOAD_UNAVAILABLE");
    auto buf=std::unique_ptr<uint8_t[]>(new(std::nothrow) uint8_t[smartusb::ota_chunk_bytes]);
    if(!buf)return probe_reject(req,"503 Service Unavailable","Upload buffer unavailable");
    const auto gen=probe_ota_maintenance.generation();
    bool ok=probe_ota_stage.begin(gen,probe_ota_facts(),expected.bytes,probe_now());
    size_t off=0;
    while(ok&&off<expected.bytes){
        if(!probe_ota_lease_alive()||probe_now()-start>=smartusb::ota_total_ms){ok=false;break;}
        const size_t want=std::min(smartusb::ota_chunk_bytes,expected.bytes-off);
        const int n=esp_http_client_read(r.client,reinterpret_cast<char *>(buf.get()),int(want));
        if(n<=0||size_t(n)>want||r.headers->bad){ok=false;break;}
        ok=probe_ota_lease_alive()&&probe_ota_stage.write(gen,probe_ota_facts(),buf.get(),size_t(n),probe_now());
        if(ok)off+=size_t(n);
    }
    ok=ok&&off==expected.bytes&&esp_http_client_is_complete_data_received(r.client)&&probe_ota_lease_alive();
    r.close();buf.reset(); // release TLS buffers before flash signature verification
    ok=ok&&probe_ota_stage.finish(gen,probe_ota_facts(),probe_now());
    const auto *verified=ok?probe_ota_stage.verified():nullptr;
    esp_app_desc_t desc{};
    ok=verified&&digest_matches(expected,verified->sha256)&&
        esp_ota_get_partition_description(smartusb::ota_partition(verified->slot),&desc)==ESP_OK&&
        !strcmp(desc.version,expected.version);
    if(!ok){probe_ota_cancel_active();return probe_reject(req,"409 Conflict","RELEASE_NOT_VERIFIED_HOLD_RETAINED");}
    return probe_reply(req,"200 OK","Signed release verified in inactive slot; boot unchanged");
}
