#include "c3_admin_password.hpp"
#include <cassert>
#include <cstdio>
using namespace smartusb::c3;
int main(){
    FactoryRecord f;uint8_t random[ap_random_bytes]={1};
    assert(factory_from_random(random,f));
    const char password[]="fixture password";
    uint8_t salt[admin_salt_bytes]={1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};
    assert(!verify_admin(f,password,sizeof(password)-1));
    assert(!set_admin_digest(f,"short",5,salt));
    assert(!valid_admin_password("1234567",7));
    assert(valid_admin_password("12345678",8));
    assert(set_admin_digest(f,password,sizeof(password)-1,salt));
    assert(verify_admin(f,password,sizeof(password)-1));
    assert(!verify_admin(f,"fixture passwore",16));
    assert(!set_admin_digest(f,password,sizeof(password)-1,salt));
    for(auto b:f.digest)std::printf("%02x",static_cast<unsigned>(b));
    std::puts("");
    uint8_t fast[admin_digest_bytes]{};
    assert(derive_admin_fast(password,sizeof(password)-1,salt,fast));
    assert(verify_admin_fast(f,fast,password,sizeof(password)-1));
    assert(!verify_admin_fast(f,fast,"fixture passwore",16));
    assert(!verify_admin_fast(f,fast,"short",5));
    for(auto b:fast)std::printf("%02x",static_cast<unsigned>(b));
    std::puts("");
    salt[0]=99;
    assert(set_admin_digest(f,"new password 123",16,salt));
    assert(!verify_admin(f,password,sizeof(password)-1));
    assert(verify_admin(f,"new password 123",16));
    salt[0]=100;
    assert(set_admin_digest(f,"test1234",8,salt));
    assert(verify_admin(f,"test1234",8));
}
