# Piano di implementazione — Smart USB Manager

- Data aggiornamento: 2026-12-04
- Versione: 1.5-plan
- Baseline documentale precedente: 573c8265f05ee291cab0d650832d92faaec93cb3
- Requisiti: [SPEC 01 v1.7](../specs/01-smart-usb-manager.md) e [SPEC 02 v0.5](../specs/02-report-manager.md)
- [Handoff](../HANDOFF.md) · [Mockup interattivo aggiornato](../mockups/smart-usb-manager.html)
- Stato aggiornato 2026-12-05: fase A software completata sul branch `feature/firmware-foundation` (CI finale PASS); gate fisici NON ESEGUITI, C1–D produttivi non avviati. [Report fase A](../phase-a-pre-hardware.md) · [Gate hardware](../../hardware/gates.md). Main invariato. Aggiornamento di avanzamento, senza modifica di requisiti o versione del piano.

## 1. Strategia

Un solo progetto ESP-IDF, esteso per incrementi. Obiettivo prioritario: sostituire la rimozione fisica della chiavetta. Non anticipare il prodotto completo prima di verificare MSC e handoff sul TL2310. Consentire sviluppo locale anche se la rete SMB non è disponibile; ogni gate blocca le funzionalità pertinenti, tutti i gate applicabili e SPEC 02 bloccano il rilascio completo.

Non sviluppare parser Hach nel firmware, cumulativo grezzo, sessioni utente o applicative, gestione utenti, scheduler multipli, cataloghi o framework di sincronizzazione. Non modificare mockup, licenza, visibilità o main senza richiesta.

## 2. PRE-HARDWARE — Lavoro eseguibile subito

### A1 — Build minima riproducibile
- [x] Creare branch di implementazione dalla SPEC aggiornata, quando autorizzato; un solo progetto firmware/ con CMake, sdkconfig.defaults, main e dipendenze fissate.
- [x] Target esp32s3, ESP-IDF e esp_tinyusb compatibili. Candidati della revisione precedente: ESP-IDF 5.5.4 ed esp_tinyusb 2.4.0, da verificare, non versioni imposte. Fissare toolchain e lockfile. Nessuna PSRAM presunta.
- [x] Prima build effettiva, istruzioni Windows/flash BOOT e una CI semplice se disponibile, con artefatti BIN, bootloader, partition table, flasher_args, hash, commit e log size. Nessuna pubblicazione automatica o credenziale in CI.
- [ ] Verificare pinout LILYGO standard: candidati SDMMC CLK12/CMD16/D0 14/D1 17/D2 21/D3 18; APA102 DAT40/CLK39, BOOT0, UART TX43/RX44; controllare LCD e revisione effettiva prima dell'uso. Documentazione/pinout candidato verificati; verifica fisica rinviata al gate 1 (non impedisce uscita A software).

### A2 — PoC USB/SD e pagina minimale
- [x] Adattare esempio MSC ufficiale con SD, nessun doppio mount e auto-format disattivata.
- [x] Coordinatore minimo: NONE/USB_HOST/FIRMWARE; stato globale, operazione attiva e conferme reali. Eventi tardivi non riabilitano storage.
- [x] Wi-Fi di prova, endpoint status, comando esplicito di consultazione/ritorno, download semplice solo quando FIRMWARE. Handoff sperimentale in build/procedura di test su dati non produttivi.
- [x] Diagnostica USB, mount/unmount, reset, heap minimo e blocco maggiore, stack; non presumere console USB Serial/JTAG disponibile durante MSC (PHY condivisa). HTTP o UART documentata come alternativa.
- [x] Test logici mirati: conflitti, mount fallito, accesso negato a proprietà errata, ritorno dopo chiusura I/O; fake solo nei test.
- [x] Compilare e documentare artefatto e istruzioni di prova. Niente UI definitiva, configurazione estesa, display completo, recovery generale o SMB integrato obbligatorio in questa prima build.

### A3 — Preparazione parallela, non bloccante
- [x] Verificare compilazione libsmb2 con ESP-IDF e licenze; comando di prova separato nello stesso progetto, senza connettersi alla rete reale dalla CI.
- [x] Preparare test sintetici per chiusura con payload elaborato, collisioni, retry e interruzioni; non inventare schema analitico.
- [x] Preparare una checklist hardware/gates.md e istruzioni bring-up. Annotare commit, versione toolchain, PASS/FAIL/PARTIAL/BLOCKED/NOT-RUN ed evidenze.
- [ ] Se disponibili prima del dongle: prova chiavetta normale su TL2310, ricreazione file, misure senza USB, esportazione manuale e CSV anonimizzato; raccogliere requisiti SMB non sensibili. Prove precedenti su chiavetta normale parziali; completare al gate 2/4, opzionale prima dell'hardware.

**Uscita A:** build PoC USB/SD/web riuscita e riproducibile, esiti test e guida flash. Eventuali altre build/test separati esplicitati. Nessuna dichiarazione di funzionamento fisico. **Uscita A software soddisfatta:** [CI 47544129199](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47544129199), commit sorgente `76d8cc53fdab687f6b3a29c72f49b29b0be1e70c`; prove fisiche ancora bloccate.

## 3. HARDWARE REQUIRED — Rischi fondamentali

Utilizzare microSD di test FAT32, chiavetta normale di riferimento, PC Windows, dongle reale, TL2310 in finestra di test, barcode collegato e, per SMB, share autorizzata. Niente dati insostituibili. Prima flash e verifica su PC; backup firmware originario solo se utile e autorizzato, non in repository. Non usare erase-flash come soluzione predefinita.

### Gate 1 — Scheda, SD e alimentazione
- [ ] Confermare revisione, flash/PSRAM, pin, SD, boot e procedura di recupero. Lettura/scrittura di prova con proprietà firmware.
- [ ] Verificare alimentazione dalla porta Hach sotto scrittura SD, Wi-Fi e barcode, brownout/reset e tensione/assorbimento ove misurabili.
- [ ] Misurare risorse in condizioni reali. Completare carico integrato al gate 5 se inizialmente parziale.
- PASS: scheda e SD funzionanti, recupero noto, stabilità e risorse sufficienti per il carico provato.

### Gate 2 — MSC e CSV
- [ ] Prima PC: enumerazione, un volume, scrittura/lettura, espulsione, persistenza e hash.
- [ ] Baseline chiavetta normale sul TL2310 (Continue file, percorso, più misure, riaccensione). Confronto con dongle: elenco indipendente delle misure attese e file sentinella in Backup.
- [ ] Ispezione dati senza mount concorrente; acquisire struttura reale CSV anonimizzata.
- PASS: riconoscimento, persistenza, nessuna perdita/duplicazione imputabile al dongle, alterazione archivio o corruzione.

### Gate 3 — Handoff (bloccante per la consultazione)
- [ ] Verificare API/eventi TinyUSB fissati, auto-mount, I/O tardivi, gestione cache host; distinguere host PC cooperante e Hach.
- [ ] Provare fine misura → revoca host verificata → mount firmware → lettura → flush/unmount → USB disponibile. Inattività/ritardo/detach da soli non dimostrano flush host.
- [ ] Provare ritorno senza archiviazione, poi nuove misure nello stesso CSV.
- [ ] Spostare un CSV di test con copia verificata o rename recuperabile; logger senza CSV, ritorno USB, nuova misura; verificare nome, contenuto, assenza di riesportazione ambigua.
- [ ] Provare misura senza USB, recupero dalla memoria interna/esportazione manuale. Definire comportamento supportato.
- [ ] Ripetere almeno 20 cicli proposti con più accensioni, archiviazione e ritorno semplice; verificare record attesi, originali e assenza riavvii Hach.
- PASS: procedura ripetibile sufficientemente sicura; esclusività e persistenza dimostrate nelle condizioni supportate. Se cache o ricreazione restano irrisolte, STOP consultazione/chiusura; non forzare l'handoff.

Gate 1–3 precedono l'implementazione produttiva locale. I lavori indipendenti possono proseguire senza dichiarare i gate superati.

## 4. Sviluppo funzionale per incrementi

### C1 — Accesso ai file e stato globale (gate 1–3)
- [ ] Consolidare MSC, Wi-Fi e coordinatore dalla PoC; nessuna lettura FAT in acquisizione.
- [ ] Elenco CSV, download limitato/streaming, status globale e polling semplice. Tutti i browser vedono modalità e file correnti. Selezioni locali; niente identificazione utente.
- [ ] API indicative: GET /api/status, GET /api/files, GET /api/files/download; POST /api/consult, /api/return. POST /api/archive in C2, /api/backup/run e /api/backup/test in C3. Non simulare successo.
- [ ] Riferimento tecnico alla revisione dei CSV, invalidato dopo ritorno USB/chiusura/riavvio; impedire richieste obsolete. Comandi incompatibili respinti (es. 409); risposta accepted distinta dall'esito finale. Nessun path arbitrario.
- [ ] Ritorno manuale/automatico configurabile, timeout monotono e segnali di attività del browser anche durante elaborazione locale. Polling passivo non rinnova. Download con timeout e chiusura risorse.
- [ ] Test due PC, stato globale, richieste contemporanee, ritorno con download interrotto, perdita rete e mount fallito.

### C2 — Chiusura locale (gate 3)
- [ ] Struttura Backup/anno/mese/Originali, nessuna entità sessione, collisioni case-insensitive gestite senza sovrascrittura. Tutti i CSV ammessi archiviati, non solo quelli selezionati.
- [ ] Definire contratto minimo con SPEC 02: revisione input, schema/versione/intestazione CSV elaborato, payload confermato e correzioni puntuali ID, zero risultati esplicito, data effettiva della misura e dimensione massima. Il firmware assegna a tutti gli originali interi e al cumulativo il mese locale della chiusura accettata, fissato nel lavoro persistente anche per retry/recupero. Nessuna suddivisione per data misura. Fixture sintetiche per test; definire gestione clock assente prima dell'uso reale.
- [ ] Un solo lavoro persistente, payload elaborato e destinazioni stabili prima di modifiche. Verificare disponibilità spazio, nomi, hash e condizioni attuali.
- [ ] Spostare direttamente nella destinazione definitiva, con rename soltanto se collaudato per recupero, altrimenti copia/flush/lettura verificata e rimozione sorgente. Originali byte-identici salvo correzioni esplicite dell'ID campione. Per file corretti, validare il contratto di sostituzione puntuale su CSV reale; mantenere sorgente fino a pubblicazione verificata, preservare valori analitici e ogni altro campo, rifiutare modifiche non autorizzate. Persistenza e recovery della correzione con lo stesso lavoro di chiusura, nessun audit permanente.
- [ ] Accorpare righe elaborate al cumulativo; intestazione unica. Iniziare con temporaneo streaming del vecchio cumulativo più nuove righe e pubblicazione recuperabile; non rileggere i grezzi per ricostruire risultati. Nessun append cieco dopo reset.
- [ ] Confermare chiusura solo a originali e risultati persistiti, logger priva dei CSV archiviati; restituzione USB. Backup non blocca il commit locale.
- [ ] Recovery minimo: riconciliare stesso lavoro/payload e riscontri, nessuna doppia aggiunta. Test power cut prima/dopo trasferimento originale, rimozione sorgente, pubblicazione cumulativo e conferma; retry HTTP, due PC, pagina obsoleta, zero risultati, assenza payload, conflitto, SD piena e ora non attendibile. Testare misure del mese precedente archiviate nel corrente, file a cavallo di mese conservato intero e retry dopo cambio mese con destinazione invariata.
- Uscita: percorso verificato con risultati sintetici, non prodotto analitico completo. SPEC 02 necessaria per uso reale.

### C3 — Backup mensile e pulizia (gate 4)
Gate 4 può essere eseguito parallelamente a C1/C2 quando rete disponibile:
- [ ] Verificare su share autorizzata dialect, autenticazione, signing/cifratura e permessi; account limitato, nessun downgrade SMB1.
- [ ] Copia file temporaneo, chiusura, lettura remota e verifica hash, pubblicazione e recupero manuale. Verificare conflitti, rename, interruzioni, DNS/connect e timeout di tutte le fasi. Misurare heap/stack, throughput e uscita controllata. PASS solo con rete reale autorizzata e risorse sufficienti.

Implementazione:
- [ ] Giorno 1–28 configurabile, default proposto 5, backup dei mesi conclusi dovuti (anche arretrati); manuale per mesi conclusi. Controllo all'apertura e durante consultazione/archiviazione, mai commutazione USB autonoma. Nessuno scheduler giornaliero o settimanale.
- [ ] Copiare cartella completa originali + cumulativo nel percorso SMB completo configurato per il dongle, aggiungendo solo anno/mese; unico trasferimento seriale con riscontro minimo per file/mese e destinazione, non sync engine. Riconciliare temporanei, non sovrascrivere conflitti. Nuova destinazione invalida le precedenti conferme. Timeout/stop sicuro, stato pendente e retry alla prossima occasione.
- [ ] Solo dopo gate 4 e test recovery: aggiungere opzione pulizia disattivata di default. Verifica integrale della versione corrente, registrare conferma prima di cancellare. Mai logger, mese corrente, lavori incompleti o cancellazioni remote. Ripresa prudente dopo reset; se remoto non verificabile, stop. Non riaprire mesi per misure tardive; bloccare e segnalare eventuali conflitti anomali con mesi già rimossi, senza sovrascriverli.
- [ ] Test giorno di scadenza, arretrati, mese corrente escluso, server offline, copia incompleta, conflitto, cambio destinazione, interruzione cleanup, ripristino manuale da SMB. Backup verificato non equivale a garanzia di futura disponibilità del server.

### C4 — Interfaccia, configurazione e sicurezza
- [x] Aggiornare il mockup dimostrativo mantenendo lo stile: top bar, Misurazioni, Archivio, ingranaggio, stato globale; niente redesign e niente simulazioni in produzione.
- [ ] Pannello unico admin: Wi-Fi/AP protetto, NTP, sede/nome/modello/cespite, cartella acquisizione, ritorno e timeout, backup e pulizia, display/LED/branding/tema, diagnostica e import/export senza segreti. Sezioni operatori e stampa integrate da SPEC 02.
- [ ] NVS cifrata, provisioning e trasporto admin protetti, password non restituita, validazione input/CSRF/origin, no credenziali in log; rete autorizzata per operazioni condivise o protezione operativa se IT la richiede. Nessuna eFuse senza procedura approvata. Test isolamento, password errata, richieste non autorizzate e path traversal.
- [ ] Display/LED stati coerenti; pulsante breve/3 s/10 s al rilascio; logo browser in formato limitato; avviso SD e spazio cached esplicito. Test BOOT e risparmio.
- [ ] Funzioni accessorie dopo il percorso principale; nessun account o meccanismo proprietario browser.

### D — SPEC 02 e integrazione

Aggiornamento requisiti 2026-12-07: schema base Hach osservato nella SPEC 02 v0.5, ID report da Commento:, NTU fissa con validazione unità risultato e senza conversioni. Sviluppo/test browser isolati con fixture non produttive possibili su incarico esplicito; non anticipare integrazione o rilassare gate fisici. Attività preparatoria autorizzata: core JavaScript isolato in [report-manager/](../../report-manager/README.md), parser e motore con test sintetici; non equivale a completare D o l'integrazione. 24/24 test PASS anche in [Node CI](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47818568090); nessun gate fisico superato.
- [ ] Implementare impostazioni reali con validazione atomica prima di modificare stato, NVS protetta, gestione credenziali e import/export senza segreti; collaudare display/LED, soglia SD, timer e backup. Mockup: bozze multi-categoria, conferma scarto, salvataggio locale best effort, import/export e reset demo; non riutilizzare persistenza browser o autenticazione demo nel firmware.
- [ ] Implementare apertura in sola lettura dei CSV archiviati e ricerca ID sui cumulativi locali, mese/tutti i mesi, senza ricalcolare i valori storici. Scansione sequenziale e limiti di memoria, annullamento, errore parziale, mesi solo rete esclusi. Testare ID con zeri iniziali, occorrenze ripetute, date misura diverse dal mese archivio, nessun risultato, file non leggibile, ritorno e cleanup. Mockup dimostrativo aggiornato; funzionalità produttiva non implementata.
- [ ] Completare i casi Hach non osservati (errori, log, varianti, operatore misura) e il contratto della [SPEC 02](../specs/02-report-manager.md) su CSV reale anonimizzato. Vista Misurazioni e pannello admin già aggiornati nel mockup; verificare i flussi nel browser prima della UI produttiva.
- [ ] Implementare nel browser apertura singolo/tutti, raggruppamento duplicati, QC10 più vicino al target e QC02 prima valida, override manuale, soglie QC e campioni, LOQ/decimali, anomalie, ordinamento originale/crescente con anomalie in fondo, editing ID e valori. Selezione report indipendente dalla selezione celle. Mapping operatore e identificazione strumento; pannello admin comune. Schema CSV v1 definito in SPEC 02 §8; mese archiviazione già deciso. Integrare serializzatore e validare contratto chiusura. Testare riordinamento dopo correzioni, duplicati, limiti e parsing errori.
- [ ] Report grafico, stampa A4, PDF tramite browser/Windows, copia stile Excel (click/drag, Shift+click, Ctrl+C, intestazione colonna) e pulsanti risultati/tabella; preservare celle vuote e ordine nel range, formato TSV per più colonne. Test sul gestionale reale. Verificare stampante aziendale reale; IP diretto solo se necessario, niente PowerShell o driver ESP32.
- [ ] Integrare comando unico di chiusura con payload finale e correzioni ID, convalida revisione, esito persistito. Test ID persistito solo nel campo corretto, NTU manuale solo nell'elaborato, record esclusi conservati, rifiuto sorgenti obsolete, reset durante correzione. Test che selezionare pochi risultati non escluda originali; più file, più operatori, zero selezioni esplicite, doppio clic e retry.

## 5. Gate 5 — Integrazione e collaudo finale

- [ ] Stesso firmware con MSC, Wi-Fi/HTTP, display, sicurezza, archiviazione e SMB; proprietà SD esclusiva. Ripetere 20 cicli proposti e prova prolungata (almeno 4 ore proposte, da adattare al lavoro effettivo).
- [ ] Risorse: heap interno libero/minimo/blocco maggiore, DMA, stack high-water mark, flash, tempi e throughput. Misurare acquisizione, consultazione, copia, backup, ritorno, riconnessione e HTTPS; fissare margini e timeout dai dati, non dalla SRAM nominale. Buffer iniziale 4 KiB, polling 2 s e budget backup 60 s soltanto candidati sperimentali, da validare. Nessuna attesa indefinita o allocazione fallita.
- [ ] Collaudo guasti e recupero: interruzioni alimentazione e rete, retry, SD piena/assente, ora ignota, accessi multipli, cleanup, backup verificato e recupero manuale; niente formattazione automatica.
- [ ] Verificare criteri SPEC §10: nessun dato atteso mancante, duplicato introdotto, originale alterato fuori dalle correzioni ID autorizzate, CSV corrotto, doppio mount o riavvio Hach richiesto nell'handoff supportato. Evidenze indipendenti, non solo conteggi.
- [ ] Consegnare firmware identificato da commit e build, istruzioni installazione/recupero e uso quotidiano, limiti, decisioni aperte e report gate. Nessun rilascio operativo prima di evidenze e approvazione.

Un gate fallito richiede revisione circoscritta, non aggiramenti, cambio hardware preventivo o introduzione automatica di agenti PC. Non committare credenziali/dati reali. Le spunte della fase A attestano soltanto attività software documentate nel report fase A; nessun gate fisico è stato superato.

Aggiornamento collaudo browser 2026-12-07: adapter locale separato generato dal CSS del mockup e dal core JS, caricamento CSV da PC, tabella e interazioni di prova, stampa marcata COLLAUDO. Nessuna integrazione hardware, persistenza o rilascio. Test browser sintetico e 24/24 core PASS in [CI](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47819681294); collaudo con utente, clipboard/stampa effettivi e integrazione restano aperti.

Aggiornamento stampa 07/12/2026: layout A4 approvato SPEC 02 §9, anteprima locale e test browser/PDF. Nessuna integrazione hardware; stampa fisica da verificare.

CI [47842331382](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47842331382), commit sorgente 3b143269f27ae64852761d5cab0df2c78d9a1f7b: 24/24 core PASS, Chromium PASS, PDF A4 30 righe/1 pagina e 75 righe/3 pagine PASS (tutti gli ID una sola volta, numerazione pagine e header presenti, limite sinistro del testo 57.0 pt, circa 20.1 mm). [Artefatto HTML ZIP](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47842331382/artifacts/16070212183), SHA-256 e3240750a9cbd1503430696a597f7dcbab628569b9ede58699cc78dc737242a5, verificato anche dopo download; scadenza 06/01/2027. Verifiche fisiche stampa/foratura ancora aperte.

Aggiornamento cumulativo 07/12/2026: approvato operatore unico del report, SPEC 01 v1.7/SPEC 02 v0.5. Serializzatore browser isolato e test sintetici; nessuna archiviazione reale, revisione, recovery o UI produttiva. Lasciare aperte le attività di integrazione e gate fisici.
