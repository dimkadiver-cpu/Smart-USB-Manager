#include "ownership.hpp"
#include <cassert>
#include <cstdio>
using smartusb::Owner;
using smartusb::Ownership;
static void boot(Ownership &s) {
    auto t = s.begin(Owner::USB_HOST);
    assert(t && s.owner() == Owner::NONE && s.busy());
    assert(s.complete(t, Owner::USB_HOST, true));
}
int main() {
    { Ownership s; assert(!s.begin_io()); assert(!s.begin(Owner::FIRMWARE, true)); boot(s); assert(!s.begin_io()); puts("PASS boot and acquisition deny FAT"); }
    { Ownership s; boot(s); assert(!s.begin(Owner::FIRMWARE)); assert(s.owner() == Owner::USB_HOST); puts("PASS explicit host release required"); }
    { Ownership s; boot(s); auto t = s.begin(Owner::FIRMWARE, true); assert(t && !s.begin_io() && !s.begin(Owner::USB_HOST)); assert(s.complete(t, Owner::FIRMWARE, true)); puts("PASS transition and conflict"); }
    { Ownership s; boot(s); auto t = s.begin(Owner::FIRMWARE, true); assert(!s.complete(t, Owner::FIRMWARE, false)); assert(s.failed() && !s.begin_io() && !s.begin(Owner::USB_HOST)); puts("PASS failed mount is sticky"); }
    { Ownership s; boot(s); auto t = s.begin(Owner::FIRMWARE, true); assert(!s.complete(t, Owner::USB_HOST, true)); assert(s.failed()); puts("PASS mismatched observation faults"); }
    { Ownership s; boot(s); auto t = s.begin(Owner::FIRMWARE, true); assert(!s.complete(t-1, Owner::FIRMWARE, true)); assert(s.owner() == Owner::NONE); assert(s.complete(t, Owner::FIRMWARE, true)); assert(!s.complete(t, Owner::USB_HOST, true)); puts("PASS late and duplicate completions ignored"); }
    { Ownership s; boot(s); auto t = s.begin(Owner::FIRMWARE, true); assert(s.complete(t, Owner::FIRMWARE, true)); assert(s.begin_io() && !s.begin_io() && !s.begin(Owner::USB_HOST)); s.end_io(); auto r = s.begin(Owner::USB_HOST); assert(r && !s.begin_io()); assert(s.complete(r, Owner::USB_HOST, true)); puts("PASS serialized I/O and return"); }
    { Ownership s; boot(s); auto t = s.begin(Owner::FIRMWARE, true); assert(s.complete(t, Owner::FIRMWARE, true)); auto r = s.begin(Owner::USB_HOST); assert(!s.complete(r, Owner::NONE, false)); assert(!s.complete(r, Owner::USB_HOST, true) && s.owner() == Owner::NONE); puts("PASS failed return cannot revive USB"); }
    { Ownership s; boot(s); auto t = s.begin(Owner::FIRMWARE, true); s.fault(); assert(!s.complete(t, Owner::FIRMWARE, true) && !s.begin_io()); puts("PASS unexpected fault blocks late events"); }
    { Ownership s; boot(s); assert(!s.begin_quiesce()); auto t=s.begin(Owner::FIRMWARE,true); assert(s.complete(t,Owner::FIRMWARE,true)); assert(s.begin_io()); assert(!s.begin_quiesce()); s.end_io(); auto q=s.begin_quiesce(); assert(q&&s.busy()&&s.owner()==Owner::NONE&&!s.begin_io()&&!s.begin(Owner::USB_HOST)); assert(!s.complete_quiesce(q-1,true)); assert(s.complete_quiesce(q,true)&&!s.busy()); assert(!s.complete_quiesce(q,true)); puts("PASS exclusive FAT quiesce to NONE"); }
    { Ownership s; boot(s); auto t=s.begin(Owner::FIRMWARE,true); assert(s.complete(t,Owner::FIRMWARE,true)); auto q=s.begin_quiesce(); assert(!s.complete_quiesce(q,false)&&s.failed()&&!s.begin(Owner::USB_HOST)); puts("PASS failed maintenance unmount stays faulted"); }
}
