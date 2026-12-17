from pathlib import Path
src = Path("../report-manager/field/device.js").read_text()
routes = Path("main/c3_field_routes.inc").read_text()
setup = Path("main/c3_http_setup.inc").read_text()
assert 'const c3Mode=()=>c3Profile' in src
assert 'c3Profile=status.c3_http===true' in src
assert 'const statusFresh=()=>field.status!==null' in src
assert '"X-C3-Challenge":data.challenge' in src
assert '"/api/c3/challenge"' in src and '"X-C3-Request":"yes"' in src
assert 'secure-tls-controls").hidden=c3Mode()' in src
assert 'classify(req->method==HTTP_GET?Method::GET:Method::POST,path)' in routes
assert 'return allows(c3_route_access(req),f)' in routes
assert 'probe_ota_network_allowed()' in routes
assert 'f.field_test=runtime_storage_allowed' in routes
for path in ('/report','/api/status','/api/field/settings','/api/field/device-settings','/diagnostics'):
    assert f'"{path}"' in setup
assert 'c3_operator_page(req)' in setup
assert '"/api/admin/firmware/release"' in setup
for path in ('/api/consult','/api/return','/api/field/list','/api/field/file','/api/field/archive-test','/api/field/smb-test'):
    assert f'"{path}"' in setup
assert '"X-Field-Revision":field.status.revision' in src
assert '"X-OTA-PC-Ejected":"yes"' in src
assert "store.save_smb(next,true)" in Path("main/field_smb.inc").read_text()
assert '"/api/field/close-test"' in setup  # legacy admin test route, not ordinary UI
assert 'fetch("/api/operator/close"' in src and 'fetch(operator?"/api/operator/close":"/api/field/close-test"' not in src
assert 'test_marker("/sd",Mode::PC_WORKFLOW)' in routes
assert 'field_return_command()' in routes
assert 'c3_operator_tokens.consume' in routes
assert 'c3_active_operator_request' in routes
assert '"X-C3-Operator":data.challenge' in src
for path in ('/api/operator/consult','/api/operator/return','/api/operator/close','/api/operator/challenge'):
    assert f'"{path}"' in setup and f'"{path}"' in src
assert 'ownership.owner()==Owner::USB_HOST?(!c3_trial_pc_only()||c3_trial_marker):' in routes
assert 'ownership.owner()==Owner::FIRMWARE&&fat_card&&runtime_consult_released' in routes
assert 'c3_same_card' not in routes
api = Path("main/field_api.inc").read_text()
assert '"scope=archive-months"' in api and 'field_one_month(s,query+20)' in api
assert 'read("archive-months")' in src and 'read("archive&month="+month)' in src
assert 'data.revision!==index.revision' in src
# Regression: capacity is derived from the exact profile route table before
# HTTP starts. In particular all 41 integrated handlers must fit.
startup = setup[setup.index("static bool c3_start_setup(){"):]
assert startup.index("routes[]={") < startup.index("config.max_uri_handlers=static_cast<uint16_t>(route_count)") < startup.index("httpd_start(&server")
assert "route_count=sizeof(routes)/sizeof(routes[0])" in startup
assert startup.index("httpd_register_uri_handler(server,&u)") < startup.index("c3_rf_ready=true")
assert "show_ap_credentials" not in startup
renderer = setup[setup.index("static void c3_render_network(){"):setup.index("static esp_err_t c3_root")]
assert "const bool show_ap=ap_active&&c3_protected_ap();" in renderer
assert "if(!c3_rf_ready)" in renderer
assert "ready?ip:nullptr" in renderer
assert "c3_display_until" not in setup and "c3_show_secret" not in setup
lcd = Path("main/field_lcd.hpp").read_text()
assert "ap_credentials_||last_mode_!=mode" in lcd
assert "last_mode_=mode;drawn_=true;ap_credentials_=false;" in lcd
assert "C3 HTTP registration failed:" in startup
assert 'extra,c3?60000:8000' in src
assert 'if(secureLoginPending||field.commanding)return;' in src
fast_login = setup[setup.index("static bool c3_verify_admin_login("):setup.index("static esp_err_t c3_setup(")]
assert "if(state==LoadState::VALID)" in fast_login
assert fast_login.index("return ok;") < fast_login.index("if(!verify_admin(c3_factory,p,n))") < fast_login.index("c3_cache_admin_fast(c3_factory,p,n)")
assert "c3_admin.may_login(c3_now())" in setup and "c3_admin.failed_login(c3_now())" in setup
assert "c3_read_password(req,password,n)&&c3_verify_admin_login(password,n)" in setup
for path in ('/api/admin/password/change','/api/admin/network/ap-off'):
    assert f'"{path}"' in setup and f'"{path}"' in src
assert '"/api/admin/password/recover"' in setup
assert '"/api/admin/password/recovery-cancel"' in setup
assert "recovery_remaining_ms" in setup
assert "c3_admin_recovery.active(c3_now())" in setup
assert "c3_setup_store.change_admin(next,true)" in setup
assert "c3_admin_recovery.clear();c3_revoke();" in setup
print("PASS C3 operator HTTP integration contract (static); physical validation outstanding")

# C3 analytical configuration is read automatically without admin; writes remain guarded.
assert 'await draftLoad(true)' in src and 'reportSettingsOverride={...emptyC3Draft}' in src
assert 'settingsFromValues(id=>values[id],true)' in src
assert '$("#draft-load").hidden=c3Mode()' in src
assert '$("#lab-settings button[type=submit]").hidden=c3' in src
settings_cpp=Path("main/field_settings.inc").read_text()
assert 'defined(CONFIG_SMART_USB_OTA_INTEGRATED) && !defined(CONFIG_SMART_USB_C3_INTEGRATED)' in settings_cpp
assert '!field_request(req)||!field_admin(req)' in settings_cpp

# SPEC 05 date is independent of admin/NTP; backup watermark is checked
# before any new local closure and before remote filesystem mutation.
assert 'const operator=c3Mode()&&field.status?.operator_pc_ready;' in src
assert 'closureDate,dateConfirmed:true' in src
assert 'BoundaryNvs::consistent(boundary)' in routes
assert 'new_closure_after_boundary(month->valuestring,boundary)' in routes
assert 'corrections,c3_close_trace,persist_date,c3_accept_close_checkpoint,&pending)' in routes
assert 'last_close_matches_card' in routes and 'last_close_matches_card' in src
assert 'ClosePhase::ARCHIVED' in routes and 'lr::persist_verified' in routes and 'cleaned=cleanup_completed_pc' in routes
assert 'CloseOutcomeNvs::save' not in routes
assert 'secureFirmware.state==="CONFIRMED"&&secureFirmware.can_ack&&!secureFirmware.lease' in src
smb = Path("main/field_smb.inc").read_text()
assert smb.index('BoundaryNvs::begin_publication(month.c_str())') < smb.index('if(!dir(conn.ctx,base)')
assert 'history_confirmed' in Path("main/c3_backup.inc").read_text()

# Automatic recovery requires actual raw FAT audit + identity + work policy.
main = Path("main/main.cpp").read_text()
assert 'sdmmc_read_sectors(r.card,out,sector,1)' in main
assert 'result=verify(' in main
assert 'c3_reconcile_inspected_storage(true,true)' in main
assert 'c3_probe_card(usb_card)' in main and 'probe.work_pending' in main
assert 'PcCardNvs::' not in main and 'c3_card_identity' not in main
assert 'c3_local_recovery_allowed(plan)' in main and 'lr::verify_outputs' in main
assert 'CloseOutcomeNvs::save' not in main

# SPEC 06 remote pull is explicit, fixed-source, TLS-verified and reuses OtaStage.
pull=Path("main/c3_release_ota.inc").read_text()
for path in ('/api/admin/firmware/release-check','/api/admin/firmware/release-download'):
    assert f'"{path}"' in setup and f'"{path}"' in src
assert 'cfg.crt_bundle_attach=esp_crt_bundle_attach' in pull
assert 'cfg.disable_auto_redirect=true' in pull and 'allowed_url(h->redirect)' in pull
monitor=Path("main/c3_ota_monitor.inc").read_text()
assert 'c3_local_date(date)' in pull and 'probe_ota_auth(req,true)' in monitor
assert 'same(j.manifest,actual)' in monitor and 'digest_matches(j.manifest,verified->sha256)' in monitor
assert 'probe_ota_stage.begin' in monitor and 'probe_ota_stage.finish' in monitor
assert 'esp_restart(' not in pull and 'ota_select_update(' not in pull
finish=monitor.split('static void finish_if_ready(){',1)[1].split('// Called under coordinator lock',1)[0]
assert finish.index('real_guard(j,f)') < finish.index('ota_select_update(') < finish.index('esp_restart()')
assert 'c3_ota_prepare_backup_boundary()' in finish and 'ota_reboot_allowed(' in finish
assert 'httpd_req_async_handler_begin' in monitor and 'httpd_req_async_handler_complete' in monitor
assert 'c3_monitor_dispatch' in setup and 'u.handler=c3_monitor_dispatch' in setup
assert 'c3_monitor::finish_if_ready();' in setup and 'c3_monitor::active()' in setup
assert 'probe_ota_stage.verified()!=nullptr' in monitor and 'real_guard(j,f)' in monitor

# NTP configuration is admin-only, stored independently, no public default.
ntp=Path("main/c3_backup.inc").read_text()
assert 'NtpNvs::read(c3_ntp_host)' in ntp and 'NtpNvs::save(next)' in ntp
assert 'esp_sntp_servermode_dhcp(!c3_ntp_host[0])' in ntp
assert 'c3_clock_deinit();' in ntp and 'c3_ntp_wait_dhcp' in ntp
for path in ('/api/admin/ntp/settings','/api/admin/ntp/sync'):
    assert f'"{path}"' in setup and f'"{path}"' in src

# Operator map uses existing report revision/authorization and preserves legacy record.
assert 'FIELD_SETTINGS_KEY_V2="report_v2"' in settings_cpp
assert 'field_operators_valid(item)' in settings_cpp and 'operators_seen' in settings_cpp
assert 'err==ESP_ERR_NVS_NOT_FOUND' in settings_cpp and 'nvs_set_str(handle,key,value)' in settings_cpp
assert 'const char *key=FIELD_SETTINGS_KEY_V2,*value=stored;' in settings_cpp
assert 'if(!v2_present)' in settings_cpp and 'field_settings_read_key(FIELD_SETTINGS_KEY,buffer' in settings_cpp
assert 'strcmp(legacy_rev,stored)' in settings_cpp and 'cJSON_Duplicate(operators,true)' in settings_cpp
assert 'measurementOperator' in Path("../report-manager/collab/app.js").read_text()
# OTA preparation only grants existing qualified-PC handoff, never staging.
ota_src=Path("main/probe_ota.inc").read_text()
prepare=ota_src.split('const bool prepare=',1)[1].split(';',1)[0]
assert 'c3_pc_qualified' not in prepare and 'c3_trial_marker' not in prepare
assert 'Owner::USB_HOST' in prepare and 'storage_boot_allowed' in prepare and 'BootInterlock::RELEASED' in prepare
assert 'before.operator_pc_ready' in src and 'memory.operator_pc_ready' in src
assert 'if(!secureFirmware.can_begin||secureFirmware.phase!=="IDLE"||secureFirmware.lease)' in src
print("PASS operator map and qualified OTA preparation contracts (static)")

# A live consultation is not a storage recovery. Persisted guard is unchanged.
assert 'recovery_required=(c3_split_storage_pending()||c3_can_recover_pending_handback())&&!live_consultation' in routes
assert 'const bool ota_recovery=c3_can_recover_pending_handback();' in routes
assert 'if(!resume&&!ota_recovery' in routes
assert 'c3_offline_controller_quiescent=false;' in main
assert 'c3_retain_offline_work_guard()' in ota_src
assert 'storage_boot_allowed(StorageGuardNvs::read())&&c3_trial_release_verified()' in ota_src
assert 'fat_card&&runtime_consult_released&&!ownership.failed()' in routes
assert 'recovery_required?"true":"false",c3_storage_recovery_result' in routes
# Normal C3 commands never fall back to admin; missing eligibility is a local rejection.
command = src[src.index("async function fieldCommand("):src.index('$("#field-consult").addEventListener')]
assert 'if(!field.status.operator_pc_ready)' in command
assert 'if(c3Mode())' in command and 'else headers={...headers,...testAdminHeaders()}' in command
assert 'sent?"Esito non confermato: ":"Comando non inviato: "' in command
print("PASS recovery status and operator-only C3 command contract (static)")

# Markerless normal workflow: ordinary host acknowledgement is distinct from Windows eject.
assert 'header_is(req,"X-C3-Host-Ready","yes")' in main
assert 'runtime_pc_ejected=pc_ejected' in main and 'runtime_consult_released=true' in main
assert 'restricted_trial&&(!pc_ejected||!c3_trial_marker)' in main
assert 'inspect_clean({uint64_t(card.csd.capacity),c3_audit_read,&reader},c3_trial_pc_only())' in main
assert 'c3_trial_pc_only()&&!test_marker("/sd",Mode::PC_WORKFLOW)' in routes
assert 'c3_trial_pc_only()&&ownership.owner()==Owner::FIRMWARE' in routes
assert 'closeTest.hidden=!c3Mode()||!consulting' in src
assert 'if(field.loading||field.commanding||field.owner!=="FIRMWARE"||!field.status?.operator_pc_ready)return;' in src
assert 'pcTest?{"X-PoC-Host-Ejected":"yes"}:{"X-C3-Host-Ready":"yes"}' in src
print("PASS marker-independent ordinary storage/consultation/close UI contract (static)")
