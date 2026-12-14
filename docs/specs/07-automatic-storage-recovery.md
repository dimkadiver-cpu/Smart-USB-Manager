# SPEC 07 — Recupero automatico della memoria e ritorno in acquisizione

Versione 0.1 — direzione operativa approvata il 14/12/2026; progetto da revisionare prima del piano implementativo. Baseline di riferimento: `f05ab76996a0cbfc4a7558fc586202b8c9b381b3`, branch `feature/github-release-ota`. Nessuna implementazione SPEC 07 in questa revisione.

Estensione di [SPEC 05](05-operational-simplification.md), non sostituzione del coordinatore, dell'audit FAT32 o del motore di archiviazione. [SPEC 06](06-github-release-ota.md) conserva i contratti OTA, firma, rollback e autorizzazione. Il collaudo produttivo TL2310 resta aperto: il candidato corrente è PC_TEST_ONLY.

## 1. Evidenze e problema

- L'utente riferisce connessione Wi-Fi aziendale, NTP funzionante, OTA manuale del monitor, conferma su LCD e ritorno alla schermata normale dopo rilascio; acquisizione di misure sul TL2310 riferita positiva. Stato rilevato: USB_HOST, HOLD=false, consultation_interrupted=false; successivamente FIRMWARE con pc_workflow=true, operator_pc_ready=false. La versione/slot del firmware in esecuzione non sono stati riletti dall'endpoint amministrativo.
- Chiusura locale fallita con CLOSURE_OUTCOME_UNCERTAIN, close_stage=VALIDATING_JSON, close_attempts=1, last_close_uncertain=true, last_close_job vuoto, owner=FIRMWARE. Il ramo di errore precede run() di archiviazione: non è confermata la persistenza PREPARING in CloseOutcomeNvs::save(). Causa specifica non ancora identificata. Nessuna prova che NVS sia corrotta o che i CSV siano persi.
- Dopo estrazione/reinserimento dal TL2310 fermo, l'utente riferisce che era in acquisizione; il readback post boot è owner=NONE, maintenance_hold=true, consultation_interrupted=true, storage_recovery_required=false, storage_recovery_result=LEGACY_HOLD_OR_INVALID_GUARD, fat_audit_reads=0, reset_reason=1, error=false. Ultimo readback precedente alla rimozione disponibile: FIRMWARE, non USB_HOST; non è accertato che il ritorno fosse stato completato e persistito. L'errore è compatibile con guardia CONSULTING e identità di recupero non valida/disponibile o HOLD già attivo, ma non ne dimostra la causa.
- Il codice attuale distingue già RELEASED+CLEAN da RELEASED+CONSULTING identificato; solo quest'ultimo può accedere all'audit/replay automatici PC. Il boot converte altri casi in HOLD conservativo; un successivo boot non deve trasformare un HOLD ambiguo in autorizzazione.
- L'OTA manuale è bloccato se la guardia storage non è CLEAN. La diagnostica archiviazione e HTTPS è già candidata nella SPEC 06; non risolve questo problema di recovery. Non accumulare workaround per singolo riavvio.

## 2. Contratto operativo

Accensione ordinaria e rimozione/reinserimento in acquisizione, su unità e scheda ammesse, devono ripristinare automaticamente USB senza login, AP, NTP, Internet o conferme. In consultazione interrotta o chiusura interrotta, tentare automaticamente un recupero limitato e verificabile; se riesce, tornare in acquisizione senza password e senza un secondo rilascio manuale. Un esito incerto non è un successo.

Separare i domini: stato memoria (ACQUISITION, CONSULTATION, ARCHIVING, RECOVERING, BLOCKED), rete (online/offline/AP) e manutenzione OTA (IDLE/HOLD esplicito, staging, verifica boot, rollback). I tre stati visibili OPERATIVO, RECUPERO AUTOMATICO, HOLD/BLOCCATO sono una proiezione coerente, non tre nuove fonti concorrenti di autorità. La distinzione tra blocco storage e HOLD OTA deve essere persistente e diagnosticabile, anche attraverso reset.

Nessun nuovo login per il percorso ordinario. La configurazione amministrativa, l'OTA, i casi ambigui e il commissioning rimangono protetti. Nessun indebolimento di esclusione MSC/FAT, safe eject PC, verifica firma o rollback.

## 3. Matrice di avvio e recupero

| Evidenza persistente e stato effettivo | Azione prevista |
|---|---|
| Immagine READY, RELEASED, guardia CLEAN, scheda ammessa | Avviare USB senza audit FAT completo e senza dipendenze di rete. |
| UNMOUNTED verificato, stessa scheda, nessun lavoro pendente, nessun HOLD OTA | Completare il checkpoint CLEAN, qualificazione e MSC con readback, senza rimontare FAT inutilmente. |
| CONSULTING interrotto, identità affidabile, nessun HOLD OTA | Esclusione MSC; audit raw FAT32 read-only supportato, verifica identità/marker e lavoro; se NO_PENDING verificato, unmount e CLEAN, poi USB. Nessuna cancellazione dei CSV. |
| Consultazione con modifiche o lavoro PREPARING | Verificare originali, piano, ricevute e assenza di pubblicazione; solo rollback/replay positivamente dimostrato e testato. Altrimenti BLOCKED. |
| Lavoro READY/DONE/cleanup interrotto, manifest, CID/job e ricevute coerenti | Riusare recovery engine idempotente; verificare sorgenti e destinazioni, nessun doppio append; persistere esito prima di cleanup e release USB. |
| SMB interrotto | Preservare dati locali e watermark; ripetere soltanto lavoro di backup verificabile, senza bloccare acquisizione a causa della rete. Se FAT era montata, applicare comunque recovery storage. |
| Download OTA interrotto o boot pending/rollback | Applicare contratto SPEC 06: slot precedente o rollback verificato, staging incompleto non avviabile, HOLD esplicito e nessuna restituzione automatica finché l'interlock OTA non è riconciliato. |
| Vecchio HOLD+CONSULTING senza origine provabile, record incompatibile/assente, scheda diversa o lavoro ambiguo | Recupero guidato una tantum, senza conversione automatica del vecchio HOLD in RELEASED. |
| FAT dirty/incoerente/non supportata, timeout, I/O o risorse insufficienti | BLOCCATO, conservare originali, esporre motivo, niente format/repair implicito. |

La prova di integrità strutturale FAT32 non certifica ogni byte dei CSV, non dimostra lo svuotamento delle cache del TL2310 e non giustifica un mount RW se l'audit non è positivo. Non promettere recupero di ogni interruzione o di formati non supportati.

## 4. Progetto tecnico da definire prima dell'implementazione

1. Ricostruire tutte le transizioni di `InterlockNvs`, `StorageGuardNvs`, `PcCardNvs`, `CloseOutcomeNvs` e coordinatore ownership: boot, consult, return, OTA, archiviazione, checkpoint e gestione errori. Verificare in particolare perché un ritorno riferito in acquisizione può riavviare come CONSULTING; distinguere comando richiesto da successo effettivo. Non attribuire a priori il difetto alla stessa causa di CLOSURE_OUTCOME_UNCERTAIN.
2. Specificare modello persistente versionato minimo e invarianti, riusando o sostituendo in modo esplicito i record esistenti (niente database o journal duplicato). Separare motivo OTA da recovery storage; nessuna assunzione di commit atomico fra chiavi NVS o fra NVS e FAT. Tabella cut point, migrazione e rollback legacy fail-closed. Verificare commit/readback prima di dichiarare stato raggiunto. Diagnostica distinguibile anche in assenza di record valido, senza esporre credenziali.
3. Identità e commissioning: mantenere attuali limiti PC, CID, marker e legame immagine finché non è definito e validato un contratto di ammissione TL2310. Valutare esplicitamente transizione identità dopo OTA e cambio scheda; non riqualificare automaticamente una scheda ignota o rimuovere i marker PC in questa fase. Nessuna nuova autorizzazione Hach implicita.
4. Riusare audit FAT32 raw read-only e classificatore lavoro SPEC 05, con esclusione host, limiti misurati (attuali limiti candidati: 20 s e bound risorse) e ricontrollo CID dopo mount/unmount. Definire esito per ogni fallimento, limite di tentativi per boot e comportamento in caso di seconda interruzione durante recovery; niente loop di riavvii o scritture continue.
5. Concludere il ritorno USB solo dopo lavoro riconciliato, FAT unmounted, checkpoint/guardia CLEAN confermati e avvio MSC/ownership verificati. Non visualizzare ACQUISIZIONE prima delle evidenze. Completare diagnostica e collaudo del registro NVS prima di fare affidamento su di esso per il recovery.
6. Non accoppiare operazioni storage al risultato HTTPS, backup o NTP. Non introdurre nuovi task concorrenti FAT/MSC/LCD senza prova della serializzazione. Mantenere immagine firmata, verifica hash/versione, policy OTA e fallback manuale SPEC 06.

## 5. Interfaccia e diagnostica

- LCD: RECUPERO / Verifica memoria, fase reale (controllo, recupero lavoro, ripristino USB), NON SCOLLEGARE durante lavoro; niente percentuali inventate. A esito positivo schermata ACQUISIZIONE normale. Se bloccato, motivo breve e IP se disponibile; distinguere manutenzione OTA da errore memoria.
- Web: stato e risultato ultimo recovery, causa originaria, fase, eventuale motivo di blocco, azione manuale soltanto quando realmente richiesta. Apertura/refresh non attivano un secondo recupero. Nessun pulsante amministrativo obbligatorio per un recovery verificato. Non far apparire un generico «errore» o «HOLD» senza motivo.
- API: riusare i campi storage_recovery_result, fat_audit_reads/ms, consultation_interrupted, owner, busy, error, maintenance_hold, close_nvs_reason/error e aggiungere i soli campi necessari per distinguere origine, fase/esito recovery e motivo dell'eventuale blocco. Definire versione del contratto, persistenza minima dell'esito e limiti di RAM/stack/NVS nel piano. Niente payload CSV, segreti o URL firmati nei log.

## 6. Sequenza e gate di accettazione

- P0: installare solo dopo recupero sicuro e build firmata il candidato diagnostico SPEC 06 già verde; raccogliere readback versione/slot e JSON prima/dopo close, return e boot. Individuare causa NVS e motivo HOLD. Riprodurre il problema su PC e SD sacrificabile; conservare evidenze/hash degli originali. Se non riproducibile, registrare incertezza e definire strumentazione mirata.
- P1: design e matrice persistente, review migrazione/rollback, test host con failure injection NVS, cut point e ownership esclusiva. P2: integrazione recovery idempotente e diagnostica; test FAT/archiviazione/SMB, CI C3, browser e mockup. P3: collaudo fisico PC e SD sacrificabile, con prova spegnimento/rimozione in acquisizione ripetuta, boot senza rete, interruzione consultazione read-only, cut point controllati di chiusura, secondo cut durante recovery, scheda diversa, record invalido, memoria corrotta, errore NVS e ripristino sicuro dopo OTA/rollback. P4: gate TL2310 specifico, compreso comportamento cache e tempi di enumerazione, misure reali prima/dopo riavvio, verifica CSV indipendente, replica su seconda unità. Nessuna prova distruttiva sullo strumento in servizio.
- PASS operativo: boot normale sempre acquisizione sui casi ammessi, senza intervento admin; recovery automaticamente concluso sui soli casi verificabili, nessun doppio append, nessuna perdita di originali, nessuna esposizione USB/FAT concorrente. Tutti i casi non verificabili conservano i dati e indicano un percorso di recupero preciso; OTA HOLD esplicito mai aggirato.
- Registrare tempi e risorse reali per audit/boot/USB, non imporre soglie arbitrarie senza baseline. CI non sostituisce la prova fisica. La SPEC 07 non autorizza merge main o deployment produttivo.

## 7. Stato

Specifica funzionale approvata come direzione; progetto tecnico, piano dettagliato, codice e test SPEC 07 non ancora eseguiti. Priorità immediata: recupero sicuro e diagnostica del candidato SPEC 06, poi correzione della causa dei blocchi e implementazione recovery. Le evidenze del 14/12 sono riportate nel [handoff](../HANDOFF.md).
