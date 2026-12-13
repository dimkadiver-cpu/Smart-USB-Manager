# SPEC 06 — Collaudo fisico del monitor OTA Web/LCD (PC_TEST_ONLY)

13/12/2026. Candidato sul branch feature/github-release-ota. Non autorizza TL2310, merge o release produttiva. Complementare a [SPEC 05 PC validation](2026-12-13-spec05-integrated-pc-validation.md). Non ripetere una migrazione seriale su dispositivo già configurato.

## 1. Prerequisiti e installazione iniziale

- Verificare il commit codice effettivo e CI firmware/browser **tutte verdi**. Candidato codice al momento della redazione: `5ff691db35d33a94223716b2358710b1fd31dd74`; se viene corretto, usare il nuovo SHA verificato, non quello del documento.
- Collegare solo a PC, microSD FAT32 sacrificabile con marker C3-PC-TEST, copie indipendenti di fixture e nessun lavoro pendente. Conservare file, credenziali/NVS, partizioni e chiavi; nessun erase.
- Registrare stato reale corrente da LCD e `curl.exe --noproxy "*" http://IP-MOSTRATO/api/status`. In Impostazioni → Sistema e diagnostica, verificare versione/slot attivo e selezionato, fase, error/HOLD, NTP. Non assumere slot B dalla precedente conferma verbale. Prima di ogni update, espulsione sicura Windows + consultazione qualificata oppure HOLD riconciliato.
- Build locale con ESP-IDF 5.5.4 e le chiavi RSA-3072 esistenti, fuori dal repository. In ambiente ESP-IDF sul PC, dal clone aggiornato con fast-forward:
  ```powershell
  git fetch origin
  git switch feature/github-release-ota
  git pull --ff-only
  python firmware/tools/build_c3_package.py --commit SHA_CODICE_VERIFICATO --signing-key PERCORSO_PEM_PRIVATO_ESISTENTE --public-key PERCORSO_PEM_PUBBLICO_ESISTENTE --work-dir NUOVA_CARTELLA_PRIVATA_SENZA_SPAZI
  ```
  Sostituire i segnaposto; non generare una nuova chiave, non usare fixture CI, non condividere PEM privato o pacchetto completo. Verificare manifest PC_TEST_ONLY, SHA-256, firma e identità del BIN.
- Installare **una volta** via OTA manuale già funzionante: selezionare BIN, manutenzione, upload/verifica, riavvio esplicito, nuovo login, conferma/ack e rilascio esplicito quando ammesso. Il monitor nuovo non può osservare la sua prima installazione perché il firmware in esecuzione è ancora quello vecchio. Non usare il prototipo separato P0.
- Rileggere versione effettiva, slot e stato USB; se il firmware non è VALID o la procedura non è riconciliata, STOP. Dopo ogni update riqualificare SD/PC secondo procedura esistente; review storia SMB se richiesta.

## 2. Prova monitor manuale prima di pubblicare qualunque release

Per ridurre build e riavvii intermedi, è possibile usare lo stesso BIN firmato del monitor per una sola prova di staging manuale, senza selezionare o riavviare lo slot. L'upload manuale esistente non impone versione diversa; il check/pull GitHub sì. Se si vuole provare anche il reboot manuale con il monitor già attivo, usare un secondo candidato firmato e identificabile, oppure eseguirlo nel ciclo A→B→A successivo. Non dichiarare prova manuale reboot eseguita se ci si limita allo staging.

| Passo | Azione | Evidenza attesa |
|---|---|---|
| M1 | Da acquisizione sicura, aprire consultazione PC e confermare manutenzione + BIN. Se il trasferimento LAN è troppo veloce, usare throttling del browser autorizzato; non modificare firmware o dati. | Compare monitor; LCD AGGIORNAMENTO, CARICAMENTO, percentuale reale; USB/FAT non esposte. |
| M2 | Osservare una prova rallentata >=20 s, almeno cinque campioni distinti durante trasferimento. Aprire/chiudere monitor e una seconda scheda con cookie già valido. | GET firmware risponde mentre POST upload è in corso; progress monotono su bytes_written, non byte inviati dal browser. Nessuna seconda mutazione su reopen. Nuovo login da altro browser bloccato durante job per mantenere l'unica sessione C3. |
| M3 | Alla fine del trasferimento controllare stato. | 100% significa tutti i write accettati, non firma valida. Fase VERIFYING (può essere breve), poi VERIFIED solo dopo verifica, guardia finale e cleanup. HTTP 202 significa trasferimento ricevuto, non autorizzazione al reboot. Slot attivo/selezionato invariato. |
| M4 | Annullare la staging verificata, senza riavvio. | CANCELED, HOLD conservato, can_release solo se controller lo ammette, nessuna modifica automatica di USB. Rilasciare esplicitamente quando sicuro. |
| M5 | Nuovo upload, annullare durante progress. | 202 richiesta annullamento legata a op_id; stato resta attivo finché cleanup non confermato, poi CANCELED/HOLD. Nessun reboot. |
| M6 | Provare interruzione upload (chiusura connessione/tab, oppure perdita Wi-Fi controllata; non togliere alimentazione durante scrittura). | Ultima lettura non attuale nel browser; al rientro esito reale, immagine corrente invariata, HOLD mantenuto e nessuna nuova operazione automatica. Se cookie/token persi, seguire login/riconciliazione dopo termine job. |

Verificare fisicamente LCD orientamento, leggibilità, percentuale, frequenza di aggiornamento, assenza di flicker problematico, luminosità normale durante OTA e ritorno alla schermata operativa dopo owner USB_HOST. Dopo errore e fine cleanup il percorso AP deve rimanere accessibile.

## 3. Prova NTP e GitHub pull (solo dopo PASS monitor fisico)

- Confermare `clock_ready=true` e ora plausibile, fonte DHCP o server manuale autorizzato. Testare NTP assente/non raggiungibile: check rifiutato con TLS_CLOCK_REQUIRED, nessun distacco o staging. Non aggirare TLS/hostname/data.
- Preparare una nuova versione distinta del firmware monitor, firmarla sul PC con la chiave esistente e verificare il pacchetto. Nessuna release da ogni commit. Solo dopo autorizzazione esplicita, preparare i due asset:
  ```powershell
  python firmware/tools/prepare_c3_release.py --package PERCORSO_PACKAGE_VERIFICATO --public-key PERCORSO_PEM_PUBBLICO_ESISTENTE --output NUOVA_CARTELLA_ASSET
  ```
  Pubblicare manualmente solo `smart_usb_manager.bin` e `smartusb-ota.txt` sul tag `c3-<12 SHA>` come latest non prerelease, con indicazione PC_TEST_ONLY. Non pubblicare chiave privata, NVS, CSV, token o l'intero pacchetto. Nessuna pubblicazione è eseguita da questa checklist.
- In acquisizione, eseguire check esplicito: versione/dimensione previste e owner USB_HOST invariato. Provare versione corrente (nessun update proposto) quando praticabile.
- Espulsione sicura Windows + consultazione qualificata, confermare download; monitor Web e LCD mostrano manifest, connessione, byte scritti, verifica e attesa riavvio. Rifiutare altri POST, secondo update e ritorno USB durante job. HTTP 202 non significa verificato.
- Dopo VERIFIED confrontare SHA-256 e target con manifest; nessuna selezione slot finché non si conferma il riavvio. Confermare reboot, riconnettersi, login, PENDING_VERIFY e countdown reale, conferma firmware/ack. Non inventare progress, source o op_id dopo reboot. Verificare versione e slot attesi, impostazioni/NTP persistenti, eventuale review SMB, ritorno esplicito in acquisizione.
- Eseguire seconda direzione A→B→A e prova mancata conferma entro 120 s soltanto su PC/SD di prova con immagini note e procedura di recupero. Rollback deve riportare precedente versione senza rilascio automatico. Se precedente firmware non include monitor, usare status OTA/UI legacy (limite normale, non simulare monitor nel firmware precedente).

## 4. Errori, risorse e criteri di accettazione

Per prove su asset alterati/manifest/digest/firma non validi, utilizzare fixture controllate di collaudo; non pubblicare una release latest intenzionalmente corrotta su repository usato da unità operative. Se test reale richiede strumentazione non disponibile, lasciare NOT-RUN. La build ordinaria non espone endpoint di fault injection.

| Controllo | Evidenza da raccogliere |
|---|---|
| Rete/clock/lease | NTP mancante, perdita STA/IP, scadenza reale; nessun write successivo oltre I/O in corso e nessuna promozione dopo revoca. |
| Doppie operazioni | Secondo upload/pull, reboot, return, SMB, modifica rete/NTP bloccati durante job; cancel con op_id corretto e token, nessuna autorità dal monitor. |
| Verifica | Immagine/digest/versione/firma errati rifiutati; boot selected invariato. Test host e fixture CI non equivalgono a prova fisica. |
| Reattività | Per trasferimento rallentato >=20 s: almeno 5 progress distinti, nessuna regressione; GET p95 <=1 s come obiettivo, LCD nuovo avanzamento entro 2 s come obiettivo. Annotare tempi reali e scostamenti. |
| Risorse | GET admin monitor.metrics: guard_calls, guard_failures, guard_max_ms, samples, worker_stack_hwm, heap_free_sample_min, largest_internal_sample_min, heap_min_boot, http_stack_hwm. Minimi campionati non sono minimi matematici esatti; heap_min_boot è dal boot, non solo dal job. Confrontare upload/TLS/finish e cicli successivi; zero watchdog, crash, leak progressivo o esaurimento socket. |
| Limiti | Guard RPC 1 s, idle OtaStage 10 s, totale 180 s dall'ammissione (include manifest/TLS), lease 300 s al massimo ma sessione admin può scadere prima, conferma boot 120 s. Un singolo I/O bloccante già in corso può ritardare cleanup; misurare, non promettere hard real-time. |

Per raccogliere JSON admin **senza copiare cookie/token/password**, dalla console del browser già autenticato sulla chiavetta:
```js
await (await fetch("/api/admin/firmware", {cache:"no-store"})).json()
```
Registrare snapshot durante e a fine job prima del reboot (le metriche RAM non persistono), Network timing delle richieste GET già eseguite dal monitor, foto LCD e stato pubblico /api/status. Non avviare polling aggressivo aggiuntivo; annotare se si usa throttling. Riportare commit, BIN SHA, versione/slot, fonte NTP, prove PASS/FAIL/NOT-RUN e blocker nel handoff.

**Gate ancora aperti:** nessuna prova fisica di questo candidato, nessuna prova reale GitHub TLS, nessuna misura di risorse del worker sul T-Dongle-S3, nessuna release firmata pubblicata. Il gate TL2310 resta indipendente e non autorizzato. Non dichiarare pronto per produzione sulla sola base della CI.
