#include "c3_storage_guard_nvs.hpp"
#include <cassert>
#include <cstdio>
using namespace smartusb::c3;
using G=StorageGuardNvs;
int main(){
    assert(G::read()==StorageGuard::ABSENT);
    assert(!G::begin()&&!G::finish());
    fake_guard::fail_commit=true;
    assert(!G::initialize()&&G::read()==StorageGuard::ABSENT);
    fake_guard::fail_commit=false;
    assert(G::initialize()&&G::read()==StorageGuard::CLEAN);
    assert(!G::initialize()&&!G::finish());
    fake_guard::fail_write=true;
    assert(!G::begin()&&G::read()==StorageGuard::CLEAN);
    fake_guard::fail_write=false;
    assert(G::begin()&&G::read()==StorageGuard::CONSULTING);
    assert(!G::initialize()&&!G::begin());
    fake_guard::fail_commit=true;
    assert(!G::finish()&&G::read()==StorageGuard::CONSULTING);
    fake_guard::fail_commit=false;
    fake_guard::fail_read=true;
    assert(G::read()==StorageGuard::INVALID&&!G::finish());
    fake_guard::fail_read=false;
    assert(G::finish()&&G::read()==StorageGuard::CLEAN);
    fake_guard::value=0;
    assert(G::read()==StorageGuard::INVALID&&!G::initialize()&&!G::begin()&&!G::finish());
    fake_guard::present=false;
    assert(!storage_boot_allowed(G::read()));
    std::puts("PASS C3 consultation NVS guard transitions and fault injection (mock only)");
}
