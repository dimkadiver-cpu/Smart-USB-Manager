# SPEC 09 — Firmware Update Simplification
Date: 2026-12-17. Status: software candidate with full CI PASS; partial serial-service contract and physical validation outstanding. Not release-approved.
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


## P1 migration decision table (implementation design)
Apply in priority order; no row authorizes storage handback. Native boot reconciliation and independently verified authenticity are prerequisites, not consequences of rewriting a trial record.

| Legacy evidence | Native observation | Required action |
| --- | --- | --- |
| Any | Invalid image, incoherent selection, invalid expected record | Recovery; preserve evidence |
| Valid expected intent | NEW or PENDING_VERIFY matching intent | Resume native update validation; retain rollback deadline |
| Valid expected intent | VALID matching selected running image | Finish interrupted confirmation idempotently |
| Valid expected intent | Demonstrated rollback | Record rollback; preserve storage guard |
| Valid expected intent | Interrupted selection without demonstrated rollback | Reconcile locally only with exact prepared predecessor and coherent native state; otherwise preserve intent and require explicit recovery |
| Absent expected intent | PENDING_VERIFY or NEW | Recovery; do not confirm unknown intent |
| Terminal trial, exact running identity | VALID, selected equals running | Admit firmware after local checks |
| Terminal trial, different identity, same or different slot | VALID, selected equals running | Require independently anchored authenticity; replace historical identity only, do not assert rollback |
| Absent trial | VALID, selected equals running | Commission only with verified authenticity |
| Open/prepared/restore trial without expected intent | VALID, selected equals running | Preserve evidence; resolve only with verified identity and unambiguous transition, otherwise recovery |
| Invalid trial | Any | Preserve evidence; authenticated recovery |
| Any | Native state absent/undefined | Preserve existing bootstrap contract; no general automatic acceptance |

### Trust boundary
Audit finding: ota_stage.cpp uses esp_image_verify, project/version contract and partition digest in ota_inspect_image. The digest identifies bytes but is not an independent trust anchor. With hardware Secure Boot disabled, do not infer serial authenticity from successful image inspection alone. Automatic serial reconciliation remains gated until an independently provisioned verification mechanism is established. Ordinary OTA continues using existing signed-update verification. Do not enable eFuses as part of migration.

### Persistence and testing
Keep existing record encodings readable. Before changing the schema, establish an explicit current-image record independent of predecessor availability, and a recoverable ordering for writes and readback. Never clear expected intent before its terminal outcome is durable. Fixtures must cover each table row, repeated recovery, and interrupted writes. Storage admission remains separate and retains host-release and unfinished-transaction evidence.


### P3 — Durable one-shot automatic handback
Acceptance and pending handback share the existing trial_v1 blob: state ACCEPTED_HAND_BACK (10) retains the exact previous/candidate identities, and is written only on automatic acceptance of the verified open trial. No separate commit can leave an ordinary historical ACCEPTED record armed. The current identity and actual running image must match the candidate; native READY/VALID, HOLD, absent expected intent, no lease or staged image, local checks and all existing storage guards remain necessary. Explicit ACCEPTED does not arm handback.

The controller keeps the intent until RELEASED is committed and read back, then persists plain ACCEPTED before starting MSC. If power fails with HOLD, revalidate and retry; if power fails after RELEASED, consume before boot storage startup or any new HOLD, then run ordinary boot admission. New authenticated maintenance sessions and manual release consume first; failed consumption blocks the transition. A new prepared trial cannot supersede an unconsumed intent. Invalid NVS is never erased. Existing encodings stay readable; older firmware does not recognize state 10 and must fail closed rather than treat it as ordinary acceptance. This does not change rollback or serial trust policy. Native tests exercise record transition, stale identity, idempotence and read/write/commit failures; full power-cut and physical tests remain required.


### P3 — OTA without usable microSD (clean guard)
A clean released boot with failed read-only card inspection, positive controller deinit, no observed pending work and no host exposure permits firmware-only entry; the result is not proof of card absence or clean FAT. Protected network/admin recovery remains available in this state, so STA may be configured and confirmed without inserting SD. Actual OTA still requires terminal trial/boot evidence and an authenticated STA. Retained HOLD admission and can_begin share the same quiescence predicate, including absent expected intent, no staged image/lease, and ownership NONE. Native self-test/ACK do not use SD. After acceptance, pending handback remains durable while media unavailable; storage release still requires actual audit, clean guard and no pending work. No hot swap guarantee; insert media with power off. Interrupted consultation / known offline work follows the separate P3 policy below; no bypass of its storage guard.


### P3 — OTA with offline pending storage work
The RELEASED/CONSULTING case may enter firmware-only HOLD with terminal trial and READY boot evidence, authenticated STA, absent expected record, no lease or staged image, positive controller quiescence, owner NONE, no mounted FAT/MSC, no active I/O/fault and no host exposure in this boot. The CONSULTING guard is retained throughout staging, selection, native verification, ACK and acceptance; it is not equivalent to live I/O or permission to expose the card. A mounted consultation with unresolved work still follows the prior restrictive route; no forced eject or live unmount is introduced. Invalid/absent guards and uncertain controller teardown are not admitted. Fresh reset with no SD operation is quiescent; invalidate that evidence before every offline mount/audit and restore only on successful teardown. A failed mount with uncertain teardown faults the coordinator until restart. A verified pending transaction discovered under CLEAN at handback is durably marked CONSULTING. Both auto and manual release continue to require clean guard and verified no pending work. Existing explicit offline recovery is available on authenticated STA for an exact pending OTA handback, with the same full audit, recovery plan/receipt validation and unmount checks. Recovery finishes CLEAN but retains HOLD; the normal durable handback controller then re-audits before MSC. Historical HOLD remains AP-only. No new replay or destructive recovery is authorized. Physical interruption tests remain required.


### P2 — Serial service recovery: known identity only (task 4 increment)
The former authenticated SHA-only rebind endpoint is disabled. A digest echoed by a browser binds a request to the observed image; it is not proof of authenticity. A new explicit authenticated STA action may rebind a terminal trial only if CurrentImageNvs already contains the exact signed-OTA image length and digest. Slot relocation is permitted only with coherent native VALID, selected=running, READY, absent expected record, no lease/staging, HOLD and verified quiescence. CLEAN or CONSULTING guard is retained; invalid/absent guard blocks. A pending handback or unresolved/invalid trial cannot be superseded. CurrentImageNvs is never seeded or rewritten by this service action. The prior slot remains historical evidence only; no rollback compatibility and no automatic acquisition are inferred. This is an existing trusted-software-chain identity check, not a hardware root of trust; assume authorized physical service, preserved NVS, and independent verification of the signed BIN and readback on the trusted PC. It does not defend against an attacker able to rewrite flash and NVS or establish authenticity of an arbitrary serial image.

For unknown image, missing prior identity or corrupted/unresolved records: fail closed; do not authorize a new image from its embedded key, reported SHA or administrator entry. Recovery on the authorized service PC: identify a known previous BIN from trusted local package/manifest, verify its RSA signature against the separately retained project public key (not a key obtained from the installed image), verify its full length and digest against the trusted record, inspect actual partition table and native selection before any write, preserve NVS and SD, and restore only the known image/slot using the existing controlled serial procedure. Verify complete readback before reconnecting; then use normal signed OTA if admission is coherent. If the known image or trusted records are unavailable, stop for a separately authorized provisioning/recovery design. Do not write otadata, erase NVS or change eFuses on inference. The current incident may be in this unsupported unknown-image category; physical diagnosis and approval are outstanding. First bootstrap/legacy ABSENT path is unchanged, not a general commissioning solution for unknown serial images. Automatic acceptance of arbitrary new serial images remains blocked pending an independently provisioned trust mechanism. No flash performed.


### P2 — Interrupted update recovery (task 5 increment)
The local controller may acknowledge an exact PREPARED update with absent expected intent and native READY predecessor, or PREPARED/ABORTED with matching expected candidate and demonstrated ROLLED_BACK/INTERRUPTED disposition. It requires the exact predecessor bytes, selected=running, native VALID, local checks and quiescent HOLD without lease/stage. Existing ACK rechecks partition and commits the terminal outcome before clearing expected. No automatic release from historical ABORTED; no native confirmation or new rollback claim. Unknown or invalid evidence stays held. Tests cover the decision matrix; real power cuts and remaining rollback/handback paths still require validation.


### P4 — Guided OTA UI
Initial authenticated BIN/GitHub transfer authorizes installation and automatic reboot after worker verification and cleanup, retaining all native selection and durable checks. Web monitor is observational; cancellation remains available only when authorized. Manual reboot/confirm/ACK, trial accept/restore and serial recovery are exceptional diagnostics, not ordinary workflow. Authentication may be required again to observe post-reboot status; local verification and handback do not depend on the browser. Physical validation pending.


### P4 — LCD automatic update flow
Replace ordinary manual reboot/confirm prompts with verified, restarting, local check and storage-wait labels. Keep exceptional bootstrap confirmation explicit. Show actual transfer progress only, return to ordinary IP/acquisition screen after release, and retain AP/offline recovery address display. Service failures direct the operator to web diagnostics. LCD timing and readability require physical testing.


## Final software review — 2026-12-17
Candidate `02540f08b4f8312181f8a73c848abee4b9e9495a`. Full firmware CI [50065997620](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/50065997620): 8/8 success. Browser core [50060189804](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/50060189804) success on last web change 3ef585a; no later web-code changes. This is compilation and automated test evidence, not device qualification.

Rollback handback increment: ABORTED_HAND_BACK (11) carries a one-shot intent for the exact prior image only when CurrentImageNvs already matches it. It is consumed into ABORTED before MSC using the same admission ordering as acceptance. Historical ABORTED never re-arms. Older readers may reject states 10/11; rollback into older code may require service reconciliation. Interrupted PREPARED without expected record may resolve to ABORTED without an automatic handback. Unknown serial identity and missing or invalid evidence remain unsupported for automatic reconciliation; the original incident is not demonstrated resolved. Ordinary transfer requires a valid session and network through final guard; technical boot checks thereafter run locally. Browser fixtures cover exceptional controls but not a physical automatic reboot. No independent hardware trust claim.

Task 10 documentation review does not certify completion of the full acceptance matrix. See current HANDOFF for exact build candidate, safe pre-install gate and physical test matrix. Local signed build, physical tests and explicit approval are required before merge/release. No destructive migration authorized.
