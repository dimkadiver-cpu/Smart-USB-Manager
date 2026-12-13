# SPEC 06 — Monitor OTA condiviso Web/LCD: progetto tecnico e piano

Data: 13/12/2026. Branch feature/github-release-ota. Stato: proposta tecnica da revisionare prima del codice, PC_TEST_ONLY.
Riferimenti: [SPEC 06](../specs/06-github-release-ota.md), [HANDOFF](../HANDOFF.md), [anteprima grafica](../mockups/ota-monitor.html).
Non sostituisce le guardie SPEC 05/06 e non autorizza Hach, merge, firma, flash o release.

## 1. Baseline osservata

- probe_ota.inc:247–278 e c3_release_ota.inc:113–159: upload e pull sincroni, lock ProbeOtaLock per l'intera richiesta; progresso locale offset/off incrementato dopo OtaStage::write.
- probe_ota.inc:141–187: GET firmware prende lo stesso lock, bytes descrive l'immagine verificata/record durevole, non il trasferimento. Non cambiarne silenziosamente la semantica.
- c3_http_setup.inc:579–595, 680–710: tick LCD/rete/backup serializzato sul task HTTP, periodo 500 ms. field_lcd.hpp: display 160x80, renderer con cache, SPI software e rotazione.
- ota_stage.cpp:90–139: esp_ota_begin/write/end, verifica immagine/digest e stato VERIFIED; una sola istanza, nessuna selezione slot in staging. ota_upload_policy.hpp: chunk 4096 B, idle 10 s, totale 180 s, slot 3 MiB. probe_ota.inc: lease 300 s, deadline conferma boot 120 s. Conservare limiti e controlli, misurare anche overhead nuovo.
- admin_session.hpp e ownership.hpp: oggetti non thread-safe, ownership esplicitamente serializzata. c3_network.inc: stato rete ordinario sul task HTTP; epoch di associazione/IP atomici. Non spostare semplicemente gli handler esistenti in un task.
- report-manager/field/device.js: secureExclusive/secureBusy e refresh attuale vincolati all'operazione; upload/pull aspettano risposta finale. GET di monitoraggio non deve dipendere da secureBusy.
- CI codice 2fc0507: firmware 49167994803 e browser 49167994810 completed/success. Prova fisica NTP/HTTPS non dimostrata.

## 2. Scelta architetturale proposta

Un solo worker OTA FreeRTOS, creato/riservato su richiesta (oppure residente solo se misure giustificano), per i due trasporti. Nessun secondo server, WebSocket, DB, file temporaneo SD o scrittura NVS per chunk. Pull: POST autenticato ammette lavoro e restituisce 202 con op_id; worker esegue manifest pinning e HTTPS. Upload: POST binario esistente, httpd_req_async_handler_begin prima del ritorno dell'handler, il worker riceve il body sul socket riservato e risponde con esito terminale; altro socket per polling. Chiamare httpd_req_async_handler_complete esattamente una volta anche su errore, nessun accesso successivo alla copia; chiudere socket con body non consumato. Validare il ciclo di vita, copia header, cleanup, disponibilità socket e comportamento reale della versione ESP-IDF 5.5.4 prima di confermare. Non passare puntatori a header/stack del request originale. Un solo job, coda capacità 1 senza lavori in attesa, nessun retry implicito.

Alternative scartate per ora: sola progress bar JS (non misura flash e server occupato); secondo server (duplica sessioni/route e aumenta superficie); upload in POST a chunk applicativi (nuovo protocollo/replay/offset); worker per LCD (rischio accesso concorrente al display). Se async ESP-IDF non funziona nel profilo reale, fermare il piano e rivalutare protocollo manuale; niente fallback che dichiari monitor funzionante mentre il server è occupato.

Il check release, prima dell'HOLD, rimane inizialmente invariato: azione di sola verifica e nessun detach. UI mostra 'Verifica disponibilità…' senza avanzamento; non promette risposta concorrente durante check sincrono. Fase di staging successiva include nuova verifica manifest del tag esatto.

### 2.1 Autorità, concorrenza e guardie

- Handler HTTP mantiene autenticazione STA/Host/Origin/CSRF, lease, validazione lunghezza/manifest e tutte le condizioni attuali. Prima dell'ammissione verifica HOLD durevole, owner NONE, MSC fermo, FAT smontata, assenza lavoro pendente e slot READY; acquisisce risorse/async request e riserva job sotto coordinamento serializzato. Nessun job se risorse non disponibili. Ripristino della riserva su errore, HOLD invariato.
- Confine esplicito di ownership: il worker acquisisce ProbeOtaLock e possiede in esclusiva OtaStage e Maintenance durante job; gli altri contesti non accedono a questi oggetti né provano a prendere quel lock durante job. Stato job attivo pubblicato PRIMA di restituire al server. Job immutabile con gen, manifest/length, copia interna sessione/expiry e epoch di rete; dati segreti mai in snapshot. Gli oggetti normali di rete/sessione/storage restano di proprietà del task HTTP.
- Per mantenere controlli senza data race: richiesta di guardia worker -> task HTTP tramite mailbox singola, httpd_queue_work e notifica con timeout bounded, risposta per job+sequence (nessun puntatore a stack, scarto risposte tardive). Il task HTTP verifica sessione originale non scaduta, STA effettiva/persistita, eventuale clock valido per pull, epoch/IP, fatti reali di ownership/storage. Non prende ProbeOtaLock e non tocca OtaStage/Maintenance: usa il contesto immutabile ammesso dal controller. Il worker verifica anche proprio gen/lease deadline/cancel e HOLD/readback tramite OtaStage. Controllo prima/dopo I/O bloccante, prima di ogni write, prima e dopo finish e verifica manifest; deadline mai prorogata dal polling. Nessun lock breve tenuto durante TLS, flash, RPC, render o risposta HTTP. Se guardia non risponde/epoch cambia/sessione revocata: fail closed; non si continua sulla base dell'ultima risposta. Validare latenza e race tra revoca e write; al più una singola chiamata flash già iniziata può terminare, mai promuovere a VERIFIED azionabile dopo revoca. Non cancellare handle da un altro task.
- Filtro centralizzato delle route durante riserva/job/finalizzazione, default deny: niente consultazione/ritorno, close, FAT list/file, SMB, modifica rete/NTP/admin/settings, manutenzione/reboot/confirm/ack/release o secondo OTA. Permettere solo pagina statica necessaria a riapertura, challenge/login/logout controllati, GET monitor, GET firmware con fast path snapshot, eventuale GET status costruito senza leggere stato worker, e POST cancel autenticato e vincolato a lease/op_id. Verificare che ogni route ammessa non chiami indirettamente probe_ota_network_allowed o storage IO. Login che sostituisce la sessione originale e logout revocano il job (non trasferiscono lease). Durante attivo, richieste rifiutate prima di leggere body; aggiornare inventory e test anche route nuove. Se necessario GET status risponde 409 OTA_ACTIVE con client che mostra manutenzione, non errore storage.
- Tick HTTP: ramo OTA attivo prima di probe_ota_tick e c3_backup_tick; non esegue mutazioni rete, backup, storage o recovery fisica, non attende lock lungo. Osserva epoch/link/clock e rende LCD da snapshot; network event continua a segnalare perdita link. In caso di perdita rete il worker abortisce al punto bounded successivo; dopo cleanup riprende riconnessione normale. Verificare c3_clock_tick e callback per impedire sync/epoch obsoleti; nessun nuovo source NTP durante job. Pulsante fisico solo wake, altre azioni rifiutate, niente reboot/release.
- Cancellazione: POST con admin/CSRF/token e identità job valida imposta richiesta sticky, ritorna 202 'annullamento richiesto'; worker solo proprietario abort/cancel e cleanup. Se esito già terminale, usare percorso esistente, mai annullare una selezione boot già avvenuta. Arbitraggio finale tra successo e cancel sotto coordinamento breve; non mostrare can_reboot finché guardia finale, digest/versione (pull), cleanup socket/TLS e handback del worker non sono completati. Expiry anche durante verifica: se scaduto, annulla VERIFIED e conserva HOLD.
- Fine job: worker chiude TLS/body/socket, libera buffer, cancella stage se errore o revoca, pubblica esito coerente e restituisce proprietà al coordinatore. Ordine: lock rilasciato, risorse pulite, handback con memory ordering, stato active=false. Il coordinatore riconcilia stage/lease prima di esporre azioni vere. Task creation/queue/alloc failure, timeout e errori di handback devono avere percorso bounded e HOLD conservato. Non toccare deadline task del boot pending: quel percorso non ammette staging. Verificare shutdown/restart e niente use-after-free del request.

Nota: mailbox/ownership è una proposta da prototipare. Non aggiungere lock globale a tutto il firmware, non condividere AdminSession, Ownership o Maintenance senza disciplina di proprietà verificata. Se la guardia per chunk non raggiunge prestazioni/affidabilità, rivedere il confine prima del codice definitivo.

## 3. Snapshot e API

Riutilizzare GET /api/admin/firmware, aggiungendo oggetto monitor con schema 1; durante job fast path autenticato senza ProbeOtaLock e senza leggere stage. Non cambiare significato dei campi legacy, restituire tutti can_* false durante job (salvo can_cancel reale del nuovo percorso). Nessuna nuova API pubblica. Accesso admin esistente, Cache-Control no-store. Nessun token, URL redirect, password, segreto, dump di rete o dettagli TLS sensibili.

Snapshot POD a dimensione fissa, copia coerente in lock breve (non leggere campi atomici separati con combinazioni impossibili). Campi:
- schema=1, op_id nonce non segreto generato all'ammissione (unico nel boot), seq monotono, active, source=MANUAL/GITHUB/UNKNOWN, running_version, target_version o null;
- phase, bytes_written e bytes_total (null se ignoto), error_code enum, outcome, cancel_requested;
- boot state e can_* provenienti dal controller, non calcolati dal browser; valori sconosciuti null/indisponibili; nessun token nel monitor.
- bytes_written aumenta solo dopo OtaStage::write true; total noto da Content-Length validato o manifest. percentuale = floor(100 * bytes_written / bytes_total) con interi sufficientemente larghi; 0 <= bytes_written <= total; se total ignoto niente numero. Non trasferire byte legacy verificati nel nuovo campo senza evidenza.
- Target manuale inizialmente sconosciuto; usare versione effettivamente verificata da immagine, non nome file. Pull usa target dichiarato nel manifest fino a verifica.
- Conservare snapshot terminale in RAM fino al prossimo job o rilascio, senza scritture aggiuntive per progresso. Dopo reboot costruire snapshot da OtaBootSnapshot/ExpectedImageNvs e HOLD, con source UNKNOWN, op_id nuovo o null, bytes null se non attestabili. Non inventare 100%, source o continuità del precedente op_id. Se boot READY/HOLD senza prova di un job interrotto, mostrare 'Manutenzione — trasferimento precedente non verificabile' non 'rollback' o 'successo'.

| Fase UI | Evidenza | Azione principale |
|---|---|---|
| PREPARING | job ammesso, HOLD | attendere |
| FETCH_MANIFEST / CONNECTING | nuova verifica / apertura HTTPS | annulla se autorizzato |
| TRANSFERRING | write accettata | annulla se autorizzato |
| VERIFYING | finish / digest / firma / versione in corso | attendere o richiesta annulla coordinata |
| VERIFIED | verifiche concluse e handback, boot non selezionato | Riavvia |
| REBOOT_SELECTED | boot selezionato da controller | azione esistente, non ripetere upload |
| PENDING_VERIFY | nuovo boot non VALID | Conferma firmware (deadline vera) |
| CONFIRMED | native VALID + record | riconciliazione secondo SPEC 05 |
| READY/HOLD | controller pronto, memoria non ancora rilasciata | Torna in acquisizione se can_release |
| RELEASED | owner USB_HOST realmente osservato dopo rilascio | chiudi monitor |
| FAILED / CANCELED | cleanup/esito accertato | azioni effettive controller, HOLD |
| ROLLED_BACK / INTERRUPTED | record boot osservato | riconcilia, HOLD |

Disconnessione/riconnessione è stato di trasporto del browser, non stato dispositivo. Usare l'ultima lettura marcata non attuale, disabilitare azioni e chiedere riconnessione/login se necessario. Reboot richiede conferma esplicita, non parte da 100% o da perdita rete. Mantiene l'acknowledge SPEC 05 esistente (automatico soltanto dopo conferma esplicita e readback CONFIRMED/can_ack; nessun rilascio automatico).

## 4. Web e LCD

Web: pannello dedicato nello stesso Report Manager, sovrapposizione/pagina interna senza secondo server. Stili attuali, non redesign. Apertura quando operazione inizia, riapribile dalla scheda Firmware e automaticamente se un nuovo GET rileva active o boot da riconciliare. Titolo 'Aggiornamento firmware'; fase principale, progresso/byte reali, versione attuale/target/sorgente; avviso 'Non scollegare la chiavetta'; azioni pertinenti in un unico punto, non duplicate nel pannello tecnico. Non chiamare mutazioni su refresh. Polling separato da secureExclusive/secureBusy e fetch upload pendente, 1 richiesta alla volta ogni 1 s proposto, backoff fino a 5 s su errore, stop quando non necessario. Secondo tab autenticato vede lo stato ma non ottiene lease. In caso di token perso seguire recupero esistente, non conservarlo in localStorage. 202 pull non significa successo. Timeout UI non significa fallimento certo: riconciliare GET. 100% + VERIFYING = trasferimento completo ma non verificato.

LCD 160x80: layout orizzontale, quattro fasce proposte: y=0–13 'AGGIORNAMENTO', y=15–33 fase, y=37–55 percentuale grande + barra sottile, y=64–79 'NON SCOLLEGARE'. Per fase non numerica, testo breve: 'VERIFICA', 'RIAVVIA DA WEB', 'CONFERMA DA WEB', 'ROLLBACK', 'ERRORE', 'USB IN PAUSA'. Niente testo segreto; verificare larghezze con font effettivo e rotazione. Ridisegnare solo fasce cambiate; invalidare cache al cambio modo. Priorità monitor su screensaver durante HOLD OTA attivo o esito da riconciliare; luminosità normale configurata. Non forzare massimo. Render nel task HTTP già proprietario display, cadenza tick 500 ms; nessun accesso GPIO/SPI dal worker. Se problema rete, mostrare stato reale e, a fine cleanup, consentire normale AP recovery; non nascondere per sempre credenziali/indirizzo quando serve riconnettersi. Ritorno a schermata acquisizione solo quando owner USB_HOST accertato. Il mockup è grafico, non un test.

## 5. Piano di implementazione con gate

P0 — prototipo e audit (bloccante): inventory di tutti gli accessi a stage/maintenance, sessione/ownership, NVS e rendering, incluso task deadline e callback; controllare API async e lifetime ESP-IDF 5.5.4, socket budget; provare task/GET/LCD concorrenti con trasferimento sintetico rallentato senza flash. Definire e documentare lock order e sequenza handback, misurare stack/heap. Nessuna produzione fino al PASS P0.

P1 — modello puro: nuovo ota_monitor_policy.hpp e test host (schema, percentuale/monotonicità, phase/outcome, boot mapping, cancellation arbitration, default deny busy routes, reset/seq). Integrare snapshot in GET firmware preservando compatibilità; test statici route inventory e JSON bounded. Nessun cambiamento ai gate OtaStage. Test zero total, max 3 MiB, overflow, unknown source e op_id diverso.

P2 — coordinatore e manuale: implementare worker e mailbox, job admission/rollback/cleanup e fast path; async upload in C3 soltanto, legacy probe C1/C2 invariato; verificare rifiuto delle route e scadenza/revoca durante ogni fase. Iniettare errori task/queue/async begin, buffer, socket recv, abort, flash write/end, guard timeout e cancel race. Dopo trasferimento corretto confronto byte/hash/versione e slot attivo immutato. Test native + C3 compile + regressioni legacy.

P3 — pull: adattare manifest/open/stream a guard callback del worker, senza accessi diretti a c3 state fuori task HTTP; stessa allowlist host, TLS CA/hostname/date, 4KiB, digest/version pin, nessun URL arbitrario; TLS cleanup prima di firma. 202 job id; fallimento manifest/connessione conserva HOLD, nessuna promozione. Test timeout, redirect, TLS, NTP, hash, firma, release changed, dati troncati e disconnessione. Check release in acquisizione resta read-only.

P4 — UI Web/LCD: device.js polling e rendering, mockup allineato e CSS/generatore; test browser manual/pull con ritardi, refresh/reopen, secondo browser, non-admin, token perso, 100% ancora verifica, errori, riavvio, conferma/ack e rilascio separato. field_lcd.hpp nuova vista/cache, route tick e wake, test layout/rotazione e compile tutte configurazioni rilevanti. Non introdurre percentuali sintetiche in produzione.

P5 — collaudo fisico PC_TEST_ONLY: installare una volta il firmware monitor con OTA manuale (non è possibile osservare quella installazione con firmware ancora non in esecuzione). Raccogliere /api/status, /api/admin/firmware e NTP; test OTA manuale osservabile usando versione successiva firmata, poi release distinta preparata localmente con i due asset firmati. Prima di pubblicazione richiede PASS monitor fisico e autorizzazione esplicita. Eseguire prove su PC/SD sacrificabile, A→B→A, loss rete, cancel, expiry, reboot non richiesto assente, rollback, riconciliazione e ripristino acquisizione, persistenza impostazioni/NTP/SMB. Non usare TL2310 prima del gate dedicato.

### Criteri misurabili proposti (non ancora validati su hardware)

- Trasferimento rallentato >=20 s: almeno 5 snapshot con byte distinti, nessuna regressione, Web risponde durante upload e pull; 100% solo dopo tutti i write.
- Poll singolo ogni 1 s: p95 risposta GET <=1 s su LAN di prova, nessuna attesa del lock lungo; LCD mostra nuovo progresso entro 2 s in trasferimento ordinario, nessun flicker evidente. Distinguere brevi finestre flash/crypto da blocco permanente; documentare max e p95. Valori sono obiettivi di collaudo proposti, non misure.
- Misurare baseline e picco durante TLS/finish, heap minimo e largest internal block, high-water mark task HTTP/worker, durata guardia/flash, timeout e socket occupati; zero watchdog, overflow, crash, leak progressivo su cicli ripetuti. Soglia stack/heap da fissare dopo P0 in base a consumi reali, non ridurre protezioni per raggiungerla. Rispetto dei limiti esistenti 10/180/300/120 s; documentare eventuale overshoot del singolo I/O bounded.
- Test di concorrenza: tutti i POST non ammessi 409/403, GET stato non causa storage IO, nessuna seconda istanza stage, nessuna promozione dopo cancel/revoca, nessun ritorno USB automatico, boot selected immutato fino a comando reboot. Misurare anche cleanup async senza socket persi.
- CI host/native, firmware C3, browser e regressioni esistenti PASS; evidenza hardware separata. Registrare commit, BIN SHA, versione/slot, risultati e blocker in HANDOFF.

Riferimento API: https://docs.espressif.com/projects/esp-idf/en/release-v5.5/esp32s3/api-reference/protocols/esp_http_server.html ; verificare implementazione fissata v5.5.4 prima di P2.
