#include "ota_monitor_policy.hpp"
#include <cassert>
#include <iostream>
#include <type_traits>
#include "panel_policy.hpp"
using namespace smartusb;
using namespace smartusb::c3;
using namespace smartusb::c3::ota_monitor;
constexpr char running[]="ota-l1-c3-123456789abc",target[]="ota-l1-c3-abcdef123456";
static void manual(){
    Model m;assert(m.snapshot().percent()==-1);
    assert(!m.begin(0,Source::MANUAL,8192,running,sizeof(running)));
    assert(!m.begin(1,Source::MANUAL,0,running,sizeof(running)));
    assert(!m.begin(1,Source::MANUAL,8192,running,sizeof(running),target,sizeof(target)));
    assert(m.begin(1,Source::MANUAL,8192,running,sizeof(running)));
    assert(!m.begin(2,Source::MANUAL,8192,running,sizeof(running)));
    assert(!m.receiving(2));assert(m.receiving(1));assert(!m.wrote(1,4097));
    assert(m.wrote(1,4096));assert(m.snapshot().percent()==50);auto seq=m.snapshot().seq;
    assert(!m.verifying(1));assert(!m.wrote(2,4096));assert(m.snapshot().seq==seq);
    assert(m.wrote(1,4096));assert(m.snapshot().percent()==100&&m.snapshot().active);
    assert(!m.wrote(1,1));assert(!m.verified(1,target,sizeof(target),true));
    assert(m.verifying(1));assert(!m.verified(1,target,sizeof(target),false));
    assert(m.verified(1,target,sizeof(target),true));assert(!m.snapshot().active);
    assert(m.snapshot().phase==Phase::VERIFIED&&!std::strcmp(m.snapshot().target_version,target));
    assert(!m.begin(1,Source::MANUAL,8192,running,sizeof(running)));
}
static void pull_cancel(){
    Model m;
    assert(!m.begin(1,Source::GITHUB,8192,running,sizeof(running),running,sizeof(running)));
    assert(m.begin(1,Source::GITHUB,ota_slot_bytes,running,sizeof(running),target,sizeof(target)));
    assert(!m.receiving(1));assert(m.fetching(1));assert(m.connecting(1));assert(m.receiving(1));
    for(size_t n=0;n<ota_slot_bytes;n+=ota_chunk_bytes){assert(m.wrote(1,ota_chunk_bytes));assert(m.snapshot().percent()==int((n+ota_chunk_bytes)*100/ota_slot_bytes));}
    assert(m.verifying(1));assert(!m.verified(1,running,sizeof(running),true));
    assert(m.request_cancel(1));assert(!m.verified(1,target,sizeof(target),true));
    assert(m.failed(1,Error::CANCELED,false));assert(m.snapshot().active&&m.snapshot().phase==Phase::CLEANUP_REQUIRED);
    assert(!m.begin(2,Source::MANUAL,8192,running,sizeof(running)));
    assert(m.failed(1,Error::CANCELED,true));assert(m.snapshot().phase==Phase::CANCELED);
    assert(m.begin(2,Source::MANUAL,8192,running,sizeof(running)));assert(!m.failed(1,Error::TRANSPORT,true));
    assert(m.receiving(2));assert(m.request_cancel(2));assert(m.wrote(2,4096));
    assert(m.snapshot().percent()==50);assert(!m.verifying(2));assert(m.failed(2,Error::CANCELED,true));
}
static void boot(){
    Model m;
    assert(m.restore(BootDisposition::READY,MaintenanceState::HOLD,running,sizeof(running)));
    assert(m.snapshot().phase==Phase::HOLD_UNKNOWN&&!m.snapshot().op_id&&m.snapshot().percent()==-1);
    assert(m.restore(BootDisposition::PENDING_UPDATE,MaintenanceState::PENDING_VERIFY,target,sizeof(target)));
    assert(m.snapshot().phase==Phase::PENDING_VERIFY&&m.snapshot().source==Source::UNKNOWN);
    assert(m.restore(BootDisposition::ROLLED_BACK,MaintenanceState::HOLD,running,sizeof(running)));
    assert(m.snapshot().phase==Phase::ROLLED_BACK);
    assert(m.restore(BootDisposition::INTERRUPTED,MaintenanceState::HOLD,running,sizeof(running)));
    assert(m.snapshot().phase==Phase::INTERRUPTED);
    assert(m.restore(BootDisposition::CONFIRMED,MaintenanceState::ERROR,target,sizeof(target)));
    assert(m.snapshot().phase==Phase::ERROR);
    assert(m.begin(4,Source::MANUAL,8192,running,sizeof(running)));
    assert(!m.restore(BootDisposition::READY,MaintenanceState::IDLE,running,sizeof(running)));
}
static void routes_and_guard(){
    for(const auto &r:routes){
        auto mode=busy_route(r.method,r.path);
        if(r.method==Method::POST){
            bool allowed=!std::strcmp(r.path,"/api/admin/logout")||!std::strcmp(r.path,"/api/admin/firmware/cancel");
            assert((mode!=BusyRoute::DENY)==allowed);
        }
    }
    assert(busy_route(Method::GET,"/api/status")==BusyRoute::FAST_READ);
    assert(busy_route(Method::GET,"/api/field/file")==BusyRoute::DENY);
    assert(busy_route(Method::POST,"/unknown")==BusyRoute::DENY);
    GuardTicket g;assert(g.begin(1,1,100,20));assert(!g.begin(1,2,100,20));
    assert(!g.answer(2,1,101,true));assert(g.answer(1,1,102,true));assert(!g.answer(1,1,103,true));
    assert(g.consume(1,1,119));assert(!g.consume(1,1,119));assert(!g.begin(1,1,120,20));
    assert(g.begin(1,2,120,20));assert(!g.answer(1,1,121,true));assert(!g.answer(1,2,140,true));
    assert(!g.consume(1,2,140));assert(g.begin(2,1,141,20));assert(!g.answer(1,2,142,true));
    assert(g.answer(2,1,142,false));assert(!g.consume(2,1,143));
    assert(!g.begin(2,2,UINT64_MAX-1,2));
}
static void failures(){
    for(auto error:{Error::RESOURCE,Error::TRANSPORT,Error::CLOCK,Error::GUARD,
                    Error::TIMEOUT,Error::MANIFEST,Error::WRITE,Error::VERIFY,Error::CLEANUP}){
        Model m;assert(m.begin(1,Source::MANUAL,8192,running,sizeof(running)));
        assert(m.receiving(1)&&m.wrote(1,4096));
        assert(m.failed(1,error,true));
        auto s=m.snapshot();assert(!s.active&&s.phase==Phase::FAILED&&s.error==error&&s.percent()==50);
        assert(!m.verified(1,target,sizeof(target),true)&&!m.wrote(1,4096));
        assert(m.begin(2,Source::MANUAL,8192,running,sizeof(running))&&m.snapshot().percent()==0);
    }
    GuardTicket g;assert(g.begin(1,1,100,10));assert(!g.consume(1,1,110));
    assert(g.begin(2,2,111,10));assert(!g.answer(1,1,112,true));
    assert(g.answer(2,2,113,true)&&g.consume(2,2,114));
}
static void lcd_layout(){
    for(unsigned i=0;i<=static_cast<unsigned>(Phase::ERROR);++i){
        auto p=static_cast<Phase>(i);
        for(auto source:{Source::MANUAL,Source::GITHUB,Source::UNKNOWN}){
            const auto *label=lcd_label(p,source);
            assert(panel_text_width(std::strlen(label),2,1)<=150);
            for(const char *c=label;*c;++c)assert((*c>='A'&&*c<='Z')||*c==' ');
        }
    }
    assert(panel_text_width(13,2,1)<=150&&panel_text_width(14,1,1)<=150&&panel_text_width(4,3,2)<=150);
    Snapshot s;s.phase=Phase::TRANSFERRING;s.progress_known=true;s.bytes_written=8192;s.bytes_total=8192;
    assert(lcd_progress(s)==100);s.phase=Phase::VERIFYING;assert(lcd_progress(s)==-1);
    s.phase=Phase::VERIFIED;
    assert(!std::strcmp(lcd_operational_label(s,false,false,false),"VERIFICATO"));
    assert(!std::strcmp(lcd_operational_label(s,false,false,true),"CONTROLLA WEB"));
    s.phase=Phase::REBOOT_SELECTED;
    assert(!std::strcmp(lcd_operational_label(s,false,false,false),"RIAVVIO"));
    s.phase=Phase::PENDING_VERIFY;
    assert(!std::strcmp(lcd_operational_label(s,false,false,false),"CONTROLLO"));
    assert(!std::strcmp(lcd_operational_label(s,true,false,false),"CONVALIDA DA WEB"));
    s.phase=Phase::CONFIRMED;
    assert(!std::strcmp(lcd_operational_label(s,false,true,false),"ATTESA MEMORIA"));
    assert(panel_text_width(std::strlen("ATTESA MEMORIA"),2,1)<=150);
    assert(panel_text_width(std::strlen("CONTROLLA WEB"),2,1)<=150);
    assert(panel_text_width(std::strlen("VEDI INTERFACCIA"),1,1)<=150);
}
int main(){failures();lcd_layout();static_assert(std::is_trivially_copyable<Snapshot>::value,"bounded POD snapshot");manual();pull_cancel();boot();routes_and_guard();std::cout<<"PASS OTA monitor policy: manual, pull/cancel, boot, routes, guard correlation\n";}
