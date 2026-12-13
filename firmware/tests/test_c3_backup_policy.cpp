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
    assert(valid_civil_date("2024-02-29")&&valid_civil_date("2000-02-29"));
    assert(!valid_civil_date("1900-02-29")&&!valid_civil_date("2026-02-29"));
    assert(!valid_civil_date("2026-04-31")&&!valid_civil_date("0000-01-01"));
    assert(!valid_civil_date("2026-1-01")&&!valid_civil_date("2026-00-01"));
    ClosureDate accepted,manual;
    assert(resolve_closure_date("2026-12-31","2027-01-01",accepted));
    assert(accepted.source==ClosureDateSource::DEVICE&&valid_closure_date(accepted,"2026-12"));
    assert(!valid_closure_date(accepted,"2027-01"));
    assert(resolve_closure_date("","2027-01-01",manual)&&manual.source==ClosureDateSource::MANUAL);
    assert(valid_closure_date(manual,"2027-01")&&!same_closure_date(accepted,manual));
    assert(!resolve_closure_date(nullptr,nullptr,manual));
    assert(!resolve_closure_date("2026-02-30","2026-03-01",manual));
    BackupReceipt b{month_index("2026-12"),1797033600u},checked;
    assert(decode_receipt(encode_receipt(b),checked)&&checked.month==b.month&&checked.epoch==b.epoch);
    assert(decode_receipt(encode_receipt({month_index("9999-12"),UINT32_MAX}),checked)&&checked.epoch==UINT32_MAX);
    assert(!decode_receipt(0,checked)&&!decode_receipt(encode_receipt(b)|(uint64_t{1}<<49),checked));
    assert(!encode_receipt({-1,0}));
    std::puts("PASS C3 monthly eligibility, closure clock rule and durable receipt encoding");
}
