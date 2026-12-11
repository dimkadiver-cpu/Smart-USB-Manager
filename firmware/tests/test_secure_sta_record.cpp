#include "secure_sta_record.hpp"
#include <cassert>
#include <cstdio>
using namespace smartusb;
int main(){
    StaProfile p;
    std::strcpy(p.ssid,"fixture-network");std::strcpy(p.password,"synthetic-only");std::strcpy(p.hostname,"smartusb-test");
    uint8_t encoded[STA_RECORD_SIZE]{};
    assert(encode_sta(p,encoded));
    StaProfile decoded;
    assert(decode_sta(encoded,sizeof(encoded),decoded));
    assert(!std::strcmp(p.ssid,decoded.ssid)&&!std::strcmp(p.password,decoded.password)&&!std::strcmp(p.hostname,decoded.hostname));
    assert(!decode_sta(encoded,sizeof(encoded)-1,decoded)&&decoded.password[0]==0);
    encoded[3]=2;assert(!decode_sta(encoded,sizeof(encoded),decoded));
    assert(encode_sta(p,encoded));std::memset(encoded+37,'X',64);
    assert(!decode_sta(encoded,sizeof(encoded),decoded)&&decoded.password[0]==0);
    std::strcpy(p.hostname,"-invalid");assert(!encode_sta(p,encoded));
    for(auto b:encoded)assert(b==0);
    std::strcpy(p.hostname,"valid");std::strcpy(p.password,"short");assert(!encode_sta(p,encoded));
    std::memset(p.ssid,'A',32);p.ssid[32]=0;std::memset(p.password,'B',63);p.password[63]=0;
    std::memset(p.hostname,'c',31);p.hostname[31]=0;assert(encode_sta(p,encoded));assert(decode_sta(encoded,sizeof(encoded),decoded));
    wipe_secret(&decoded,sizeof(decoded));assert(decoded.password[0]==0);
    std::puts("secure STA record PASS (synthetic only)");
}
