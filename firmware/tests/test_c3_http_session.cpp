#include "c3_http_session.hpp"
#include <cassert>
#include <cstdio>
using namespace smartusb::c3;
int main(){
    PreAuth p;
    char a[65]{},b[65]{};
    std::memset(a,'a',64);std::memset(b,'b',64);
    assert(!p.issue(a,0,2,100));
    assert(p.issue(a,1,2,100));
    assert(!p.issue(a,1,2,101));
    assert(!p.consume(a,64,3,2,101));
    assert(!p.consume(a,64,1,3,101));
    assert(p.consume(a,64,1,2,101));
    assert(!p.consume(a,64,1,2,102));
    assert(p.issue(b,1,2,200));
    assert(!p.consume(b,64,1,2,60200));
    p.clear();
    for(char ch='a';ch<='d';++ch){std::memset(a,ch,64);assert(p.issue(a,1,2,100));}
    std::memset(a,'e',64);assert(!p.issue(a,1,2,100));
    assert(p.issue(a,1,2,60100));
    // Admin and operator challenges occupy independent stores. A token
    // issued for one role cannot authorize the other role.
    PreAuth login,operation;
    assert(login.issue(a,1,2,100));
    assert(!operation.consume(a,64,1,2,101));
    assert(operation.issue(b,1,2,100));
    assert(!login.consume(b,64,1,2,101));
    assert(operation.consume(b,64,1,2,101));
    assert(!operation.consume(b,64,1,2,102));
    login.clear();assert(!login.consume(a,64,1,2,102));
    char cookie[128]{},token[65]{};
    std::snprintf(cookie,sizeof(cookie),"smartusb_c3=%s",a);
    assert(c3_cookie(cookie,token)&&std::strcmp(token,a)==0);
    std::strcat(cookie,"; x=1");assert(!c3_cookie(cookie,token)&&!token[0]);
    assert(!c3_cookie("smartusb_c3=invalid",token));
    assert(!c3_cookie(nullptr,token));
    std::puts("PASS c3 pre-auth single-use, expiry, socket binding, cookie parsing");
    AdminRecovery recovery;
    assert(!recovery.active(0)&&recovery.open(1000));
    assert(!recovery.active(999)&&recovery.active(300999)&&!recovery.active(301000));
    assert(recovery.remaining(1000)==300000&&recovery.remaining(301000)==0);
    recovery.clear();assert(!recovery.active(1001));
    assert(!recovery.open(UINT64_MAX));
    char payload[]="old-pass\nnew-pass\nnew-pass";
    char *fields[3]{};size_t lengths[3]{};
    assert(password_fields(payload,sizeof(payload)-1,false,fields,lengths));
    assert(lengths[1]==8&&std::strcmp(fields[1],"new-pass")==0);
    char bad[]="new-pass\nwrong-pw";
    char *f2[3]{};size_t l2[3]{};
    assert(!password_fields(bad,sizeof(bad)-1,true,f2,l2));
    char good[]="new-pass\nnew-pass";
    char *f3[3]{};size_t l3[3]{};
    assert(password_fields(good,sizeof(good)-1,true,f3,l3));
    char control[]="new-pass\nnew-pass\n";
    char *f4[3]{};size_t l4[3]{};
    assert(!password_fields(control,sizeof(control)-1,true,f4,l4));
}
