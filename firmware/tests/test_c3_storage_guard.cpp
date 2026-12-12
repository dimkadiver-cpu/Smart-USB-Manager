#include "c3_storage_guard.hpp"
#include <cassert>
#include <cstdio>
using namespace smartusb::c3;
int main(){
    assert(!storage_boot_allowed(StorageGuard::ABSENT));
    assert(storage_boot_allowed(decode_storage_guard(storage_clean)));
    assert(!storage_boot_allowed(decode_storage_guard(storage_consulting)));
    assert(!storage_boot_allowed(decode_storage_guard(0)));
    assert(!storage_boot_allowed(decode_storage_guard(0xffffffffu)));
    std::puts("PASS C3 durable consultation guard model");
}
