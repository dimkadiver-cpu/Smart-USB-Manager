# Handoff — Smart USB Manager

Aggiornato 2026-12-07 — **fase A PRE-HARDWARE conclusa; pausa pianificata fino all'arrivo del T-Dongle-S3 fisico.** Progettazione funzionale consolidata su main tramite PR #1 (merge commit `e2876ea377c3c2ff0d6f3f69194a4dd451ea9de5`); SPEC 01 v1.7, SPEC 02 v0.5 (cumulativo v1 e stampa approvata), piano v1.5 e mockup restano la baseline funzionale. I documenti correnti prevalgono sulle decisioni storiche incompatibili. Il firmware PoC e le evidenze sono sul branch `feature/firmware-foundation`, NON su main. Main di partenza: `efc0c28621a97066eb03a7086a0629c2b0926341`. Nessun merge autorizzato.

## Documenti autorevoli

- [SPEC 01 v1.7 — Smart USB Manager](specs/01-smart-usb-manager.md)
- [Piano v1.5](plans/2026-12-02-smart-usb-manager-implementation.md)
- [Mockup HTML aggiornato](mockups/smart-usb-manager.html), stile approvato conservato: riferimento grafico, non simulazione da usare come logica di produzione.
- [SPEC 02 v0.5 — Report Manager](specs/02-report-manager.md): formato osservato su CSV reale, ID da Commento:, NTU fissa, casi non osservati e contratto da chiudere.
- [Report conclusivo fase A](phase-a-pre-hardware.md): build, test, versioni, limiti, hash e prove CI.
- [Guida firmware Windows e flash](../firmware/README.md) e [checklist hardware](../hardware/gates.md): punti di partenza operativi.
- [Lockfile effettivo](../firmware/dependencies.lock) e [workflow CI](../.github/workflows/firmware-foundation.yml).

## Visione confermata

Sostituire lo spostamento fisico della chiavetta con consultazione web. Hach TL2310, T-Dongle-S3 standard acquistato. Continue file: ogni misura aggiorna il CSV; riaccensione può creare nuovo CSV; eliminazione del corrente permette ricreazione, contenuto da verificare. ID campione usato come codice operatore, barcode nella nota. Le prove precedenti sono con una chiavetta normale, non con il dongle.

Flusso: misure → consultazione via IP/hostname → elaborazione/selezione nel browser → stampa/PDF/copia → comando unico Archivia e torna in acquisizione. Tutti i CSV grezzi conservati integralmente, salvo correzioni esplicite del solo ID campione salvate alla chiusura, anche controlli e misure escluse; cumulativo mensile contiene solo risultati selezionati ed elaborati, con formato indipendente dal CSV Hach. Il dongle gestisce file, non interpreta dati analitici. Una sessione è ciò che si trova in logger, niente entità software. Più CSV o misure accumulate non richiedono ricostruzione delle sessioni.

Stato operativo globale, tutti i PC sulla rete autorizzata vedono la stessa modalità; selezione locale; nessun lock browser o account individuale. Serializzare accessi SD e respingere comandi obsoleti/duplicati. Ritorno manuale o automatico configurabile senza archiviare. Impostazioni admin protette in un unico pannello; anagrafica sigle/operatori e report in SPEC 02, operatore report modificabile senza alterare operatore della misura. Stampa tramite browser/Windows, niente driver sul dongle.

Ogni dongle è autonomo; sede, nome, modello e cespite configurabili, hostname e percorso SMB completo indipendenti. Backup SMB autonomo mensile dal giorno configurato, copia originale + cumulativo, verifica e retry alla prossima occasione. Credenziali opzionali secondo server, conservate protette. Pulizia locale opzionale (default off) solo dopo copia completa verificata dei mesi conclusi. Nessun recupero automatico remoto o cancellazione remota.

## Vincoli e punti aperti

Esclusività FAT, persistenza cache host, handoff, ricreazione CSV e non modifica archivi esposti allo strumento da provare. Nessun formato automatico. Un solo piccolo lavoro recuperabile, payload elaborato e correzioni ID persistiti prima della chiusura; il cumulativo non è ricostruibile dai grezzi. Nessuna doppia aggiunta al retry. Gate hardware/SMB con evidenze reali, non dichiarare PASS da build.

Criterio mese confermato: data locale della chiusura accettata per tutti gli originali interi e il cumulativo, fissata prima delle modifiche e stabile nei retry. La data misura resta nel risultato ma non determina la cartella. Nessuna riapertura ordinaria dei mesi precedenti o suddivisione dei grezzi; bloccare eventuali conflitti anomali con archivi già rimossi. Ora non attendibile, varianti CSV non osservate e contratto SPEC 02 da chiudere prima dell'uso. Stampante fisica e IT/SMB da verificare.

Stack candidato ESP-IDF/C++, TinyUSB/esp_tinyusb, microSD FAT32, NVS, HTTP/HTTPS, libsmb2, SNTP, display/LED. Scheda standard senza PSRAM secondo documentazione, verifica fisica e misure risorse. Un solo progetto; niente database, motore universale, sync engine o frontend pesante.

## Stato verificato al termine della fase A

| Area | Stato al 2026-12-05 |
|---|---|
| A1 — progetto, toolchain, lock, build e guida flash | PASS software; pinout e revisione ancora candidati |
| A2 — PoC USB MSC/SD, coordinatore, Wi-Fi/HTTP, download | PASS compilazione/link e test logici; nessuna prova sul dispositivo |
| A3 — recovery sintetico, checklist, libsmb2 | PASS test/modello e compilazione separata; niente recovery produttivo o connessione SMB |
| Gate 1, 2, 3, 4 | BLOCKED / non eseguiti |
| C1–C4, D e gate 5 | NON AVVIATI (mockup dimostrativo già approvato) |

- Commit sorgente verificato dalla CI: `76d8cc53fdab687f6b3a29c72f49b29b0be1e70c`. Chiusura fase A documentata in `3cb1cc10f4e61652f5846a727231fa2eb97cf147`; gli aggiornamenti di handoff successivi sono soltanto documentali. Verificare sempre HEAD e main reali all'avvio.
- [CI finale 47544129199](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47544129199): tutti e tre i job PASS, 9 test C++ (UBSan, warning come errori), 5 test Python sintetici, tre configurazioni ESP32-S3 (standard, handoff sperimentale, AP attivo), lockfile invariato, 14 checksum verificati prima dell'upload e dopo il download. libsmb2 6.2 compilata separatamente; warning upstream presenti. La CI precedente aveva fallito per safe.directory Git in Docker, corretto; non ripetere quel debug salvo nuove evidenze.
- Versioni fissate: ESP-IDF 5.5.4, esp_tinyusb 2.4.0, TinyUSB 0.21.0~2, GCC Xtensa 14.2.0. Immagine Docker e lockfile pin; SHA-256 lock `0474fdbbc468e5f4af4ca4103f798df5ebe4a5ad8dee0affac0e64ac3a860e02`. Dettagli nel report.
- BIN standard e sperimentale con AP disabilitato: 319552 byte. Configurazione AP/HTTP/FAT attiva: 911152/1536000 byte (59,32% partizione), DIRAM statica 116263/341760 (34,02%); IRAM dedicata 16384/16384. Sono dati del linker, non heap o stack reali.
- [ZIP firmware verificato](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47544129199/artifacts/15943186883), SHA-256 `e18571e752a380497398eb284c774125d27dc922f0791d16da22264a8e7f926f`, scadenza 2026-12-19. Contiene BIN standard e sperimentale senza password, bootloader, tabella partizioni, parametri flash, lock, configurazioni, log e SHA256SUMS. Se scaduto, rigenerare dal branch con toolchain fissata; non scaricare binari non identificati. La build AP attivo con stringa pubblica di test è stata compilata e linkata, ma volutamente non pubblicata. Per HTTP fisico creare localmente una build PoC con password temporanea, non quella aziendale.
- Non è stata eseguita alcuna prova di flash, USB reale, Wi-Fi reale, cache Hach, FAT fisica o SMB reale. Test recovery sintetici non attestano persistenza. La riproducibilità verificata riguarda dipendenze/toolchain e ricompilazione, non identità bit per bit tra commit diversi.

## Ripartenza con un nuovo agente — incarico immediato

**Quando l'utente conferma che il T-Dongle-S3 è arrivato: avviare esclusivamente il collaudo hardware (fase B / gate 1–3 del piano v1.5).** Non ricominciare la fase A, non creare inutilmente un secondo branch, non ridisegnare il mockup e non iniziare C1–D prima dei relativi gate. Non effettuare merge su main senza autorizzazione esplicita.

1. Leggere integralmente questo handoff, entrambe le SPEC, piano v1.5, report fase A, README firmware e hardware/gates.md. Verificare HEAD di `feature/firmware-foundation`, main, eventuali commit successivi e CI; riutilizzare il branch esistente. Su PC con accesso al repository: checkout del branch; se il clone esiste già, aggiornare solo con fast-forward. Non resettare il lavoro dell'utente.
2. **Primo passo concreto:** identificare modello standard, revisione PCB e microSD di test FAT32; verificare pinout/flash/PSRAM, materiale per diagnostica UART 3,3 V (non obbligatorio per ogni prova), ambiente Windows/ESP-IDF e disponibilità del PC. Chiedere solo le informazioni fisiche mancanti (ad es. foto revisione o COM rilevata), non decisioni già consolidate. Non iniziare dal torbidimetro né usare dati reali.
3. Gate 1, prima parte PC: controllare eventuale firmware/dati originali prima del flash, autorizzazione per sovrascrittura, entrare in BOOT, identificare COM, verificare hash e configurazione del BIN o ricompilare localmente con lock invariato. Usare procedura ufficiale/README. Mai erase-flash come default, mai formattazione automatica; usare microSD sacrificabile. Verificare boot, recupero, enumerazione USB, SD e diagnostica; registrare eventuali errori prima di modificare codice.
4. Gate 2, parte PC: file sintetico `logger/POC.CSV` e sentinella `Backup/sentinel.csv`; hash, scrittura/append, espulsione sicura Windows, riconnessione e integrità. Per test HTTP/handoff preparare una build locale con `CONFIG_SMART_USB_POC_HANDOFF=y` e password AP temporanea 8–63 caratteri tramite menuconfig (non committare password, sdkconfig o BIN personalizzato).
5. Gate 3, pre-verifica PC: collegarsi a SmartUSB-PoC, aprire http://192.168.4.1/, verificare status e rifiuto del download con USB_HOST. Solo dopo espulsione sicura del PC mantenendo alimentazione, usare consultazione; confrontare hash, verificare FAT esclusiva, ritorno MSC, nuove scritture, conflitti, eventi tardivi e interruzioni. Queste prove sono parte dei gate, non PASS del gate Hach.
6. Soltanto dopo il percorso PC stabile, completare alimentazione reale Hach/barcode, baseline TL2310 con chiavetta normale, confronto dongle in acquisizione (gate 1–2), formato CSV anonimizzato e procedura di fine scrittura/rilascio host (gate 3). L'ack HTTP non dimostra flush Hach. Se manca un rilascio dimostrabile, STOP consultazione e chiusura. Verificare nome/contenuto del CSV ricreato, ritorno semplice, misure in assenza USB, export manuale e almeno 20 cicli proposti; dettagli in hardware/gates.md.
7. Gate 4 SMB indipendente, solo su share autorizzata e con prerequisiti del piano; la libreria compilata non basta. C1–C4/D solo secondo prerequisiti, gate 5 e approvazione prima del rilascio. Registrare ogni prova in hardware/gates.md o in report di evidenza linkato, con commit, SHA-256 BIN, risultati e blocker. Un gate rimane NOT-RUN/BLOCKED/PARTIAL finché non soddisfa i criteri reali.

**Limiti tecnici da mantenere:** PoC usa teardown/reinit USB + FAT separato perché il setter TinyUSB fissato non propaga correttamente gli errori interni; auto-mount disabilitato, ownership NONE/USB_HOST/FIRMWARE, errori latched, eventi USB solo diagnostici. Handoff disabilitato di default. HTTP seriale e sincrono, download fisso max 1 MiB e nessun endpoint archive o SMB produttivo. Non aggiungere recovery automatico o soluzioni per nascondere fallimenti. L'operatore deve osservare i risultati fisici; l'agente non può dichiararli da remoto senza evidenza.

**Cose da non fare:** redesign, secondo progetto, database, nuove funzionalità non richieste, parser Hach nel firmware, riutilizzo dello stato demo come backend, credenziali reali o CSV riservati nel repo, formattazione/erase-flash automatici. Nessun cambio licenza o visibilità. Non chiedere di nuovo decisioni già nelle specifiche: segnalare solo ambiguità realmente bloccanti.

## Stato del mockup al passaggio

Riferimento HTML su main, ultima implementazione demo al commit `7c7707c95a75c5ef7ce1155e01b6fa63570a8c89`. L'anteprima è stata provata dall'utente sul tablet prima dell'ultimo aggiornamento delle impostazioni; accesso demo corretto tramite azioni JavaScript dirette. Ultimo aggiornamento: 30/30 controlli logici su configurazione con DOM simulato, inclusi salvataggio, validazione, display, soglia SD, protezione delle bozze e fallback storage. Non è un test end-to-end del browser o del dispositivo. Password `demo` esclusivamente per il mockup; nessuna credenziale reale. Persistenza browser best effort, non NVS. Non trasferire dati sintetici, timer simulati, backup simulato o login demo nella produzione. Riutilizzare grafica e logica browser pertinente soltanto dopo convalida su CSV reali e API effettive.

## Report Manager

Seguire SPEC 02: tabella editabile, QC10 più vicino al target, QC02 prima valida, duplicati selezionabili, soglie visive QC/valori elevati, LOQ, decimali, ordinamento originale o crescente con anomalie strutturali in coda, copia stile Excel e pulsanti, stampa/PDF, cumulativo. Valori NTU manuali solo nell'elaborato, correzioni ID anche nel grezzo; niente audit. Non inventare campioni assenti dal file. Mockup aggiornato secondo SPEC 02 senza redesign generale; verificare interazioni effettive nel browser prima della UI produttiva. Dati e backup sono simulati. Formato base osservato sul CSV del 02/12/2026: 31 record NTU, ID da Commento: (23), risultato (3), unità risultato (4), data (1). NTU unica e fissa; nessuna conversione o selettore. Operatore report quello mostrato in intestazione; confermare se la fonte della sigla misura resta ID campione: (12). Non confondere con ID operatore: (11), sempre vuoto nel file osservato. Rimangono da chiudere varianti/errori, scope QC su più file/giorni, limiti numerici, contratto e prova gestionale. Il file originale non è stato committato. Su incarico esplicito del 07/12 è stato avviato il core browser isolato in [report-manager/](../report-manager/README.md): parser TL2310 e motore di elaborazione, fixture sintetiche, test JavaScript (24/24 PASS in isolate e in [Node CI](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47818568090)). Nessun mockup, firmware o integrazione produttiva modificati. Le regole ancora aperte bloccano l'output finale per duplicati multi-file/multi-giorno e log sconosciuti. Operatore unico nel cumulativo confermato; mapping Hach per eventuale proposta automatica operatore e contratto di chiusura ancora aperti; nessuna inferenza dalle intestazioni. Il collaudo hardware riparte comunque dal gate 1.

Archivio: anteprima in sola lettura dei grezzi e cumulativi, ricerca ID nei cumulativi locali per mese o tutti i mesi; mantenere valori storici e tutte le occorrenze, non cercare sul server SMB. Nessun indice/database. Scansione sequenziale, annullabile e con limiti in produzione; mockup interattivo su dati sintetici aggiornato. Nessuna ristampa storica prevista.

Impostazioni mockup completate per la simulazione browser: bozza tra categorie, salvataggio unico, conferma scarto, persistenza locale best effort, import/export/reset non segreti, anteprima display/LED e soglia SD. Backup/rete e hardware restano simulati. Produzione: NVS protetta, credenziali e autenticazione reali, validazione atomica e collaudo.


### Collaudo browser indipendente (07/12/2026)

Aggiunto adapter di collaudo locale in `report-manager/collab/`, generato dal CSS del mockup originale e dai moduli core. Nessuna modifica al mockup originale, firmware o API. Istruzioni in [README](../report-manager/README.md): generare HTML con `node report-manager/collab/build.mjs`, aprirlo e caricare CSV dal PC. Impostazioni analitiche esplicite; valori dimostrativi non approvati. Nessuna persistenza, archiviazione, rete o scrittura originali. Il parser effettivo è stato eseguito localmente sul CSV reale (31 record NTU; nessun dato pubblicato); test Chrome sintetico e 24/24 core PASS in [CI](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47819681294); [HTML scaricabile](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47819681294/artifacts/16058018843) (ZIP, scadenza 06/01/2027; rigenerabile). Prova browser completa con CSV reale e clipboard/stampa fisiche ancora da eseguire. Collaudo fisico sempre dal gate 1.


### Stampa approvata (07/12/2026)
SPEC 02 v0.4 §9: A4 verticale, 20 mm a sinistra per foratura, 10 mm altri lati; header a tre blocchi, titolo Torbidità, data e operatore, tabella N./ID/NTU, riepilogo, firma opzionale e pagine numerate. Adapter locale con anteprima e impostazioni intestazione/logo temporanee, output marcato COLLAUDO. Nessuna modifica al motore analitico, mockup originale o firmware. CI [47842331382](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47842331382), commit sorgente 3b143269f27ae64852761d5cab0df2c78d9a1f7b: 24/24 core PASS, Chromium PASS, PDF A4 30 righe/1 pagina e 75 righe/3 pagine PASS (tutti gli ID una sola volta, numerazione pagine e header presenti, limite sinistro del testo 57.0 pt, circa 20.1 mm). [Artefatto HTML ZIP](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47842331382/artifacts/16070212183), SHA-256 e3240750a9cbd1503430696a597f7dcbab628569b9ede58699cc78dc737242a5, verificato anche dopo download; scadenza 06/01/2027. Verifiche fisiche stampa/foratura ancora aperte. Stampa fisica e configurazione definitiva restano da verificare. Selettore duplicati approvato: valore + data/ora, file/riga solo tooltip.

Rifinitura stampa su PDF reale dell'utente (07/12/2026): aumentata leggibilità/ariosità di header e data/operatore, senza modificare tabella, margini, ordine o motore. Specifica §9 aggiornata; verifica CI da registrare. Il PDF utente non è committato. Disabilitare intestazioni/piè di pagina automatici del browser per non stampare URL locale e data browser.

Rifinitura finale stampa richiesta 07/12: riepilogo a 5 mm dalla tabella, firma a 5 mm dal riepilogo, numerazione e dicitura COLLAUDO al fondo di ciascun foglio. Header e tabella V4 invariati. Verifiche automatiche aggiornate; stampa fisica da confermare.

CI finale footer V5: [run 47857056207](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47857056207), commit e31bcc7a2f25a4d3d892db15f6ad36d923eb8a24; core 24/24, Chromium e PDF 30/75 righe PASS, posizione numero pagina verificata su ogni foglio. Stampa fisica da verificare. Nessuna integrazione hardware.

V6: distanza firma dal riepilogo 10 mm (prima 5), logo PNG/JPEG/WebP fino a 1 MB, validazione immagini e rimozione; test browser di caricamento effettivo e PDF con logo su ogni pagina. Esito CI da verificare. Nessuna modifica firmware o motore analitico.

V7: logo orizzontale sopra laboratorio/sede, fascia dedicata 12 mm alta, larghezza blocco sinistro, proporzioni preservate. PDF utente mostra logo 165×35 (non committato). Nessun cambiamento alla firma o tabella; test precedenti V6 falliti al cleanup directory Chrome, introdotto retry. Esito CI V7 da verificare.

V8: su richiesta utente, posizione logo selezionabile sopra laboratorio/sede oppure a fianco (originale quadrato). Impostazione temporanea nel collaudo e da rendere persistente nel pannello admin di produzione. Test browser/PDF per entrambe le disposizioni. Firma, tabella e firmware invariati.

V8 CI [47860133146](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47860133146), sorgente 8b09928cd509913184f630f0630369358a8871f6: 24/24 core, Chromium upload PNG/JPEG/WebP e cambio disposizione, PDF A4 con entrambe le posizioni su 30 e 75 risultati: PASS. Verifiche fisiche e configurazione persistente sul dispositivo restano aperte.

### Cumulativo v1 (07/12/2026)
Report V8 provato e approvato dall'utente. Confermata una sola colonna Operatore, valore del report. SPEC 01 v1.7 e SPEC 02 v0.5: Data misura;Ora;ID campione;NTU;Operatore;Data report;Sede;Cespite. Conservare struttura archivio YYYY-MM.csv e Originali/ già in SPEC 01. Core isolato `report-manager/src/cumulative.mjs` serializza solo finalRows senza ricalcolo; niente accodamento, I/O, UI nuova o modifiche al firmware. Timestamp = record Hach selezionato, anche dopo correzione NTU; timestamp non interpretabile vuoto (da confermare prima dell'integrazione). UTF-8 senza BOM, CRLF, da verificare import Excel aziendale. Test aggiunti. Il mese e la chiusura recuperabile restano responsabilità firmware. Nessun gate fisico superato.
