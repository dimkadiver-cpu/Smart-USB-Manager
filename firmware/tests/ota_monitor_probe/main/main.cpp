// P0 synthetic concurrency probe ONLY. No OTA/USB/SD/SMB implementation.
// Never install on a configured or signed Smart USB Manager unit.
#include <atomic>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdint>
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "nvs_flash.h"
#include "lwip/sockets.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "field_lcd.hpp"
#include "ota_monitor_policy.hpp"

#if CONFIG_HTTPD_QUEUE_WORK_BLOCKING
#error "P0 requires nonblocking HTTP control work enqueue"
#endif
namespace {
using smartusb::c3::ota_monitor::GuardTicket;
constexpr char TAG[]="ota-probe";
constexpr size_t chunk=smartusb::ota_chunk_bytes;
constexpr uint32_t synthetic_total=1024*1024;
constexpr uint64_t guard_timeout=1000;
struct Job {uint64_t id;uint32_t total;httpd_req_t *request;int fd;};
enum class Result:uint8_t {IDLE,RUNNING,DONE,CANCELED,FAILED,CLEANUP_ERROR};
struct State {
    uint64_t id=0;
    uint32_t total=0,consumed=0,ticks=0,guards=0,max_guard_ms=0,worker_hwm=0;
    bool active=false,cancel=false,fatal=false;
    Result result=Result::IDLE;
};
State state;
portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;
GuardTicket ticket;
bool guard_inflight=false;
uint64_t guard_job=0,guard_seq=0;
QueueHandle_t queue=nullptr;
httpd_handle_t server=nullptr;
smartusb::FieldLcd lcd;
std::atomic<bool> tick_queued{false};

uint64_t now_ms(){return uint64_t(esp_timer_get_time()/1000);}
State snapshot(){portENTER_CRITICAL(&mux);auto out=state;portEXIT_CRITICAL(&mux);return out;}
const char *name(Result r){
    switch(r){
        case Result::RUNNING:return "RUNNING";case Result::DONE:return "DONE";
        case Result::CANCELED:return "CANCELED";case Result::FAILED:return "FAILED";
        case Result::CLEANUP_ERROR:return "CLEANUP_ERROR";default:return "IDLE";
    }
}
esp_err_t reply(httpd_req_t *r,const char *status,const char *body){
    httpd_resp_set_status(r,status);httpd_resp_set_hdr(r,"Cache-Control","no-store");
    return httpd_resp_sendstr(r,body);
}
esp_err_t reject(httpd_req_t *r,const char *status,const char *body){
    reply(r,status,body);return ESP_FAIL;
}
bool reserve(uint32_t total,uint64_t &id){
    portENTER_CRITICAL(&mux);
    const bool ok=!state.active&&!state.fatal&&!guard_inflight&&state.id!=UINT64_MAX;
    if(ok){
        id=state.id+1;const auto ticks=state.ticks;state={};
        state.id=id;state.total=total;state.ticks=ticks;state.active=true;state.result=Result::RUNNING;
    }
    portEXIT_CRITICAL(&mux);return ok;
}
void terminal(uint64_t id,Result r,bool fatal){
    portENTER_CRITICAL(&mux);
    if(state.id==id&&state.active){
        state.result=r;state.active=false;state.fatal=fatal;
    }
    portEXIT_CRITICAL(&mux);
}
void guard_work(void *){
    const auto now=now_ms();
    portENTER_CRITICAL(&mux);
    if(guard_inflight){
        ticket.answer(guard_job,guard_seq,now,state.active&&state.id==guard_job&&!state.cancel);
        guard_inflight=false;
    }
    portEXIT_CRITICAL(&mux);
}
bool guard(uint64_t id,uint64_t seq){
    const auto start=now_ms();
    portENTER_CRITICAL(&mux);
    const bool ok=!guard_inflight&&ticket.begin(id,seq,start,guard_timeout);
    if(ok){guard_inflight=true;guard_job=id;guard_seq=seq;}
    portEXIT_CRITICAL(&mux);
    if(!ok)return false;
    if(httpd_queue_work(server,guard_work,nullptr)!=ESP_OK){
        const auto now=now_ms();
        portENTER_CRITICAL(&mux);
        guard_inflight=false;ticket.consume(id,seq,now);
        portEXIT_CRITICAL(&mux);return false;
    }
    for(;;){
        const auto now=now_ms();
        portENTER_CRITICAL(&mux);
        const bool finished=!guard_inflight||now-start>=guard_timeout;
        bool accepted=false;
        if(finished){
            accepted=ticket.consume(id,seq,now);
            if(state.id==id){
                ++state.guards;
                state.max_guard_ms=std::max(state.max_guard_ms,uint32_t(now-start));
            }
        }
        portEXIT_CRITICAL(&mux);
        if(finished)return accepted;
        vTaskDelay(1);
    }
}
void worker(void *){
    Job j{};
    // Stack footprint intentionally mirrors a 4 KiB receive buffer. P0 measures
    // stack usage; production may allocate the buffer from heap as before.
    char buf[chunk];
    for(;;){
        if(xQueueReceive(queue,&j,portMAX_DELAY)!=pdTRUE)continue;
        uint64_t seq=0,start=now_ms(),last=start;
        uint32_t offset=0;bool ok=true;
        while(ok&&offset<j.total){
            auto now=now_ms();
            if(now-start>=smartusb::ota_total_ms||now-last>=smartusb::ota_idle_ms||!guard(j.id,++seq)){ok=false;break;}
            const size_t want=std::min(chunk,size_t(j.total-offset));
            int n=int(want);
            if(j.request){
                n=httpd_req_recv(j.request,buf,want);
                if(n==HTTPD_SOCK_ERR_TIMEOUT)continue;
            }
            if(n<=0||size_t(n)>want||!guard(j.id,++seq)){ok=false;break;}
            // Simulated accepted bytes ONLY; no firmware write, no actual TLS.
            offset+=uint32_t(n);last=now_ms();
            const auto hwm=uint32_t(uxTaskGetStackHighWaterMark(nullptr));
            portENTER_CRITICAL(&mux);
            state.consumed=offset;state.worker_hwm=hwm;
            portEXIT_CRITICAL(&mux);
            vTaskDelay(pdMS_TO_TICKS(80));
        }
        ok=ok&&offset==j.total&&guard(j.id,++seq);
        bool cleanup=true;
        if(j.request){
            // In v5.5.4 async_complete frees the copy even if notification
            // fails. Shut down a failed/unread socket before returning it.
            const auto response=reply(j.request,ok?"200 OK":"409 Conflict",
                ok?"Synthetic transfer complete; nothing written":"Synthetic transfer interrupted");
            if(offset!=j.total||response!=ESP_OK)shutdown(j.fd,SHUT_RDWR);
            cleanup=httpd_req_async_handler_complete(j.request)==ESP_OK;
            j.request=nullptr;
        }
        // Terminal state is published only after releasing the request copy.
        portENTER_CRITICAL(&mux);
        if(state.id==j.id&&state.active){
            state.fatal=!cleanup;
            state.result=!cleanup?Result::CLEANUP_ERROR:state.cancel?Result::CANCELED:ok?Result::DONE:Result::FAILED;
            state.active=false;
        }
        portEXIT_CRITICAL(&mux);
    }
}
esp_err_t status(httpd_req_t *r){
    const auto s=snapshot();char body[640]{};
    snprintf(body,sizeof(body),"{\"synthetic\":true,\"job\":%llu,\"active\":%s,\"cancel\":%s,\"result\":\"%s\",\"bytes_consumed\":%u,\"total\":%u,\"ticks\":%u,\"guards\":%u,\"max_guard_ms\":%u,\"heap_free\":%u,\"heap_min\":%u,\"largest_internal\":%u,\"http_hwm\":%u,\"worker_hwm\":%u}",
        static_cast<unsigned long long>(s.id),s.active?"true":"false",s.cancel?"true":"false",name(s.result),
        unsigned(s.consumed),unsigned(s.total),unsigned(s.ticks),unsigned(s.guards),unsigned(s.max_guard_ms),
        unsigned(esp_get_free_heap_size()),unsigned(esp_get_minimum_free_heap_size()),
        unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),
        unsigned(uxTaskGetStackHighWaterMark(nullptr)),unsigned(s.worker_hwm));
    httpd_resp_set_type(r,"application/json");return reply(r,"200 OK",body);
}
esp_err_t upload(httpd_req_t *r){
    if(!smartusb::valid_ota_size(r->content_len)||httpd_req_get_hdr_value_len(r,"Transfer-Encoding"))
        return reject(r,"400 Bad Request","Synthetic sector-aligned body required");
    uint64_t id=0;
    if(!reserve(uint32_t(r->content_len),id))return reject(r,"409 Conflict","Probe busy");
    Job j{id,uint32_t(r->content_len),nullptr,httpd_req_to_sockfd(r)};
    if(j.fd<0||httpd_req_async_handler_begin(r,&j.request)!=ESP_OK){
        terminal(id,Result::FAILED,false);return reject(r,"503 Service Unavailable","Async unavailable");
    }
    if(xQueueSend(queue,&j,0)!=pdTRUE){
        shutdown(j.fd,SHUT_RDWR);
        const bool clean=httpd_req_async_handler_complete(j.request)==ESP_OK;
        terminal(id,clean?Result::FAILED:Result::CLEANUP_ERROR,!clean);return ESP_FAIL;
    }
    return ESP_OK;
}
esp_err_t pull(httpd_req_t *r){
    if(r->content_len||httpd_req_get_hdr_value_len(r,"Transfer-Encoding"))
        return reject(r,"400 Bad Request","Empty request required");
    uint64_t id=0;
    if(!reserve(synthetic_total,id))return reject(r,"409 Conflict","Probe busy");
    Job j{id,synthetic_total,nullptr,-1};
    if(xQueueSend(queue,&j,0)!=pdTRUE){
        terminal(id,Result::FAILED,false);return reject(r,"503 Service Unavailable","Worker unavailable");
    }
    char body[96]{};
    snprintf(body,sizeof(body),"{\"synthetic\":true,\"job\":%llu}",static_cast<unsigned long long>(id));
    httpd_resp_set_type(r,"application/json");return reply(r,"202 Accepted",body);
}
esp_err_t cancel(httpd_req_t *r){
    char id[24]{};char *end=nullptr;
    if(r->content_len||httpd_req_get_hdr_value_str(r,"X-Probe-Job",id,sizeof(id))!=ESP_OK)
        return reject(r,"400 Bad Request","Job id required");
    const auto job=strtoull(id,&end,10);
    if(!job||!end||*end)return reject(r,"400 Bad Request","Invalid job");
    portENTER_CRITICAL(&mux);
    const bool ok=state.active&&state.id==job;
    if(ok)state.cancel=true;
    portEXIT_CRITICAL(&mux);
    return reply(r,ok?"202 Accepted":"409 Conflict",ok?"Cancellation requested":"No matching job");
}
void tick_work(void *){
    auto s=snapshot();
    char label[22]{};
    if(s.active&&s.total)snprintf(label,sizeof(label),"TEST %u",unsigned(uint64_t(s.consumed)*100/s.total));
    else snprintf(label,sizeof(label),"%s",name(s.result));
    lcd.show(s.active?smartusb::PanelMode::ARCHIVING:smartusb::PanelMode::RECOVERY,label,"NO FLASH","AP");
    portENTER_CRITICAL(&mux);++state.ticks;portEXIT_CRITICAL(&mux);
    tick_queued.store(false);
}
void tick(void *){
    if(!tick_queued.exchange(true)&&httpd_queue_work(server,tick_work,nullptr)!=ESP_OK)tick_queued.store(false);
}
void wifi(){
    // Only on a spare bench board. No erase fallback, no production credentials.
    ESP_ERROR_CHECK(nvs_flash_init());ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    if(!esp_netif_create_default_wifi_ap())abort();
    wifi_init_config_t cfg=WIFI_INIT_CONFIG_DEFAULT();ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    wifi_config_t ap{};const char ssid[]="SmartUSB-OTA-PROBE";
    memcpy(ap.ap.ssid,ssid,sizeof(ssid));ap.ap.ssid_len=sizeof(ssid)-1;
    char pass[17]{};snprintf(pass,sizeof(pass),"%08lx%08lx",static_cast<unsigned long>(esp_random()),static_cast<unsigned long>(esp_random()));
    memcpy(ap.ap.password,pass,strlen(pass));ap.ap.authmode=WIFI_AUTH_WPA2_PSK;ap.ap.max_connection=2;ap.ap.channel=1;
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP,&ap));ESP_ERROR_CHECK(esp_wifi_start());
    ESP_LOGW(TAG,"SYNTHETIC BENCH ONLY: AP %s password %s, no firmware staging",ssid,pass);
}
}
extern "C" void app_main(){
    wifi();
    lcd.init();lcd.init_pwm();
    queue=xQueueCreate(1,sizeof(Job));if(!queue)abort();
    if(xTaskCreate(worker,"probe_worker",12288,nullptr,5,nullptr)!=pdPASS)abort();
    httpd_config_t cfg=HTTPD_DEFAULT_CONFIG();cfg.stack_size=12288;
    ESP_ERROR_CHECK(httpd_start(&server,&cfg));
    const struct {const char *uri;httpd_method_t method;esp_err_t (*fn)(httpd_req_t *);} routes[]={
        {"/probe/status",HTTP_GET,status},{"/probe/upload",HTTP_POST,upload},
        {"/probe/pull",HTTP_POST,pull},{"/probe/cancel",HTTP_POST,cancel}};
    for(const auto &route:routes){httpd_uri_t u{};u.uri=route.uri;u.method=route.method;u.handler=route.fn;ESP_ERROR_CHECK(httpd_register_uri_handler(server,&u));}
    esp_timer_create_args_t args{};args.callback=tick;args.name="probe_lcd";
    esp_timer_handle_t h=nullptr;ESP_ERROR_CHECK(esp_timer_create(&args,&h));ESP_ERROR_CHECK(esp_timer_start_periodic(h,500000));
}
