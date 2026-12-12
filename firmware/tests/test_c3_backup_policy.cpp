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
    std::puts("PASS C3 monthly eligibility and durable schedule record");
}
