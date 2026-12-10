# Hardware gates — PARTIAL / BLOCKED

Checkpoint 2026-12-05: phase A software PASS ([evidence](../docs/phase-a-pre-hardware.md), [CI 47544129199](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47544129199)); no physical test executed. Resume on `feature/firmware-foundation`, not main. Tested source `76d8cc53fdab687f6b3a29c72f49b29b0be1e70c`. See [handoff](../docs/HANDOFF.md) and [Windows build/flash](../firmware/README.md). Begin with PC-only portions of gates 1–3 before attempting TL2310 handoff; full gate PASS still requires applicable Hach checks. The PC-only preliminary checks do not relax any gate criterion.

Record date, board revision, firmware commit, toolchain/lockfile, binary hash, SD model/size, power supply, host, operator and observations for each run. Attach only anonymized logs/hashes; no laboratory CSV or credentials in Git. PASS/FAIL/PARTIAL/BLOCKED/NOT-RUN are distinct. All tests use disposable FAT32 test media and non-production measurements. Stop on any unexplained loss, duplicate, corruption, reset, mount overlap or unsafe power event; preserve evidence rather than formatting.

| Gate | Initial status | Prerequisite |
|---|---|---|
| 1 board/SD/power | PARTIAL | Physical T-Dongle-S3, built and identified firmware |
| 2 MSC/CSV | PARTIAL | Gate 1; PC first, then TL2310 |
| 3 handoff/cache | PARTIAL (solo HTTP, handoff NOT-RUN) | Gates 1–2 and explicit controlled test procedure |
| 4 SMB | BLOCKED | Authorized share and physical/network test environment |
| 5 integration | NOT-RUN | C1–D and gates 1–4 |

## Evidenze fisiche — 2026-12-10 (riferite dall'operatore)

- Scheda etichettata T-Dongle-S3 standard, FCC ID 2ASYE-T-DONGLE-S3; revisione PCB e PSRAM non verificate. Prima accensione con alimentatore 5 V/1 A, display di fabbrica visibile.
- ROM bootloader accessibile su COM3, USB Serial/JTAG. esptool 5.7.0: ESP32-S3 QFN56 rev v0.2, flash 16 MiB quad, 3,3 V. Backup integrale di fabbrica 16777216 B, SHA-256 `f6b2e3a5731fb4fd2234a4974eb80f6ad4d0336b2d62e003b572bcfee16bf898`, verifica diretta digest matched; conservato sul PC, non in Git.
- ZIP CI 47544129199, sorgente 76d8cc53fdab687f6b3a29c72f49b29b0be1e70c: SHA-256 ZIP e 14 file del manifesto corrispondenti. Flash standard autorizzato: bootloader 20832 B a 0x0, partizioni 3072 B a 0x8000, app 319552 B a 0x10000; hash verificati da esptool. Nessun erase-flash integrale.
- Windows riconosce USB MSC e mostra il contenuto di una microSD exFAT. Solo osservazione di lettura/visibilità, non prova di scrittura o persistenza, né di mount locale exFAT/FAT32. Scheda con dati importanti esclusa dalle ulteriori prove.
- Clone Windows del branch a HEAD 7b8317d99274562d228670b762f7d95baff44fc9; ESP-IDF 5.5.4 attivo, build standard 319552 B PASS, build locale AP + handoff 911136 B PASS, 41% circa della partizione app disponibile. Hash BIN locale e lock effettivo non ancora registrati; nessuna affermazione di identità binaria con CI.
- Avvio PoC Wi-Fi senza SD confermato da browser a 192.168.4.1 e API status. Risposta: owner NONE, busy false, error true, heap_free 248408 B, heap_min 236188 B, largest_internal 200704 B, http_stack_hwm 5680 B, reset_reason 1, experimental_handoff true. Errore storage compatibile con SD assente. Log flash PoC non acquisito; esecuzione osservata tramite HTTP. Credenziale AP temporanea non pubblicata.
- Gate 1 PARTIAL; gate 2 PARTIAL (enumerazione/lettura PC exFAT); gate 3 PARTIAL limitatamente al prerequisito Wi-Fi/HTTP, handoff non eseguito; gate 4 BLOCKED, gate 5 NOT-RUN. Nessun gate fisico complessivo PASS. Mancano FAT32 sacrificabile, verifica recupero/risorse sotto carico, persistenza, Hach e rilascio host, SMB.

Prossima prova: microSD FAT32 dedicata, verifica PC scrittura/append/hash/espulsione/riconnessione, poi handoff PC controllato e ritorno. Solo dopo prerequisiti pertinenti, prova TL2310 in acquisizione con misure non produttive e confronto indipendente; nessun handoff Hach senza evidenza di flush/rilascio. Non usare dati insostituibili.

## Bring-up — gate 1

CI artifact has no AP password; default flash tests do not expose HTTP. To verify HTTP/status and experimental ownership transfer, rebuild locally with a disposable password and handoff enabled after default boot checks. Keep configuration/BIN containing the password local. Verify actual BIN hash and lockfile, not just the ZIP digest. Artifact expires 2026-12-19; regenerate if necessary.

1. Confirm standard (not Plus/Dual), PCB revision, nominal flash/PSRAM and pin mapping against LILYGO docs. Record photo/revision, confirm SD pins and UART. Use disposable FAT32 SD; do not format via firmware. Preserve any irreplaceable original firmware/data before flash if authorized.
2. Hold BOOT on insertion, identify COM port, flash the exact local build with idf.py -p COMx flash; unplug/replug without BOOT. Verify recovery by entering bootloader again, without erase-flash. UART 3.3V or test HTTP logs; no simultaneous assumed USB Serial/JTAG during MSC.
3. Default build: confirm boot, USB media and SD read/write from PC, no firmware FAT access. Boot without SD and invalid filesystem (separate disposable card): no automatic format, diagnostic/error; never expect automatic retry. Enable PoC only after default boot verified.
4. Check supply under SD writes, Wi-Fi, barcode attached; record brownout/reset, voltage/current if measurable, heap min/largest internal/stack HWM. Verify stable operation; Hach power suitability not inferred from nominal board specs.

## Gate 2 — MSC persistence

1. Windows: one volume, enumerate, create logger/POC.CSV with synthetic unique lines; create Backup/sentinel.csv. Record independent expected records and SHA-256 of both via Get-FileHash. Write/append, safely eject, reconnect; compare bytes and hashes. Repeat; inspect OS disk errors. Verify download blocked in USB_HOST when using the AP-enabled test build (not the blank-password build).
2. Normal USB reference on TL2310: Continue file, measure independently recorded IDs/time/values, reinsert during same power cycle, reboot, manually export. Record file paths/names and compare independent list; capture anonymized format. Separately test removal of current CSV and record recreation name/content, measure while USB absent and manual export behavior. No PoC assumptions.
3. Repeat with dongle in acquisition only after PC pass; verify raw records, hash, unchanged Backup sentinel; compare with normal USB reference. Do not expose production data. Any corruption or unexplained record mismatch fails.

## Gate 3 — experimental handoff (blocking)

PC first: configure PoC handoff and disposable AP; connect to SmartUSB-PoC, open http://192.168.4.1/. Use the test fixture from gate 2.
- While USB_HOST verify GET /api/files/download returns 409. Verify consult without explicit confirmation rejected. Click Windows safe removal, wait OS success and keep power. Only then consult; record USB stop, MSC deletion/deferred check, SD deinit and FAT mount logs. Check state NONE/error if a step fails; never treat an accepted request or timeout as success. Download fixture, compare SHA-256 with pre-eject bytes.
- Return without archive after download; verify FAT unmount before USB install, Windows re-enumeration, subsequent write persistence. Try two browsers, duplicate/conflicting requests, interrupted download and return after close; wrong-owner reads rejected. Test missing/non-FAT media only on expendable cards; no formatting. Capture USB late events and pending I/O behavior.
- PC safe removal acknowledgement is not proof of Hach flush. Before attempting handoff on TL2310, identify actual end-of-write and host release mechanism using independent measurement records and capture evidence. The test HTTP header is not a host-cache confirmation. If no defensible procedure exists, STOP (do not use consult on TL2310).
- Only after a controlled procedure is established, test Hach end measurement -> host release -> exclusive FAT read -> return; check original bytes, sentinel, no missing/duplicated records, same CSV continued after simple return. Test moving a disposable CSV with verified copy or validated rename in a separate controlled procedure (no archive endpoint in this PoC), then new measure, record name/content, compare independent record list. Test measurements without USB and manual export. Repeat at least 20 proposed cycles across multiple power cycles. Compare hashes and individual records, not counts alone. Gate PASS only with demonstrably supported safe procedure, no unexplained host resets, missing/duplicate/altered records, corruption or overlapping ownership. Otherwise STOP consultation and closure.

## Gate 4 — SMB (independent)

Obtain IT approval, exact authorized destination and dialect, signing/encryption/authentication requirements; account restricted to test share. No SMB1 downgrade. Test temporary remote copy, readback/hash, rename, conflict, interrupted transfer, DNS/network timeout, resource footprint, manual retrieval. Compile-only probe is not a pass. No automatic deletion.

## Gate 5 — integrated

After implementation of C1–D, repeat gates with full firmware, at least proposed 20 cycles and 4 h load, measure heap/DMA/stack/throughput and check failure/recovery cases, report/print/clipboard, security and SPEC 02 on actual anonymized CSV. No release without approval.

## Evidence record (copy per run)

- Gate/test:
- Commit, IDF, lock hash, binary SHA-256:
- Board/SD/host, test date, condition:
- Expected / observed results (independent records and hashes):
- UART/HTTP/USB/power evidence:
- Result and reason:
- Open issue / next controlled verification:
