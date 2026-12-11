#pragma once
#include <cstdint>
namespace smartusb::c3 {
// IPv4 values in host byte order. Do not infer ingress from Host or Origin.
struct Subnet { uint32_t ip=0,mask=0; };
constexpr Subnet setup_subnet{0xc0a80401u,0xffffff00u};
inline bool valid_mask(uint32_t mask){
    const uint32_t inv=~mask;
    return mask&&inv>=3&&(inv&(inv+1u))==0;
}
inline bool host_on(Subnet n,uint32_t ip){
    if(!valid_mask(n.mask)||!ip||(ip>>24)==127||(ip>>24)>=224||(ip>>24)==0)return false;
    const uint32_t bits=ip&~n.mask;
    return (ip&n.mask)==(n.ip&n.mask)&&bits&&bits!=~n.mask;
}
inline bool overlaps(Subnet a,Subnet b){
    const uint32_t common=a.mask&b.mask;
    return (a.ip&common)==(b.ip&common);
}
inline bool sta_subnet_ok(Subnet n){
    return host_on(n,n.ip)&&!overlaps(n,setup_subnet);
}
enum class Link { NONE, AP, STA };
inline Link socket_link(uint32_t src,uint32_t dst,bool ap_on,bool sta_ready,Subnet sta){
    if(src==dst)return Link::NONE;
    // Refuse ambiguous AP/STA reachability, including overlapping masks.
    if(sta_ready&&!sta_subnet_ok(sta))return Link::NONE;
    if(ap_on&&dst==setup_subnet.ip&&host_on(setup_subnet,src))return Link::AP;
    if(sta_ready&&dst==sta.ip&&host_on(sta,src)&&!host_on(setup_subnet,src))return Link::STA;
    return Link::NONE;
}
constexpr uint64_t trial_ms=300000;
class NetworkTrial {
public:
    bool begin(uint64_t now,uint32_t epoch){
        if(active_||now>UINT64_MAX-trial_ms)return false;
        active_=true;deadline_=now+trial_ms;epoch_=epoch;return true;
    }
    bool active()const{return active_;}
    bool expired(uint64_t now)const{return active_&&now>=deadline_;}
    bool can_confirm(uint64_t now,uint32_t epoch,bool matching,Subnet sta,
                     bool admin_sta_socket)const{
        return active_&&!expired(now)&&epoch!=epoch_&&matching&&sta_subnet_ok(sta)&&admin_sta_socket;
    }
    uint64_t remaining(uint64_t now)const{return active_&&now<deadline_?deadline_-now:0;}
    void clear(){active_=false;deadline_=0;epoch_=0;}
private:
    bool active_=false;uint64_t deadline_=0;uint32_t epoch_=0;
};
}
