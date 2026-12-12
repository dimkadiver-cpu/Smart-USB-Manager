#include "c3_backup_policy.hpp"
#include <cassert>
#include <cstdio>
using namespace smartusb::c3;
int main(){
    BackupSchedule s{true,5},v{};
    assert(decode_schedule(encode_schedule(s),v)&&v.enabled&&v.day==5);
    assert(!decode_schedule(0,v)&&!decode_schedule(0x43334200u,v));
    assert(!backup_due("2026-12","2027-01",4,s));
    assert(backup_due("2026-12","2027-01",5,s));
    assert(backup_due("2026-11","2027-01",1,s));
    assert(!backup_due("2027-01","2027-01",31,s));
    assert(!backup_due("2027-02","2027-01",31,s));
    assert(!backup_due("2026-13","2027-01",31,s));
    assert(!backup_due("2026-12","2027-01",5,{false,5}));
    assert(closure_month_allowed("2026-12","2026-12",false,false));
    assert(!closure_month_allowed("2026-12","",false,false));
    assert(!closure_month_allowed("2026-11","2026-12",false,false));
    assert(closure_month_allowed("2026-11","2026-12",true,false));
    assert(closure_month_allowed("2026-11","",false,true));
    assert(!closure_month_allowed("2026-13","",true,true));
    BackupReceipt b{month_index("2026-12"),1797033600u},checked;
    assert(decode_receipt(encode_receipt(b),checked)&&checked.month==b.month&&checked.epoch==b.epoch);
    assert(decode_receipt(encode_receipt({month_index("9999-12"),UINT32_MAX}),checked)&&checked.epoch==UINT32_MAX);
    assert(!decode_receipt(0,checked)&&!decode_receipt(encode_receipt(b)|(uint64_t{1}<<49),checked));
    assert(!encode_receipt({-1,0}));
    std::puts("PASS C3 monthly eligibility, closure clock rule and durable receipt encoding");
}
