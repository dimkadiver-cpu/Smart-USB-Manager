#include "network_policy.hpp"
#include <cassert>
#include <cstdio>
using namespace smartusb;
int main(){
    NetworkPolicy p;NetworkFacts f;f.ap_active=true;
    assert(p.tick(f,0)==NetworkAction::NONE);
    f.configured=true;
    assert(p.tick(f,0)==NetworkAction::CONNECT);
    assert(p.tick(f,999)==NetworkAction::NONE);
    assert(p.tick(f,1000)==NetworkAction::CONNECT);
    assert(p.tick(f,2999)==NetworkAction::NONE);
    assert(p.tick(f,3000)==NetworkAction::CONNECT);
    f.sta_ready=true;f.auto_off=true;f.ap_clients=false;
    assert(p.tick(f,4000)==NetworkAction::NONE);
    assert(p.tick(f,34000)==NetworkAction::NONE); // no proof or admin
    f.proof=true;f.admin_ready=true;f.recovery_available=true;
    f.busy=true;assert(p.tick(f,35000)==NetworkAction::NONE);
    f.busy=false;f.ap_clients=true;assert(p.tick(f,36000)==NetworkAction::NONE);
    f.ap_clients=false;f.setup=true;assert(p.tick(f,37000)==NetworkAction::NONE);
    f.setup=false;assert(p.tick(f,38000)==NetworkAction::DISABLE_AP);
    f.ap_active=false;f.sta_ready=false;assert(p.tick(f,39000)==NetworkAction::RESTORE_AP);
    f.ap_active=true;f.sta_ready=true;f.proof=false;assert(p.tick(f,40000)==NetworkAction::NONE);
    assert(p.tick(f,100000)==NetworkAction::NONE);
    p.reset(110000);f.sta_ready=false;
    assert(p.tick(f,110000)==NetworkAction::CONNECT);
    assert(sta_commit_allowed(true,true,true,true,true,99,100));
    assert(!sta_commit_allowed(true,true,true,true,true,100,100));
    assert(!sta_commit_allowed(true,false,true,true,true,99,100));
    assert(!sta_commit_allowed(false,true,true,true,true,99,100));
    assert(!sta_commit_allowed(true,true,true,false,true,99,100));
    assert(!sta_commit_allowed(true,true,true,true,false,99,100));
    assert(!sta_commit_allowed(true,true,false,true,true,99,100));
    std::puts("network policy PASS");
}
