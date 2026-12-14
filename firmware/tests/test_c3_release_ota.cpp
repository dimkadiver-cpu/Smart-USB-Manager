#include "c3_release_ota_policy.hpp"
#include <cassert>
#include <string>
#include <cstdio>
using namespace smartusb::c3::release_ota;
int main(){
    std::string hash(64,'a');
    std::string data="SMARTUSB-OTA-C3-PC-1\nversion=ota-l1-c3-0123456789ab\nbytes=8192\nsha256="+hash+"\n";
    Manifest m;
    const std::string observed="SMARTUSB-OTA-C3-PC-1\nversion=ota-l1-c3-2cbc9798160b\nbytes=1511424\nsha256=06f2b8d03b219d88de0a4576d65ee837c98317b0ed74149b967d2e645186c45b\n";
    assert(observed.size()==138);
    assert(parse(observed.data(),observed.size(),m)&&m.bytes==1511424);
    assert(std::string(m.version)=="ota-l1-c3-2cbc9798160b");
    assert(parse(data.data(),data.size(),m)&&m.bytes==8192);
    char url[256]{};
    assert(asset_url(m,true,url,sizeof(url))&&std::string(url)=="https://github.com/dimkadiver-cpu/Smart-USB-Manager/releases/download/c3-0123456789ab/smart_usb_manager.bin");
    assert(allowed_url(url)&&allowed_url(latest_url));
    assert(allowed_url("https://release-assets.githubusercontent.com/abc?sig=foo"));
    assert(!allowed_url("http://github.com/dimkadiver-cpu/Smart-USB-Manager/releases/latest/download/smartusb-ota.txt"));
    assert(!allowed_url("https://github.com.evil.test/dimkadiver-cpu/Smart-USB-Manager/releases/"));
    assert(!allowed_url("https://github.com/other/repo/releases/"));
    assert(!allowed_url("https://release-assets.githubusercontent.com@evil.test/a"));
    assert(!allowed_url("https://release-assets.githubusercontent.com/a\\foo"));
    assert(!allowed_url("https://release-assets.githubusercontent.com/a#foo"));
    assert(!allowed_url("https://release-assets.githubusercontent.com:443/a"));
    uint8_t digest[32];std::memset(digest,0xaa,sizeof(digest));
    assert(digest_matches(m,digest));digest[0]=0xab;assert(!digest_matches(m,digest));
    auto other=m;other.bytes=12288;assert(!same(m,other)&&same(m,m));
    auto bad=data+"url=https://evil.test\n";assert(!parse(bad.data(),bad.size(),other));
    bad=data;bad.replace(bad.find("8192"),4,"9999999999999");assert(!parse(bad.data(),bad.size(),other));
    bad=data;bad.replace(bad.find("8192"),4,"8193");assert(!parse(bad.data(),bad.size(),other));
    bad=data;bad[bad.find("0123456789ab")]='G';assert(!parse(bad.data(),bad.size(),other));
    bad=data;bad[bad.find(hash)]='\0';assert(!parse(bad.data(),bad.size(),other));
    assert(!parse(data.data(),data.size()-1,other));
    std::puts("PASS fixed GitHub release manifest, exact size/digest, HTTPS redirect policy");
}
