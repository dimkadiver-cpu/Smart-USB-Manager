#include "c3_access_policy.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
using namespace smartusb::c3;
int main(){
    Facts f;
    for(const auto &r:routes)assert(!allows(r.access,f));
    f.interface=Interface::STA;f.local_verified=true;f.host_valid=true;
    f.configured=true;f.origin_valid=true;f.csrf_valid=true;
    assert(allows(classify(Method::GET,"/api/field/file"),f));
    assert(allows(classify(Method::GET,"/api/field/settings"),f));
    assert(allows(Access::OPERATOR_WRITE,f));
    assert(!allows(classify(Method::POST,"/api/field/settings"),f));
    assert(!allows(classify(Method::POST,"/api/consult"),f));
    assert(!allows(classify(Method::POST,"/api/field/close-test"),f));
    assert(allows(classify(Method::POST,"/api/operator/consult"),f));
    assert(allows(classify(Method::POST,"/api/operator/return"),f));
    assert(allows(classify(Method::POST,"/api/operator/close"),f));
    assert(allows(classify(Method::POST,"/api/operator/activity"),f));
    assert(!allows(classify(Method::POST,"/api/admin/storage/timeout"),f));
    assert(!allows(classify(Method::POST,"/api/field/archive-test"),f));
    assert(!allows(classify(Method::GET,"/diagnostics"),f));
    assert(!allows(classify(Method::POST,"/api/admin/firmware/release"),f));
    assert(!allows(classify(Method::POST,"/api/admin/firmware/accept"),f));
    assert(!allows(classify(Method::POST,"/api/admin/firmware/restore"),f));
    assert(!allows(classify(Method::POST,"/api/admin/storage/recover-test"),f));
    assert(!allows(classify(Method::POST,"/api/admin/firmware/release-check"),f));
    assert(!allows(classify(Method::POST,"/api/admin/firmware/release-download"),f));
    assert(!allows(classify(Method::GET,"/api/admin/ntp/settings"),f));
    assert(!allows(classify(Method::POST,"/api/admin/ntp/settings"),f));
    f.admin_session=true;
    assert(allows(classify(Method::GET,"/api/admin/ntp/settings"),f));
    assert(allows(classify(Method::POST,"/api/admin/ntp/settings"),f));
    assert(allows(classify(Method::POST,"/api/admin/ntp/sync"),f));
    assert(allows(classify(Method::POST,"/api/admin/firmware/release-check"),f));
    assert(allows(classify(Method::POST,"/api/admin/firmware/release-download"),f));
    assert(allows(classify(Method::POST,"/api/admin/firmware/release"),f));
    assert(allows(classify(Method::POST,"/api/admin/firmware/accept"),f));
    assert(allows(classify(Method::POST,"/api/admin/firmware/restore"),f));
    assert(!allows(classify(Method::POST,"/api/admin/network/trial"),f));
    assert(allows(classify(Method::POST,"/api/admin/storage/recover-test"),f)); // split storage, not legacy HOLD
    assert(allows(classify(Method::POST,"/api/admin/network/confirm"),f));
    assert(!allows(classify(Method::POST,"/api/field/archive-test"),f));
    f.field_test=true;
    assert(allows(classify(Method::POST,"/api/field/archive-test"),f));
    f.csrf_valid=false;
    assert(!allows(Access::OPERATOR_WRITE,f));
    assert(!allows(classify(Method::POST,"/api/operator/close"),f));
    assert(!allows(Access::ADMIN_WRITE,f));
    assert(!allows(Access::FIELD_TEST_WRITE,f));
    f.csrf_valid=true;f.origin_valid=false;
    assert(!allows(Access::ADMIN_STA_WRITE,f));
    f.origin_valid=true;f.host_valid=false;
    assert(!allows(Access::OPERATOR_READ,f));
    f.host_valid=true;f.local_verified=false;
    assert(!allows(Access::ADMIN_READ,f));
    f.local_verified=true;f.interface=Interface::AP;
    assert(!allows(Access::LOCAL_PAGE,f));
    f.protected_ap=true;
    assert(allows(classify(Method::POST,"/api/admin/network/trial"),f));
    assert(allows(classify(Method::POST,"/api/admin/storage/recover-test"),f));
    assert(allows(classify(Method::POST,"/api/field/smb-config-test"),f));
    f.field_test=false;
    assert(!allows(classify(Method::POST,"/api/field/smb-config-test"),f));
    assert(!allows(classify(Method::POST,"/api/admin/network/confirm"),f));
    for(const auto &r:routes)
        if(r.method==Method::POST&&std::strncmp(r.path,"/api/admin/firmware/",20)==0)
            assert(!allows(r.access,f));
    assert(!allows(Access::SETUP,f));
    assert(allows(classify(Method::POST,"/api/admin/password/change"),f));
    assert(!allows(Access::ADMIN_RECOVERY,f));
    f.admin_session=false;f.admin_recovery=true;
    assert(allows(classify(Method::POST,"/api/admin/password/recover"),f));
    assert(allows(classify(Method::POST,"/api/admin/password/recovery-cancel"),f));
    assert(!allows(Access::ADMIN_READ,f)&&!allows(Access::ADMIN_WRITE,f));
    f.interface=Interface::STA;
    assert(!allows(Access::ADMIN_RECOVERY,f));
    f.interface=Interface::AP;f.csrf_valid=false;
    assert(!allows(Access::ADMIN_RECOVERY,f));
    f.csrf_valid=true;f.admin_recovery=false;
    f.configured=false;f.factory_setup=true;f.admin_session=false;
    assert(allows(classify(Method::POST,"/api/admin/setup"),f));
    assert(!allows(Access::ADMIN_LOGIN,f));
    assert(!allows(Access::OPERATOR_READ,f));
    f.factory_setup=false;
    assert(!allows(Access::SETUP,f));
    f.factory_setup=true;f.interface=Interface::STA;
    assert(!allows(Access::SETUP,f));
    assert(classify(Method::POST,"/api/admin/tls/stage")==Access::DENY);
    assert(classify(Method::GET,"/api/files/download")==Access::DENY);
    assert(classify(Method::POST,"/api/field/network-test")==Access::DENY);
    assert(classify(Method::GET,"/api/consult")==Access::DENY);
    assert(classify(Method::POST,"/api/consult/")==Access::DENY);
    assert(classify(Method::POST,nullptr)==Access::DENY);
    for(const auto &a:routes)for(const auto &b:routes)
        if(&a!=&b)assert(a.method!=b.method||std::strcmp(a.path,b.path)!=0);
    std::cout<<"c3 access policy PASS (model only)\n";
}
