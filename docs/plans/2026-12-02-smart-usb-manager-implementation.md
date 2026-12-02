# Piano di implementazione — Smart USB Manager (SPEC 01)

- Data: 2026-12-02
- Versione: 1.0-plan
- Stato: piano da eseguire; nessun firmware o gate dichiarato completato
- Repository: dimkadiver-cpu/Smart-USB-Manager (privata)
- Baseline: branch docs/smart-usb-manager-spec, commit 59bf95722969ac136c2a514228022345104aa6f1
- Requisiti: [SPEC 01 v1.1](../specs/01-smart-usb-manager.md)
- Contesto: [HANDOFF](../HANDOFF.md)
- UI: [mockup HTML approvato](../mockups/smart-usb-manager.html)

## 1. Obiettivo e strategia di esecuzione

Realizzare un firmware per il LILYGO T-Dongle-S3 standard (non Plus) capace di presentare la microSD come memoria USB al Hach TL2310, trasferirne la proprietà al firmware su richiesta web, conservare gli originali, generare mensili grezzi e copiarli autonomamente in una condivisione SMB.

Il dongle è stato acquistato ma non è ancora disponibile. L'implementazione deve quindi procedere su due piani distinti: preparare subito un firmware di prova compilabile e i test software; validare fisicamente i rischi bloccanti appena arriva la scheda. Solo dopo si completa il prodotto. Non modificare la SPEC 01 o il mockup senza nuova necessità esplicita; le regole analitiche appartengono alla SPEC 02.

| Fase | Dipendenze | Risultato |
|---|---|---|
| A — PRE-HARDWARE | Repository, toolchain, fonti hardware e librerie | Firmware PoC compilato, build riproducibile, test software, istruzioni flash e prove |
| B — HARDWARE REQUIRED | T-Dongle-S3, microSD di test, TL2310, rete SMB autorizzata | Cinque gate documentati, scelte tecniche verificate e budget reali |
| C — POST-GATE | Tutti i gate pertinenti superati; schema CSV verificato | V0.1–V1.0, funzioni complete e collaudo |
| D — SPEC 02 | Campione CSV reale anonimizzato e requisiti di refertazione | Specifica e piano separati; non parte di questo piano |

Regola di avanzamento: un'attività software può essere completata con build/test riproducibili. Un gate hardware può essere completato soltanto con evidenza fisica. Se l'agente non ha ancora il dispositivo, concludere A e documentare le attività B come BLOCKED-HARDWARE o BLOCKED-RETE, senza inventare risultati. Un gate fallito richiede revisione motivata, non aggiramenti automatici. Lo sviluppo completo C parte dopo tutti e cinque i gate, come da SPEC 01; le prove minime di archiviazione e SMB richieste dai gate sono naturalmente consentite prima.

## 2. Regole di implementazione e struttura minima

Mantenere un solo progetto ESP-IDF, esteso progressivamente, non cinque firmware scollegati. Quattro responsabilità logiche e un coordinatore unico. Preferire componenti nativi e dipendenze versionate; niente driver MSC personalizzato, database, event bus generalista, pool di worker, framework frontend pesanti, WebSocket, ZIP annuali, ordinamento globale sul microcontrollore, sincronizzazione bidirezionale, retention automatica o motore universale di parsing.

Layout proposto (i file nascono quando richiesti dal task, non creare directory o classi vuote per anticipare esigenze):

~~~
Smart-USB-Manager/
  README.md
  .gitignore
  .github/workflows/build.yml
  docs/
    HANDOFF.md
    specs/01-smart-usb-manager.md
    mockups/smart-usb-manager.html
    plans/2026-12-02-smart-usb-manager-implementation.md
    hardware/bring-up.md
    hardware/gates.md
  firmware/
    CMakeLists.txt
    sdkconfig.defaults
    dependencies.lock
    main/
      CMakeLists.txt
      idf_component.yml
      main.cpp
      board.h
      coordinator.{h,cpp}
      usb_manager.{h,cpp}
      file_manager.{h,cpp}
      network_manager.{h,cpp}
      device_manager.{h,cpp}
      web/
        index.html
        app.js
        style.css
  tests/
    CMakeLists.txt
    test_coordinator.cpp
    test_archive.cpp
    test_calendar.cpp
    fixtures/
~~~

I nomi dei file sono indicativi e modificabili per semplicità; non duplicare board profile, interfacce o livelli di astrazione inutilmente. Un piccolo modulo di logica pura può essere condiviso tra firmware e test nativi. Usare le librerie ESP-IDF per i task di piattaforma; un worker per le operazioni lunghe e un solo coordinatore che autorizza l'accesso SD. Non bloccare il task USB o la risposta di stato HTTP con SMB o I/O prolungati.

Branch: partire dalla baseline documentale approvata; creare un branch di implementazione dedicato (proposta: feat/smart-usb-poc) quando inizia il codice, mantenendo commit piccoli e verificabili. Non fare merge in main, cambiare visibilità o aggiungere licenza senza indicazione dell'utente. Nessun dato di laboratorio reale, credenziale Wi-Fi/SMB/admin, hostname riservato, dump NVS, file di configurazione locale o log contenente dati sensibili nel repository. Dati di prova sintetici o anonimizzati.

## 3. Baseline tecnica e decisioni da confermare

| Elemento | Impostazione di partenza |
|---|---|
| Target | esp32s3; T-Dongle-S3 standard, flash 16 MB nominali, no PSRAM |
| SDK | ESP-IDF C/C++; candidato iniziale v5.5.4, da verificare in A1 con le dipendenze effettive |
| MSC | espressif/esp_tinyusb, famiglia API con storage handle ed eventi di mount; candidato 2.4.0, da verificare in A1 |
| SD | SDMMC con pin LILYGO; FAT32, un volume, nessuna formattazione automatica |
| SMB | libsmb2 con supporto ESP-IDF; scegliere e fissare release/commit verificato, no dipendenze mobili |
| Web | esp_http_server; per accesso amministrativo verificare esp_https_server o canale equivalente autorizzato |
| Configurazione | NVS, protezione credenziali nativa della piattaforma |
| Display | ST7735, 160 x 80 RGB565; APA102 e pulsante BOOT |
| Ora | SNTP, fuso Europe/Rome configurabile, stato di attendibilità esplicito |
| Test | CMake/CTest nativi per logica pura, eventuali test Unity ESP-IDF mirati sul dispositivo |

Le versioni sopra sono candidati esistenti, non una combinazione già compilata o validata. A1 deve fissare una versione esatta di SDK, esp_tinyusb e relative dipendenze, libsmb2 e toolchain, evitando release candidate, versioni ritirate e riferimenti floating. Se la combinazione non compila o non offre le API richieste, sostituirla motivatamente, documentare i risultati e ripetere la build. La revisione hardware finale e il pinout verificato prevalgono sulla configurazione proposta.

Pinout preliminare dalla documentazione LILYGO della scheda standard: SDMMC CLK 12, CMD 16, D0 14, D1 17, D2 21, D3 18; LED DAT 40 e CLK 39; BOOT GPIO0; QWIIC/UART TX 43, RX 44. Verificare anche i pin LCD dallo schema/esempi del produttore e consolidarli in board.h, senza assumere quelli di una scheda Plus o di un altro prodotto. Identificare revisione fisica, tensioni e connessioni prima di pilotare pin non verificati. Iniziare SDMMC in modalità documentata conservativa; cambiare clock/bus width soltanto se necessario e misurato.

Usare preferibilmente l'esempio MSC ufficiale adattato alla SD della scheda. Le API MSC cambiano tra versioni: non mescolare esempi legacy e moderni. Verificare comportamento di auto-mount, auto-format, richieste SCSI, attese e callback sul codice effettivamente fissato. Le API di cambio mount point e gli eventi del driver aiutano a gestire la proprietà ma non dimostrano il flush della cache lato TL2310.

### 3.1 Fonti tecniche

Consultate per la stesura e da ricontrollare contro le revisioni effettivamente fissate in A1:

- [LILYGO — T-Dongle-S3 standard, pinout, alimentazione e procedura BOOT](https://github.com/Xinyuan-LilyGO/T-Dongle-S3/blob/main/docs/en/t-dongle-s3/REAMDE.MD)
- [Repository hardware LILYGO](https://github.com/Xinyuan-LilyGO/T-Dongle-S3)
- [ESP-IDF — toolchain ESP32-S3 v5.5.4](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/get-started/linux-macos-setup.html)
- [ESP-IDF — gestione USB Serial/JTAG](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/usb-serial-jtag-console.html)
- [ESP-USB — MSC, storage ed eventi](https://docs.espressif.com/projects/esp-usb/en/latest/esp32s3/usb_device.html)
- [esp_tinyusb — registry](https://components.espressif.com/components/espressif/esp_tinyusb)
- [ESP-IDF CI Action](https://github.com/espressif/esp-idf-ci-action)
- [libsmb2 — supporto ESP-IDF, autenticazione, timeout e licenze](https://github.com/sahlberg/libsmb2)
- [Esempio SMB per ESP-IDF](https://github.com/nopnop2002/esp-idf-smb-client)

Non selezionare la versione più recente solo per il numero. Conservare commit/versioni verificati e licenze delle dipendenze. libsmb2 include condizioni LGPL: verificarne gli obblighi in caso di distribuzione del firmware, senza decidere ora una licenza del progetto. La compatibilità di ESP-IDF, MSC e SMB sul TL2310 non è dimostrata dalle sole fonti.

## 4. Fase A — PRE-HARDWARE (eseguibile subito)

### A1 — Toolchain, repository, build e CI

- [ ] Leggere SPEC 01 e HANDOFF, verificare che la repository contenga la baseline documentale prevista, creare branch di implementazione.
- [ ] Creare progetto ESP-IDF minimo in firmware/ con CMake, sdkconfig.defaults, target esp32s3 e app_main; prima build senza dipendenze superflue.
- [ ] Verificare e fissare versioni SDK/componenti. Aggiungere esp_tinyusb tramite Component Manager; integrare libsmb2 da release/commit esatto tramite il suo meccanismo ESP-IDF supportato. Non importare esempi completi né fork se non necessario. Commit del lockfile, configurazioni riproducibili e istruzioni di acquisizione delle dipendenze.
- [ ] Aggiornare .gitignore per build, configurazioni locali, dump e segreti. Documentare SDK e installazione per Windows (utente finale) e ambiente CI. Usare un solo workflow di build; niente infrastruttura CI dedicata.
- [ ] Configurare .github/workflows/build.yml per push e pull request pertinenti, permessi minimi contents: read, checkout delle dipendenze, SDK fissato, test nativi e build esp32s3. Bloccare le versioni delle action (preferibilmente SHA verificato); produrre artifact privato con BIN, bootloader, partition table, flasher_args.json o equivalente, ELF/map per debug, hash, commit, versioni e log di dimensione. Non pubblicare firmware su release pubbliche, non flashare automaticamente.
- [ ] Verificare primo run effettivo della CI oppure eseguire build nell'ambiente locale di sviluppo; non dichiarare verde un workflow solo scritto. Se Actions non disponibile, build locale documentata e CI ancora pendente.

Comandi di riferimento da rendere riproducibili nella toolchain effettivamente selezionata (dalla root):

~~~sh
git submodule update --init --recursive  # solo se utilizzati per una dipendenza fissata
cd firmware
idf.py --version
idf.py set-target esp32s3
idf.py build
idf.py size
idf.py size-components
~~~

Eseguire set-target nella configurazione iniziale; non ripeterlo inutilmente a ogni build se azzera impostazioni. Non committare percorsi macchina o credenziali. Il test nativo, una volta creato tests/CMakeLists.txt:

~~~sh
cmake -S tests -B build-tests
cmake --build build-tests
ctest --test-dir build-tests --output-on-failure
~~~

**Uscita A1:** almeno una build riproducibile completa, dipendenze fissate, esiti/log e artifact associati al commit. Firmware non ancora validato fisicamente. Se la compilazione integrata fallisce, ridurre il problema e risolverlo, senza passare a una nuova architettura.

### A2 — Coordinatore e interfaccia di ownership

- [ ] Implementare coordinator.h/.cpp con proprietà NONE / USB_HOST / FIRMWARE, attività e stato rete indipendenti. La presentazione deriva da condizioni reali, non comanda la proprietà.
- [ ] Un solo punto di ammissione per lavori SD e transizioni; mantenere l'ownership NONE durante le fasi non confermate. Registrare un identificativo operazione e gestire eventi tardivi/out-of-order senza riaprire lo storage. Nessun I/O FAT con USB_HOST o NONE.
- [ ] Modellare soltanto la logica necessaria: richieste consultazione/ritorno, operazione attiva, errore, completamento reale mount/unmount, timeout inattività monotono, richiesta di ritorno durante backup. Un solo operatore attivo; comando incompatibile respinto.
- [ ] Test nativi mirati, senza simulatore generalista: apertura/polling web non cambia ownership; mount fallito non concede accesso; eventi inattesi o tardivi non riabilitano host; nessun ritorno mentre file aperto; scadenza senza archiviazione; perdita Wi-Fi non sospende USB; errori e conflitti.
- [ ] Separare le conferme reali dal test double: il fake di mount/host è solo per test nativi; nessun endpoint o flag di produzione può forzare la proprietà.

**Uscita A2:** test della logica pura passano; transizioni sicure nel modello. Non equivale a sicurezza fisica dell'handoff.

### A3 — Firmware PoC USB/SD e diagnostica hardware

- [ ] Definire board.h con pin documentati, impostazioni conservative e hardware target esplicito. Non abilitare PSRAM per la standard.
- [ ] Implementare init SD e MSC reale nel firmware, basandosi sui componenti esistenti. Distinguere inizializzazione scheda da mount FAT; un solo proprietario del volume; niente doppio mount esp_vfs_fat_* + backend MSC.
- [ ] Impostare formattazione automatica OFF anche nei percorsi di recovery e negli esempi adattati. Se SD assente, corrotta o formato non supportato, stato ERROR e istruzioni non distruttive.
- [ ] Predisporre modalità iniziale sicura: al primo avvio PoC non esporre un volume non verificato; init/recupero a proprietà NONE, poi esposizione MSC. Includere funzioni diagnostiche minime per leggere/esportare un file di test quando FIRMWARE e tornare alla MSC. Handoff sperimentale disabilitato per uso normale finché gate 3 non è superato; attivabile solo in build/procedura di prova esplicita, su dati di test.
- [ ] Aggiungere tracce di richiesta, eventi di mount, I/O in corso e cambio ownership, USB connected/ready, errori SD/MSC, motivo reset, heap libero/minimo/blocco maggiore, stack high-water mark, eventuali DMA. Non loggare singoli dati analitici né scrivere continuamente in flash.
- [ ] Predisporre runbook Windows di flash e recupero BOOT, senza ancora eseguire operazioni sulla scheda. Verificare che il collegamento USB usato come MSC non venga dato per disponibile anche come console Serial/JTAG: usare diagnostica HTTP e, se necessario, UART documentata. Evitare composite USB CDC/MSC come requisito, perché può alterare la compatibilità Hach.

**Uscita A3:** firmware reale compilato con MSC/SD e strumenti di prova, ownership testata a livello logico, manuale flash pronto. Gate 1–3 restano pendenti.

### A4 — Rete, web minimale e device

- [ ] Predisporre Wi-Fi STA, eventi disconnessione/riconnessione, setup AP protetto e configurazione minima NVS. Per prove non usare credenziali hardcoded o inviate via CI; utilizzare provisioning locale con credenziali di test. Non implementare automaticamente rete aziendale non autorizzata.
- [ ] Server HTTP minimo: status JSON, pagina di prova con stato e richieste esplicite di consultazione/ritorno, endpoint di download singolo in proprietà FIRMWARE. Comando lungo restituisce accepted/job-id; stato finale ottenuto dal coordinatore, non dalla sola risposta HTTP. Proteggere le operazioni di prova, disabilitare mutazioni tramite GET.
- [ ] La pagina PoC mostra stati e diagnostica essenziali, senza copiare l'intero mockup. Le risorse web definitive saranno adattate dal mockup in C4; non mantenere due applicazioni di produzione o un server di simulazione.
- [ ] Integrare driver display/LED documentati con schermata stato/IP semplice, pulsante BOOT solo dopo avvio operativo e debounce, senza frame buffer multipli. Prove reali al gate 1 e 5.
- [ ] Predisporre NTP/SNTP e flag ora attendibile. Non dipendere dalla rete per ricevere/salvare originali.
- [ ] Definire il canale amministrativo della PoC e la strategia di prova di protezione NVS/trasporto: niente password reali nella build, risposta status o log. Non programmare eFuse irreversibili, flash encryption o secure boot alla cieca; documentare compatibilità con reflashing/ROM download e modalità di recupero prima di eventuale provisioning finale.

**Uscita A4:** build e test software, endpoint minimi e controllo esplicito pronti per le prove. Nessuna dichiarazione su Wi-Fi, display o sicurezza reale senza hardware.

### A5 — SMB PoC e preparazione file/recovery

- [ ] Integrare libsmb2 e un comando di prova che apre una connessione solo per un lavoro richiesto. Parametri server/share/percorso espliciti, account di test a privilegi limitati, SMB2/3, supporto signing/crypto da verificare sul server; non implementare Kerberos/discovery senza necessità dimostrata.
- [ ] Scrivere/leggere un piccolo file sintetico in una directory di test autorizzata, in streaming, con hash SHA-256 usando la piattaforma. Impostare timeout libreria (es. smb2_set_timeout se presente), verificare anche limiti di DNS/connect e gestione richieste bloccate; un timeout di comando non prova che l'intero lavoro sia temporalmente limitato.
- [ ] Usare una connessione e un file per volta, chiudere/rilasciare risorse, registrare tempi ed errori non sensibili. Test di errori con stub minimi; eventuale server SMB di test locale è utile ma non sostituisce il server aziendale. Non accedere al server reale dalla CI.
- [ ] Preparare test di copia verificata, percorsi normalizzati, collisioni, journal pendente, mese/anno e timestamp non attendibile, con file sintetici. Nessun parser Hach definitivo finché non è disponibile un CSV reale anonimizzato. Non implementare scheduler SMB completo, catalogo dei file o gestione di tutti i mensili prima dei gate.
- [ ] Completare documentazione hardware/bring-up.md e scheda delle evidenze hardware/gates.md, con identificativo commit e check per i gate 1–5. Test di build, test nativi e prove fisiche sono tre esiti separati.

**Uscita A5 (PRE-HARDWARE ready):** firmware PoC unico compilato (MSC + Wi-Fi/HTTP + diagnostica + display + SMB di prova), artifact privato scaricabile e istruzioni per flash/test. Se qualche integrazione non compila, indicare il blocco e non marcare l'intera fase pronta. L'agente può consegnare quanto effettivamente compilato e riprendere da quel punto all'arrivo. Non presentare binari non provati come firmware utilizzabile nel laboratorio.

## 5. Fase B — HARDWARE REQUIRED

### B0 — Preparazione dell'ambiente e prima installazione

Prerequisiti: T-Dongle-S3 standard reale, microSD di prova con dati esclusivamente sintetici (FAT32 preparato e verificato separatamente), PC Windows per flash, TL2310 in finestra di test, chiavetta normale di riferimento, lettore barcode, rete/share autorizzate per gate SMB. Non usare dati di produzione o una SD contenente originali insostituibili.

1. Identificare revisione, pinout, slot SD, eventuali differenze dalla documentazione e supporto al recupero BOOT. Se opportuno conservare il firmware originario su storage locale autorizzato, non in GitHub; non caricare dump contenenti credenziali.
2. Avviare il PC con SDK esatto o usare gli artifact completi del commit verificato; verificare hash. Con firmware MSC già presente, entrare in download mode tenendo premuto BOOT mentre si inserisce il dongle nel PC, secondo procedura LILYGO. Dopo flash, disinserire e reinserire senza BOOT. Non iniziare dal TL2310.
3. Identificare porta effettiva in Gestione dispositivi; esempio da terminale ESP-IDF in firmware/:

~~~sh
idf.py -p COMx flash
idf.py -p COMx monitor
~~~

COMx è un segnaposto; monitor è disponibile solo se la console scelta è realmente esposta. Usare gli argomenti generati dalla build per eventuale flash binari senza ricompilare, mai offset inventati. Non usare erase-flash come soluzione predefinita. Il flashing ordinario non deve inizializzare/formattare la microSD. USB Serial/JTAG e USB OTG condividono risorse PHY; non presumere una console sempre funzionante con MSC.

4. Verificare che il recupero del firmware sia praticabile prima delle prove di scrittura e di qualunque configurazione irreversibile. Registrare solo riferimenti e log anonimizzati.

### Gate 1 — Scheda, alimentazione, memoria e periferiche

**Input:** firmware A1–A4, hardware identificato, SD di test.
- [ ] Su PC: boot, identificazione chip/flash/PSRAM, reset reason, SD e capacità, display/LED, pulsante in condizioni operative. Verificare lettura/scrittura di un file di prova e hash con firmware proprietario, senza host MSC attivo.
- [ ] Confrontare configurazione pin reale; correggere board.h soltanto con evidenze. Registrare heap e stack baseline prima/dopo init SD, Wi-Fi, display e HTTP.
- [ ] Sul TL2310, verificare alimentazione e stabilità nelle condizioni previste, incluso barcode collegato, trasmissione Wi-Fi e scritture SD. Registrare brownout/reset e tensione/assorbimento ove misurabili con strumento appropriato. La corrente massima indicata da LILYGO non è una misura del consumo effettivo né prova della capacità della porta Hach.
- [ ] Misurare risorse secondo §6; non assumere che la SRAM nominale sia tutta allocabile.
- [ ] Verificare avvio offline, assenza/errore SD, comportamento BOOT e recupero da flash. Se non è ancora possibile generare traffico MSC reale, completare la prova di alimentazione sotto carico a gate 2 e 5 prima di confermare gate 1 definitivo.

**PASS:** scheda identificata; SD e periferiche previste funzionanti, boot e recupero documentati, nessun brownout/reset inatteso nel carico verificato, margini di memoria preliminari sufficienti e alimentazione valutata. Se la prova di carico è incompleta, stato PARTIAL; non considerare il gate chiuso. **STOP:** hardware differente, instabilità, supporto SD non affidabile o risorse insufficienti.

### Gate 2 — MSC sul PC e sul TL2310

**Input:** bring-up e alimentazione preliminare verificati.
- [ ] Prima prova con PC: enumerazione, capacità corretta, un solo volume, lettura/scrittura file noto, espulsione sicura, riavvio e confronto hash. Nessun mount FAT concorrente.
- [ ] Registrare una baseline sul TL2310 con normale chiavetta: almeno alcune misure identificabili, file risultanti, comportamento Continue file e accensioni. Confermare modalità di Auto Store/Auto Send, percorso effettivo e ruolo di ID/nota; non modificare l'uso del lettore barcode.
- [ ] Ripetere con dongle, esclusivamente in acquisizione. Verificare riconoscimento strumento, creazione directory, crescita incrementale, persistenza dopo spegnimento, nessun danno a file sentinella in una cartella Backup di test. Per ispezionare la SD prima di validare gate 3 usare una procedura fisica sicura equivalente alla normale chiavetta: non montarla dal firmware durante accesso host.
- [ ] Confrontare ogni record con un elenco indipendente delle misure attese; documentare intestazioni, separatore, codifica, date e eventuale identificativo misura. Richiedere un campione reale anonimizzato per i futuri test, preservando sintassi e struttura.
- [ ] Completare la misura di alimentazione con traffico reale e barcode.

**PASS:** zero misure attese mancanti, duplicazioni imputabili al dongle, CSV corrotti o modifiche ai file sentinella; persistenza, log e comportamento ripetibile. **STOP:** rifiuto MSC, errori persistenti o modifiche host agli archivi. Non aggiungere filesystem virtuali o cambiare hardware prima di diagnosi e nuova decisione.

### Gate 3 — Handoff e ricreazione CSV (bloccante)

**Input:** MSC funzionante, scheda di prova, build sperimentale esplicitamente autorizzata.
- [ ] Ispezionare versione fissata di esp_tinyusb: proprietà/mount effettivi, callback e comportamento SCSI/detach; verificare che mount automatici e I/O tardivi non aggirino il coordinatore.
- [ ] Sul PC provare host flush/eject e ritorno; osservare anche l'errore di mount. Distinguere prova su PC (host cooperante) dal TL2310.
- [ ] Sul TL2310 completare una misura e richiedere consultazione con la procedura concordata. Raccogliere tracce degli eventi USB/SCSI effettivamente osservabili, scritture pendenti e conferme di mount; definire e validare una procedura di quiescenza/flush dell'host. Nessuna attesa fissa o assenza traffico costituisce prova da sola. Non dichiarare USB pronta solo per successo di una chiamata API.
- [ ] Sequenza richiesta: rifiuto nuove operazioni incompatibili; fine I/O e revoca host verificata → NONE → mount FIRMWARE confermato → lettura/verifica file → chiusura file/flush/unmount verificato → NONE → USB_HOST ed effettiva disponibilità allo strumento. Una transizione fallita resta non operativa e non autorizza il filesystem. Il driver può incapsulare questi passaggi, ma le garanzie vanno verificate.
- [ ] Dopo il ritorno senza archiviazione, effettuare altre misure e verificare continuazione corretta del file, nessun riavvio TL2310. Ripetere con spegnimenti, Wi-Fi interrotto e richieste concorrenti.
- [ ] Con proprietà FIRMWARE, spostare/copiare in sicurezza un CSV di test, verificare copia byte-identica e rimuovere dalla cartella logger soltanto dopo verifica recuperabile. Restituire USB, eseguire altra misura. Verificare nome/contenuto del nuovo CSV e se lo strumento riesporta misure precedenti. Non deduplicare valori identici senza identità nativa verificata.
- [ ] Provare separatamente misura con USB in pausa: determinare se resta nella memoria Hach, se viene riesportata al ritorno e se serve esportazione manuale. Definire procedura operativa; non assumere recupero automatico.
- [ ] Eseguire i 20 cicli minimi proposti con elenco indipendente delle misure attese; includere consultazione senza archiviazione, archiviazione/ricreazione, più accensioni e file, caso appena dopo fine misura e verifica file sentinella. I 20 cicli sono un minimo di collaudo, non garanzia matematica.

**PASS:** procedura di handoff affidabile per il flusso supportato, evidenze di esclusività e persistenza coerenti, zero perdita/duplicazione imputabile al sistema, corruzioni, alterazioni o riavvii TL2310 necessari per handoff normale. La semplice ripetizione di 20 cicli non basta se il problema cache rimane irrisolto. **STOP:** impossibilità di stabilire una procedura di handoff sufficientemente sicura; mantenere acquisizione o stato sicuro e sottoporre alternative all'utente. Non sostituire la verifica con un ritardo.

### Gate 4 — SMB diretto (bloccante)

**Input:** accesso autorizzato a una condivisione di prova, account a privilegi limitati, firmware A5.
- [ ] Identificare dialect SMB2/3 e requisiti di autenticazione, signing ed eventuale cifratura del server senza richiedere credenziali reali in chat/repository. Usare un account dedicato alla directory di test/backup.
- [ ] Con FIRMWARE proprietario, eseguire connessione, creazione directory/test file, scrittura a blocchi, close, lettura e verifica hash; testare pubblicazione del temporaneo remoto e comportamento di rename/sostituzione di un file di prova. Registrare negoziazione ed esito in forma non sensibile.
- [ ] Testare server non raggiungibile, credenziali errate, perdita connessione durante write/read e interruzione richiesta di ritorno. Misurare latenza DNS/connect, timeout, chiusura risorse e retry del file; verificare che il job non trattenga USB indefinitamente. Un temporaneo non verificato non è un backup riuscito.
- [ ] Ripetere con file sintetici della dimensione attesa e uno più grande rispetto al buffer, registrando throughput, heap/minimo/blocco maggiore e stack. Non forzare la disabilitazione delle protezioni server o downgrade SMB1.
- [ ] Confermare che la copia è recuperabile dal server, non soltanto scrivibile.

**PASS:** compatibilità con la configurazione reale autorizzata, file remoti verificati, errori gestiti, ritorno controllato e risorse sufficienti. **STOP:** policy incompatibile, RAM insufficiente, timeout non controllabile. Non sostituire SMB diretto con script PC senza nuova approvazione. Un server SMB locale di test non chiude questo gate.

### Gate 5 — Integrazione e stabilità

**Input:** gate 1–4 superati, un solo firmware contenente tutte le funzioni minime.
- [ ] Eseguire sequenze complete USB → consultazione → lettura/copia test → SMB → USB, con Wi-Fi, display, LED e HTTP attivi. Ripetere i cicli con log, confrontando i risultati del gate 3. Le operazioni SD restano serializzate.
- [ ] Provare download da browser interrotto, perdita rete, ritorno durante backup, timeout inattività, secondo browser con comando incompatibile. Nessun uso SD dopo restituzione host.
- [ ] Eseguire prove di interruzione alimentazione in punti controllati su SD di test; verificare recuperabilità di file e stato. Non promettere resistenza assoluta alla corruzione FAT o a scritture host non ancora persistite.
- [ ] Prova prolungata proposta: una normale sessione di laboratorio simulata (inizialmente almeno 4 ore, da adeguare al flusso reale) con cicli ripetuti e trasferimenti, osservando minima memoria libera, blocco allocabile, stack, eventuale leak, reset, disponibilità e tempi. Nessun dato di produzione.
- [ ] Verificare carico del canale amministrativo protetto, provisioning e NVS sulla scheda prima di fissare la configurazione di rilascio. Una prova con HTTP e credenziali usa-e-getta non autorizza il trasporto non protetto di credenziali reali.

**PASS:** tutti i componenti funzionano nello stesso firmware, margini misurati sufficienti, nessun reset inatteso/leak riproducibile/errore di integrità, sicurezza e recovery praticabili. Fissare versioni, pin e budget validati; non mantenere più varianti sperimentali inutili. **STOP:** se non è possibile far convivere le funzionalità con risorse e sicurezza accettabili, proporre modifiche circoscritte basate su misurazioni.

## 6. Budget risorse e registro dei gate

Misurare a ogni gate, non solo alla fine. Usare API ESP-IDF per heap libero/minimo e maggiore blocco allocabile, stack high-water mark con unità dichiarate, dimensioni ELF/app/partizioni e log di reset. Quando necessario distinguere memoria interna, DMA e heap generale; non sommare quantità sovrapposte.

| Punto di misura | Evidenze |
|---|---|
| Boot / inattivo | Heap libero/minimo, blocco massimo, stack, flash |
| ACQUISITION | MSC attiva, Wi-Fi/HTTP/display, scrittura SD reale |
| Handoff | Eventi/tempi, allocazioni, proprietà e recovery |
| CONSULTATION | Lettura/download progressivo, spazio e file aperti |
| ARCHIVING | Buffer copia/hash e parser minimo, tempi e temporanei |
| BACKUP | Negoziazione SMB, firma/cifratura effettiva, write/read/hash, timeout |
| Dopo ritorno | Risorse rilasciate, nessuna regressione dopo cicli ripetuti |

Parametri iniziali **sperimentali**, non requisiti approvati né risultati: buffer I/O riutilizzabile 4 KiB (da ridimensionare per DMA/allineamento e libsmb2); polling stato circa 2 s; comando SMB con timeout iniziale 10 s e massimo un tentativo aggiuntivo per finestra; budget globale iniziale backup automatico 60 s per finestra, riesaminato in base alla dimensione tipica e misure effettive. Il budget globale deve coprire anche connect/DNS e chiusura, non essere solo un timer grafico; il coordinatore smette di avviare nuovi file e raggiunge un punto sicuro. Se la libreria non garantisce limiti/cancellazione controllata, il gate non è superato. Non interrompere a metà scritture locali critiche per rispettare un numero arbitrario.

Definire soglie di rilascio in base al peggior caso misurato: margine positivo per allocazioni e stack, nessuna allocazione fallita e spazio app sufficiente. Come soglia iniziale da verificare, considerare headroom heap interno almeno pari alla maggiore allocazione aggiuntiva necessaria osservata con un margine concordato (proposta 20%); controllare anche blocco contiguo e memoria DMA, non soltanto totale. Non fissare un valore di heap assoluto senza misure. Documentare soglie numeriche e ragionamento prima di chiudere gate 5. Se non bastano, ridurre buffer/componenti attivi o serializzare meglio, prima di cambiare hardware.

Mantenere un solo documento hardware/gates.md con tabella di stato e riferimenti a evidenze (log anonimizzati, hash, conteggi, commit, toolchain e configurazione di test). Stati: NOT-RUN, BLOCKED-HARDWARE, BLOCKED-RETE, PARTIAL, FAIL, PASS. Per ciascun test indicare prerequisiti, risultato atteso, osservato e motivo dell'esito. Non committare CSV reali, dump, password o dettagli riservati della rete. Per verifica locale usare hash e conteggi e, solo se autorizzato, fixture anonimizzate che preservano struttura.

## 7. Fase C — POST-GATE (implementazione del prodotto)

### C1 — V0.1: acquisizione e consultazione affidabili

- [ ] Consolidare MSC e coordinatore dal firmware validato. All'avvio verificare SD e marker di recupero prima di concedere ownership host. Gestire setup rete indipendentemente da ownership; normale acquisizione non dipende da Wi-Fi/NTP.
- [ ] Implementare il protocollo di handoff validato al gate 3 e protezioni contro mount automatico e I/O tardivo. Non lasciare comandi sperimentali che aggirano il coordinatore. Gestire richiesta manuale, timeout inattività monotono, ritorno senza archiviazione, browser chiuso e rete persa. Polling di stato non rinnova il timeout; attività pertinente e accessi in corso sì.
- [ ] Endpoint minimi reali (nomi proposti, non standard vincolante):

| Metodo/percorso | Responsabilità |
|---|---|
| GET /api/status | Stato, attività, USB, rete, SD e backup; no segreti, no accesso SD in acquisizione |
| GET /api/files | Elenco paginato/limitato, solo FIRMWARE |
| GET /api/files/download | Download singolo con riferimento server-side validato e lease di accesso per la durata |
| POST /api/consult | Richiesta di consultazione esplicita |
| POST /api/return | Ritorno manuale, accodamento della sola richiesta di stop sicuro se necessario |
| POST /api/archive | Chiusura sessione, attivo da C2 |
| POST /api/month/rebuild | Rigenerazione mensile, attivo da C2 |
| POST /api/backup/test, /api/backup/run | Test/backup, attivi da C3 |
| GET/POST /api/config | Lettura redatta e salvataggio amministrativo, estesi in C4 |

Non restituire risultati positivi prima di completamento. Risposta busy/conflitto esplicita (es. 409), richiesta accettata (es. 202), accesso negato se non autorizzato. Liste/file non richiamabili direttamente tramite path arbitrari. Limiti input/payload; validazione server-side e protezione CSRF/cross-origin. Nessuna API non implementata deve simulare successo. Una sola attività I/O SD per volta; durante download, ritorno/archiviazione attende chiusura o abort controllato con rilascio lease. Stato e impostazioni indipendenti restano leggibili.

**Test:** consultazione/ritorno reali, apertura pagina e cambio tab senza commutazione, errore mount, comandi concorrenti, download interrotto, timeout, nessun accesso FAT durante acquisizione. **Uscita:** V0.1 collaudata sul TL2310 con dati di test, non uso operativo ancora.

### C2 — V0.2: archivio grezzo, recovery e mensili

**Dipendenze:** gate 3 superato, CSV reale anonimizzato e schema verificato; eventuale riesportazione Hach risolta con regola affidabile.

- [ ] Definire unicamente il parsing minimo di struttura CSV e data misura, preservando valori testuali e originali byte-identici. Fixture per separatore, encoding, BOM, quote, newline, data, record non validi, record lunghi e ripetizioni legittime, secondo formato reale. Non introdurre parser universale o elaborazione SPEC 02. Limiti di record/buffer espliciti: se superati, preservare originali e segnalare mensile incompleto.
- [ ] Implementare path /logger configurabile, estensioni, validazione ID e collisioni case-insensitive FAT; non consentire path traversal o sovrapposizione con Backup/temporanei. /Backup/<ID>/<YYYY>/<MM>/Originali/<session-id>/, SenzaData se ora archiviazione non attendibile; session-id persistente con collision check, senza dipendere dal clock. Non rinominare archivi precedenti cambiando ID.
- [ ] Un'unica operazione pendente persistente (NVS marker e piccolo journal su SD) con identificativo, origine/destinazione e stato recuperabile. Scrivere il marker prima della prima modifica distruttiva, riprendere la stessa sessione dopo reset. Inventario su filesystem, non array di tutti i record.
- [ ] Per ogni file ammissibile: copia a temporaneo, flush/close, verifica dimensione + SHA-256 in lettura, pubblicazione e riscontro recuperabile; rimuovere la sorgente solo dopo evidenza sufficiente. Dopo interruzione, se origine e destinazione esistono confrontarle; se non coerenti, conservare entrambe, segnalare conflitto, nessuna sovrascrittura/cancellazione. Un rename diretto è ammesso solo se specificamente validato. Verificare spazio per copia temporanea e mensile prima di modificare; se insufficiente non eliminare originali.
- [ ] Individuare i mesi di misura interessati (anche mesi precedenti e sessioni cross-month/SenzaData), registrare stato mensili pendenti prima di completare il lavoro sugli originali. Se data/schema non interpretabili, evidenziare i periodi interessati o uno stato globale di originali non classificati: nessun mensile potenzialmente incompleto marcato completo.
- [ ] Rigenerazione deterministica in streaming dei soli mesi modificati, leggendo originali archiviati, una intestazione, ordine stabile di sessione/file/posizione senza sort globale dei record. Per enumerazione riproducibile e memoria limitata, iniziare con percorso semplice misurato (es. scansioni ripetute per nomi ordinati o riepilogo minimo delle sessioni); introdurre indici soltanto se i tempi misurati lo richiedono. Non leggere i mensili precedenti come fonte, non fare append cieco.
- [ ] Scrivere un temporaneo mensile, validare conteggi e struttura, sostituire in modo recuperabile senza perdere l'ultima versione valida in caso di interruzione; FAT non offre transazioni multi-file. La revisione nuova resta pendente finché non è verificata; aggiornare stato backup per i file/revisioni modificati. Solo dopo un punto sicuro chiudere il journal. Distinguere originali conservati da mensili non aggiornati, permettere ripresa senza nuova sessione.
- [ ] Download singoli e navigazione per strumento, anno/mese/sessione/SenzaData; rigenerazione manuale. Niente ZIP o cancellazione automatica. Avviso spazio residuo, misurato solo con FIRMWARE; cached con indicazione esplicita in acquisizione.

**Test:** confronto byte e hash, tutti i CSV non solo selezionati, collisioni, cross-month/SenzaData, header una volta, ripetizioni, formato ignoto, SD piena, ritentare ogni fase, power cut prima/dopo copia verificata e rimozione origine/pubblicazione mensile; nessun doppio record a seguito di retry. **Uscita:** archivio locale e mensili deterministici, procedure di recovery documentate e validate.

### C3 — V0.3: backup SMB autonomo

**Dipendenze:** gate 4 superato, archiviazione C2, scadenze temporali definite.

- [ ] Configurazione destinazione UNC server/share/percorso, utente/dominio/password persistenti in modo protetto, test accesso/permessi. Nessun segreto nelle risposte/log. Account autorizzato, niente SMB1 o downgrade sicurezza.
- [ ] Implementare scheduler semplice: ogni archiviazione, giornaliero, settimanale (lunedì–domenica proposto), mensile (default proposto); controllo all'apertura web e nelle finestre di consultazione/archiviazione. La sola apertura/polling non interrompe USB. Periodi di calendario basati sull'ora locale attendibile; se non disponibile sospendere scadenze, consentire backup manuale e per archiviazione senza data inventata. Recuperare periodi mancanti; backup manuale anche periodo corrente.
- [ ] Un riepilogo persistente minimo di file/revisione/destinazione verificata, senza database. Derivare lavori pendenti da inventario archivi e riepilogo. Originali e mensili selezionabili; se entrambi selezionati includere originali cross-month nelle loro cartelle. Un mensile chiuso modificato o un originale tardivo invalida il corrispondente esito e torna subito pendente; cambio destinazione/credenziali/contenuto gestito senza riusare conferme non pertinenti. Originali immutati già verificati non vanno ritrasmessi inutilmente, ma verificare almeno presenza nel caso previsto dalla SPEC.
- [ ] Una connessione e un file alla volta. Copia a nome temporaneo, lettura remota e verifica hash, pubblicazione e controllo dell'esito; conflitto remoto su originale → avviso, nessuna sovrascrittura silenziosa. Mensile aggiornato con procedura di pubblicazione/recovery validata al gate 4. Esito registrato solo dopo verifica, con identità della destinazione.
- [ ] Timeout e budget misurati; retry limitato e dell'intero file incompleto, nessuna ripresa per offset. Ritorno manuale/priorità acquisizione: fermare nuove operazioni, chiudere file e connessione, salvare stato pendente, rilasciare SD. Fallimento SMB non invalida archivio locale. Nessuna cancellazione locale o remota.
- [ ] Stato backup in top bar e impostazioni: ultimo esito, in corso, pendente, errore, copia verificata al momento del trasferimento (non garanzia di conservazione futura).

**Test:** periodi chiusi, mese tardivo, arretrati, clock sconosciuto, backup manuale, configurazione destinazione modificata, interruzione write/read/publish, conflitti, retry idempotente, server irraggiungibile, stop sicuro, verifica dei contenuti remoti e recupero manuale. **Uscita:** backup autonomo sul server autorizzato, senza agente PC.

### C4 — V0.4: UI, impostazioni, display e diagnostica

- [ ] Usare il mockup approvato come riferimento, non la sua simulazione come firmware. Adattare HTML/CSS/JS statici senza CDN a endpoint reali; top bar persistente, due soli tab, tema chiaro/scuro, branding, ingranaggio. Nessuna intestazione ridondante in Misurazioni/Archivio, come da ultima correzione utente. Nessun redesign non richiesto.
- [ ] Misurazioni: elenco, anteprima grezza limitata/download, termina sessione e archivia, ritorna acquisizione. In acquisizione nessuna lettura SD; mostrare comando esplicito di consultazione. Archivio: anno/mese/sessione, SenzaData, mensili e originali, download singoli, rigenerazione e backup. Placeholder SPEC 02; non inventare mapping analitico.
- [ ] Completare tutte le impostazioni SPEC 01 §4 (rete, DHCP/statico, hostname/NTP, strumento/ID/cartella/estensioni, timeout, display/LED, logo/tema, SMB, soglie spazio, amministrazione). Validare e salvare con NVS; import/export senza credenziali, restore configurazione senza cancellare SD, riavvio solo sicuro. Cambio percorso/ID richiede sessione pendente chiusa; mantenere archivi vecchi separati. Cambio destinazione non eredita conferme.
- [ ] Provisioning AP protetto, disattivazione dopo setup, ripristino controllato; perdita Wi-Fi non apre AP non protetto. Sicurezza amministrativa nativa, protezione delle credenziali Wi-Fi/SMB e password amministrativa (verificatore salato, non password restituita in chiaro; segreti SMB/Wi-Fi conservati perché necessari alla connessione). Cifratura NVS e gestione chiavi/versioni validate, nessun algoritmo proprietario. Verificare HTTPS/canale amministrativo protetto e isolamento rete prima di uso reale; se rete non fidata proteggere anche operazioni ordinarie. Nessun segreto nel codice frontend o risposte config. Evitare eFuse irreversibili senza procedura di recupero approvata.
- [ ] Display 160 x 80: avvio, setup, USB pronta, pausa, commutazione, archiviazione/recupero, errore, rete e IP; LED coerenti, testo esplicito. Risparmio/luminosità/rotazione, logo ridimensionato nel browser (RGB565 160 x 80 = 25.600 byte), input e storage limitati, nessun decoder generico. Pulsante: breve; 3–10 s escluso estremo superiore ritorno senza archiviare; >=10 s setup, azione al rilascio e senza interrompere scritture critiche.
- [ ] Diagnostica limitata: buffer circolare RAM, persistenti solo eventi essenziali e dati recovery, niente scrittura flash per polling/ogni record. Log scaricabile e segreti rimossi. Stato USB e SD reali; spazio cached esplicitamente marcato, no conteggio misure durante host ownership. La pulizia automatica visibile nel mockup è fuori V1, non attivabile nel firmware.

**Test:** requisiti §4, 5, 6, 7 e 10 SPEC 01, browser desktop e setup da telefono, tema, branding, logout/protezione admin, export redatto, password errata, rete persa, più browser e comandi incompatibili, timeout e pulsante, avvisi e diagnostica. **Uscita:** V0.4 funzionale senza regressioni dei gate.

### C5 — V1.0: collaudo integrato e consegna

- [ ] Ripetere la matrice funzionale SPEC 01 §12.2 sul firmware definitivo e sulla stessa revisione hardware. Rieseguire i 20 cicli di integrità con acquisizione, consultazione, archivio, ricreazione CSV e backup, includendo più accensioni e sessioni cross-month. Confrontare le misure con elenco indipendente e originali di riferimento.
- [ ] Eseguire failure injection su SD e rete di test: power cut nei punti critici di archiviazione e pubblicazione mensile/remota, errore mount, card assente/piena, formato sconosciuto, Wi-Fi/NTP assenti, server non disponibile, password errata, download/backup interrotto, ritorno e riavvio. Nessuna formattazione o eliminazione automatica.
- [ ] Verificare idempotenza, integrità, non alterazione degli archivi da host e ripristino manuale da SMB; definire procedura per misure effettuate mentre USB è indisponibile. Testare la sicurezza del setup/gestione, incluse richieste non autorizzate, traversal, limiti input, credenziali non esposte e protezione del trasporto amministrativo.
- [ ] Ripetere misure di heap/stack/blocco maggiore/flash, latenza e throughput in tutte le fasi. Confrontare con budget finali del gate 5; nessuna regressione non spiegata.
- [ ] Preparare README operativo in italiano: flash/aggiornamento e recupero, configurazione iniziale, collegamento TL2310, flusso acquisizione/consultazione/archiviazione, backup, errori e ripristino. Nessuna necessità di installare software sul PC nell'uso quotidiano; toolchain necessaria solo per sviluppo/flash.
- [ ] Produrre artifact firmware associato a tag/commit solo dopo approvazione del collaudo e decisione di rilascio. Non introdurre OTA, partizioni complesse o aggiornamenti via browser in V1 senza esigenza dimostrata.

**Criteri di rilascio:** tutti i gate e i test applicabili PASS con evidenze; 0 misure attese mancanti nelle condizioni supportate, duplicati introdotti dal dispositivo, originali alterati, CSV danneggiati, riavvii Hach necessari nel normale handoff e accessi FAT concorrenti; backup verificato; margini misurati e protezione credenziali validata; procedure di recupero note. Venti cicli non dimostrano assenza assoluta di guasti; l'uso operativo richiede accettazione dell'utente delle condizioni supportate. Se esiste un blocco, riportarlo e non dichiarare V1 pronta.

## 8. Matrice sintetica di tracciabilità

| SPEC | Implementazione | Verifica |
|---|---|---|
| §1–3 flusso | A2, A3, C1, C2 | Gate 2–3, C5 |
| §4 configurazione | A4, C4 | Gate 1/5, C4–5 |
| §5 ownership | A2–3, C1 | Test nativi, gate 2–3/5, C5 |
| §6 display/LED/pulsante | A4, C4 | Gate 1/5, C4 |
| §7 web | A4, C1, C4 | C1–5 |
| §8 originali/mensili/spazio | A5, C2 | Gate 3, C2/C5 |
| §9 SMB | A5, C3 | Gate 4–5, C3/C5 |
| §10 diagnostica/recovery | A3, A5, C2–4 | Gate 1/3/5, C5 |
| §11 vincoli embedded | A1–5, B, C | Misure di risorse, CI e revisione |
| §12 accettazione | B, C5 | Registro gate, test e report finale |
| §13 decisioni | Tutte | Revisione finale contro SPEC v1.1 |

## 9. Stop point e consegna prima dell'arrivo

Non chiedere subito tutte le informazioni del laboratorio. Nell'ordine:

1. Eseguire A1–A5 ora con riferimenti pubblici, dati sintetici e assunzioni esplicitate. Se disponibile un CSV reale anonimizzato, acquisirlo come evidenza senza anticipare la SPEC 02.
2. Consegnare un link al branch e agli artifact effettivamente compilati, esito CI/test, istruzioni Windows e una breve checklist delle prove fisiche per l'utente. Non scrivere "firmware pronto" se manca una build integrata riuscita.
3. All'arrivo chiedere solo conferma revisione hardware, microSD di prova e disponibilità del TL2310; guidare B0/gate 1–3. Richiedere informazioni SMB non sensibili e accesso autorizzato solo al gate 4. Non richiedere password reali in chat.
4. Registrare ciascun gate con evidenze. Se l'utente esegue le prove, distinguere osservazioni riferite da log effettivamente analizzati.
5. Concludere C dopo superamento dei gate; in caso di fallimento mantenere il codice utile, documentare il blocco e proporre una modifica circoscritta.

**Stato iniziale:** A1–A5, B0/gate 1–5 e C1–C5 ancora da eseguire. Il piano non è una build, un collaudo, un merge né un'autorizzazione a utilizzare il sistema su dati reali.
