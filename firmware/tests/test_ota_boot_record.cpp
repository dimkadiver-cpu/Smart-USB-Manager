#include "ota_boot_record.hpp"
#include <cassert>
#include <cstdio>
using namespace smartusb;
int main(){
    using D=BootDisposition;using N=NativeOtaState;using S=ExpectedState;
    ExpectedImage v;v.kind=ExpectedKind::UPDATE;v.slot=1;v.length=8192;v.sha256[0]=42;
    assert(v.valid());
    const auto bytes=encode_expected(v);ExpectedImage decoded;
    assert(decode_expected(bytes,decoded)&&decoded==v);
    auto bad=bytes;bad[3]=2;assert(!decode_expected(bad,decoded));
    bad=bytes;bad[6]=1;assert(!decode_expected(bad,decoded));
    bad=bytes;bad[5]=3;assert(!decode_expected(bad,decoded));
    bad=bytes;bad[8]=1;assert(!decode_expected(bad,decoded));
    bad=bytes;bad[12]=0;assert(!decode_expected(bad,decoded));
    bad=bytes;bad[4]=1;assert(!decode_expected(bad,decoded)); // Bootstrap must be A.
    BootObservation o{0,0,N::ABSENT,N::ABSENT,true,false,false};
    assert(reconcile_boot(S::ABSENT,v,o)==D::BOOTSTRAP_REQUIRED);
    o.running_state=N::PENDING_VERIFY;
    assert(reconcile_boot(S::ABSENT,v,o)==D::ERROR);
    o.running_state=N::VALID;
    assert(reconcile_boot(S::ABSENT,v,o)==D::READY);
    assert(reconcile_boot(S::INVALID,v,o)==D::ERROR);
    assert(reconcile_boot(S::VALID,v,o)==D::INTERRUPTED);
    o.selected=1;o.expected_state=N::NEW;o.expected_matches=true;
    assert(reconcile_boot(S::VALID,v,o)==D::REBOOT_SELECTED);
    o.expected_matches=false;assert(reconcile_boot(S::VALID,v,o)==D::ERROR);
    o.running=1;o.running_state=N::PENDING_VERIFY;o.expected_matches=true;
    assert(reconcile_boot(S::VALID,v,o)==D::ERROR);
    o.rollback_possible=true;assert(reconcile_boot(S::VALID,v,o)==D::PENDING_UPDATE);
    o.running_state=N::VALID;assert(reconcile_boot(S::VALID,v,o)==D::CONFIRMED);
    o.expected_matches=false;assert(reconcile_boot(S::VALID,v,o)==D::ERROR);
    o.running=0;o.selected=0;o.expected_state=N::ABORTED;
    assert(reconcile_boot(S::VALID,v,o)==D::ROLLED_BACK);
    o.expected_state=N::INVALID;assert(reconcile_boot(S::VALID,v,o)==D::ROLLED_BACK);
    v.kind=ExpectedKind::BOOTSTRAP;v.slot=0;
    o.running_state=N::PENDING_VERIFY;o.expected_matches=true;o.rollback_possible=false;
    assert(reconcile_boot(S::VALID,v,o)==D::PENDING_BOOTSTRAP);
    o.running_state=N::NEW;assert(reconcile_boot(S::VALID,v,o)==D::REBOOT_SELECTED);
    o.running_state=N::ABSENT;assert(reconcile_boot(S::VALID,v,o)==D::INTERRUPTED);
    o.running_contract=false;assert(reconcile_boot(S::VALID,v,o)==D::ERROR);
    std::puts("PASS OTA expected record and fail-closed boot reconciliation");
}
