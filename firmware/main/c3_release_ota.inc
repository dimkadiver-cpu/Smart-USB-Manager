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
template<class Guard> static bool open(const char *initial,Response &r,uint64_t deadline,Guard live){
    r.headers.reset(new(std::nothrow) Headers);
    r.url.reset(new(std::nothrow) char[url_limit]);
    auto &h=r.headers;auto &url=r.url;
    if(!h||!url||!allowed_url(initial))return false;
    strcpy(url.get(),initial);
    for(unsigned hop=0;hop<=4&&probe_now()<deadline;++hop){
        if(!allowed_url(url.get())||!live())return false;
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
        if(!live()){r.close();return false;}
        const int64_t length=esp_http_client_fetch_headers(r.client);
        const int status=esp_http_client_get_status_code(r.client);
        if(h->bad||length<0||probe_now()>=deadline||!live()){r.close();return false;}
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
template<class Guard> static bool manifest(const char *url,Manifest &m,Guard live){
    // The caller supplies a fresh controller guard, including the TLS clock.
    if(!live())return false;
    const auto deadline=probe_now()+20000;
    Response r;
    if(!open(url,r,deadline,live)||r.length>int64_t(manifest_limit))return false;
    char data[manifest_limit+1]{};size_t off=0;
    while(off<size_t(r.length)&&probe_now()<deadline&&live()){
        const int n=esp_http_client_read(r.client,data+off,int(size_t(r.length)-off));
        if(n<=0||size_t(n)>size_t(r.length)-off||r.headers->bad)return false;
        off+=size_t(n);
    }
    return off==size_t(r.length)&&esp_http_client_is_complete_data_received(r.client)&&live()&&parse(data,off,m);
}
static bool manifest(const char *url,Manifest &m){
    return manifest(url,m,[]{char date[11]{};return c3_local_date(date)&&probe_ota_sta_ready();});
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
