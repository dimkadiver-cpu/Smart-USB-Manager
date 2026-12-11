#include "c3_config_store.hpp"
#include <cassert>
#include <iostream>
using namespace smartusb;
using namespace smartusb::c3;
int main(){
    fake_nvs::reset();ConfigStore s;FactoryRecord f,g;
    StaProfile net,previous;
    std::strcpy(net.ssid,"Lab");std::strcpy(net.password,"fixture-pass");std::strcpy(net.hostname,"smartusb-test");
    uint8_t entropy[ap_random_bytes]={1,2,3,4,5,6,7,8,9,10,11,12};
    assert(factory_from_random(entropy,f));
    assert(s.factory(g)==LoadState::ABSENT);
    assert(!s.save_network(net,true));
    fake_nvs::fail_commit=true;
    assert(!s.initialize_factory(f)&&s.factory(g)==LoadState::ABSENT);
    fake_nvs::fail_commit=false;
    assert(s.initialize_factory(f)&&s.factory(g)==LoadState::VALID);
    assert(!s.initialize_factory(f));
    f.admin_configured=true;f.salt[0]=1;f.digest[0]=2;
    assert(!s.configure_admin(f,false));
    assert(s.configure_admin(f,true));
    assert(!s.configure_admin(f,true));
    assert(!s.save_network(net,false));
    assert(s.save_network(net,true));
    ConfigStore reboot;
    assert(reboot.factory(g)==LoadState::VALID&&g.admin_configured);
    assert(reboot.network(previous)==LoadState::VALID);
    assert(std::strcmp(previous.ssid,"Lab")==0);
    std::strcpy(net.ssid,"NewLab");fake_nvs::fail_commit=true;
    assert(!reboot.save_network(net,true));
    assert(reboot.network(previous)==LoadState::VALID&&std::strcmp(previous.ssid,"Lab")==0);
    fake_nvs::fail_commit=false;fake_nvs::fail_read=true;
    assert(reboot.factory(g)==LoadState::INVALID&&!g.ap_password[0]);
    assert(!reboot.save_network(net,true));
    fake_nvs::fail_read=false;
    fake_nvs::values["factory_v1"][3]=2;
    const unsigned writes=fake_nvs::writes;
    assert(reboot.factory(g)==LoadState::INVALID);
    assert(!reboot.initialize_factory(f)&&!reboot.save_network(net,true));
    assert(fake_nvs::writes==writes);
    fake_nvs::values.erase("factory_v1");
    assert(reboot.factory(g)==LoadState::ABSENT);
    f.admin_configured=false;f.salt[0]=0;f.digest[0]=0;
    assert(!reboot.initialize_factory(f)); // orphan network cannot auto-reset
    std::cout<<"c3 store PASS (mock NVS, not power-loss hardware evidence)\n";
}
