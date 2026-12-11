#include "interlock_record.hpp"
#include <cassert>
#include <cstdio>
#include <initializer_list>
using namespace smartusb;
int main(){
    assert(InterlockRecord::decode(InterlockRecord::hold)==BootInterlock::HOLD);
    assert(InterlockRecord::decode(InterlockRecord::released)==BootInterlock::RELEASED);
    for(uint32_t v:{0u,0xffffffffu,0x534d0201u,0x534d0100u})
        assert(InterlockRecord::decode(v)==BootInterlock::INVALID);
    assert(InterlockRecord::valid_hold_readback(InterlockRecord::hold,InterlockRecord::hold));
    assert(!InterlockRecord::valid_hold_readback(InterlockRecord::hold,InterlockRecord::released));
    Maintenance boot(true,BootInterlock::HOLD,false);
    assert(boot.blocks_storage());
    std::puts("interlock record PASS");
}
