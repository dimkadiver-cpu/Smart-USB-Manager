# Piano — SPEC 05: semplificazione operativa (P0–P4)

13/12/2026 — Riferimento: [SPEC 05 v0.2](../specs/05-operational-simplification.md). Branch feature/firmware-foundation; codice Fix10b a3c5acbc8776e77c651438e57b1886b1a063c580. Nessun rilascio TL2310. Sequenza a gate, niente modifica distruttiva di NVS/SD, nuove eFuse, chiavi o flash non riconciliati.

## P0 — Stabilizzazione, prima di ogni nuovo flash

- [x] Lettura del branch a 620a71c099cba1111ecd1e4d52edf0f182db1476: inventario main.cpp, c3_field_routes.inc, probe_ota.inc, c3_backup_policy.hpp, interlock/storage NVS, field_archive.hpp, field_smb.inc, device.js; confronto contratti SPEC 01/03/04 e handoff.
- [x] CI push Fix10b verificata: Firmware foundation 49141362411 e Report Manager core 49141362464, completed/success. Verifiche host/CI non equivalgono a prova SD/ESP32.
- [ ] Con dispositivo raggiungibile, raccogliere senza mutazioni GET /api/status (ad esempio da PowerShell: curl.exe --noproxy "*" http://IP-MOSTRATO/api/status) e versione/slot da Impostazioni → Sistema e diagnostica, oppure GET /api/admin/firmware con sessione admin esistente. Non condividere cookie/token/password. Non assumere IP invariato; usare quello LCD. Registrare owner, busy/error, revision, maintenance_hold, consultation_interrupted, clock_ready, pc_workflow, operator_pc_ready, close_stage/result/attempts, reset_reason, stack/heap. Confrontare versione effettiva con manifest locale e slot attivo/selezionato; il solo nome file BIN non prova il boot.
- [ ] Se irraggiungibile, annotare LCD/LED e ottenere serial log o AP protetto con procedura fisica già documentata; nessun reinserimento ripetuto a tentativi, nessun comando di release forzato. Se HOLD+CONSULTING, recuperare con procedura Fix10b soltanto dopo identificazione SD sacrificabile e verifica offline prevista dal manuale; niente scritture da PC contemporanee a FAT/MSC. Se stato non coerente o origine HOLD ignota, fermarsi e registrare evidenza.
- [ ] Su PC e SD di prova, con stato sicuro e build verificata, riprodurre chiusura con fixture CSV equivalente al caso reale (incluso file lock estraneo), report e correzioni ID. Prima/dopo registrare nomi e hash SHA256, risultati attesi, checkpoint e tempi; verificare originali, cumulativo, logger, cleanup, USB owner. NTP assente: utilizzare esclusivamente percorso admin di test già previsto da Fix10b; non confonderlo con UX finale.
- [ ] Se HTTP fallisce, raccogliere stato rileggibile, fase browser e serial log; distinguere request non entrata, commit, cleanup, USB e risposta. Non ritentare mutazioni alla cieca; determinare se esiste lavoro persistito prima di qualunque retry. Correggere causa misurata, non presumere reset, heap o timeout. Test regressione mirato e CI.
- [ ] Gate P0: installazione/slot e stato riconciliati, chiusura e ritorno PC dimostrati su dati non produttivi oppure anomalia riprodotta e risolta con evidenza. In assenza del dispositivo P0 è parziale: non dichiararlo completato. Nessuna abilitazione TL2310.


**Evidenza P0 acquisita:** Readback utente: version ota-l1-c3-2026f95f785a (commit 2026f95f785a7601a671b76c1bbbb1fe0239c2f9, verificato antenato di Fix10b di due commit), running=selected=0, READY/HOLD, lease=false, can_release=true. Status owner NONE, busy/error false, STA/AP attivi, RECOVERY_AP, consultation_interrupted=false, clock_ready=false, backup DISABLED; assenti checkpoint Fix10b, coerenti con versione precedente. Il dispositivo riferisce guardia compatibile con rilascio, non prova integrità SD o hash BIN. Prima di aggiornare verificare SD sacrificabile, assenza lavoro pendente, backup e pacchetto privato firmato Fix10b con manifest; niente rilascio USB prima del test previsto. P0 chiusura fisica ancora aperto. Non usare il commit P1 non integrato come candidato P0. Nessuna autorizzazione TL2310.

## P1 — Stato e recupero

- [ ] Test-first: matrice pura boot e recupero predisposta in c3_storage_boot_policy.hpp con test_c3_storage_guard.cpp (non integrata nel runtime; CI da verificare); test RELEASED/CLEAN, RELEASED/CONSULTING, HOLD legacy, native OTA non READY, record invalidi/assenti, reset e rollback. Niente dipendenza da Wi-Fi, NTP, SMB o browser.
- [ ] Progettare record CID/profilo e migrazione: mantenere hold_v1, consult_v1; aggiunta minima solo per identità/autorizzazione e metadati indispensabili. Scrittura/readback identità prima di CONSULTING, verifiche al mount, revoca persistente su cambio, errori fail-closed. Test NVS mock per ogni punto di interruzione e vecchio firmware; nessuna autorizzazione ricavata da marker da solo. Attivazione operatore persistente in P2.
- [ ] Estrarre recupero da c3_storage_recover_test in helper del coordinatore con esclusione MSC e precondizioni esplicite; verifica CID e marker prima di mutare; riusare recover_pc_work, validare tutti i lavori e controlli FAT necessari. Non chiamare HTTP dal boot. Bloccare staging ambiguo, collisioni, I/O, mismatch; conservare file. Nessuna formattazione. Non affermare che il mount certifica FAT.
- [ ] In main.cpp sostituire conversione automatica storage→HOLD; boot RECOVERING con RELEASED+CONSULTING solo quando OTA READY; mantenere HOLD reale/legacy. Completare recupero/flush/unmount, guardia CLEAN readback, poi start USB; nessuna azione da browser necessaria nei casi dimostrabili. Mantenere guardia consult_v1 visibile al rollback.
- [ ] Fault injection su identità, guardia, detach, mount, staging, READY, publish raw/cumulativo, verifica, rimozione sorgenti, DONE, cleanup, unmount, CLEAN, avvio MSC. Test interruzioni e prova FAT su SD reale; casi non dimostrabili restano bloccati. Verificare che recovery non tocchi SD se OTA HOLD reale/ignoto.
- [ ] Gate P1: test native, build profili c3/legacy e CI; PC con assenza rete, NTP, SMB e browser, almeno cinque power cycle smoke, interruzione consultation senza lavoro e READY/DONE. Zero perdite, doppioni o esposizione concorrente. Non simulare il risultato del collaudo fisico.

## P2 — Operatore, data e interfaccia

- [ ] Qualificazione PC una sola volta admin su SD identificata; usare record P1. Reboot e browser diversi accedono senza login; cambio SD invalida permesso; verificare marker al mount e mantenere safe eject Windows. Test CSRF/revisione/ownership e negazione endpoint Hach.
- [ ] Inventariare c3_access_policy.hpp, c3_field_routes.inc, c3_http_setup.inc e route inventory. Conservare auth dei segreti/OTA, limitazioni input e località. Sostituire percorso UI AP→STA per recupero storage con procedura eccezionale sulla connessione disponibile; eccezioni admin, nessun bypass HOLD. Non creare nuovi ruoli.
- [ ] Definire contratto date: test calendario e bisestili, timezone Europe/Rome, clock trusted vs manuale, cambio mese durante job, replay legacy/nuovo. Validazione server; NTP assente data proposta/editabile e confermata nel riepilogo; non impostare ora globale. Fissare mese/payload/manifest/sorgenti nel job; mismatch su retry rifiutato.
- [ ] Backup conflict: limite massimo mese pubblicato/tentato, commit/readback prima di mutazione SMB; verificare record di migrazione e storia precedente, bloccare mutazioni ambigue, non cancellare. Applicare sia manuale sia scheduler, preservare ricevuta descrittiva esistente. Test ordine copie non cronologico, errori intermedi, cambio destinazione, ritorno NTP e retry.
- [ ] Modificare device.js e mockup generato: Consulta misure, una conferma host; Archivia e torna in acquisizione con riepilogo e eventuale data; ritorno senza archiviazione; stato esplicito, versione e motivo, azione applicabile. Togliere login operatore e messaggi HOLD ambigui; mantenere conferme necessarie e card admin. Nessun layout analitico riscritto.
- [ ] Esito job rileggibile dopo refresh/reboot dove accettato; registrazione minima vincolata a job/CID, non duplicare payload. Evitare stale revision, doppio clic e doppio browser; risposte HTTP perse; misurare latenza e introdurre worker singolo limitato solo se evidenza P0/P2 lo richiede. Aggiornare test browser mobile/desktop e mockup allineato.
- [ ] Gate P2: flusso end-to-end PC senza login dopo prima qualifica, data manuale senza NTP, ritorno/acquisizione anche senza SMB, retry senza doppioni, credenziali/OTA ancora admin.

## P3 — OTA e rete

- [ ] Separare fallimento/setup/riconnessione STA da stato memoria; AP fisico, PSK su LCD come SPEC 04, trial e persistenza già implementati. Test rete assente, perdita STA durante acquisizione/archiviazione, nuovo browser, DHCP, reboot senza rete. Nessun reset USB per rete.
- [ ] Riordinare UI OTA in percorso guidato admin: ingresso manutenzione sicuro, BIN firmato, verifica, riavvio controllato, riconnessione e conferma, rilascio esplicito dove richiesto; non alterare firme, lease, scadenze, expected record, layout o rollback. Nessun nuovo endpoint alternativo di release.
- [ ] Test A→B→A, mancata conferma, interruzione, rollback al firmware precedente, configurazione preservata, nessun USB con HOLD. Mantenere policy e test legacy.
- [ ] Gate P3: CI e prova PC con OTA/rete; backup manuale/automatico separatamente verificato, nessuna cancellazione non autorizzata.

## P4 — Collaudo e replica

- [ ] PC: checklist P0–P3, file estranei, correzioni, cumulativo, esito idempotente, verifica SHA, microSD e power loss reali, NTP/SMB, display e consumi. Nessun dato produttivo.
- [ ] Gate Hach indipendente: determinare procedura verificabile di fine scritture/cache e detach; non inferire da inattività o test PC. Se non dimostrabile, non attivare consultazione Hach. Dopo approvazione, prova SPEC 01 con minimo proposto 20 cicli e misure indipendentemente registrate; zero perdite, doppioni, alterazioni, corruzioni e riavvii necessari. Nessun marker PC sul TL2310.
- [ ] Seconda unità vergine: stesso pacchetto firmato, commissioning locale, credenziali proprie, configurazione e percorsi separati, riavvio e OTA conservando configurazione. Nessuna copia di NVS o segreti.
- [ ] Gate rilascio: evidenze reali, risorse e rischi documentati, approvazione esplicita prima di merge/main e uso produttivo.

## Stato iniziale e limiti

P0 remoto completato; P0 fisico non eseguito, BIN in esecuzione non confermato, secondo errore chiusura non diagnosticato. P1: sola policy pura e test predisposti, non integrati nel runtime; resto P1–P4 non implementato. Le decisioni progettuali del §8 (mantenere guardie legacy, limite conservativo mesi SMB, record esito minimo) sono soluzioni tecniche proposte per l'obiettivo approvato; implementarle solo con test e senza ampliare il perimetro.
