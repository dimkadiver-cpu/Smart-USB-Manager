#pragma once
#include <cstddef>
#include <cstring>

namespace smartusb::c3 {
// Pure, fail-closed authorization contract. Not yet connected to an HTTP server.
// The adapter must independently verify actual interface, source and destination,
// Host/Origin, CSRF, session, and all operation-specific storage/OTA interlocks.
enum class Method { GET, POST };
enum class Access { DENY, LOCAL_PAGE, SETUP, OPERATOR_READ, OPERATOR_WRITE,
                    ADMIN_LOGIN, ADMIN_RECOVERY, ADMIN_READ, ADMIN_WRITE, ADMIN_AP_WRITE,
                    ADMIN_STA_WRITE, FIELD_TEST_WRITE, FIELD_TEST_AP_WRITE };
enum class Interface { UNKNOWN, AP, STA };
struct Route { Method method; const char *path; Access access; };
inline constexpr Route routes[] = {
    {Method::GET,"/",Access::LOCAL_PAGE},
    {Method::GET,"/report",Access::LOCAL_PAGE},
    {Method::GET,"/setup",Access::LOCAL_PAGE},
    {Method::GET,"/admin.js",Access::LOCAL_PAGE},
    {Method::GET,"/api/c3/challenge",Access::LOCAL_PAGE},
    {Method::GET,"/api/status",Access::OPERATOR_READ},
    {Method::GET,"/api/operator/challenge",Access::OPERATOR_READ},
    {Method::POST,"/api/operator/consult",Access::OPERATOR_WRITE},
    {Method::POST,"/api/operator/return",Access::OPERATOR_WRITE},
    {Method::POST,"/api/operator/close",Access::OPERATOR_WRITE},
    {Method::POST,"/api/operator/activity",Access::OPERATOR_WRITE},
    {Method::POST,"/api/admin/storage/timeout",Access::ADMIN_WRITE},
    {Method::GET,"/api/field/list",Access::OPERATOR_READ},
    {Method::GET,"/api/field/file",Access::OPERATOR_READ},
    {Method::POST,"/api/consult",Access::FIELD_TEST_WRITE},
    {Method::POST,"/api/return",Access::FIELD_TEST_WRITE},
    {Method::GET,"/api/field/settings",Access::OPERATOR_READ},
    {Method::POST,"/api/field/settings",Access::ADMIN_WRITE},
    {Method::GET,"/api/field/device-settings",Access::ADMIN_READ},
    {Method::POST,"/api/field/device-settings",Access::ADMIN_WRITE},
    {Method::GET,"/diagnostics",Access::ADMIN_READ},
    {Method::POST,"/api/admin/storage/recover-test",Access::ADMIN_WRITE}, // legacy HOLD additionally AP-only in handler
    {Method::POST,"/api/field/archive-test",Access::FIELD_TEST_WRITE},
    {Method::POST,"/api/field/close-test",Access::FIELD_TEST_WRITE},
    {Method::GET,"/api/admin/ntp/settings",Access::ADMIN_READ},
    {Method::POST,"/api/admin/ntp/settings",Access::ADMIN_WRITE},
    {Method::POST,"/api/admin/ntp/sync",Access::ADMIN_WRITE},
    {Method::GET,"/api/admin/backup/settings",Access::ADMIN_READ},
    {Method::POST,"/api/admin/backup/settings",Access::ADMIN_WRITE},
    {Method::POST,"/api/field/backup-test",Access::FIELD_TEST_WRITE},
    {Method::POST,"/api/field/smb-test",Access::FIELD_TEST_WRITE},
    {Method::POST,"/api/field/smb-config-test",Access::FIELD_TEST_AP_WRITE},
    {Method::POST,"/api/admin/setup",Access::SETUP},
    {Method::POST,"/api/admin/login",Access::ADMIN_LOGIN},
    {Method::POST,"/api/admin/password/change",Access::ADMIN_AP_WRITE},
    {Method::POST,"/api/admin/password/recover",Access::ADMIN_RECOVERY},
    {Method::POST,"/api/admin/password/recovery-cancel",Access::ADMIN_RECOVERY},
    {Method::POST,"/api/admin/network/ap-off",Access::ADMIN_STA_WRITE},
    {Method::GET,"/api/admin/status",Access::ADMIN_READ},
    {Method::POST,"/api/admin/logout",Access::ADMIN_WRITE},
    {Method::POST,"/api/admin/network/trial",Access::ADMIN_AP_WRITE},
    {Method::POST,"/api/admin/network/confirm",Access::ADMIN_STA_WRITE},
    {Method::POST,"/api/admin/network/cancel",Access::ADMIN_AP_WRITE},
    {Method::GET,"/api/admin/firmware",Access::ADMIN_READ},
    {Method::POST,"/api/admin/firmware/maintenance",Access::ADMIN_STA_WRITE},
    {Method::POST,"/api/admin/firmware/upload",Access::ADMIN_STA_WRITE},
    {Method::POST,"/api/admin/firmware/release-check",Access::ADMIN_STA_WRITE},
    {Method::POST,"/api/admin/firmware/release-download",Access::ADMIN_STA_WRITE},
    {Method::POST,"/api/admin/firmware/cancel",Access::ADMIN_STA_WRITE},
    {Method::POST,"/api/admin/firmware/reboot",Access::ADMIN_STA_WRITE},
    {Method::POST,"/api/admin/firmware/confirm",Access::ADMIN_STA_WRITE},
    {Method::POST,"/api/admin/firmware/acknowledge",Access::ADMIN_STA_WRITE},
    {Method::POST,"/api/admin/firmware/accept",Access::ADMIN_STA_WRITE},
    {Method::POST,"/api/admin/firmware/restore",Access::ADMIN_STA_WRITE},
    {Method::POST,"/api/admin/firmware/release",Access::ADMIN_STA_WRITE},
};
inline Access classify(Method method,const char *path){
    if(!path)return Access::DENY;
    for(const auto &r:routes)
        if(r.method==method&&std::strcmp(r.path,path)==0)return r.access;
    return Access::DENY;
}
struct Facts {
    Interface interface=Interface::UNKNOWN;
    bool local_verified=false, host_valid=false, origin_valid=false;
    bool csrf_valid=false, admin_session=false, configured=false;
    bool factory_setup=false, protected_ap=false, field_test=false, admin_recovery=false;
};
// field_test is a trusted build/runtime eligibility fact, never a request flag.
// This policy cannot grant ownership, infer host eject or authorize a FAT write.
inline bool allows(Access access,const Facts &f){
    if(!f.local_verified||!f.host_valid||f.interface==Interface::UNKNOWN)return false;
    const bool ap=f.interface==Interface::AP&&f.protected_ap;
    if(f.interface==Interface::AP&&!ap)return false;
    const bool mutation=f.origin_valid&&f.csrf_valid;
    switch(access){
        case Access::LOCAL_PAGE:return true;
        case Access::SETUP:return ap&&f.factory_setup&&!f.configured&&mutation;
        case Access::ADMIN_LOGIN:return f.configured&&mutation;
        case Access::ADMIN_RECOVERY:return ap&&f.configured&&f.admin_recovery&&mutation;
        case Access::OPERATOR_READ:return f.configured;
        case Access::OPERATOR_WRITE:return f.configured&&mutation;
        case Access::ADMIN_READ:return f.configured&&f.admin_session;
        case Access::ADMIN_WRITE:return f.configured&&f.admin_session&&mutation;
        case Access::ADMIN_AP_WRITE:return ap&&f.configured&&f.admin_session&&mutation;
        case Access::ADMIN_STA_WRITE:return f.interface==Interface::STA&&f.configured&&f.admin_session&&mutation;
        case Access::FIELD_TEST_WRITE:return f.field_test&&f.configured&&f.admin_session&&mutation;
        case Access::FIELD_TEST_AP_WRITE:return ap&&f.field_test&&f.configured&&f.admin_session&&mutation;
        case Access::DENY:return false;
    }
    return false;
}
}
