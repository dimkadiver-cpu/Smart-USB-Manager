# Piano implementativo C4/C5 — migrazione unica USB e OTA

2026-12-11. Baseline SPEC 03 v0.2 (bf31401), SPEC 01 v1.7 e SPEC 02 v0.5. Integra piano v1.9; non sostituisce i gate hardware. Branch feature/firmware-foundation; nessun merge. Ciascun task è un commit separabile con test; non dichiarare collaudo fisico da CI. Non ripetere fase A.

## P0 — Salvaguardia e regressione 403
- [ ] Registrare HEAD, stato CI, build attuale e SHA-256 locale (hardware/PC: operatore). Preservare backup fabbrica e pre-migrazione; nessun reset del clone.
- [ ] Estrarre controllo indirizzi di field_admin.inc in helper testabile, test IPv4 AP, mapped AP, IPv6 nativo, STA, lunghezza/troncamento e password/header; mantenere guardia. Verificare anche field_request, consult/return e risposta frontend agli errori HTTP; mai mostrare successo per 403.
- [ ] CI regressione base/estesa e prova fisica AP/PC autorizzato nel flash programmato. Non richiedere un flash separato se non indispensabile.

## P1 — Fondazione layout e stato manutenzione (senza effetti hardware)
- [ ] Aggiungere partitions_ota.csv e profilo sdkconfig OTA separato; mantenere default legacy single_app_large. NVS e phy_init invariati, otadata e secure_cfg come SPEC 03. Test layout aritmetico, allineamenti, sovrapposizioni, flash 16 MiB e margine artefatti firmati.
- [ ] Modello puro del gate manutenzione e stati upload, token/generazione e interlock persistente; test USB_HOST/busy/error/NONE, recovery, concorrenza, timeout, reset in ciascuno stato e rollback con HOLD. Il modello non concede rilascio host; evidenza esterna esplicita e validata.
- [ ] Integrare in coordinatore esistente con unico contesto serializzato: nessuna mutazione diretta da callback, pulsante o timer. Introdurre NVS interlock v1 con commit/rilettura, default fail-closed in profilo OTA. Boot NVS/stato OTA prima di start_usb. Legacy invariato. Test injection errori NVS; nessun auto-erase.
- [ ] Dimostrare sul PC safe eject + ownership FIRMWARE, oppure modalità manutenzione locale senza MSC esposta. Quest'ultima richiede procedura di alimentazione separata e prova fisica; non implementare come bypass Hach. Stato di errore NONE non è una precondizione sufficiente.

## P2 — C4 dispositivo (indipendente da P3/P4)
- [ ] Ispezionare field_lcd.hpp, field_led.hpp e mockup; riusare otto stati/label, conservare GPIO38 active-low. Separare snapshot reale stato/driver; test mapping, offline, busy/recovery/setup e priorità errori.
- [ ] Impostazioni tipizzate, validate e versionate in NVS non segreta, modifica atomica, default rollback-compatibili. Collegare controlli reali (luminosità normale/ridotta, timeout, rotazione, LED on/off/luminosità, branding/logo RGB565 limitato), senza cambiare layout report.
- [ ] Timer monotono e redraw selettivo su snapshot cambiato; evitare polling browser come fonte refresh. Driver non modifica ownership. Test al buio/risveglio, stringhe lunghe, transizioni, valori limite e mancata persistenza.
- [ ] Pulsante debounce e classificazione al rilascio <3 s, 3–<10 s, >=10 s; azioni tramite coordinatore, rifiuto durante I/O; non interferire BOOT. Verifica fisica GPIO/revisione, avvio e pressioni ai confini.
- [ ] LED colori concordati e riduzione luminosità; niente CPU dinamica ora. Confrontare consumo/riscaldamento con baseline nelle stesse condizioni; non inventare target o misure.

## P3 — Rete persistente e amministrazione sicura
- [ ] Separare configurazione attiva e candidata, Wi-Fi driver RAM-only, rollback profilo fallito, reconnect backoff limitato, status IP/hostname e recupero fisico AP protetto. AP off solo dopo prova STA da PC autorizzato e persistenza valida; niente timeout che perda unico accesso.
- [ ] Implementare adapter NVS segreti custom con chiave HMAC già provisionata, init esplicito, niente CONFIG_NVS_ENCRYPTION globale, generate_keys/auto-burn o fallback in chiaro. Test di assenza chiave e scopo errato fail-closed. Nessun segreto reale persistito prima dell'autorizzazione eFuse. Se HMAC non disponibile, build di test isolata con fixture non segrete e rete temporanea in RAM, non dichiarare pronta.
- [ ] Procedura separata read-only eFuse, scelta blocco e threat model, backup/recupero e autorizzazione esplicita prima di ogni burn. Chiave TLS e credenziali uniche dispositivo solo protette, certificato con SAN verificato dal client. HTTPS admin, login/server session breve, rate limit, CSRF/Origin, no CORS, log redatti. Riusare unico pannello; PoC HTTP non autorizza OTA LAN. Test auth negativa, reset session, richieste cross-origin, perdita rete e trust.
- [ ] Verificare opzioni reali ESP-IDF 5.5.4 per TLS/NVS e RAM/stack con SMB; nessuna produzione su LAN non autorizzata. Non duplicare pannelli.

## P4 — C5 OTA applicativa
- [ ] Config ESP-IDF rollback e verifica firma nativa RSA-PSS senza Secure Boot hardware, build CI con chiave temporanea; pipeline release con chiave offline dell'operatore, mai Git. Bin firmato iniziale e successivi della stessa trust chain. Verificare Kconfig reale, dimensione e padding/firma, metadata layout/contratto in sezione firmata e lettura robusta dal candidato.
- [ ] Bootstrap A: otadata erased, boot HOLD, verifica, selezione A tramite API, riavvio controllato, PENDING_VERIFY→VALID, evidenza record. Nessun precedente slot a questo stadio: recupero USB. Verificare esatta semantica sul 5.5.4. Bloccare B fino a conferma A.
- [ ] Implementare begin maintenance/status/upload/cancel/reboot/confirm/release con auth e token, Content-Length/limiti/timeout, streaming iniziale 4 KiB, abort su errori, digest e verifica firma e metadata dopo end. Persistire HOLD e slot/hash atteso prima di selezionare boot. Rifiutare stage concorrente e modifiche configurazione/storage. Cancel non cancella HOLD automaticamente. Reboot separato; gestire perdita risposta.
- [ ] In boot pending verificare schema/config, risorse, servizi, HTTPS e stato OTA prima di MSC; conferma nuova sessione STA entro finestra candidata 120 s. Rollback nativo su mancata conferma o errore; se impossibile HOLD e recupero fisico, nessun loop. A dopo rollback legge HOLD. VALID non rilascia automaticamente MSC; solo release sicuro.
- [ ] Sezione Firmware del pannello esistente: stato reale e motivi blocco, versione/commit/slot, file BIN, progress bytes inviati vs verificati, annulla, conferma riavvio e conferma post-boot. Test browser con adapter simulato chiaramente identificato, nessun esito fittizio in firmware.
- [ ] Test negativi: firmware errato/firmato da altra chiave/contratto incompatibile, dimensione/troncamento, timeout, replay, reset prima/dopo selezione e durante pending, rollback impossibile, NVS failure e rete assente. Nessun reboot durante USB_HOST o attività SD/SMB.

## P5 — Candidato unico e collaudo
- [ ] Build matrix legacy e OTA (base, estesa SMB/LCD/LED/archivio), test nativi/UBSan, browser/report V9/stampa V8, firma test, manifest SHA-256, partition-table e verifica binari. CI verde sul commit effettivo; no pubblicazione release. Dimensioni e risorse documentate.
- [ ] Preparare checklist USB di migrazione con lettura tabella attuale, offset NVS verificati, backup flash e hash, flash bootloader/tabella/app A/otadata secondo manifest, inizializzare secure_cfg solo con autorizzazione. Nessun erase-flash globale; nessuna eFuse senza approvazione separata; niente flash sul TL2310. Recovery BOOT/COM e prova A obbligatori.
- [ ] Collaudo PC autorizzato con microSD sacrificabile: 403, display/LED/pulsante, rete persistente/recupero, HTTPS, A→B→A e B guasta→A, power loss, integrità SD/NVS, reboot/HOLD e misure heap/stack/DMA.
- [ ] Hach: gate 1–3 restano PARTIAL fino a confronto indipendente e rilascio host dimostrato; se manca procedura sicura, consultazione/chiusura e OTA collegato rimangono BLOCKED. Non ritardare P1–P4 isolati per questo. Gate 4 SMB autorizzato, gate 5 e approvazione prima di uso produttivo.
- [ ] Documentare commit, hash, log e risultati reali nel HANDOFF; nessun merge.

## Ordine e parallelismo

P0 e P1 prima di operazioni OTA; P2 e P3 possono avanzare in parallelo su componenti indipendenti; P4 dipende da P1 e contratto auth P3 (test isolati con fixture ammessi). P5 dipende da tutti i requisiti critici; eventuali rifiniture grafiche non critiche dichiarate aperte. Non creare nuovo progetto, database o framework. Un unico flash programmato se fattibile, non promessa di un solo intervento se la migrazione fallisce. CPU dinamica esclusa. Rilascio Hach ed eFuse sono blocker distinti, da gestire senza bypass.

## Stato all'apertura

Solo SPEC revisionata e piano; nessun gate fisico nuovo, nessun flash/merge. Le spunte saranno aggiornate soltanto con evidenza relativa al commit specifico.
