// C3 only: one OTA worker, exclusive staging and HTTP-owned admission/guards.
// No new boot/flash authority. The model describes accepted writes only.
#include "ota_monitor_policy.hpp"
#include "freertos/task.h"
#include "lwip/sockets.h"
#if CONFIG_HTTPD_QUEUE_WORK_BLOCKING
#error "OTA monitor requires nonblocking HTTP control work enqueue"
#endif
namespace c3_monitor {
using namespace smartusb::c3::ota_monitor;
using M=smartusb::MaintenanceState;
using D=smartusb::BootDisposition;
using Manifest=smartusb::c3::release_ota::Manifest;
struct Job {
    uint64_t id=0,started=0,expiry=0;
    uint32_t gen=0,assoc=0,ip_epoch=0,ip=0,total=0;
    uint8_t running=0xff,selected=0xff;
    Source source=Source::UNKNOWN;
    Manifest manifest{};
    httpd_handle_t server=nullptr;
    httpd_req_t *upload=nullptr;
    int fd=-1;
};
struct Completion {
    bool ready=false,verified=false,clean=true;
    Error error=Error::NONE;
    char target[32]{};
};
static portMUX_TYPE mux=portMUX_INITIALIZER_UNLOCKED;
static Model model;
static Job job;
static Completion completion;
struct Metrics {
    uint64_t id=0;
    uint32_t guards=0,guard_failures=0,max_guard_ms=0,samples=0;
    uint32_t worker_hwm=0,heap_free_min=0,largest_internal_min=0;
};
static Metrics metrics;
static GuardTicket ticket;
static uint32_t guard_nonce=0;
static bool guard_pending=false;
static smartusb::MaintenanceFacts guard_facts;
static Phase reconciled=Phase::IDLE;
static Error controller_error=Error::NONE;
static bool released=false;

static Snapshot snapshot(){
    portENTER_CRITICAL(&mux);auto s=model.snapshot();portEXIT_CRITICAL(&mux);return s;
}
static bool active(){return snapshot().active;}
static void sample_worker(const Job &j){
    const auto hwm=uint32_t(uxTaskGetStackHighWaterMark(nullptr));
    const auto heap=uint32_t(esp_get_free_heap_size());
    const auto largest=uint32_t(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
    portENTER_CRITICAL(&mux);
    if(metrics.id==j.id){
        metrics.worker_hwm=metrics.samples?std::min(metrics.worker_hwm,hwm):hwm;
        metrics.heap_free_min=metrics.samples?std::min(metrics.heap_free_min,heap):heap;
        metrics.largest_internal_min=metrics.samples?std::min(metrics.largest_internal_min,largest):largest;
        ++metrics.samples;
    }
    portEXIT_CRITICAL(&mux);
}
static void guard_metric(const Job &j,uint64_t elapsed,bool ok){
    bool sample=false;
    portENTER_CRITICAL(&mux);
    if(metrics.id==j.id){
        ++metrics.guards;if(!ok)++metrics.guard_failures;
        metrics.max_guard_ms=std::max(metrics.max_guard_ms,uint32_t(std::min(elapsed,uint64_t(UINT32_MAX))));
        sample=metrics.guards%16==0||!ok;
    }
    portEXIT_CRITICAL(&mux);
    if(sample)sample_worker(j);
}
static bool quiescent(const smartusb::MaintenanceFacts &f){
    return f.owner==Owner::NONE&&!f.busy&&!f.fault&&!f.unfinished_work&&f.host_release_verified&&f.msc_stopped&&f.fat_unmounted;
}
// Only HTTP task calls this: never read controller session, network or
// ownership from the worker. Stage additionally checks durable HOLD itself.
static bool real_guard(const Job &j,smartusb::MaintenanceFacts &f){
    const auto s=snapshot();const auto now=probe_now();
    if(!s.active||s.op_id!=j.id||s.cancel_requested||now>=j.expiry||
       now-j.started>=smartusb::ota_total_ms||probe_ota_expiry!=j.expiry||
       !probe_ota_lease_alive()||!c3_rf_ready.load()||
       c3_assoc_epoch.load()!=j.assoc||network_ip_epoch.load()!=j.ip_epoch||
       c3_sta_subnet().ip!=j.ip||runtime_storage_allowed||
       smartusb::InterlockNvs::read()!=smartusb::BootInterlock::HOLD)return false;
    if(j.source==Source::GITHUB){char date[11]{};if(!c3_local_date(date))return false;}
    f=probe_ota_facts();
    return quiescent(f)&&c3_assoc_epoch.load()==j.assoc&&network_ip_epoch.load()==j.ip_epoch&&
        probe_now()<j.expiry&&probe_now()-j.started<smartusb::ota_total_ms;
}
static void guard_work(void *arg){
    const auto nonce=static_cast<uint32_t>(reinterpret_cast<uintptr_t>(arg));
    Job j{};
    portENTER_CRITICAL(&mux);
    const bool current=guard_pending&&nonce==guard_nonce;
    if(current)j=job;
    portEXIT_CRITICAL(&mux);
    if(!current)return;
    smartusb::MaintenanceFacts f{};
    const bool ok=real_guard(j,f);
    const auto now=probe_now();
    portENTER_CRITICAL(&mux);
    if(guard_pending&&nonce==guard_nonce){
        // nonce is also the correlation sequence; never dereference arg.
        if(ticket.answer(j.id,nonce,now,ok))guard_facts=f;
        guard_pending=false;
    }
    portEXIT_CRITICAL(&mux);
}
static bool guard(const Job &j,smartusb::MaintenanceFacts &f){
    const auto start=probe_now();
    uint32_t nonce=0;
    portENTER_CRITICAL(&mux);
    const auto s=model.snapshot();
    bool ok=s.active&&s.op_id==j.id&&!s.cancel_requested&&!guard_pending&&
        guard_nonce!=UINT32_MAX&&start<j.expiry&&start-j.started<smartusb::ota_total_ms;
    if(ok){
        nonce=++guard_nonce;
        ok=ticket.begin(j.id,nonce,start,1000);
        if(ok)guard_pending=true;
    }
    portEXIT_CRITICAL(&mux);
    if(!ok)return false;
    if(httpd_queue_work(j.server,guard_work,reinterpret_cast<void*>(static_cast<uintptr_t>(nonce)))!=ESP_OK){
        const auto now=probe_now();
        portENTER_CRITICAL(&mux);
        guard_pending=false;ticket.consume(j.id,nonce,now);
        portEXIT_CRITICAL(&mux);guard_metric(j,now-start,false);return false;
    }
    for(;;){
        const auto now=probe_now();
        portENTER_CRITICAL(&mux);
        const bool finished=!guard_pending||now-start>=1000;
        bool accepted=false;
        if(finished){
            accepted=ticket.consume(j.id,nonce,now);
            if(accepted)f=guard_facts;
            guard_pending=false;
        }
        portEXIT_CRITICAL(&mux);
        if(finished){guard_metric(j,now-start,accepted);return accepted;}
        vTaskDelay(1);
    }
}
static bool phase(const Job &j,Phase p){
    portENTER_CRITICAL(&mux);
    bool ok=false;
    if(p==Phase::FETCH_MANIFEST)ok=model.fetching(j.id);
    else if(p==Phase::CONNECTING)ok=model.connecting(j.id);
    else if(p==Phase::TRANSFERRING)ok=model.receiving(j.id);
    else if(p==Phase::VERIFYING)ok=model.verifying(j.id);
    portEXIT_CRITICAL(&mux);return ok;
}
static bool wrote(const Job &j,size_t n){
    portENTER_CRITICAL(&mux);const bool ok=model.wrote(j.id,n);portEXIT_CRITICAL(&mux);return ok;
}
// Called by worker under ProbeOtaLock. Session/lease cleanup stays HTTP-owned.
static bool discard_stage(const Job &j){
    const auto state=probe_ota_maintenance.state();
    const auto gen=probe_ota_maintenance.generation();
    if(state==M::RECEIVING||state==M::VERIFIED){
        if(gen!=j.gen||!probe_ota_stage.cancel(gen)){probe_ota_maintenance.fault();return false;}
    }else if(state==M::HOLD&&gen){
        if(gen!=j.gen||!probe_ota_maintenance.cancel(gen,true)){probe_ota_maintenance.fault();return false;}
    }
    return probe_ota_maintenance.state()==M::HOLD;
}
static Error manual(const Job &j,size_t &offset,char (&target)[32]){
    auto buf=std::unique_ptr<uint8_t[]>(new(std::nothrow) uint8_t[smartusb::ota_chunk_bytes]);
    if(!buf)return Error::RESOURCE;
    smartusb::MaintenanceFacts f{};
    if(!guard(j,f)||!phase(j,Phase::TRANSFERRING))return Error::GUARD;
    if(!probe_ota_stage.begin(j.gen,f,j.total,probe_now()))return Error::WRITE;
    auto last=probe_now();
    while(offset<j.total){
        const auto now=probe_now();
        if(now-last>=smartusb::ota_idle_ms||now-j.started>=smartusb::ota_total_ms)return Error::TIMEOUT;
        if(!guard(j,f))return Error::GUARD;
        const size_t want=std::min(smartusb::ota_chunk_bytes,size_t(j.total)-offset);
        const int n=httpd_req_recv(j.upload,reinterpret_cast<char*>(buf.get()),want);
        if(n==HTTPD_SOCK_ERR_TIMEOUT)continue;
        if(n<=0||size_t(n)>want)return Error::TRANSPORT;
        // Count actual body consumption separately from the accepted flash bytes.
        offset+=size_t(n);
        if(!guard(j,f))return Error::GUARD;
        last=probe_now();
        if(!probe_ota_stage.write(j.gen,f,buf.get(),size_t(n),last)||!wrote(j,size_t(n)))return Error::WRITE;
    }
    buf.reset();
    if(!guard(j,f)||!phase(j,Phase::VERIFYING))return Error::GUARD;
    if(!probe_ota_stage.finish(j.gen,f,probe_now()))return Error::VERIFY;
    const auto *v=probe_ota_stage.verified();esp_app_desc_t desc{};
    if(!v||esp_ota_get_partition_description(smartusb::ota_partition(v->slot),&desc)!=ESP_OK||
       !copy_version(target,desc.version,sizeof(desc.version)))return Error::VERIFY;
    return guard(j,f)?Error::NONE:Error::GUARD;
}
static Error pull(const Job &j,char (&target)[32]){
    using namespace c3_release_pull;
    smartusb::MaintenanceFacts f{};
    const auto live=[&]{return guard(j,f);};
    Manifest actual;char url[256]{};
    if(!phase(j,Phase::FETCH_MANIFEST)||!live())return Error::GUARD;
    if(!asset_url(j.manifest,false,url,sizeof(url))||!manifest(url,actual,live)||!same(j.manifest,actual))return Error::MANIFEST;
    if(!phase(j,Phase::CONNECTING)||!live())return Error::GUARD;
    Response r;
    if(!asset_url(j.manifest,true,url,sizeof(url))||!open(url,r,probe_now()+20000,live)||
       r.length!=int64_t(j.total))return Error::TRANSPORT;
    sample_worker(j); // sample while TLS is allocated
    auto buf=std::unique_ptr<uint8_t[]>(new(std::nothrow) uint8_t[smartusb::ota_chunk_bytes]);
    if(!buf)return Error::RESOURCE;
    if(!live()||!phase(j,Phase::TRANSFERRING))return Error::GUARD;
    if(!probe_ota_stage.begin(j.gen,f,j.total,probe_now()))return Error::WRITE;
    size_t off=0;
    while(off<j.total){
        if(!live())return Error::GUARD;
        const size_t want=std::min(smartusb::ota_chunk_bytes,size_t(j.total)-off);
        const int n=esp_http_client_read(r.client,reinterpret_cast<char*>(buf.get()),int(want));
        if(n<=0||size_t(n)>want||r.headers->bad)return Error::TRANSPORT;
        if(!live())return Error::GUARD;
        if(!probe_ota_stage.write(j.gen,f,buf.get(),size_t(n),probe_now())||!wrote(j,size_t(n)))return Error::WRITE;
        off+=size_t(n);
    }
    const bool complete=esp_http_client_is_complete_data_received(r.client);
    r.close();buf.reset(); // no TLS buffers during signature verification
    r.headers.reset();r.url.reset();
    if(!complete)return Error::TRANSPORT;
    if(!live()||!phase(j,Phase::VERIFYING))return Error::GUARD;
    if(!probe_ota_stage.finish(j.gen,f,probe_now()))return Error::VERIFY;
    const auto *verified=probe_ota_stage.verified();esp_app_desc_t desc{};
    if(!verified||!digest_matches(j.manifest,verified->sha256)||
       esp_ota_get_partition_description(smartusb::ota_partition(verified->slot),&desc)!=ESP_OK||
       strcmp(desc.version,j.manifest.version)||!copy_version(target,desc.version,sizeof(desc.version)))return Error::VERIFY;
    return live()?Error::NONE:Error::GUARD;
}
static void worker(void *){
    Job j{};
    portENTER_CRITICAL(&mux);j=job;portEXIT_CRITICAL(&mux);
    Completion done{};size_t consumed=0;
    sample_worker(j);
    {
        ProbeOtaLock lock;
        if(!lock){done.error=Error::RESOURCE;}
        else{
            done.error=j.source==Source::MANUAL?manual(j,consumed,done.target):pull(j,done.target);
            done.verified=done.error==Error::NONE;
            if(!done.verified)done.clean=discard_stage(j);
        }
    }
    if(j.upload){
        // Response is admission/transport evidence, not final authorization.
        // The controller rechecks the original lease after socket cleanup.
        const auto res=probe_reply(j.upload,done.verified?"202 Accepted":"409 Conflict",
            done.verified?"Transfer staged; read firmware status for final verification":"Upload failed; HOLD retained");
        if(consumed!=j.total||res!=ESP_OK)shutdown(j.fd,SHUT_RDWR);
        if(httpd_req_async_handler_complete(j.upload)!=ESP_OK)done.clean=false;
        j.upload=nullptr; // complete frees even when its notification fails
    }
    sample_worker(j);
    ESP_LOGI(TAG,"OTA monitor worker done stack=%u heap=%u min=%u largest=%u",
        unsigned(uxTaskGetStackHighWaterMark(nullptr)),unsigned(esp_get_free_heap_size()),
        unsigned(esp_get_minimum_free_heap_size()),unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)));
    done.ready=true;
    portENTER_CRITICAL(&mux);completion=done;portEXIT_CRITICAL(&mux);
    vTaskDelete(nullptr);
}
// HTTP-only handback: no stage reads until worker has released its lock and
// completed all TLS/request cleanup. No can_reboot until this succeeds.
static void finish_if_ready(){
    Completion done{};Job j{};
    portENTER_CRITICAL(&mux);done=completion;j=job;portEXIT_CRITICAL(&mux);
    if(!done.ready)return;
    ProbeOtaLock lock(0);if(!lock)return;
    smartusb::MaintenanceFacts f{};
    const auto s=snapshot();
    bool good=done.verified&&done.clean&&real_guard(j,f)&&probe_ota_stage.verified()!=nullptr;
    if(good){
        portENTER_CRITICAL(&mux);good=model.verified(j.id,done.target,sizeof(done.target),true);portEXIT_CRITICAL(&mux);
    }
    if(!good){
        const bool clean=discard_stage(j)&&done.clean;
        probe_ota_clear_lease();
        if(!clean)probe_ota_maintenance.fault();
        const auto now=probe_now();
        const auto error=!clean?Error::CLEANUP:s.cancel_requested?Error::CANCELED:
            now>=j.expiry||now-j.started>=smartusb::ota_total_ms?Error::TIMEOUT:
            done.error==Error::NONE?Error::GUARD:done.error;
        portENTER_CRITICAL(&mux);model.failed(j.id,error,true);portEXIT_CRITICAL(&mux);
    }
    portENTER_CRITICAL(&mux);completion={};job={};portEXIT_CRITICAL(&mux);
    // SPEC09: initial authenticated transfer authorizes installation too.
    // Worker cleanup is complete; recheck the session and durable boot state.
    if(good&&probe_ota_lease_alive()&&quiescent(probe_ota_facts())&&
       probe_ota_maintenance.generation()==j.gen&&
       c3_ota_prepare_backup_boundary()&&
       smartusb::ota_select_update(probe_ota_maintenance,probe_ota_stage,j.gen,probe_ota_facts())&&
       smartusb::ota_reboot_allowed(probe_ota_facts())){
        probe_ota_boot=smartusb::ota_boot_snapshot();
        probe_ota_clear_lease();
        vTaskDelay(pdMS_TO_TICKS(250));
        esp_restart();
    }else if(good){
        // Keep verified/selected evidence; never retry selection blindly.
        probe_ota_boot=smartusb::ota_boot_snapshot();
        controller_error=Error::GUARD;
    }
}
// Called under coordinator lock after normal authentication and preconditions.
static bool start(httpd_req_t *req,Source src,uint32_t total,const Manifest &manifest_value,uint64_t &id,bool &async_taken){
    const auto *desc=esp_app_get_description();
    if(!desc||active()||!c3_trial_terminal_slot()||!quiescent(probe_ota_facts())||
       runtime_storage_allowed||smartusb::InterlockNvs::read()!=smartusb::BootInterlock::HOLD)return false;
    Job j{};esp_fill_random(&j.id,sizeof(j.id));
    if(!j.id)return false;
    j.source=src;j.total=total;j.manifest=manifest_value;j.started=probe_now();
    j.expiry=probe_ota_expiry;j.gen=probe_ota_maintenance.generation();
    j.assoc=c3_assoc_epoch.load();j.ip_epoch=network_ip_epoch.load();j.ip=c3_sta_subnet().ip;
    j.running=probe_ota_boot.observed.running;j.selected=probe_ota_boot.observed.selected;j.server=req->handle;
    if(!j.gen||!j.ip||!j.server)return false;
    if(src==Source::MANUAL){j.fd=httpd_req_to_sockfd(req);if(j.fd<0)return false;}
    portENTER_CRITICAL(&mux);
    const bool admitted=model.begin(j.id,src,total,desc->version,sizeof(desc->version),
        src==Source::GITHUB?manifest_value.version:nullptr,src==Source::GITHUB?sizeof(manifest_value.version):0);
    if(admitted){completion={};job=j;metrics={};metrics.id=j.id;}
    portEXIT_CRITICAL(&mux);
    if(!admitted)return false;
    released=false;reconciled=Phase::IDLE;controller_error=Error::NONE;
    if(src==Source::MANUAL){
        if(httpd_req_async_handler_begin(req,&j.upload)!=ESP_OK){
            portENTER_CRITICAL(&mux);model.failed(j.id,Error::RESOURCE,true);job={};portEXIT_CRITICAL(&mux);
            probe_ota_cancel_active();return false;
        }
        async_taken=true;
        portENTER_CRITICAL(&mux);job.upload=j.upload;portEXIT_CRITICAL(&mux);
    }
    if(xTaskCreate(worker,"c3_ota",12288,nullptr,5,nullptr)!=pdPASS){
        bool clean=true;
        if(j.upload){
            shutdown(j.fd,SHUT_RDWR);
            clean=httpd_req_async_handler_complete(j.upload)==ESP_OK;
        }
        probe_ota_cancel_active();
        if(!clean)probe_ota_maintenance.fault();
        portENTER_CRITICAL(&mux);model.failed(j.id,clean?Error::RESOURCE:Error::CLEANUP,true);job={};portEXIT_CRITICAL(&mux);
        return false;
    }
    id=j.id;return true;
}
static const char *phase_name(Phase p){
    switch(p){
        case Phase::IDLE:return "IDLE";case Phase::HOLD_UNKNOWN:return "HOLD_UNKNOWN";
        case Phase::PREPARING:return "PREPARING";case Phase::FETCH_MANIFEST:return "FETCH_MANIFEST";
        case Phase::CONNECTING:return "CONNECTING";case Phase::TRANSFERRING:return "TRANSFERRING";
        case Phase::VERIFYING:return "VERIFYING";case Phase::VERIFIED:return "VERIFIED";
        case Phase::REBOOT_SELECTED:return "REBOOT_SELECTED";case Phase::PENDING_VERIFY:return "PENDING_VERIFY";
        case Phase::CONFIRMED:return "CONFIRMED";case Phase::ROLLED_BACK:return "ROLLED_BACK";
        case Phase::INTERRUPTED:return "INTERRUPTED";case Phase::FAILED:return "FAILED";
        case Phase::CANCELED:return "CANCELED";case Phase::CLEANUP_REQUIRED:return "CLEANUP_REQUIRED";
        case Phase::RELEASED:return "RELEASED";case Phase::BOOTSTRAP_REQUIRED:return "BOOTSTRAP_REQUIRED";
        default:return "ERROR";
    }
}
static const char *error_name(Error e){
    switch(e){
        case Error::NONE:return "NONE";case Error::RESOURCE:return "RESOURCE";case Error::TRANSPORT:return "TRANSPORT";
        case Error::CLOCK:return "CLOCK";case Error::GUARD:return "GUARD";case Error::TIMEOUT:return "TIMEOUT";
        case Error::MANIFEST:return "MANIFEST";case Error::WRITE:return "WRITE";case Error::VERIFY:return "VERIFY";
        case Error::CLEANUP:return "CLEANUP";case Error::CANCELED:return "CANCELED";default:return "UNKNOWN";
    }
}
static const char *source_name(Source s){return s==Source::MANUAL?"MANUAL":s==Source::GITHUB?"GITHUB":"UNKNOWN";}
// Caller owns ProbeOtaLock or is using the active snapshot fast path.
static Snapshot view_locked(){
    auto s=snapshot();if(s.active)return s;
    const auto *app=esp_app_get_description();
    if(app)copy_version(s.running_version,app->version,sizeof(app->version));
    const auto d=probe_ota_boot.disposition;const auto m=probe_ota_maintenance.state();
    if(m==M::ERROR){s.phase=Phase::ERROR;return s;}
    if(d==D::READY){
        if(m==M::IDLE){
            s.phase=released&&ownership.owner()==Owner::USB_HOST?Phase::RELEASED:Phase::IDLE;
            if(s.phase==Phase::IDLE){s={};if(app)copy_version(s.running_version,app->version,sizeof(app->version));}
        }else if(m==M::VERIFIED&&probe_ota_stage.verified()){s.phase=Phase::VERIFIED;}
        else if(m==M::HOLD){
            if(s.phase!=Phase::FAILED&&s.phase!=Phase::CANCELED){
                s.phase=!probe_ota_token[0]&&reconciled!=Phase::IDLE?reconciled:Phase::HOLD_UNKNOWN;
                if(s.phase==reconciled)s.error=controller_error;
                // Reconstruct only the confirmed phase from persistent
                // trial evidence. Do not invent transfer metrics or history.
                smartusb::c3::TrialRecord trial;
                if(s.phase==Phase::HOLD_UNKNOWN&&!probe_ota_token[0]&&
                   smartusb::c3::TrialNvs::read(trial)==smartusb::c3::TrialLoad::VALID&&
                   (trial.open()||trial.accepted())&&
                   trial.candidate.slot==probe_ota_boot.observed.running&&
                   probe_ota_boot.observed.running_state==smartusb::NativeOtaState::VALID)
                    s.phase=Phase::CONFIRMED;
                if(s.phase==Phase::CONFIRMED&&!s.target_version[0])
                    copy_version(s.target_version,s.running_version,sizeof(s.running_version));
            }
        }else s.phase=Phase::ERROR;
    }else{
        Model boot;if(app&&boot.restore(d,m,app->version,sizeof(app->version))){
            const auto b=boot.snapshot();s.phase=b.phase;
            if(!s.op_id){s=b;if(d==D::PENDING_UPDATE||d==D::PENDING_BOOTSTRAP||d==D::CONFIRMED)
                copy_version(s.target_version,s.running_version,sizeof(s.running_version));}
        }else s.phase=Phase::ERROR;
    }
    return s;
}
static bool render_lcd(bool show_ap,bool sta){
    auto s=snapshot();
    bool bootstrap=false,waiting_storage=false,selection_failed=false;
    if(!s.active){
        // Preserve the address/credentials screen on recovery AP or offline.
        if(show_ap||!sta)return false;
        ProbeOtaLock lock(0);if(!lock)return false;
        s=view_locked();
        bootstrap=probe_ota_boot.disposition==D::PENDING_BOOTSTRAP;
        selection_failed=s.phase==Phase::VERIFIED&&controller_error!=Error::NONE;
        // Only a live durable handback intent denotes automatic memory checks.
        smartusb::c3::TrialRecord trial;
        const bool handback=smartusb::c3::TrialNvs::read(trial)==smartusb::c3::TrialLoad::VALID&&trial.auto_handback();
        waiting_storage=handback&&probe_ota_boot.disposition==D::READY&&
            !strcmp(c3_technical_result,"WAITING_STORAGE");
        // Preserve normal address visibility for historical/exceptional HOLD.
        if(s.phase==Phase::CONFIRMED&&probe_ota_boot.disposition==D::READY&&!handback)return false;
        if(waiting_storage&&(c3_split_storage_pending()||ownership.failed()))return false;
    }
    if(s.phase==Phase::IDLE||s.phase==Phase::RELEASED||
       (s.phase==Phase::HOLD_UNKNOWN&&!s.op_id)||
       (s.phase==Phase::ERROR&&!s.op_id))return false;
    field_lcd.rotate(device_settings.rotated);
    const bool warning=lcd_warning(s.phase)||selection_failed;
    field_lcd.show_ota(s.cancel_requested&&s.active?"ANNULLAMENTO":lcd_operational_label(s,bootstrap,waiting_storage,selection_failed),
        s.cancel_requested&&s.active?-1:lcd_progress(s),warning,waiting_storage||warning);
    if(field_lcd.pwm_ready())field_lcd.brightness(device_settings.lcd_normal);
    field_led.configure(device_settings.led_enabled,device_settings.led_brightness);
    field_led.color(255,warning?0:110,0);
    return true;
}
static bool json(const Snapshot &s,char *out,size_t cap){
    char id[24]="null",target[40]="null",written[16]="null",total[16]="null",pct[16]="null";
    if(s.op_id)snprintf(id,sizeof(id),"\"%016llx\"",static_cast<unsigned long long>(s.op_id));
    if(s.target_version[0])snprintf(target,sizeof(target),"\"%s\"",s.target_version);
    if(s.progress_known){
        snprintf(written,sizeof(written),"%u",unsigned(s.bytes_written));snprintf(total,sizeof(total),"%u",unsigned(s.bytes_total));
        if(s.percent()>=0)snprintf(pct,sizeof(pct),"%d",s.percent());
    }
    Metrics measured{};
    portENTER_CRITICAL(&mux);if(s.op_id&&metrics.id==s.op_id)measured=metrics;portEXIT_CRITICAL(&mux);
    char resources[320]="null";
    if(measured.id){
        const int rn=snprintf(resources,sizeof(resources),"{\"guard_calls\":%u,\"guard_failures\":%u,\"guard_max_ms\":%u,\"samples\":%u,\"worker_stack_hwm\":%u,\"heap_free_sample_min\":%u,\"largest_internal_sample_min\":%u,\"heap_min_boot\":%u,\"http_stack_hwm\":%u}",
            unsigned(measured.guards),unsigned(measured.guard_failures),unsigned(measured.max_guard_ms),unsigned(measured.samples),
            unsigned(measured.worker_hwm),unsigned(measured.heap_free_min),unsigned(measured.largest_internal_min),
            unsigned(esp_get_minimum_free_heap_size()),unsigned(uxTaskGetStackHighWaterMark(nullptr)));
        if(rn<=0||size_t(rn)>=sizeof(resources))return false;
    }
    const int n=snprintf(out,cap,"{\"schema\":1,\"op_id\":%s,\"seq\":%llu,\"active\":%s,\"source\":\"%s\",\"running_version\":\"%s\",\"target_version\":%s,\"phase\":\"%s\",\"bytes_written\":%s,\"bytes_total\":%s,\"percent\":%s,\"error\":\"%s\",\"cancel_requested\":%s,\"metrics\":%s}",
        id,static_cast<unsigned long long>(s.seq),s.active?"true":"false",source_name(s.source),
        s.running_version[0]?s.running_version:"unknown",target,phase_name(s.phase),written,total,pct,error_name(s.error),s.cancel_requested?"true":"false",resources);
    return n>0&&size_t(n)<cap;
}
static esp_err_t status_with(httpd_req_t *req,const char *base,const Snapshot &s){
    char mon[1024]{},body[2304]{};
    const size_t len=strlen(base);
    if(!len||base[len-1]!='}'||!json(s,mon,sizeof(mon)))return probe_reject(req,"503 Service Unavailable","Monitor unavailable");
    const int n=snprintf(body,sizeof(body),"%.*s,\"monitor\":%s}",int(len-1),base,mon);
    if(n<=0||size_t(n)>=sizeof(body))return probe_reject(req,"503 Service Unavailable","Monitor unavailable");
    return c3_response(req,"200 OK",body,"application/json");
}
static esp_err_t active_status(httpd_req_t *req){
    if(!probe_socket(req,false,false))return probe_reject(req,"403 Forbidden","Authentication required");
    const auto s=snapshot();Job j{};
    portENTER_CRITICAL(&mux);j=job;portEXIT_CRITICAL(&mux);
    // Session and link are still owned by this HTTP context.
    const bool lease=probe_ota_lease_alive();
    const bool cancel=lease&&!s.cancel_requested&&probe_socket(req,true,false);
    const bool receiving=s.phase==Phase::TRANSFERRING||s.phase==Phase::VERIFYING;
    char body[768]{};
    snprintf(body,sizeof(body),"{\"version\":\"%s\",\"running\":%u,\"selected\":%u,\"state\":\"READY\",\"phase\":\"%s\",\"lease\":%s,\"can_begin\":false,\"can_upload\":false,\"can_reboot\":false,\"can_confirm\":false,\"can_cancel\":%s,\"can_ack\":false,\"remaining_s\":0,\"timed_out\":false,\"bytes\":0,\"sha256\":\"\",\"can_release\":false}",
        s.running_version,unsigned(j.running),unsigned(j.selected),receiving?"RECEIVING":"HOLD",lease?"true":"false",cancel?"true":"false");
    return status_with(req,body,s);
}
static esp_err_t cancel_active(httpd_req_t *req){
    if(req->content_len||httpd_req_get_hdr_value_len(req,"Transfer-Encoding")||!probe_ota_auth(req,true))
        return probe_reject(req,"403 Forbidden","Maintenance authentication required");
    const auto s=snapshot();char id[17]{},expected[17]{};
    snprintf(expected,sizeof(expected),"%016llx",static_cast<unsigned long long>(s.op_id));
    if(httpd_req_get_hdr_value_str(req,"X-OTA-Operation",id,sizeof(id))!=ESP_OK||strcmp(id,expected))
        return probe_reject(req,"409 Conflict","Operation changed");
    portENTER_CRITICAL(&mux);const bool ok=model.request_cancel(s.op_id);portEXIT_CRITICAL(&mux);
    return probe_reply(req,ok?"202 Accepted":"409 Conflict",ok?"Cancellation requested; HOLD retained":"Operation unavailable");
}
} // namespace c3_monitor

static esp_err_t c3_monitor_status_response(httpd_req_t *req,const char *base){
    return c3_monitor::status_with(req,base,c3_monitor::view_locked());
}
static void c3_monitor_note_ack(smartusb::BootDisposition d){
    using namespace c3_monitor;
    controller_error=Error::NONE;
    reconciled=d==D::CONFIRMED?Phase::CONFIRMED:d==D::ROLLED_BACK?Phase::ROLLED_BACK:
        d==D::INTERRUPTED?Phase::INTERRUPTED:Phase::IDLE;
}
static void c3_monitor_note_release(){c3_monitor::released=ownership.owner()==Owner::USB_HOST;}
static void c3_monitor_note_discard(bool explicit_cancel,bool timed_out){
    using namespace c3_monitor;
    const auto s=snapshot();
    if(s.op_id&&!s.active&&s.phase==Phase::VERIFIED){
        reconciled=explicit_cancel?Phase::CANCELED:Phase::FAILED;
        controller_error=explicit_cancel?Error::CANCELED:timed_out?Error::TIMEOUT:Error::GUARD;
    }
}
static esp_err_t c3_monitor_upload(httpd_req_t *req){
    using namespace c3_monitor;
    ProbeOtaLock lock;if(!lock)return probe_reject(req,"503 Service Unavailable","OTA busy");
    probe_ota_expire();
    if(!probe_ota_auth(req,true))return probe_reject(req,"403 Forbidden","Maintenance authentication required");
    if(!probe_header(req,"Content-Type","application/octet-stream"))
        return probe_reject(req,"415 Unsupported Media Type","Select a signed BIN");
    if(!probe_ota_length(req))return probe_reject(req,"413 Payload Too Large","Invalid signed image length");
    if(probe_ota_boot.disposition!=D::READY||probe_ota_maintenance.state()!=M::HOLD)
        return probe_reject(req,"409 Conflict","Initial slot not VALID or HOLD unavailable");
    bool async_taken=false;uint64_t id=0;
    if(!start(req,Source::MANUAL,uint32_t(req->content_len),{},id,async_taken))
        return async_taken?ESP_FAIL:probe_reject(req,"503 Service Unavailable","OTA worker unavailable");
    return ESP_OK;
}
static esp_err_t c3_release_ota_download(httpd_req_t *req){
    using namespace c3_monitor;
    uint64_t id=0;bool async_taken=false;
    {
        ProbeOtaLock lock;if(!lock)return probe_reject(req,"503 Service Unavailable","OTA busy");
        probe_ota_expire();
        if(req->content_len||httpd_req_get_hdr_value_len(req,"Transfer-Encoding")||!probe_ota_auth(req,true))
            return probe_reject(req,"403 Forbidden","Maintenance authentication required");
        if(probe_ota_boot.disposition!=D::READY||probe_ota_maintenance.state()!=M::HOLD)
            return probe_reject(req,"409 Conflict","UPDATE_STATE_BLOCKED");
        Manifest expected;char date[11]{};
        const auto *running=esp_app_get_description();
        if(!c3_release_pull::header_manifest(req,expected)||!running||!strcmp(running->version,expected.version))
            return probe_reject(req,"400 Bad Request","INVALID_OR_CURRENT_RELEASE");
        if(!c3_local_date(date))return probe_reject(req,"409 Conflict","TLS_CLOCK_REQUIRED");
        if(!start(req,Source::GITHUB,uint32_t(expected.bytes),expected,id,async_taken))
            return probe_reject(req,"503 Service Unavailable","OTA worker unavailable");
    }
    char body[96]{};
    snprintf(body,sizeof(body),"{\"op_id\":\"%016llx\",\"accepted\":true}",static_cast<unsigned long long>(id));
    return c3_response(req,"202 Accepted",body,"application/json");
}
