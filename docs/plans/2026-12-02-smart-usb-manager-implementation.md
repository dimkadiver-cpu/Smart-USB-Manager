# Piano di implementazione — Smart USB Manager

- Data aggiornamento: 2026-12-11
- Versione: 1.9-plan
- Baseline documentale precedente: 573c8265f05ee291cab0d650832d92faaec93cb3
- Requisiti: [SPEC 01 v1.7](../specs/01-smart-usb-manager.md) e [SPEC 02 v0.5](../specs/02-report-manager.md)
- [Handoff](../HANDOFF.md) · [Mockup interattivo aggiornato](../mockups/smart-usb-manager.html)
- Stato aggiornato 2026-12-11: fase A software completata; candidato esteso avviato fisicamente e CI 48665843266 PASS. Gate 1–3 PARTIAL, gate 4 BLOCKED, gate 5 NOT-RUN. C1–D sperimentali anticipati, non produttivi. [Report fase A](../phase-a-pre-hardware.md) · [Gate hardware](../../hardware/gates.md) · [Handoff corrente](../HANDOFF.md). Main invariato.

## Revisione sequenza autorizzata — 2026-12-10

L'utente autorizza ad anticipare lo sviluppo verso un firmware quasi completo dopo i primi riscontri fisici separati USB MSC e HTTP. Questa revisione modifica l'ordine di sviluppo, non le SPEC, i criteri dei gate o l'autorizzazione al rilascio. Restare sul branch feature/firmware-foundation, nessun merge main. Le indicazioni storiche di non iniziare C1–D prima dei gate sono superate solo per preparazione/integrazione reversibile e test isolati come segue.

1. Conservare firmware PoC verificato come riferimento riproducibile; registrare commit, lock, SHA-256 dei BIN locali e stato reale. Prima di ogni nuovo flash conservare la build funzionante. Non abilitare nuove operazioni SD nel firmware usato per il primo collaudo Hach.
2. C4/D anticipabili: integrare mockup approvato (non ridisegnarlo), core browser V9 e layout stampa V8, configurazione validata, NVS e protezione admin, display/LED dopo verifica pin/revisione, stato e diagnostica reali. Funzioni prive di backend devono risultare indisponibili, non simulare successo. Test sintetici e regressione browser/firmware; non chiamare questa integrazione produttiva completata.
3. C1 anticipabile: contratti API e implementazione read-only con accesso esclusivamente in ownership FIRMWARE, revisione input, limiti/streaming, path ammessi, serializzazione, timeout, rifiuto stato obsoleto e test. Nessuna lettura FAT in USB_HOST/NONE; lasciare consultazione Hach disabilitata fino al gate 3. Mantenere PoC PC esplicito, non confonderlo con sicurezza host.
4. C2/D anticipabili in isolamento: contratto chiusura, payload cumulativo, correzioni ID, recovery e collisioni con fixture e test di interruzione. Nessuna chiusura/archiviazione/scrittura produttiva attivabile prima del gate 3 e della verifica del contratto SPEC 02/clock; niente cancellazioni automatiche. Integrare archivio read-only rispettando ownership e gate.
5. C3 anticipabile in isolamento: adattatore libsmb2 e test locali, timeout/errori, nessuna connessione non autorizzata, backup e pulizia reali bloccati fino al gate 4 e ai prerequisiti locali. Nessun segreto in Git; niente SMB1 o eFuse non approvate.
6. Ogni incremento deve avere build e test di regressione, evidenze e limiti dichiarati; se il gate fallisce, correggere il sottosistema interessato, non aggirare la protezione. Gate 5 e approvazione operativa obbligatori.

Priorità del prossimo giorno di laboratorio (11/12): usare PoC già funzionante e microSD FAT32 sacrificabile, completare preliminari PC e poi acquisizione Hach non produttiva. Non subordinare questa prova alla UI completa; non sostituire i test hardware con sviluppo. Nessun nuovo firmware integrato è dichiarato pronto per il campo in assenza di build/test.

## Evidenze fisiche — 2026-12-10 (riferite dall'operatore)

- Scheda etichettata T-Dongle-S3 standard, FCC ID 2ASYE-T-DONGLE-S3; revisione PCB e PSRAM non verificate. Prima accensione con alimentatore 5 V/1 A, display di fabbrica visibile.
- ROM bootloader accessibile su COM3, USB Serial/JTAG. esptool 5.7.0: ESP32-S3 QFN56 rev v0.2, flash 16 MiB quad, 3,3 V. Backup integrale di fabbrica 16777216 B, SHA-256 `f6b2e3a5731fb4fd2234a4974eb80f6ad4d0336b2d62e003b572bcfee16bf898`, verifica diretta digest matched; conservato sul PC, non in Git.
- ZIP CI 47544129199, sorgente 76d8cc53fdab687f6b3a29c72f49b29b0be1e70c: SHA-256 ZIP e 14 file del manifesto corrispondenti. Flash standard autorizzato: bootloader 20832 B a 0x0, partizioni 3072 B a 0x8000, app 319552 B a 0x10000; hash verificati da esptool. Nessun erase-flash integrale.
- Windows riconosce USB MSC e mostra il contenuto di una microSD exFAT. Solo osservazione di lettura/visibilità, non prova di scrittura o persistenza, né di mount locale exFAT/FAT32. Scheda con dati importanti esclusa dalle ulteriori prove.
- Clone Windows del branch a HEAD 7b8317d99274562d228670b762f7d95baff44fc9; ESP-IDF 5.5.4 attivo, build standard 319552 B PASS, build locale AP + handoff 911136 B PASS, 41% circa della partizione app disponibile. Hash BIN locale e lock effettivo non ancora registrati; nessuna affermazione di identità binaria con CI.
- Avvio PoC Wi-Fi senza SD confermato da browser a 192.168.4.1 e API status. Risposta: owner NONE, busy false, error true, heap_free 248408 B, heap_min 236188 B, largest_internal 200704 B, http_stack_hwm 5680 B, reset_reason 1, experimental_handoff true. Errore storage compatibile con SD assente. Log flash PoC non acquisito; esecuzione osservata tramite HTTP. Credenziale AP temporanea non pubblicata.
- Gate 1 PARTIAL; gate 2 PARTIAL (enumerazione/lettura PC exFAT); gate 3 PARTIAL limitatamente al prerequisito Wi-Fi/HTTP, handoff non eseguito; gate 4 BLOCKED, gate 5 NOT-RUN. Nessun gate fisico complessivo PASS. Mancano FAT32 sacrificabile, verifica recupero/risorse sotto carico, persistenza, Hach e rilascio host, SMB.

Prossima prova: microSD FAT32 dedicata, verifica PC scrittura/append/hash/espulsione/riconnessione, poi handoff PC controllato e ritorno. Solo dopo prerequisiti pertinenti, prova TL2310 in acquisizione con misure non produttive e confronto indipendente; nessun handoff Hach senza evidenza di flush/rilascio. Non usare dati insostituibili.

## Incremento OTA — decisione approvata, da avviare dopo il primo collaudo TL2310

Obiettivo: aggiornare il firmware compilato sul PC di casa caricando il solo BIN applicativo dal browser del PC del laboratorio, raggiunto tramite accesso remoto già autorizzato dall'operatore. Nessun servizio cloud, agente PC aggiuntivo, auto-update GitHub o pubblicazione Internet del dongle.

**Ordine vincolante:** (1) primo collaudo con il candidato attualmente installato, microSD sacrificabile e prerequisiti PC, poi acquisizione TL2310 non produttiva; consultazione Hach solo con rilascio/flush dimostrato; (2) raccolta evidenze e correzioni emerse; (3) definire e revisionare il contratto OTA, aggiornare SPEC 01 per le nuove funzioni e implementare C5 insieme al sottoinsieme C4 dispositivo/rete descritto di seguito; (4) flash USB di migrazione con nuovo bootloader/tabella partizioni, preservando la configurazione; (5) collaudare OTA su dispositivo non produttivo; (6) usare OTA per successive iterazioni da remoto. Non attendere la conclusione di tutti i gate per sviluppare OTA, ma non anticiparlo al primo collaudo. Non cambiare il firmware attuale per questa attività documentale.

### Allineamento C4 dispositivo + C5 OTA — unico candidato post-collaudo

Dopo il primo collaudo TL2310 (non prima), coordinare le correzioni emerse, il completamento dei controlli fisici già previsti da SPEC 01/mockup e OTA nella stessa finestra di sviluppo e nella stessa build di migrazione USB. Non introdurre nuovi requisiti grafici, non cambiare layout stampa V8, non riaprire l'intero C4 né subordinare OTA al completamento di C1–D produttivi. Mantenere modifiche e test separabili per sottosistema; se un difetto non critico del display ritarda OTA, rinviare la sola rifinitura dichiarandola aperta, senza saltare i prerequisiti di sicurezza.

- [ ] LCD: riprodurre le otto schermate del mockup originale (Acquisizione/USB PRONTA; Consultazione/USB IN PAUSA; Commutazione/ATTENDERE; Archiviazione/ARCHIVIAZIONE; Avvio/AVVIO; Configurazione/SETUP; Ripristino/RIPRISTINO; Errore/USB NON PRONTA). Intestazione, stato Wi-Fi/IP effettivo, indicazione SD, laboratorio/branding, colori e leggibilità su 160×80; niente stato simulato o indicazione di USB pronta non verificata. Gestire Wi-Fi assente come condizione trasversale. Aggiornamento automatico anche senza polling browser; evitare redraw inutili, blocchi I/O e reset. Verificare orientamento/offset fisici, font e testi lunghi. Conservare GPIO38 active-low.
- [ ] LED: verde acquisizione, blu consultazione, giallo attività, rosso errore, viola setup; avvio neutro come mockup, senza confondere proprietà SD con operazione effettiva. Pilotaggio e luminosità coerenti, opzione LED disattivato.
- [ ] Impostazioni C4 già previste: display sempre acceso oppure risparmio con timeout e luminosità ridotta; luminosità normale, rotazione 0°/180°, LED on/off e luminosità, branding/logo RGB565 limitato secondo SPEC. Collegare controlli reali al pannello admin esistente, salvare configurazione non segreta in NVS con validazione e default compatibili con rollback. Risparmio non deve interrompere acquisizione/servizi. Non inventare modalità display nuove rispetto al mockup.
- [ ] Pulsante fisico valutato al rilascio: breve <3 s controllo/risveglio display; 3–<10 s ritorno sicuro senza archiviare; ≥10 s setup protetto. Verificare BOOT/revisione, debounce e riavvio; nessuna azione distruttiva, nessuna interruzione scritture, nessun bypass ownership/flush. Non interferire con ingresso ROM bootloader.
- [ ] Rete e accesso admin: persistenza STA protetta, riconnessione, recupero AP protetto e accessibilità dopo reboot/rollback; realizzare insieme ai prerequisiti C5, non duplicare sistemi di impostazioni. Nessuna credenziale aziendale o LAN non autorizzata.
- [ ] Collaudo con microSD FAT32 sacrificabile: otto stati in condizioni realmente raggiungibili, luminosità/attenuazione/risveglio, LED e pulsante, riavvio e persistenza, regressione MSC/HTTP/report e risorse sotto carico. Stati non raggiungibili in sicurezza sul TL2310 vanno provati su fixture/PC o marcati BLOCKED, non forzati.
- [ ] Integrare C5 e questi incrementi C4 nel candidato di migrazione. Conservare build funzionante precedente, completare CI e test locali, effettuare un unico flash USB programmato se possibile; poi prove fisiche OTA, rollback e regressioni. Ulteriori rifiniture applicative via OTA soltanto dopo esito positivo. La procedura USB resta necessaria per recupero o modifiche future a bootloader/partizioni.

### C4 — Riduzione consumi e riscaldamento

Da integrare nell'incremento C4 + C5 successivo al primo collaudo TL2310, riutilizzando le impostazioni già previste e senza aggiungere infrastruttura:

- [ ] Attenuare la retroilluminazione LCD dopo un periodo configurabile di inattività, applicando la luminosità ridotta prevista dal mockup; ripristinarla con il comando di risveglio. Non interrompere USB, rete o acquisizione.
- [ ] Ridurre la luminosità del LED di stato, usando l'impostazione già prevista e mantenendo riconoscibili i colori; rispettare l'opzione LED disattivato.
- [ ] Disattivare l'Access Point dopo connessione STA stabile e configurazione persistente verificata, secondo SPEC 01. Conservare il recupero AP protetto tramite pulsante fisico; verificare raggiungibilità del PC remoto e OTA dopo riavvio. Non disattivare AP durante il provisioning o perdere l'unico accesso di manutenzione.
- [ ] Valutare la gestione dinamica della frequenza CPU con il power management ESP-IDF. Confrontare consumi/temperatura e prestazioni con la configurazione precedente; adottarla solo se il beneficio è misurabile e i test MSC/SD, Wi-Fi, SMB e OTA non evidenziano regressioni. Nessuna sospensione automatica che interrompa i servizi.
- [ ] Ottimizzare gli aggiornamenti grafici LCD: aggiornare solo elementi modificati o al cambio di stato, evitare ridisegni completi inutili e polling che imponga refresh; mantenere indicazioni tempestive anche senza browser collegato.

Verificare il beneficio rispetto alla baseline nelle stesse condizioni di alimentazione, ambiente e carico; mantenere i cinque interventi circoscritti e compatibili con i gate esistenti. Le ottimizzazioni opzionali non devono ritardare OTA sicuro.

### C5 — Manutenzione firmware OTA (prima del gate 5)

- [ ] Verificare layout effettivo installato: oggi single_app_large, flash 16 MiB. Progetto proposto: due slot ota_0/ota_1 da 3 MiB ciascuno, otadata e NVS preservata, allineamenti e capienza verificati; nessuna partizione aggiuntiva senza esigenza. Migrazione iniziale USB esplicita, backup configurazione e verifica offset NVS prima del flash, procedura di recupero via BOOT/COM; niente erase-flash predefinito o modifica eFuse senza autorizzazione. Gli aggiornamenti applicativi ordinari non devono riscrivere bootloader o tabella partizioni.
- [ ] Aggiungere sezione Firmware al pannello admin esistente, con versione, commit sorgente, slot attivo, stato verifica/rollback, selezione BIN, avanzamento/esito reale e conferma riavvio. Non ridisegnare mockup/stampa. Usare API OTA native ESP-IDF e scrittura streaming nello slot inattivo, non microSD né buffering dell'intera immagine in RAM.
- [ ] Contratto sicurezza: accesso admin autenticato, trasporto protetto sulla rete autorizzata e protezione CSRF/origin. Verificare dimensione, formato, target, identità progetto, compatibilità layout/configurazione, integrità e autenticità crittografica (firma e chiave di verifica affidabile, non solo hash fornito dal client). Definire gestione chiavi/versioni e recupero prima di esporre OTA sulla LAN; nessun segreto in Git. Niente aggiornamento automatico da Internet.
- [ ] Manutenzione esclusiva con coordinatore: rifiutare aggiornamento se USB_HOST, scritture, download, archiviazione, backup o lavoro persistente incompleto. Ottenere rilascio host dimostrato, bloccare nuove operazioni, flush/unmount sicuri prima di riavviare; non forzare detach Hach. Se non è possibile verificare lo stato sicuro, aggiornamento bloccato. Non promettere manutenzione remota senza questo prerequisito.
- [ ] Attivare rollback nativo ESP-IDF. Validare il nuovo avvio con controlli deterministici di configurazione, risorse, servizi e accessibilità di manutenzione prima di marcare l'app valida; SD assente e servizi esterni offline non devono causare rollback ingiustificato. Testare perdita rete/alimentazione, upload interrotto, BIN errato/non firmato, avvio guasto, mancata conferma, ripristino versione precedente, NVS e SD intatte. Evitare migrazioni NVS incompatibili con rollback; non modificare dati produttivi durante validazione.
- [ ] Verificare raggiungibilità dal PC remoto via STA sulla rete di test autorizzata e riconnessione dopo riavvio. Attuale provisioning STA/SMB di prova solo RAM: serve configurazione STA persistente e protetta, o procedura locale di recupero documentata; non collegare il PC remoto a un AP isolato se ciò interrompe l'accesso remoto. Testare credenziali, indirizzo/hostname, recupero AP e alimentazione durante OTA. Nessuna esposizione WAN o credenziale aziendale prima di autorizzazione IT e sicurezza.
- [ ] Evidenze: build CI combinata, dimensioni slot, hash e commit di entrambi i BIN, esiti A→B→A e rollback guasto, continuità config e dati sintetici, misure heap/stack, rifiuto OTA in acquisizione/backup, recupero via USB. Solo dopo PASS consentire iterazioni remote su configurazione di collaudo. Gate 1–5 e approvazione operativa restano invariati; OTA non sostituisce le prove Hach.

## 1. Strategia

Un solo progetto ESP-IDF, esteso per incrementi. Obiettivo prioritario: sostituire la rimozione fisica della chiavetta. Anticipare integrazioni reversibili e test isolati secondo revisione 10/12; non attivare il prodotto completo prima di verificare MSC e handoff sul TL2310. Consentire sviluppo locale anche se la rete SMB non è disponibile; ogni gate blocca le funzionalità pertinenti, tutti i gate applicabili e SPEC 02 bloccano il rilascio completo.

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

**Uscita A:** build PoC USB/SD/web riuscita e riproducibile, esiti test e guida flash. Eventuali altre build/test separati esplicitati. Nessuna dichiarazione di funzionamento fisico. **Uscita A software soddisfatta:** [CI 47544129199](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47544129199), commit sorgente `76d8cc53fdab687f6b3a29c72f49b29b0be1e70c`; prove fisiche iniziate il 10/12; gate ancora parziali.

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

Gate 1–3 precedono l'attivazione produttiva locale. I lavori indipendenti e le integrazioni protette possono proseguire secondo revisione 10/12 senza dichiarare i gate superati.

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

Aggiornamento requisiti 2026-12-07: schema base Hach osservato nella SPEC 02 v0.5, ID report da Commento:, NTU fissa con validazione unità risultato e senza conversioni. Sviluppo/test browser isolati con fixture non produttive possibili su incarico esplicito; non rilassare gate fisici; integrazione protetta anticipabile secondo revisione 10/12. Attività preparatoria autorizzata: core JavaScript isolato in [report-manager/](../../report-manager/README.md), parser e motore con test sintetici; non equivale a completare D o l'integrazione. 24/24 test PASS anche in [Node CI](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47818568090); nessun gate fisico superato.
- [ ] Implementare impostazioni reali con validazione atomica prima di modificare stato, NVS protetta, gestione credenziali e import/export senza segreti; collaudare display/LED, soglia SD, timer e backup. Mockup: bozze multi-categoria, conferma scarto, salvataggio locale best effort, import/export e reset demo; non riutilizzare persistenza browser o autenticazione demo nel firmware.
- [ ] Implementare apertura in sola lettura dei CSV archiviati e ricerca ID sui cumulativi locali, mese/tutti i mesi, senza ricalcolare i valori storici. Scansione sequenziale e limiti di memoria, annullamento, errore parziale, mesi solo rete esclusi. Testare ID con zeri iniziali, occorrenze ripetute, date misura diverse dal mese archivio, nessun risultato, file non leggibile, ritorno e cleanup. Mockup dimostrativo aggiornato; funzionalità produttiva non implementata.
- [ ] Completare i casi Hach non osservati (errori, log, varianti, operatore misura) e il contratto della [SPEC 02](../specs/02-report-manager.md) su CSV reale anonimizzato. Vista Misurazioni e pannello admin già aggiornati nel mockup; verificare i flussi nel browser prima della UI produttiva.
- [ ] Implementare nel browser apertura singolo/tutti, raggruppamento duplicati, QC10 più vicino al target e QC02 prima valida, override manuale, soglie QC e campioni, LOQ/decimali, anomalie, ordinamento originale/crescente con anomalie in fondo, editing ID e valori. Selezione report indipendente dalla selezione celle. Mapping operatore e identificazione strumento; pannello admin comune. Schema CSV v1 definito in SPEC 02 §8; mese archiviazione già deciso. Integrare serializzatore e validare contratto chiusura. Testare riordinamento dopo correzioni, duplicati, limiti e parsing errori.
- [ ] Report grafico, stampa A4, PDF tramite browser/Windows, copia stile Excel (click/drag, Shift+click, Ctrl+C, intestazione colonna) e pulsanti risultati/tabella; preservare celle vuote e ordine nel range, formato TSV per più colonne. Test sul gestionale reale. Verificare stampante aziendale reale; IP diretto solo se necessario, niente PowerShell o driver ESP32.
- [ ] Integrare comando unico di chiusura con payload finale e correzioni ID, convalida revisione, esito persistito. Test ID persistito solo nel campo corretto, NTU manuale solo nell'elaborato, record esclusi conservati, rifiuto sorgenti obsolete, reset durante correzione. Test che selezionare pochi risultati non escluda originali; più file, più operatori, zero selezioni esplicite, doppio clic e retry.

## 5. Gate 5 — Integrazione e collaudo finale

- [ ] Completare il collaudo C5 OTA prima del rilascio: manutenzione sicura, aggiornamento autenticato, riavvio/rollback, conservazione NVS e SD, raggiungibilità e recupero fisico. Nessun cambio dei criteri Hach.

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
