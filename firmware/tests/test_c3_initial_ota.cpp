#include "c3_initial_ota.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
using namespace smartusb::c3;
int main(){
    uint8_t first[32],second[32];
    memset(first,0xff,sizeof(first));memset(second,0xff,sizeof(second));
    assert(initial_ota_layout(first,second,true,false,0));
    assert(!initial_ota_layout(first,second,false,true,0));
    first[0]=1;first[1]=first[2]=first[3]=0;
    first[24]=2;first[25]=first[26]=first[27]=0;
    // The adapter uses the ESP-ROM CRC implementation; this fixture
    // exercises equality and rejection independent of its chosen value.
    first[28]=0x12;first[29]=0x34;first[30]=0x56;first[31]=0x78;
    assert(initial_ota_layout(first,second,false,true,0x78563412));
    assert(!initial_ota_layout(first,second,true,false,0x78563412));
    assert(!initial_ota_layout(first,second,false,true,0x78563413));
    first[24]=1;assert(!initial_ota_layout(first,second,false,true,0x78563412));first[24]=2;
    first[0]=3;assert(!initial_ota_layout(first,second,false,true,0x78563412));first[0]=1;
    first[4]=0;assert(!initial_ota_layout(first,second,false,true,0x78563412));first[4]=0xff;
    second[0]=2;assert(!initial_ota_layout(first,second,false,true,0x78563412));
    std::puts("PASS C3 first boot accepts only erased or native bootloader-seeded slot A metadata");
}
