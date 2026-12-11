#include "ota_upload_policy.hpp"
#include "runtime_profile.hpp"
#include <cstring>
#include <cassert>
#include <cstdio>
#include <limits>
using namespace smartusb;
int main(){
    static_assert(!valid_ota_size(0)&&!valid_ota_size(4096)&&valid_ota_size(8192));
    static_assert(valid_ota_size(ota_slot_bytes)&&!valid_ota_size(ota_slot_bytes+4096));
    static_assert(!valid_ota_size(8193));
    assert(!valid_ota_size(std::numeric_limits<size_t>::max()));
    assert(ota_version_contract("ota-l1-c1-ab01234",18));
    assert(!ota_version_contract("ota-l2-c1-ab01234",18));
    assert(!ota_version_contract("ota-l1-c1-ab0123z",18));
    assert(!ota_version_contract("ota-l1-c1-ab01234",16)); // missing terminator
    UploadBudget b;
    assert(!b.begin(10,0)&&b.begin(8192,0)&&!b.begin(8192,0));
    assert(!b.complete(0)&&!b.accepts(4097,0)&&!b.accepts(0,0));
    assert(b.record(4096,100)&&b.received()==4096);
    assert(b.record(4095,200)&&!b.complete(200)&&!b.accepts(2,200));
    assert(b.record(1,201)&&b.complete(201)&&!b.accepts(1,202));
    b.reset();assert(!b.active()&&!b.complete(202));
    assert(b.begin(8192,1000)&&!b.alive(999)&&!b.alive(11000));
    assert(!b.record(1,11000)&&!b.active());
    assert(b.begin(ota_slot_bytes,0));
    for(uint64_t now=9000;now<ota_total_ms;now+=9000)assert(b.record(1,now));
    assert(!b.alive(ota_total_ms));b.reset();
    assert(b.begin(8192,std::numeric_limits<uint64_t>::max()-10));
    assert(!b.alive(0));b.reset();
    assert(b.begin(8192,0)&&b.record(4096,1)&&!b.complete(1));
    assert(ota_version_contract_for("ota-l1-c2-ab01234",18,true));
    assert(!ota_version_contract_for("ota-l1-c1-ab01234",18,true));
    assert(!ota_version_contract_for("ota-l1-c2-ab01234",18,false));
    assert(ota_version_c3_foundation("ota-l1-c3f-ab01234",19));
    assert(!ota_version_c3_foundation("ota-l1-c3-ab01234",18));
    assert(!ota_version_c3_foundation("ota-l1-c2-ab01234",18));
    assert(!ota_version_contract_for("ota-l1-c3f-ab01234",19,true));
    assert(ota_version_c3_integrated("ota-l1-c3-ab01234",18));
    assert(!ota_version_c3_integrated("ota-l1-c3f-ab01234",19));
    assert(!ota_version_c3_integrated("ota-l1-c2-ab01234",18));
    assert(!ota_version_c3_integrated("ota-l1-c1-ab01234",18));
    assert(!std::strcmp(maintenance_namespace_for(false),"maintenance"));
    assert(!std::strcmp(maintenance_namespace_for(true),"c3_maintenance"));
    assert(std::strcmp(maintenance_namespace_for(true),maintenance_namespace_for(false)));
    std::puts("PASS OTA upload bounds, exact bytes, timeouts and signed version contract");
}
