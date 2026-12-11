#include "admin_session.hpp"
#include <cassert>
#include <cstdio>
using namespace smartusb;
int main(){
    char s[65]{},c[65]{},wrong[65]{};
    std::memset(s,'a',64);std::memset(c,'b',64);std::memset(wrong,'c',64);
    AdminSession a;
    assert(!a.authorized(s,64,0));
    assert(!a.issue(s,s,0));
    assert(a.issue(s,c,100));
    assert(a.authorized(s,64,100));
    assert(!a.authorized(s,63,100));
    assert(!a.authorized(wrong,64,100));
    assert(!a.mutation(s,64,c,64,false,100));
    assert(!a.mutation(s,64,wrong,64,true,100));
    assert(a.mutation(s,64,c,64,true,100));
    assert(!a.authorized(s,64,300100));
    a.clear();assert(!a.authorized(s,64,101));
    for(unsigned i=0;i<5;++i)a.failed_login(1000+i);
    assert(!a.may_login(61003)&&a.may_login(61004));
    assert(!a.issue(s,c,61003));assert(a.issue(s,c,61004));
    assert(a.issue(wrong,c,61005));assert(!a.authorized(s,64,61005));
    std::puts("admin session PASS");
}
