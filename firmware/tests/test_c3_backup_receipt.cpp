#include "c3_backup_receipt_nvs.hpp"
#include <cassert>
#include <cstdio>
using namespace smartusb::c3;
int main(){
    fake_nvs::reset();BackupReceipt r;
    assert(ReceiptNvs::read(r)==ReceiptState::ABSENT);
    const BackupReceipt first{month_index("2026-11"),0};
    assert(ReceiptNvs::save(first));
    assert(ReceiptNvs::read(r)==ReceiptState::VALID&&r.month==first.month&&!r.epoch);
    fake_nvs::fail_commit=true;
    assert(!ReceiptNvs::save({month_index("2026-12"),123}));
    assert(!ReceiptNvs::invalidate());
    assert(ReceiptNvs::read(r)==ReceiptState::VALID&&r.month==first.month);
    fake_nvs::fail_commit=false;
    assert(ReceiptNvs::invalidate()&&ReceiptNvs::read(r)==ReceiptState::ABSENT);
    assert(ReceiptNvs::save({month_index("2026-12"),123}));
    fake_nvs::fail_read=true;
    assert(ReceiptNvs::read(r)==ReceiptState::INVALID&&!r.epoch);
    fake_nvs::fail_read=false;
    fake_nvs::values["backup_last_v1"].resize(2);
    assert(ReceiptNvs::read(r)==ReceiptState::INVALID);
    assert(ReceiptNvs::invalidate()&&ReceiptNvs::read(r)==ReceiptState::ABSENT);
    std::puts("PASS C3 verified backup receipt persistence, invalidation and fault injection (mock)");
}
