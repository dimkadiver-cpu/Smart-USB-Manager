#include "field_admin_policy.hpp"
#include <cassert>
#include <cstdio>
using smartusb::admin_ap_address;
using smartusb::admin_password;
int main() {
    const uint8_t ap[]={192,168,4,1}, sta[]={192,168,1,7}, zero[]={0,0,0,0};
    const uint8_t mapped[]={0,0,0,0,0,0,0,0,0,0,255,255,192,168,4,1};
    const uint8_t mapped_sta[]={0,0,0,0,0,0,0,0,0,0,255,255,192,168,1,7};
    const uint8_t native[]={0x20,1,0,0,0,0,0,0,0,0,0,0,192,168,4,1};
    assert(admin_ap_address(ap,4,ap));
    assert(admin_ap_address(mapped,16,ap));
    assert(!admin_ap_address(sta,4,ap));
    assert(!admin_ap_address(mapped_sta,16,ap));
    assert(!admin_ap_address(native,16,ap));
    assert(!admin_ap_address(mapped,15,ap));
    assert(!admin_ap_address(ap,3,ap));
    assert(!admin_ap_address(zero,4,zero));
    assert(!admin_ap_address(nullptr,4,ap));
    assert(admin_password("testonly",8,"testonly"));
    assert(!admin_password("testonlx",8,"testonly"));
    assert(!admin_password("testonl",7,"testonly"));
    assert(!admin_password("testonlyx",9,"testonly"));
    assert(!admin_password("short",5,"short"));
    assert(!admin_password(nullptr,8,"testonly"));
    assert(!admin_password("testonly",64,"testonly"));
    std::puts("admin policy PASS");
}
