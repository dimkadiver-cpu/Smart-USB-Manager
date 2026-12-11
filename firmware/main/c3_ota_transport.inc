// HTTP transport adapter for the existing OTA controller. No TLS/HMAC
// dependency. Keep the same signed-image, HOLD, lease and rollback machinery.
static auto &probe_session=c3_admin;
static uint64_t probe_now(){return c3_now();}
static bool probe_header(httpd_req_t *req,const char *name,const char *value){
    return c3_header(req,name,value);
}
static bool probe_cookie(httpd_req_t *req,char (&out)[65]){
    char cookie[128]{};
    const bool ok=httpd_req_get_hdr_value_str(req,"Cookie",cookie,sizeof(cookie))==ESP_OK&&
        smartusb::c3::c3_cookie(cookie,out);
    smartusb::wipe_secret(cookie,sizeof(cookie));return ok;
}
static bool probe_socket(httpd_req_t *req,bool sta,bool mutation=true){
    uint32_t src=0,dst=0;auto f=c3_request(req,src,dst);
    c3_session_facts(req,f,src,dst);
    if(sta&&f.interface!=smartusb::c3::Interface::STA)return false;
    return smartusb::c3::allows(mutation?smartusb::c3::Access::ADMIN_WRITE:
                                        smartusb::c3::Access::ADMIN_READ,f);
}
static bool probe_mutation(httpd_req_t *req,bool sta){
    return probe_socket(req,sta,true);
}
static void probe_random_hex(char (&out)[65]){
    smartusb::wipe_secret(out,sizeof(out));
    if(!c3_random_hex(out))smartusb::wipe_secret(out,sizeof(out));
}
static esp_err_t probe_reply(httpd_req_t *req,const char *status,const char *body){
    return c3_response(req,status,body);
}
static esp_err_t probe_reject(httpd_req_t *req,const char *status,const char *body){
    return c3_reject(req,status,body);
}
#include "probe_ota.inc"
