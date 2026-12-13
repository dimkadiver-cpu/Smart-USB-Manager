#include "c3_ntp_policy.hpp"
#include <cassert>
#include <string>
#include <cstdio>
using namespace smartusb::c3;
int main(){
    assert(valid_ntp_host("")&&valid_ntp_host("pool.ntp.org")&&valid_ntp_host("192.168.1.1")&&valid_ntp_host("ntp"));
    for(const char *s:{"https://ntp.test","ntp.test:123","ntp.test/path","a b","a..b",".a","a.","-a","a-","a.-b","a-.b","a\n","a\"","a_b","::1"})assert(!valid_ntp_host(s));
    assert(!valid_ntp_host(nullptr));
    assert(!valid_ntp_host(std::string(64,'a').c_str()));
    std::string full=std::string(63,'a')+"."+std::string(63,'b')+"."+std::string(63,'c')+"."+std::string(61,'d');
    assert(full.size()==253&&valid_ntp_host(full.c_str()));
    assert(!valid_ntp_host((full+"d").c_str()));
    std::puts("PASS NTP hostname/IPv4 configuration policy");
}
