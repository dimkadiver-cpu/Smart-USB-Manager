#pragma once
#include <cstdint>
namespace smartusb {
enum class NetworkAction { NONE, CONNECT, RESTORE_AP, DISABLE_AP };
struct NetworkFacts {
    bool configured=false, sta_ready=false, ap_active=false, busy=false;
    bool recovery_available=false, admin_ready=false, proof=false, ap_clients=true;
    bool setup=false, auto_off=false;
};
// The HTTPS adapter supplies authenticated request and observed socket facts.
// No client-provided "reachable" flag can authorize persistence.
inline bool sta_commit_allowed(bool authenticated,bool sta_socket,bool trial,
        bool matching,bool current_ip,uint64_t now,uint64_t deadline){
    return authenticated&&sta_socket&&trial&&matching&&current_ip&&now<deadline;
}
class NetworkPolicy {
public:
    void reset(uint64_t now){next_=now;delay_=1000;stable_=false;}
    NetworkAction tick(const NetworkFacts &f,uint64_t now){
        if(!f.sta_ready){stable_=false;}
        else if(!stable_){stable_=true;since_=now;delay_=1000;next_=now;}
        if(f.busy)return NetworkAction::NONE;
        if(!f.ap_active&&(!f.sta_ready||f.setup))return NetworkAction::RESTORE_AP;
        if(f.configured&&!f.sta_ready&&now>=next_){
            next_=now+delay_;delay_=delay_>=15000?30000:delay_*2;
            return NetworkAction::CONNECT;
        }
        // Never disable recovery without confirmed reachability of THIS STA
        // session, protected admin/recovery and no associated AP clients.
        if(f.sta_ready&&stable_&&now>=since_&&now-since_>=30000&&f.ap_active&&
           f.auto_off&&f.proof&&f.admin_ready&&f.recovery_available&&!f.ap_clients&&!f.setup)
            return NetworkAction::DISABLE_AP;
        return NetworkAction::NONE;
    }
private:
    uint64_t next_=0,since_=0;
    uint32_t delay_=1000;
    bool stable_=false;
};
}
