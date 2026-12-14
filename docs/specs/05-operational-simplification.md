# SPEC 05 — Semplificazione operativa e recupero autonomo c3

Versione 0.2 — revisione architetturale e decisioni implementative, 13/12/2026. Baseline codice `a3c5acbc8776e77c651438e57b1886b1a063c580` (Fix10b). Direzione operativa approvata dall'utente il 13/12/2026. Matrice e piano sottostanti precisano l'implementazione; P0 fisico resta condizione per attivare il nuovo percorso. Nessuna autorizzazione al rilascio TL2310. Questa revisione prevale sui soli contratti operativi incompatibili di SPEC 01 §§3–5, SPEC 03 §§6–8 e SPEC 04; SPEC 02 analitica e schema cumulativo invariati. SPEC e piani precedenti rimangono riferimenti storici per il collaudo.

**Aggiornamento 14/12/2026:** [SPEC 07 — recupero automatico](07-automatic-storage-recovery.md) approfondisce il recovery ordinario e il ritorno in acquisizione dopo le anomalie osservate. Riusare questo progetto; nessun gate PC/TL2310 rimosso, HOLD OTA invariato. **Revisione SPEC 07 v0.3:** superati per il target operativo i vincoli CID/associazione scheda-immagine/riqualificazione della microSD descritti nelle sezioni storiche sotto. Recupero e ricevute basati sul contenuto della scheda presente; le restrizioni del candidato PC attuale rimangono fino a implementazione e collaudo della sostituzione.

## 1. Problema e cause osservate

- Il flusso ordinario previsto in SPEC 01 era acquisizione automatica, consultazione locale senza account, chiusura unica. SPEC 04 separa operatore e amministratore; il candidato PC attuale introduce qualificazione RAM per CID e marker con primo login a ogni reboot/cambio SD, espulsione PC, ora NTP per chiusura e recupero admin AP con successivo rilascio STA.
- `main.cpp`: avvio RELEASED+CLEAN può già esporre MSC senza login. Invece CONSULTING al reboot fa entrare in HOLD OTA anche senza update; `c3_storage_recover_test` richiede ispezione offline, AP admin, guardia e HOLD; `probe_ota_release` richiede poi STA admin. Stato di consultazione, disponibilità rete e manutenzione OTA sono stati accoppiati oltre il necessario.
- `c3_backup_policy.hpp`: senza mese NTP valido, soltanto admin di test può chiudere con mese manuale. Questa dipendenza non è necessaria alla conservazione dei CSV.
- Collaudo: lettura, elaborazione, salvataggio e ritorno manuale funzionano. Chiusura 409 INVALID_REQUEST con lock LibreOffice estraneo in logger; rimosso, secondo tentativo Failed to fetch, nessun Backup o lavoro temporaneo rilevato dopo ritorno manuale. Fix10b introduce filtro coerente, checkpoint e modali; CI 49141362411 e 49141362464 verdi, ma i JSON successivi non contengono i nuovi campi: non confermato il BIN in esecuzione. Rimozione/reinserimento in consultazione ha prodotto consultation_interrupted=true, HOLD, owner NONE. Operatore riferisce perdita accesso STA e nuovo reinserimento dopo recupero. Non attribuire la seconda anomalia a crash, NTP o memoria senza evidenza.
- Le protezioni introdotte per il collaudo PC non sono tutte requisiti di UX produttiva. Non aggirare i gate Hach per eliminare i dialoghi.

## 2. Contratto operatore

Accensione ordinaria → acquisizione; apertura pagina non cambia proprietà; Consulta misure → consultazione; elaborazione → Archivia e torna in acquisizione → acquisizione. Ritorno senza archiviare conserva tutti i CSV. Nessuna password admin per il flusso, nessun account/lease personale, nessun accesso AP obbligatorio per chiusura o normale ripristino. Conferme integrate già introdotte Fix10b, mantenere una conferma significativa per il passaggio host e per l'archiviazione (mostrare numero CSV, risultati, correzioni, destinazione). Nessun dialogo duplicato o messaggio di successo non verificato.

Impostazioni persistenti, credenziali, rete, configurazione backup, diagnostica sensibile, aggiornamento firmato e reset admin restano protetti. Controlli server same-origin/local LAN, token monouso, revisione, owner, busy e verifica sorgenti invariati. Nessun accesso WAN. LAN autorizzata non equivale ad autenticazione individuale; rischio accesso condiviso accettato secondo SPEC 04. Non indebolire limiti di richiesta o validazione input.

## 3. Separare i tre domini

| Dominio | Stati concettuali | Regola |
|---|---|---|
| Memoria | STARTUP, ACQUISITION, CONSULTATION, ARCHIVING, RECOVERING, BLOCKED | Owner NONE/USB_HOST/FIRMWARE unico e indipendente da rete |
| Rete | SETUP, CONNECTING, ONLINE, OFFLINE, AP recovery | Nessun reset di USB o archivio per perdita rete |
| Manutenzione | IDLE, HOLD_OTA, VERIFYING, ROLLBACK/ERROR | Solo manutenzione vera o incertezza OTA blocca rilascio indipendentemente da SD |

Riusare il coordinatore e i record NVS versionati; non creare tre servizi o un database. Distinguere la motivazione durevole di HOLD (bootstrap/OTA/guardia storage/ignota) in modo non ambiguo. Se la vecchia combinazione HOLD+CONSULTING non consente di provare l'origine, trattarla come ambigua, recupero guidato una tantum; mai trasformare ogni HOLD in RELEASED. Aggiornamento di ogni record con commit e readback; nessuna assunzione di atomicità tra chiavi NVS o tra NVS e FAT. Rollback legacy fail-closed. Definire matrice di transizioni e cut point prima del codice. Nessun reset NVS, modifica eFuse o formattazione.

### Avvio e ripristino

- Avvio normale, unità già inizializzata, immagine READY, nessuna manutenzione, guardia CLEAN: avvio USB indipendentemente da STA/NTP/SMB/admin.
- Prima installazione/provisioning: mantenere bootstrap e autorizzazione PC una tantum; dopo i gate di produzione definire commissioning che autorizza l'unità specifica. Non confondere prima installazione con reboot.
- CONSULTING dopo perdita alimentazione: MSC resta disattivata; montare FAT soltanto con host escluso, verificare identità SD prevista e marker di collaudo, struttura e stato lavoro. Nessun lavoro e filesystem coerente verificabile: chiudere/unmount, guardia CLEAN verificata, riprendere acquisizione se non c'è HOLD OTA. Nessuna cancellazione dei CSV.
- Lavoro READY: ripetere esclusivamente payload, mese, manifest e sorgenti persistiti; verificare copie e cumulativo, no doppio append; cleanup e rilascio solo dopo esito durevole. Lavoro DONE/cleanup interrotto: riconciliare e verificare esito.
- Staging non READY: per ora mantenere BLOCKED salvo prova positiva che nessuna pubblicazione/rimozione è avvenuta e che tutti gli originali restano integri; eventuale rollback automatico deve essere progettato e provato separatamente. Marker malformato, SD diversa, filesystem incoerente, collisione, errore I/O, guardia/OTA ambigua: non esporre USB, conservare dati, indicare motivo e singolo percorso guidato. Nessuna promessa di recupero universale.
- Diagnostica operativa leggibile in pagina/LCD: versione effettiva, motivazione blocco, fase/esito recovery, azione successiva. Niente segreti. Non richiedere cambio AP→STA per un recupero automatico riuscito.

### Qualificazione PC vs uso strumento

C3-PC-TEST e FieldTest restano esclusivamente prove sacrificabili. PC: prima autorizzazione admin della scheda di prova persistita e vincolata al CID e al profilo, non alla sessione browser; verifica marker quando FAT è legittimamente disponibile. Cambio SD revoca autorizzazione; mismatch al mount blocca la chiusura, niente lettura FAT con host proprietario. Ogni consultazione PC richiede conferma espulsione sicura Windows. Nessun token o flag client autorizza un host produttivo. Profilo Hach e sua procedura specifica di fine scritture, detach e ripresa richiedono gate fisico separato; non dedurre svuotamento cache da inattività o precedenti test di sola scrittura. Non autorizzare il TL2310 con marker PC.

## 4. Data di chiusura e backup

- Con NTP locale attendibile usare data locale Europe/Rome di accettazione chiusura (mese originario SPEC 01). Data report e data misura restano campi distinti.
- Senza NTP: proporre data odierna del browser, esplicitamente marcata non verificata dal dispositivo, editabile e confermata dall'operatore nel riepilogo di chiusura; può proporre la data del report come default quando coerente, non derivare implicitamente il mese dalle misure o da un report retrodatato. Validare data calendario, mese e conferma server. Nessun admin aggiuntivo; destinazione fissata nel lavoro persistente e immutabile in retry/recupero. Data non confermata o incoerente → conservare dati, consentire ritorno senza archiviare. Non impostare l'orologio globale con data browser.
- Se mese dichiarato è già trasferito/pulito, in corso di pubblicazione SMB o confligge con ricevute note, bloccare la mutazione e indicare conflitto. La ricevuta del solo ultimo backup non basta a dimostrare la storia dei mesi; si applica il limite conservativo di §8.4. Non aggiungere ricalcoli o dividere CSV per giorno. La gestione di una chiusura manuale retrodatata in archivio già copiato richiede verifica esplicita, non sovrascrittura SMB.
- NTP continua a governare eleggibilità automatica dei mesi chiusi e pianificazione SMB: senza tempo attendibile, sospendere solo automatismo, non acquisizione/archiviazione. Copia manuale verificata di mese esplicito da admin come da SPEC 04; niente cancellazione da backup prima del gate dedicato. Rete/SMB indipendenti dalla chiusura locale.

## 5. Rete, manutenzione, semplicità UI

Conservare DHCP, profilo STA persistente, riconnessione automatica con backoff e AP WPA2 per primo setup o recupero fisico. Un IP corrente mostrato sul LCD, due se AP+STA; credenziali AP sul LCD secondo SPEC 04. Non spegnere AP prima della conferma STA e persistenza verificate. Perdita STA non riscrive credenziali o interrompe acquisizione; AP disponibile su richiesta fisica, non richiedere più accessi solo per normale archiviazione. Password admin/cambio/reset fisico invariati. Nessuna dipendenza cloud o mDNS obbligatoria.

OTA: una procedura guidata admin con selezione BIN, conferma manutenzione e riavvio, verifica immagine firmata nello slot inattivo, riconnessione e conferma del boot; automatizzare passi tecnici ripetibili solo con precondizioni provate. Conservare firma, verifica metadata, interlock persistente durante update e rollback, token, scadenze, attestazione post-boot, conferma admin del rilascio OTA dove richiesta. Non rendere unattended l'OTA né forzare USB host attivo. Un normale recupero storage non è un OTA. Visualizzare solo azione applicabile e motivazione blocchi, dettagli tecnici in diagnostica; nessuna percentuale inventata. Nessuna nuova dipendenza esterna, nessuna riscrittura del Report Manager.

## 6. Chiusura: stabilità prima della UX

Mantenere Fix10b e test reali del payload/lock; dati estranei in logger ignorati e mai rimossi, CSV con nomi non validi segnalati. Originali completi e corretti solo nel campo ID autorizzato; NTU manuali e selezione soltanto nel cumulativo. Verifica prima di cancellare sorgenti. Nessuna duplicazione su retry, stale o due browser.

Verificare il BIN installato, commit, slot attivo e selezionato, hash artefatto e offset manifest; non supporre che write_flash abbia aggiornato la app in esecuzione. Verificare chiusura Fix10b su PC; se ancora fallisce, distinguere fase client, handler raggiunto, fase transazionale, esito e owner. Conservare motivo reset, min heap, stack e latenza. Se HTTP sincrono blocca status o scade in fase lunga, introdurre worker limitato e status interrogabile solo se misure lo giustificano. Nessun polling aggressivo; nessun retry cieco dopo perdita risposta. Lavoro già accettato deve poter concludere indipendentemente da browser e Wi-Fi; se non accettato, lasciare dati intatti. Non alterare idempotenza per comodità UI.

## 7. Sequenza di lavoro e gate

P0 — Stabilizzazione: accertare firmware reale e recuperare dispositivo senza forzare guardia; CI verde del commit, esaminare chiusura con fixture reale compatibile, errori diagnostici, test archiviazione e ritorno. Bloccare nuovi flash sperimentali finché stato non riconciliato. Nessun dato produttivo.

P1 — Stato/recupero: matrice pura boot storage/OTA e migrazione conservativa, fault injection per ogni commit/ready/publish/remove/cleanup; controllo CID e guardia, recupero automatico solo dimostrabile, PC gate esplicito. Test assenza rete, NTP e browser; test rollback precedente e HOLD OTA.

P2 — Operatore/data/UI: qualificazione PC persistente e revoca; token/route inventario aggiornato; mese con conferma senza admin in assenza NTP; schema data/mese e retry; modali e motivo blocco, una sola procedura di recupero guidata per eccezioni. Test browser desktop/mobile, secondo PC, doppio clic e revisione scaduta. Non aggiungere account.

P3 — OTA/rete: ricondurre manutenzione a procedura guidata preservando i gate, rete e storage indipendenti, test credenziali e configurazione preservate, A→B→A, rollback non confermato, update interrotto. Nessuna modifica layout/chiavi/eFuse. Backup SMB e scheduling testati separatamente.

P4 — Collaudo: PC con SD di prova (compresi cicli accensione, interruzione consultazione e archiviazione, file estranei, correzioni, cumulativo, verifiche hash, USB ripristinata, SMB e ritorno automatico); poi gate reale TL2310 con procedura di fine scritture verificata, integrità/reinserimento, misure nuove e protezione degli archivi. Seconda unità vergine stesso pacchetto e configurazione autonoma. Nessun merge/rilascio produttivo prima di gate e approvazione.

### Criteri di accettazione operativi

| Scenario | Atteso |
|---|---|
| 5 riaccensioni ordinarie dopo commissioning, rete assente inclusa | USB disponibile senza password e senza AP obbligatorio |
| PC qualificato, reboot e secondo browser | consultazione con safe eject e conferma, senza login; cambio SD richiede nuova autorizzazione |
| NTP assente | chiusura con data confermata e ritorno USB senza admin, niente automazione SMB basata su ora non attendibile |
| Interruzione senza lavoro o con READY/DONE integro | riconciliazione autonoma, nessuna perdita/duplicazione, USB solo dopo unmount e guardia verificati |
| Staging ambiguo, SD diversa, OTA HOLD o errore I/O | blocco motivato, niente USB concorrente, niente cancellazione forzata |
| Risposta HTTP persa o due browser | stato/esito rileggibili; un solo lavoro, nessun doppio append |
| Credenziali/OTA | operatore non può modificare configurazioni o avviare manutenzione; firma e rollback restano efficaci |

Numero 5 per smoke test è scelta proposta, non garanzia statistica. Restano aperti: comportamento FAT dopo power loss reale, implementazione identità SD durevole e migrazione rollback, riconciliazione della storia backup legacy, gate Hach e secondo errore di chiusura. Non dichiarare questi problemi risolti sulla base dei test host.


## 8. Revisione tecnica: sostituire, non stratificare

Riferimento verificato: branch a `620a71c099cba1111ecd1e4d52edf0f182db1476` (documentazione; baseline codice Fix10b). Le CI push del commit Fix10b a3c5acbc sono state rilette: 49141362411 Firmware foundation e 49141362464 Report Manager core entrambe completed/success. Non sono prova di installazione o di collaudo fisico.

### 8.1 Inventario vincolante delle sostituzioni

| Punto attuale verificato | Intervento |
|---|---|
| `main.cpp`, boot c3: RELEASED + consult_v1 CONSULTING viene convertito in HOLD; `runtime_start_released_storage` azzera qualificazione | Eliminare conversione storage→HOLD nel normale boot nuovo. CONSULTING è guardia storage autonoma; HOLD rimane barriera manutenzione. Avviare recupero storage prima di MSC quando OTA READY e RELEASED. Sostituire azzeramento indiscriminato qualificazione con verifica CID/profilo. |
| `interlock_record.hpp`, `interlock_nvs.hpp`, `c3_storage_guard_nvs.hpp`: hold_v1 e consult_v1 | Conservare chiavi e semantica osservabile dal firmware precedente. Non creare un secondo interlock concorrente. HOLD legacy senza prova della causa = ignoto. Per il nuovo percorso la causa storage deriva dalla guardia; eventuale motivo bootstrap/OTA è metadato, mai autorizzazione a superare HOLD. |
| `c3_storage_recover_test` in `c3_field_routes.inc`: recupero soltanto admin AP, poi rilascio STA via `probe_ota_release` | Estrarre un unico recupero coordinato riutilizzabile al boot e dalla procedura guidata eccezionale. Non chiamare handler HTTP al boot. Sostituire i due passaggi AP/STA per soli problemi storage con un percorso guidato sulla rete disponibile, autenticato per eccezioni, senza falsificare stato OTA. Rimuovere il vecchio percorso UI quando sostituito; eventuale endpoint legacy rimane solo test/admin e non concede bypass. |
| `c3_pc_qualified`, `c3_pc_cid`, `c3_unqualify_pc` e `c3_pc_operator_ready` | Sostituire qualificazione solo RAM con record persistente PC/CID, revoca verificata al cambio e controllo marker a ogni mount. Nessuna autorizzazione Hach derivata. Mantenere safe eject, token, revisione e singola proprietà. |
| `c3_backup_policy.hpp::closure_month_allowed`, `c3_pc_close`, `report-manager/field/device.js::closeTest` | Sostituire prerequisito NTP/admin con data confermata e validata lato server; un solo contratto di accettazione per nuovo lavoro e replay distinto del lavoro persistito. Eliminare l'obbligo di login dovuto solo a NTP. |
| `c3_operator_status`, `device.js` e mockup generato | Sostituire rappresentazione generica di HOLD con stato storage, manutenzione, rete e prossimo passo derivati dai fatti. Rimuovere il vecchio percorso ordinario di recupero dalla UI. Campi API legacy eventualmente derivati per compatibilità, non nuove fonti di verità. |
| `probe_ota.inc`, `maintenance.hpp`, `c3_ota_transport.inc`, route inventory C3 | Mantenere un coordinatore OTA, firma/rollback, conferma admin, esclusione storage; unificare presentazione guidata, non aggiungere endpoint di rilascio alternativo. |
| `field_archive.hpp`, `field_smb.inc`, SPEC 02 | Riutilizzare transazione e verifica esistenti, preservare originali/cumulativo e copia SMB senza overwrite. Non riscrivere il motore analitico. Non introdurre database, servizi, code distribuite o altri account. |

A ogni incremento aggiornare test, route inventory e mockup generato; un controllo già sostituito non deve continuare a determinare il flusso ordinario. La procedura fisica PC e la procedura futura Hach rimangono distinte.

### 8.2 Matrice minima boot e interruzioni

Precondizione comune: identità/boot OTA verificati, nessun accesso simultaneo alla microSD, nessuna formattazione implicita. La rete non è un input alla decisione storage.

| Interlock legacy | Guardia | Evidenza | Decisione |
|---|---|---|---|
| RELEASED | CLEAN | READY, unità commissionata e SD ammessa | acquisizione senza rete |
| RELEASED | CONSULTING | READY, CID atteso, marker e controlli locali positivi, nessun lavoro | recupero esclusivo, unmount, CLEAN con readback, acquisizione |
| RELEASED | CONSULTING | READY, CID/marker validi, singolo READY/DONE/cleanup dimostrabile | replay/riconciliazione identica, verifica e unmount, CLEAN, acquisizione |
| RELEASED | CONSULTING | staging incompleto, identità ignota, errore I/O o verifica insufficiente | BLOCKED, nessun MSC, niente cancellazioni non provate |
| HOLD | qualunque | OTA reale, bootstrap o origine legacy ambigua | blocco OTA/commissioning; non autorizzare USB automaticamente |
| qualsiasi | assente/invalid (fuori bootstrap documentato) | — | BLOCKED; non inizializzare per comodità |
| qualsiasi | qualsiasi | native OTA non READY o record atteso incongruente | blocco/rollback OTA secondo SPEC 03 |

Prima del detach persistire e rileggere l'identità della SD ammessa e CONSULTING; nessuna lettura FAT in USB_HOST. Dopo il reboot avviare accesso recovery esclusivo senza MSC attiva; verificare CID prima di scrivere, marker, struttura, manifest e I/O. Un mount riuscito e `all_work_safe` da soli **non** certificano un FAT integro dopo perdita alimentazione: definire verifiche positive e provarle su SD reale; se non dimostrabili per uno scenario, mantenerlo bloccato. Non far dipendere la sicurezza da un token client. CLEAN soltanto dopo esito durevole, handle chiusi, flush e unmount verificati. Se il vecchio firmware avvia con CONSULTING, può entrare in HOLD secondo la vecchia logica: deve restare fail-closed. Al nuovo avvio successivo, HOLD+CONSULTING legacy non va interpretato come prova di assenza OTA. Vecchi record mancanti o non interpretabili non diventano autorizzazioni.

### 8.3 Commissioning e replica

Prima installazione: stesso pacchetto firmware firmato, configurazione AP e password admin specifiche, rete/strumento/backup configurabili e autorizzazione iniziale esplicita sul profilo ammesso. Per il PC la qualificazione persistente è un solo passaggio admin sulla SD sacrificabile identificata, con safe eject e marker già previsti. Un reboot/secondo browser non ripete l'autorizzazione. Una SD diversa o record invalido non eredita il permesso di consultazione, chiusura o recupero; riqualificare solo in condizioni sicure. Nessuna copia di NVS/credenziali fra unità, nessuna chiave privata nella distribuzione. L'abilitazione del profilo Hach e la procedura di fine scritture si definiscono solo dopo il gate fisico dedicato; non introdurre ora un provisioning Hach fittizio né promuovere il marker PC.

### 8.4 Mese di chiusura senza NTP e confine backup

Il nuovo lavoro contiene data civile ISO YYYY-MM-DD, origine (orologio dispositivo attendibile o conferma manuale), mese derivato lato server e identificativo/revisione. Con NTP il server assegna la propria data locale al momento di accettazione; senza NTP l'operatore conferma la data proposta nel riepilogo, non una seconda password. Validare calendario gregoriano (inclusi bisestili); il mese persistito e le informazioni di accettazione non cambiano su retry/recupero, anche se NTP torna o scatta la mezzanotte. Non imporre NTP per proseguire un lavoro READY già ammesso. Versionare il manifest se necessario senza reinterpretare i lavori legacy. Il firmware non assume che una data browser sia certificata.

Il backup corrente conserva una sola ricevuta descrittiva, non un registro storico. Scelta implementativa conservativa: un unico limite durevole per il massimo mese per cui è iniziata una pubblicazione SMB (anche parziale), aggiornato e riletto prima della prima mutazione remota; non abbassarlo cambiando destinazione o in seguito a errori. Rifiutare nuove chiusure che riaprirebbero mesi pari o precedenti a tale limite; i retry già ammessi non sono nuove chiusure. Non introdurre un database né tentare di riscrivere il remoto. Riconciliare la storia precedente prima di inizializzare il limite su un'unità già usata con SMB; la sola ultima ricevuta non prova l'assenza di altri mesi. Per una unità vergine o una SD di prova con assenza di pubblicazioni accertata il limite parte vuoto. Un conflitto storico non deve impedire il ritorno senza archiviare né la normale acquisizione; eventuale riapertura richiede decisione amministrativa separata, non fa parte di SPEC 05. Nessun delete locale da backup finché non superato il gate dedicato. Il limite è volutamente conservativo anche se un mese intermedio non era stato copiato: scelta tecnica da non confondere con una nuova funzione di archiviazione retroattiva.

### 8.5 Esito e piano

Lo stato operativo deve distinguere: richiesta non accettata, lavoro durabilmente accettato/in corso, archivio verificato ma USB non ancora ripristinata, acquisizione ripristinata, errore con motivo. Un browser riconnesso deve poter rileggere l'esito senza ripetere una mutazione; eventuale piccolo record di esito necessario va vincolato a job/CID e non contenere payload o segreti. Nessuna promessa di successo prima del readback. Non introdurre un worker prima di evidenza di blocco/latenza; se serve, un solo lavoro limitato nel coordinatore già esistente.

Piano esecutivo: [P0–P4](../plans/2026-12-13-operational-simplification-implementation.md). P0 distingue controllo remoto già completato (sorgenti/CI) e prova fisica ancora necessaria; non avanzare a flash sperimentali, gate Hach o merge produttivo con la situazione corrente non riconciliata.


**Aggiornamento operativo 14/12/2026:** [SPEC 07 §§8–9](07-automatic-storage-recovery.md) precisa operatività senza login dopo refresh/riconnessione, indipendente da CID, e timeout consultazione gestito dal firmware. Le regole storiche di qualificazione non sono il contratto target; conservare gate PC/TL2310 e accesso amministrativo alle impostazioni.


## Piano aggiornato — 14/12/2026

La review integrata e i piani [SPEC 07 storage/operatore/recovery](../plans/2026-12-14-spec07-storage-operator-recovery-implementation.md) e [SPEC 06 prova OTA/rollback](../plans/2026-12-14-spec06-ota-functional-trial-implementation.md) precisano le sostituzioni, cut point, migrazione, matrice compatibilità e gate. I vincoli CID storici incompatibili non sono da reimplementare. Proposte tecniche (ricevuta locale, bridge se incompatibilità, timer/draft) da validare in design gate; nessuna modifica firmware o prova fisica con questo aggiornamento.
