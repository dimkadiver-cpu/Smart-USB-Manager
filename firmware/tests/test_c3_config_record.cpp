#include "c3_config_record.hpp"
#include <cassert>
#include <iostream>
using namespace smartusb;
using namespace smartusb::c3;
int main(){
    FactoryRecord f,g;
    uint8_t entropy[ap_random_bytes]{};
    assert(!factory_from_random(entropy,f));
    for(size_t i=0;i<sizeof(entropy);++i)entropy[i]=static_cast<uint8_t>(i+1);
    assert(factory_from_random(entropy,f));
    assert(std::strlen(f.ap_password)==ap_password_chars&&!f.admin_configured);
    assert(std::strcmp(f.ap_password,"67305985")==0);
    uint8_t buf[factory_size]{};
    assert(encode_factory(f,buf)&&decode_factory(buf,sizeof(buf),g));
    assert(std::strcmp(f.ap_password,g.ap_password)==0);
    assert(!decode_factory(buf,sizeof(buf)-1,g)&&!g.ap_password[0]);
    buf[3]=2;assert(!decode_factory(buf,sizeof(buf),g));buf[3]=1;
    buf[5+ap_password_chars+1]=1;assert(!decode_factory(buf,sizeof(buf),g));
    f.admin_configured=true;assert(!encode_factory(f,buf));
    f.salt[0]=1;f.digest[0]=2;assert(encode_factory(f,buf)&&decode_factory(buf,sizeof(buf),g));
    assert(g.admin_configured&&g.salt[0]==1&&g.digest[0]==2);
    buf[4]=0;assert(!decode_factory(buf,sizeof(buf),g));
    uint8_t mac[6]={2,1,2,3,4,5};char name[22]{};
    assert(ap_ssid(mac,name)&&std::strcmp(name,"SmartUSB-030405")==0);
    mac[0]=1;assert(!ap_ssid(mac,name)&&!name[0]);
    // Old persisted credentials remain valid; no schema bump or reset.
    std::strcpy(f.ap_password,"0102030405060708090a0b0c");
    assert(encode_factory(f,buf)&&decode_factory(buf,sizeof(buf),g));
    assert(std::strcmp(f.ap_password,g.ap_password)==0);
    for(unsigned b=0;b<256;++b){
        std::memset(entropy,b,sizeof(entropy));entropy[0]=1;
        if(!factory_from_random(entropy,g))continue; // rejected upper tail
        assert(numeric_setup_password(g.ap_password));
        assert(std::strlen(g.ap_password)==8);
        for(char ch:g.ap_password){if(!ch)break;assert(std::strchr(ap_alphabet,ch));}
    }
    std::memset(entropy,0xff,sizeof(entropy));assert(!factory_from_random(entropy,g));
    std::memset(entropy,0,sizeof(entropy));entropy[0]=1;
    assert(factory_from_random(entropy,g)&&std::strcmp(g.ap_password,"00000001")==0);
    StaProfile p,q;
    std::strcpy(p.ssid,"TestLab");std::strcpy(p.password,"test-only-123");
    std::strcpy(p.hostname,"smartusb-01");
    uint8_t net[sta_size]{};
    assert(encode_network(p,net)&&decode_network(net,sizeof(net),q));
    assert(std::strcmp(q.ssid,p.ssid)==0&&std::strcmp(q.password,p.password)==0);
    assert(encode_sta(p,net)&&!decode_network(net,sizeof(net),q));
    assert(encode_network(p,net));net[4+8]=1;
    assert(!decode_network(net,sizeof(net),q)&&!q.password[0]);
    std::cout<<"c3 config record PASS\n";
}
