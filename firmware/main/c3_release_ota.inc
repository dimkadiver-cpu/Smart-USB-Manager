// SPEC 06: device-initiated HTTPS pull, same signed-image coordinator.
// Included after c3_backup.inc (fresh DHCP NTP available) and probe_ota.inc.
// No arbitrary URL, PAT, key, background install or storage mutation on check.
#include "c3_release_ota_policy.hpp"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include <memory>
#include "esp_heap_caps.h"
namespace c3_release_pull {
using namespace smartusb::c3::release_ota;
// HTTP-owned, RAM-only snapshot. The OTA worker never writes it.
struct CheckDiagnostic {
    const char *reason="NONE",*host="NONE";
    unsigned redirects=0,received=0,heap_min=0,largest_min=0,elapsed_ms=0;
    int status=0,api_error=0,tls_error=0,tls_code=0,tls_flags=0,sys_errno=0;
    int64_t length=-1;
    void sample(){
        const unsigned heap=esp_get_free_heap_size();
        const unsigned largest=heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
        if(!heap_min||heap<heap_min)heap_min=heap;
        if(!largest_min||largest<largest_min)largest_min=largest;
    }
    void capture(esp_http_client_handle_t c){
        if(!c)return;
        sys_errno=esp_http_client_get_errno(c);
        tls_error=esp_http_client_get_and_clear_last_tls_error(c,&tls_code,&tls_flags);
    }
};
static CheckDiagnostic last_check;
static const char *host_class(const char *url){
    if(!strncmp(url,repo_url,sizeof(repo_url)-1))return "GITHUB";
    if(!strncmp(url,"https://release-assets.githubusercontent.com/",sizeof("https://release-assets.githubusercontent.com/")-1))return "RELEASE_CDN";
    if(!strncmp(url,"https://objects.githubusercontent.com/",sizeof("https://objects.githubusercontent.com/")-1))return "OBJECTS_CDN";
    return "OTHER";
}
static bool check_fail(CheckDiagnostic *d,const char *reason,int code=0){
    if(d){d->reason=reason;d->api_error=code;d->sample();}
    return false;
}
struct Headers {
    char redirect[url_limit]{};
    bool bad=false,seen_location=false;
    const char *bad_reason="NONE";
};
static esp_err_t event(esp_http_client_event_t *e){
    if(e->event_id==HTTP_EVENT_ON_HEADER&&e->user_data&&e->header_key&&e->header_value){
        auto &h=*static_cast<Headers *>(e->user_data);
        if(!strcasecmp(e->header_key,"Location")){
            const size_t n=strnlen(e->header_value,sizeof(h.redirect));
            if(h.seen_location||n>=sizeof(h.redirect)){
                h.bad=true;h.bad_reason=h.seen_location?"DUPLICATE_LOCATION":"LOCATION_TOO_LONG";return ESP_OK;
            }
            h.seen_location=true;memcpy(h.redirect,e->header_value,n+1);
        }else if(!strcasecmp(e->header_key,"Content-Encoding")&&strcasecmp(e->header_value,"identity")){
            h.bad=true;h.bad_reason="CONTENT_ENCODING";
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
template<class Guard> static bool open(const char *initial,Response &r,uint64_t deadline,Guard live,CheckDiagnostic *d=nullptr){
    if(d)d->sample();
    r.headers.reset(new(std::nothrow) Headers);
    r.url.reset(new(std::nothrow) char[url_limit]);
    auto &h=r.headers;auto &url=r.url;
    if(!h||!url)return check_fail(d,"ALLOC_FAILED");
    if(!allowed_url(initial))return check_fail(d,"URL_NOT_ALLOWED");
    strcpy(url.get(),initial);
    for(unsigned hop=0;hop<=4&&probe_now()<deadline;++hop){
        if(d){
            d->host=host_class(url.get());d->redirects=hop;d->status=0;d->length=-1;
            d->api_error=d->tls_error=d->tls_code=d->tls_flags=d->sys_errno=0;
        }
        if(!allowed_url(url.get()))return check_fail(d,"URL_NOT_ALLOWED");
        if(!live())return check_fail(d,"GUARD_FAILED");
        h->redirect[0]=0;h->bad=false;h->seen_location=false;h->bad_reason="NONE";
        esp_http_client_config_t cfg{};
        cfg.url=url.get();cfg.method=HTTP_METHOD_GET;cfg.timeout_ms=5000;
        cfg.transport_type=HTTP_TRANSPORT_OVER_SSL;
        cfg.crt_bundle_attach=esp_crt_bundle_attach;
        cfg.disable_auto_redirect=true;cfg.event_handler=event;cfg.user_data=h.get();
        cfg.buffer_size=2048;cfg.buffer_size_tx=1024;
        r.client=esp_http_client_init(&cfg);
        if(!r.client)return check_fail(d,"CLIENT_INIT_FAILED");
        auto e=esp_http_client_set_header(r.client,"Accept-Encoding","identity");
        if(e==ESP_OK)e=esp_http_client_set_header(r.client,"User-Agent","SmartUSB-C3-OTA");
        if(e!=ESP_OK){check_fail(d,"SET_HEADER_FAILED",e);r.close();return false;}
        e=esp_http_client_open(r.client,0);
        if(d)d->sample();
        if(e!=ESP_OK){if(d)d->capture(r.client);check_fail(d,"CONNECT_FAILED",e);r.close();return false;}
        if(!live()){check_fail(d,"GUARD_FAILED");r.close();return false;}
        const int64_t length=esp_http_client_fetch_headers(r.client);
        const int status=esp_http_client_get_status_code(r.client);
        if(d){d->length=length;d->status=status;d->sample();}
        if(h->bad){check_fail(d,h->bad_reason);r.close();return false;}
        if(length<0){if(d)d->capture(r.client);check_fail(d,"FETCH_HEADERS_FAILED",int(length));r.close();return false;}
        if(probe_now()>=deadline){check_fail(d,"DEADLINE");r.close();return false;}
        if(!live()){check_fail(d,"GUARD_FAILED");r.close();return false;}
        if(status==301||status==302||status==303||status==307||status==308){
            if(!h->seen_location){check_fail(d,"LOCATION_MISSING");r.close();return false;}
            if(!allowed_url(h->redirect)){check_fail(d,"REDIRECT_NOT_ALLOWED");r.close();return false;}
            if(hop==4){check_fail(d,"REDIRECT_LIMIT");r.close();return false;}
            strcpy(url.get(),h->redirect);r.close();continue;
        }
        if(status!=200){check_fail(d,"HTTP_STATUS");r.close();return false;}
        if(length<=0||esp_http_client_is_chunked_response(r.client)){check_fail(d,"RESPONSE_LENGTH_OR_CHUNKED");r.close();return false;}
        r.length=length;return true;
    }
    return check_fail(d,"DEADLINE");
}
template<class Guard> static bool manifest(const char *url,Manifest &m,Guard live,CheckDiagnostic *d=nullptr){
    if(!live())return check_fail(d,"GUARD_FAILED");
    const auto deadline=probe_now()+20000;
    Response r;
    if(!open(url,r,deadline,live,d))return false;
    if(r.length>int64_t(manifest_limit))return check_fail(d,"MANIFEST_TOO_LARGE");
    char data[manifest_limit+1]{};size_t off=0;
    while(off<size_t(r.length)&&probe_now()<deadline&&live()){
        const int n=esp_http_client_read(r.client,data+off,int(size_t(r.length)-off));
        if(d)d->sample();
        if(r.headers->bad)return check_fail(d,r.headers->bad_reason);
        if(n<=0||size_t(n)>size_t(r.length)-off){
            if(d)d->capture(r.client);
            return check_fail(d,"READ_FAILED",n);
        }
        off+=size_t(n);if(d)d->received=unsigned(off);
    }
    if(off!=size_t(r.length))return check_fail(d,probe_now()>=deadline?"DEADLINE":"INCOMPLETE_OR_GUARD");
    if(!esp_http_client_is_complete_data_received(r.client))return check_fail(d,"INCOMPLETE_BODY");
    if(!live())return check_fail(d,"GUARD_FAILED");
    if(!parse(data,off,m))return check_fail(d,"MANIFEST_INVALID");
    if(d)d->reason="OK";
    return true;
}
static bool manifest(const char *url,Manifest &m,CheckDiagnostic *d=nullptr){
    return manifest(url,m,[]{char date[11]{};return c3_local_date(date)&&probe_ota_sta_ready();},d);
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
    CheckDiagnostic diag;const auto started=probe_now();
    const bool ok=manifest(latest_url,m,&diag);
    diag.elapsed_ms=unsigned(probe_now()-started);last_check=diag;
    if(!ok){
        char body[480]{};
        snprintf(body,sizeof(body),"RELEASE_UNAVAILABLE_OR_INVALID | %s host=%s redirects=%u http=%d length=%lld received=%u api=%d tls=%d tls_code=%d tls_flags=%d errno=%d heap=%u largest=%u ms=%u",
            diag.reason,diag.host,diag.redirects,diag.status,static_cast<long long>(diag.length),diag.received,diag.api_error,diag.tls_error,diag.tls_code,diag.tls_flags,diag.sys_errno,diag.heap_min,diag.largest_min,diag.elapsed_ms);
        return probe_reject(req,"502 Bad Gateway",body);
    }
    const auto *app=esp_app_get_description();
    char body[256]{};
    snprintf(body,sizeof(body),"{\"version\":\"%s\",\"bytes\":%u,\"sha256\":\"%s\",\"different\":%s}",
        m.version,unsigned(m.bytes),m.sha256,app&&strcmp(app->version,m.version)?"true":"false");
    return c3_response(req,"200 OK",body,"application/json");
}
