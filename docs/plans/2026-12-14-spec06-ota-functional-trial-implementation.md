# SPEC 06 — Piano estensione OTA: verifica tecnica, prova funzionale e rollback (14/12/2026)

Stato: proposta implementativa, non autorizzazione alla produzione. Baseline `20af2237d58f09ce46d086db2ba5283b9045d79b`. Integra [SPEC 06](../specs/06-github-release-ota.md) e il [piano monitor esistente](2026-12-13-spec06-ota-monitor-design-implementation.md); dipendenza [SPEC 07](2026-12-14-spec07-storage-operator-recovery-implementation.md). Riutilizzare worker/staging/mailbox/snapshot C3 e LCD; non un secondo coordinatore.

## 1. Review

- probe_ota.inc:166–194 espone capability, 347+ conferma tecnica, 414–439 deadline nativa 120000 ms e rollback PENDING_VERIFY. La prova completa non può stare in questa finestra; non disabilitare rollback nativo.
- device.js:730–759 monitor e fasi; 820–886 settings/capability; 1374+ field-ota-monitor nel gate principale. Rimuovere pulsante dedicato operativo, pannello completo esclusivo Impostazioni → Firmware; LCD esistente invariato. Controllare hidden/CSS, auth, stale e ripresa, nessuna perdita di comandi amministrativi.
- SPEC 07 cambia authority del close da CID/NVS a ricevuta locale; vecchia app potrebbe interpretare nuova SD/guardia/manifest in modo incompatibile. Rollback dello slot non ripristina NVS/CSV/SMB. Il formato plan V2 in field_archive.hpp esplicitamente non è riconosciuto da firmware più vecchi. Non presumere compatibilità solo perché la firma è valida. backup_max_v1 e backup_review_v1 proteggono la storia remota ma firmware legacy non sempre le usa.
- HTTPS GitHub separato: manifest verificato dal PC, ESP32 non riuscito; release c3-2cbc9798160b tag punta a commit main non corrispondente secondo handoff. Acquisire github_check/versione/slot; correggere tracciabilità con autorizzazione prima di nuova release, non cambiare TLS/firma per tentativi. Nessuna conclusione causa HTTPS.

## 2. Stati e autorità

Riutilizzare manutenzione/interlock/nativo, aggiungere un solo record durevole di prova versionato (preferibilmente estensione compatibile del record esistente se verificata; altrimenti record complementare minimo con readback, nessuna seconda autorità di slot). Contiene fase, slot precedente e candidato, digest/versione verificati di entrambi, compatibilità dichiarata e verificata, esito tecnico, decisione admin. Non duplicare lease, progresso, owner, payload o credenziali. Identità e stato nativo degli slot sono riletti; record mismatch/assente durante transizione non autorizza OTA o ritorno USB. Nessuna nuova scrittura periodica.

| Fase | Precondizioni e ordine | Reset/cut |
|---|---|---|
| IDLE/ACCEPTED | READY, nessuna prova aperta, admin, storage quiescente/HOLD verificato, lease | stato coerente, normale boot |
| STAGING | verificare slot inattivo, firma/hash e versione; preservare precedente; record intenzione prima di selezione | staging interrotto non avviabile; riconciliare con slot effettivo, HOLD |
| BOOT_PENDING | record precedente/candidato durevole → selezionare slot → readback → reboot | cut prima/dopo selezione: derivare da slot reali, nessun reboot loop |
| TECH_VERIFY | PENDING_VERIFY, HOLD, self-test bounded | fallimento/timeout rollback nativo se disponibile, altrimenti HOLD motivato |
| TECH_VALID | self-test positivo, intento persistito → mark valid nativo → readback | cut tra record e mark: PENDING segue deadline; VALID riconciliare prova senza ri-marcare alla cieca |
| TRIAL | prova durevole e precedente verificato/protetto → rilascio storage solo con guardie verificate | reboot normale in prova, senza scadenza; nessuna nuova OTA |
| ACCEPT | admin, revisione, record coerente, nessuna mutazione concorrente → commit/readback ACCEPTED | se cut prima del commit resta prova; dopo readback nuovo OTA ammesso |
| ROLLBACK_REQUEST | admin, compatibilità provata, precedente valido firmato, quiescenza storage/SMB, HOLD persistito → intento → select → readback → reboot | se cut, riconciliare target/slot/record, nessun retry cieco |
| ROLLBACK_BOOT | verificare slot precedente, record e dati; gate nativo se applicabile, compatibilità storage e SMB → chiudere prova e rilascio verificato | se incoerente HOLD; preservare dati, niente reset/format |
| ERROR/UNKNOWN | no release, no overwrite slot, motivo esatto | percorso amministrativo non distruttivo |

Self-test tecnico proposta: confermare app attesa e slot/secure boot/policy immagine, configurazione/record leggibili o migrazione sicura, coordinatore avviato, stato manutenzione coerente, driver e risorse minime controllati, nessuna proprietà concorrente e nessuna mutazione storage irreversibile. Verificare watchdog/tick/HTTP locale senza dipendenza STA/NTP/SMB/Internet o login. Non equiparare self-test a collaudo TL2310. Mantenere inizialmente 120 s come limite candidato esistente; misurare tempi reali e worst-case, non allungare arbitrariamente né lasciare PENDING indefinito. Preferenza progettuale conferma tecnica automatica solo con evidenza positiva, admin accetta funzionalmente dopo; se self-test non dimostrabile, mantenere rollback nativo. Verificare API ESP-IDF 5.5.4 effettive prima dell'implementazione (non consultate in questa review).

Bloccare sul server e nel coordinatore ogni nuovo staging/upload/pull/select/erase che possa sovrascrivere slot precedente finché prova aperta, anche con nuova sessione admin o reboot. Escludere bypass via endpoint legacy C3; non modificare bootloader/partizioni/eFuse. Flash seriale esterno non è controllabile da firmware: vietarlo come normale procedura di prova. Dopo VALID, ripristino applicativo = selezione del precedente verificato e reboot, NON chiamata a rollback_pending. Nessuna selezione slot arbitraria o downgrade cieco.

## 3. Matrice compatibilità e strategia di bridge

| Coppia | Scritture durante prova | Rollback |
|---|---|---|
| baseline corrente → nuovo SPEC 07 con ricevute locali/no CID | non abilitate finché il precedente non riconosce/protegge nuovo protocollo | non garantito; vietare promessa di prova completa |
| baseline → bridge compatibile | soltanto formati legacy e operazioni dimostrate compatibili; nessun nuovo formato incompatibile | consentito solo dopo test bidirezionale e guardie reali |
| bridge → candidato SPEC 07 | tutte le funzioni solo dopo prova bidirezionale di record, ricevute, cleanup, watermark e gate | ammesso con bridge compatibile e test fisici |
| schema/slot/storia SMB non riconosciuti | nessuna operazione incompatibile; UI motivo | bloccato, nessun rollback distruttivo |

Decisione tecnica proposta: se il precedente corrente non è compatibile, preparare una versione ponte che comprenda entrambi i formati e il record prova; installarla e accettarla separatamente dopo verifica. Non trasformare il bridge in nuovo modello parallelo: condividere parser/guardie del target; scritture in formato compatibile fino al passaggio. Per la prova piena del target, precedente = bridge verificato, non baseline incompatibile. Il bridge stesso deve avere un percorso di verifica/accettazione sicuro; se non dimostrabile con precedente legacy, limitare le operazioni e dichiarare limiti, non autorizzare prova piena/rollback promesso. In alternativa compatibilità diretta dimostrata sul candidato corrente evita bridge. Questa scelta è da approvare in review dopo test, non nuova funzione utente.

Matrice di test A→B→A→B: hold_v1/consult_v1 e record ignoti; pc_card_v1/close_last_v1 legacy; record prova; plan V1/V2 e ricevuta nuova; CLEAN, READY/DONE/cleanup interrotti, SD sostituita; configurazione Wi-Fi/admin/NTP/SMB; backup_max_v1/backup_review_v1 e destinazioni diverse, copia parziale e remoto immutato. Test anche cold boot su precedente dopo nuove scritture; nessuna rimozione locale o overwrite SMB per rollback. Non ripristinare snapshot NVS o SD distruttivamente. Se una coppia non passa, bloccare rollback prima di modificare slot; se non permette collaudo completo, non offrire prova funzionale illimitata come se lo permettesse.

## 4. Interfacce

API firmware: aggiungere fase prova, versione precedente, compatibilità/esito verificato e capability can_accept/can_restore, ragione blocco e scadenza solo tecnica. Due azioni admin esplicite (nomi route da consolidare in inventory): accept e restore; token/revisione/lease coerenti, niente auth operatore. Rileggere snapshot dopo errore/timeout; non auto-replay POST. Nessuna scrittura FAT per status. Monitor worker mantiene fasi/byte/progress reali, sessione e fast path esistenti. Web: pannello Firmware, stato sintetico globale, mostra precedente/candidato e periodo prova senza countdown, comandi esclusivi; LCD stato fisico corrente, nessuna modifica estetica non richiesta.

## 5. Sequenza e gate

- [ ] O0: verificare HEAD/versione installata e CI, inventario entry point OTA manuale/GitHub/legacy e stato nativo/record; preparare test di compatibilità con SPEC 07 P1 prima di modificare formato. Diagnostica HTTPS separata, no TLS bypass.
- [ ] O1: modello puro transizioni/cut point, record minimo versionato, test mocked NVS e slot, rollback indisponibile/mismatch, protezione slot precedente, review API IDF. Gate: nessun percorso che rilascia HOLD su record incerto.
- [ ] O2: integrazione conferma tecnica e trial nel coordinatore esistente; riuso worker/transport, test native/CI legacy e C3, fault injection prima/dopo ogni commit/readback, select/mark valid/reboot, lease/revoca, race manuale/pull, watchdog e risorse. Non iniziare trial con PENDING_VERIFY.
- [ ] O3: implementare accept/restore controllati, blocco server di ogni ulteriore OTA, UI in settings, mockup e route inventory. Browser login/logout/refresh/stale, nessun pulsante monitor operativo, LCD preservato; reboot durante prova e durata >120 s, nessun timeout funzionale.
- [ ] O4: verificare matrice compatibilità (bridge se necessario), test A/B su PC/SD sacrificabile e chiavi locali, primo boot positivo/negativo, timeout nativo, trial con scritture reali, backup, ritorno precedente e nuova versione, perdita rete, reset durante rollback, assenza slot valido, nessuna perdita/duplicazione. Test protezione slot anche da richieste dirette non UI; registrare slot/SHA prima/dopo, hash dati, risorse. Nessun rilascio se NOT-RUN.
- [ ] O5: aggiornare checklist monitor e PC integrato; release PC_TEST_ONLY soltanto su autorizzazione e tag coerente, manifest/hash verificati, pull HTTPS reale da ESP32 ancora aperta; produzione TL2310 solo dopo gate SPEC 07 P4 e approvazione esplicita.

Ordine comune: SPEC 07 P1 schema e compatibilità ↔ O1 modello; P1/P2 priorità operativa, O2/O3 possono procedere sul branch con test coordinati, ma nessun candidato parziale installato senza guardie. O4 con P3 prima del gate Hach. Non pubblicare né fare merge main per questa fase documentale.


## Stato implementativo candidato — 14/12/2026

Monitor Web in Impostazioni → Firmware integrato e browser CI success. Policy pura trial/restore testata, ma record durevole, protezione slot precedente, decisione amministrativa distinta e rollback post-VALID non sono ancora integrati. Rimane il precedente percorso OTA tecnico con deadline 120 s. Matrice compatibilità/bridge e test fisici NOT-RUN. Il nuovo protocollo di ricevute locali SPEC 07 non autorizza il downgrade legacy: non rilasciare o installare prima del gate. Dettagli e CI nel HANDOFF.


## Aggiornamento implementazione — commit `8f3760d`

Record durevole, protezione slot, blocco OTA durante prova, self-test tecnico automatico bounded, ACK in HOLD, azioni admin accept/restore e interfaccia sono integrati nel candidato. Il registro predecessori è vuoto: prova funzionale completa e restore rimangono inibiti fino alla prova di compatibilità esatta. La modalità ristretta con accettazione esplicita senza rollback è eccezionale, non il percorso operativo target. Browser CI success, native-tests success; restanti job firmware ancora in corso all'ultima lettura. Gate hardware/compatibilità NOT-RUN; non installare, pubblicare o fare merge. Dettagli nel [HANDOFF](../HANDOFF.md).


Review successiva: commit `35087c3` e `fb092eb` (recovery VALID/ACK e prova coppia esatta). Vedere [checklist integrata PC_TEST_ONLY](2026-12-14-spec06-07-integrated-pc-validation.md). CI del precedente candidato 8f3760d 9/9 PASS; verificare nuove CI. Compatibilità legacy non attestata; A baseline nuova, B con predecessor esatto soltanto per collaudo controllato. Tutti i gate fisici NOT-RUN.


Aggiornamento dopo prova fisica A: sostituita la strategia di collaudo precedente. Vedi ultima sezione [HANDOFF](../HANDOFF.md) e commit 1571bd6/4aa7893/38f2795. B corregge limite geometria e permette TRIAL_PC_ONLY pre-accettazione sul predecessore esatto A; nessun rollback applicativo verso A, dato difetto SD grande. Prova bidirezionale successiva B→C→B solo dopo collaudo e manifest B. Verifica fisica e CI ultimo commit ancora aperte. Non formattare SD 123 GB.
