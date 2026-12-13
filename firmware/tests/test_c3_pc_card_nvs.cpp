#include "c3_pc_card_nvs.hpp"
#include <cassert>
#include <cstdio>
using namespace smartusb::c3;
int main(){
    fake_nvs::reset();
    PcCardRecord q; q.state=PcCardState::QUALIFIED;
    std::memcpy(q.image.data(),"ota-l1-c3-a3c5acbc8776",22);
    q.cid.fields={3,0x5344,1,1234567,0x125};
    q.cid.name={'S','D','T','E','S','T',0,0};
    PcCardRecord r;assert(PcCardNvs::read(r)==PcRecordLoad::ABSENT);
    assert(PcCardNvs::revoke()&&fake_nvs::writes==0);
    assert(PcCardNvs::save(q)&&PcCardNvs::read(r)==PcRecordLoad::VALID);
    assert(r.matches(PcCardState::QUALIFIED,q.image,q.cid));
    auto other=q.cid;other.fields[3]++;
    auto newer=q.image;newer[12]='f';
    assert(!r.matches(PcCardState::QUALIFIED,q.image,other));
    assert(!r.matches(PcCardState::QUALIFIED,newer,q.cid));
    assert(!r.matches(PcCardState::CONSULTING,q.image,q.cid));
    assert(pc_manual_recovery_identity_allowed(PcRecordLoad::VALID,q,q.image,q.cid,true));
    assert(!pc_manual_recovery_identity_allowed(PcRecordLoad::VALID,q,q.image,other,true));
    assert(!pc_manual_recovery_identity_allowed(PcRecordLoad::VALID,q,newer,q.cid,true));
    assert(!pc_manual_recovery_identity_allowed(PcRecordLoad::VALID,q,q.image,q.cid,false));
    assert(!pc_manual_recovery_identity_allowed(PcRecordLoad::INVALID,q,q.image,q.cid,true));
    assert(pc_manual_recovery_identity_allowed(PcRecordLoad::ABSENT,{},q.image,q.cid,false));
    auto writes=fake_nvs::writes;assert(PcCardNvs::save(q)&&fake_nvs::writes==writes);
    auto active=q;active.state=PcCardState::CONSULTING;
    assert(pc_manual_recovery_identity_allowed(PcRecordLoad::VALID,active,q.image,q.cid,true));
    assert(!pc_manual_recovery_identity_allowed(PcRecordLoad::VALID,active,q.image,other,true));
    fake_nvs::fail_commit=true;assert(!PcCardNvs::save(active));
    fake_nvs::fail_commit=false;assert(PcCardNvs::read(r)==PcRecordLoad::VALID&&r.state==PcCardState::QUALIFIED);
    fake_nvs::fail_write=true;assert(!PcCardNvs::save(active));
    fake_nvs::fail_write=false;assert(PcCardNvs::save(active));
    assert(PcCardNvs::read(r)==PcRecordLoad::VALID&&r.matches(PcCardState::CONSULTING,q.image,q.cid));
    auto unmounted=q;unmounted.state=PcCardState::UNMOUNTED;
    fake_nvs::fail_commit=true;assert(!PcCardNvs::save(unmounted));
    fake_nvs::fail_commit=false;
    assert(PcCardNvs::read(r)==PcRecordLoad::VALID&&r.state==PcCardState::CONSULTING);
    assert(PcCardNvs::save(unmounted));
    assert(PcCardNvs::read(r)==PcRecordLoad::VALID&&r.matches(PcCardState::UNMOUNTED,q.image,q.cid));
    assert(!r.matches(PcCardState::UNMOUNTED,q.image,other));
    assert(!r.matches(PcCardState::UNMOUNTED,newer,q.cid));
    assert(pc_manual_recovery_identity_allowed(PcRecordLoad::VALID,r,q.image,q.cid,true));
    fake_nvs::fail_read=true;assert(PcCardNvs::read(r)==PcRecordLoad::INVALID);
    assert(!PcCardNvs::save(q));fake_nvs::fail_read=false;
    assert(PcCardNvs::save(q));
    assert(PcCardNvs::revoke()&&PcCardNvs::read(r)==PcRecordLoad::VALID&&r.state==PcCardState::REVOKED);
    assert(!r.matches(PcCardState::QUALIFIED,q.image,q.cid));
    assert(PcCardNvs::save(q));
    fake_nvs::values["pc_card_v1"][5]=1;
    assert(PcCardNvs::read(r)==PcRecordLoad::INVALID);
    assert(PcCardNvs::revoke()&&PcCardNvs::read(r)==PcRecordLoad::VALID&&r.state==PcCardState::REVOKED);
    auto malformed=q;malformed.cid={};assert(!PcCardNvs::save(malformed));
    fake_nvs::fail_open=true;assert(!PcCardNvs::save(q)&&PcCardNvs::read(r)==PcRecordLoad::INVALID);
    std::puts("PASS C3 PC card canonical record, identity, persistence and NVS mock failures");
}
