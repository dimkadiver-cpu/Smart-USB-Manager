#include "c3_network_policy.hpp"
#include <cassert>
#include <cstdio>
using namespace smartusb::c3;
int main(){
    const Subnet lab{0x0a140502u,0xffffff00u};
    assert(sta_subnet_ok(lab));
    assert(!sta_subnet_ok({0xc0a80410u,0xffffff00u}));
    assert(!sta_subnet_ok({0xc0a80510u,0xfffffe00u}));
    assert(!sta_subnet_ok({0x0a140502u,0xff00ff00u}));
    assert(!sta_subnet_ok({0x0a1405ffu,0xffffff00u}));
    assert(socket_link(0xc0a80402u,setup_subnet.ip,true,true,lab)==Link::AP);
    assert(socket_link(0x0a140503u,lab.ip,false,true,lab)==Link::STA);
    assert(socket_link(0x0a140503u,setup_subnet.ip,true,true,lab)==Link::NONE);
    assert(socket_link(0xc0a80402u,lab.ip,true,true,lab)==Link::NONE);
    assert(socket_link(0x0a140603u,lab.ip,false,true,lab)==Link::NONE);
    assert(socket_link(0xc0a80402u,setup_subnet.ip,true,true,{0xc0a80410u,0xffffff00u})==Link::NONE);
    NetworkTrial trial;
    assert(trial.begin(1000,10)&&!trial.begin(1001,11));
    assert(!trial.can_confirm(1001,10,true,lab,true));
    assert(!trial.can_confirm(1001,11,false,lab,true));
    assert(!trial.can_confirm(1001,11,true,lab,false));
    assert(trial.can_confirm(300999,11,true,lab,true));
    assert(trial.remaining(300999)==1&&trial.expired(301000));
    assert(!trial.can_confirm(301000,11,true,lab,true));
    trial.clear();assert(!trial.active()&&trial.begin(0,0));
    std::puts("PASS C3 STA proof, overlap and trial deadline");
}
