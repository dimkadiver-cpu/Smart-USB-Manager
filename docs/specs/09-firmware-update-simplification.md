# SPEC 09 — Firmware Update Simplification
Date: 2026-12-17. Status: proposed implementation contract, approved direction; implementation and physical validation pending.
Baseline: b0c0c383ac15b0cb472ecdfd73eec64ceca9cb75. Supersedes conflicting operator-facing OTA requirements in SPEC 03/05/06/07; preserves storage integrity and signing requirements.

## Evidence and problem
Physical serial installation: running SHA256 cb1c2b0e8c049fe6533e748a96551dc818fbe029aca64803b54d6eb2f79790a2 matches local BIN. Serial reconciliation disabled even after AP activation and storage recovery (RECOVERED_HOLD_RETAINED, owner NONE, busy/error false, consultation_interrupted false). Exact failing predicate not yet measured. probe_ota.inc c3_serial_reconcile_allowed requires READY, native VALID, running=selected, HOLD in RAM and NVS, absent expected record, no lease/staged image, runtime storage disabled, verified host release, unmounted FAT and valid storage guard. c3_ota_trial_record.hpp serial_reconciled_record additionally requires terminal old record and SAME slot. These are candidate causes, not confirmed physical diagnosis.
sdkconfig.ota-signed-probe.defaults enables RSA signed updates and native rollback but explicitly disables hardware Secure Boot and anti-rollback. Matching SHA alone is not authentication. Do not claim hardware root of trust or enable irreversible eFuses in this work.

## Target operator contract
Admin selects GitHub update or signed local BIN, confirms interruption of acquisition if needed, observes progress, automatic reboot and local technical validation, then normal operation when storage safe. No manual hash, ACK, accept, release or AP requirement in ordinary flow. Serial installation is a supported service path; reconcile automatically only on independently established image authenticity and coherent native boot state. If evidence unavailable, offer a single explicit authenticated recovery path with actionable reason, not a bypass. No guarantee of rollback after arbitrary serial overwrite. No new acquisition while host writes may be pending: explicit host quiescence/Windows safe eject where necessary remains mandatory. Never simulate host release.

## Architecture
Native ESP-IDF boot selection and rollback are authoritative for OTA execution; retain durable expected-image intent only as needed for interrupted operations, signature/digest checks and power-loss recovery. Audit trial_v1, expected_v1, interlock and storage guard before deciding which fields can be retired. Do not erase NVS wholesale during migration. Do not infer rollback compatibility from historical slot metadata. Separate firmware admission from storage admission: absent SD or unresolved offline storage work must not alone block safe firmware reconciliation or OTA when no actual I/O or unsafe host transition is in progress. Preserve unfinished storage transaction evidence; block storage release until safe. Network AP is recovery connectivity, not a mandatory security predicate when authenticated STA is available. Serialize update and storage transitions. Persist/read back critical changes and handle interrupted writes idempotently.

## State model and UI
User-facing: Ready, Updating (download/upload, verify, install), Restarting, Checking, Ready or Failed/Recovery required. Internal native pending verification and rollback remain distinct. Automatic technical confirmation already partly implemented in c3_ota_technical_tick; reuse after auditing local self-test coverage and deadline. Do not require Internet, SD, or login for boot self-test. Auto-release only after both firmware and storage admission pass; otherwise show exact actionable blocker. Firmware page: installed version, online update, manual BIN, progress and expandable diagnostics. LCD progress retained. Keep admin auth, signature verification, image bounds, cancellation safety, inactive-slot writes, watchdog and resource checks.

## Implementation sequence
P0 complete audit of boot, trial, expected record, maintenance, storage guard, frontend and build/signing trust chain; expose named failed predicates in diagnostics; reproduce current incident with fixtures. P1 define migration table for legacy terminal/open/prepared/invalid records, same/different slot serial writes, native VALID/UNDEFINED/PENDING/rollback, interrupted NVS writes. P2 implement pure tested reconciliation and automatic local controller, preserve native rollback deadline. P3 decouple storage/network gates and safe automatic return. P4 simplify web/LCD and remove obsolete operator commands from ordinary UI. P5 native/browser/firmware CI and signed local build. P6 physical validation; clean commissioning reset only as separate explicitly authorized procedure, not required for normal updates. No merge/release before physical approval.

## Acceptance matrix
- Normal boot and repeated reboot, STA only and AP recovery.
- GitHub and manual signed OTA from acquisition after safe host release, from consultation after quiescence, with SD absent/empty.
- Serial same-slot and different-slot scenarios; stale terminal/open records; native state mismatch; invalid/unsigned image rejected or explicit safe recovery; no false rollback claim.
- Power cut during download, staging, selection, first boot, confirmation, NVS reconciliation and storage handback; repeated recovery idempotent.
- Failed self-test rolls back when valid predecessor exists; no rollback available gives actionable recovery.
- Storage interrupted closure remains recoverable independently; no concurrent FAT/MSC access, no loss/duplication of archived data; no implicit formatting.
- Preserve network/admin/report settings across supported upgrades; no manual SHA or routine HOLD release; exact blocker when unsafe.
- Test actual device and Hach after build; CI alone is not physical validation.

## Open decisions
Exact legacy migration and independently anchored serial authenticity mechanism require audit of ota_inspect_image, bootloader signing trust and serial provisioning. No automatic trust based on candidate-supplied key or hash alone. Whether native UNDEFINED can be safely commissioned depends on verified boot/partition contract. Current physical device can be reset for testing only with explicit scope for configuration loss; no destructive command authorized by this specification.

<!-- Connector write verification on isolated test branch; no firmware changes. -->
