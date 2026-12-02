# Handoff — Smart USB Manager

**Data:** 2026-12-02  
**Destinatario:** prossimo agente di sviluppo/revisione  
**Stato:** specifica funzionale approvata, revisione tecnica integrata, mockup disponibile e piano di implementazione redatto; nessun firmware implementato, nessuna PoC fisica eseguita.

## 1. Repository e documenti autorevoli

- Repository privata: https://github.com/dimkadiver-cpu/Smart-USB-Manager
- Branch di lavoro: `docs/smart-usb-manager-spec`.
- Baseline prima di questo handoff: commit `df622d4f166ab607d23ad55fc1deb7928f420836`.
- Branch `main`: inizializzazione della repository; SPEC e mockup non ancora integrati in main.
- [SPEC 01 — Smart USB Manager](specs/01-smart-usb-manager.md), versione 1.1-design: fonte autorevole dei requisiti approvati e della revisione embedded.
- [Mockup HTML interattivo](mockups/smart-usb-manager.html): riferimento grafico approvato; scaricare e aprire localmente nel browser. Password demo delle impostazioni: `demo`. Dati sintetici, nessuna connessione reale. Il file è stato verificato in lettura dopo il salvataggio, ma non collaudato graficamente in un browser reale.
- [Piano di implementazione SPEC 01](plans/2026-12-02-smart-usb-manager-implementation.md), versione 1.0-plan: PRE-HARDWARE, cinque gate fisici, POST-GATE e collaudo; commit di creazione 96d3ca6fc84d391515e18aee72cfeae10670c912. Da eseguire, non ancora implementato.
- SPEC 02 — Report Manager: ancora da definire; non inventare formato analitico o schema CSV reale.

Leggere la SPEC 01 integrale prima di formulare il piano. In caso di discrepanza tra mockup e SPEC 01 v1.1, prevale la specifica. Questo handoff non sostituisce la specifica e non autorizza modifiche funzionali aggiuntive.

## 2. Obiettivo del prodotto

Trasformare il LILYGO T-Dongle-S3 **standard (non Plus)**, già acquistato dall'utente, in una memoria USB intelligente per il torbidimetro Hach TL2310. Lo strumento rimane invariato e scrive i CSV come su una normale chiavetta. L'operatore effettua le misure presso lo strumento e in una seconda fase le gestisce da PC.

Il dongle deve permettere acquisizione anche senza rete, consultazione locale via browser, archiviazione degli originali, generazione dei mensili grezzi e backup SMB autonomo verso la rete aziendale. Nessun programma, agente o script obbligatorio sul PC; nessuna dipendenza da Internet.

La SPEC 02 definirà separatamente il report analitico (tabella semplificata, identificazione campioni, ripetizioni, eventuali QC, filtri, arrotondamenti, copia/incolla, esportazione e stampa). Il riferimento concettuale è il Report Manager VBA dell'utente, non un obbligo di replica. Quasi tutta l'elaborazione analitica e la rappresentazione dovranno avvenire nel browser.

## 3. Evidenze reali e incognite

L'utente ha verificato sul TL2310 con una normale chiavetta, nella modalità Auto Send / Continue file, formato CSV:

- Scrittura incrementale nello stesso CSV durante una sessione di accensione.
- Rimozione/reinserimento della chiavetta senza nuovo CSV per il solo reinserimento.
- Nuovo CSV dopo spegnimento e riaccensione.
- Ricreazione di un CSV dopo eliminazione del precedente, senza riavvio dello strumento.
- Nota/commento associato alla singola misurazione.

Flusso Hach riportato nella SPEC approvata: campo ID campione usato per identificare l'operatore, barcode del campione nel campo nota. Non modificare il firmware dello strumento e non introdurre una gestione barcode parallela.

**Non ancora verificato:**

- Nome e contenuto del CSV ricreato: eventuale riesportazione di misure precedenti.
- Recuperabilità delle misure eseguite mentre la USB è indisponibile.
- Schema effettivo del CSV (colonne, intestazione, delimitatore, codifica, date, record multilinea, ID nativi).
- Riconoscimento della MSC emulata sul TL2310, cache host, handoff e riconnessione virtuale senza riavvio.
- Revisione effettiva della scheda, capacità reali, pinout, alimentazione con Wi-Fi e barcode, comportamento della microSD, heap/stack.
- Politiche della rete e compatibilità SMB2/3 del server aziendale (autenticazione, signing, eventuale cifratura).
- NTP aziendale, disponibilità e attendibilità dell'ora.

Le osservazioni con la chiavetta normale non dimostrano che il dongle emulato funzioni. Non presentare i test proposti come eseguiti.

## 4. Decisioni da preservare

| Ambito | Decisione vigente |
|---|---|
| Modalità normale | Acquisizione USB; aprire la pagina web non interrompe le misure |
| Consultazione | Comando esplicito; acquisizione sospesa solo dopo handoff sicuro |
| Ritorno | Manuale oppure timeout inattività configurabile, senza archiviazione implicita (5 minuti proposti) |
| Sessione | Insieme dei CSV non ancora archiviati, anche dopo più accensioni |
| Chiusura sessione | Archiviare tutti i CSV ammissibili, non soltanto quelli selezionati per refertazione; poi ripristinare acquisizione |
| Rete | Setup AP iniziale/riconfigurazione controllata; STA normalmente; credenziali persistenti non hardcoded |
| Identità | Nome strumento, ID univoco, cartella di acquisizione configurabile (default proposto /logger), estensioni avanzate |
| Archivi | /Backup/<ID>/<YYYY>/<MM>/Originali/<session-id>/, mensili derivati; SenzaData se ora archiviazione non attendibile |
| Mensili | Mese determinato dalla data della misura; originali byte-identici; un'intestazione; rigenerare solo mesi interessati in ordine deterministico |
| Duplicati | Idempotenza del lavoro del dongle, non dedup indiscriminato dei valori uguali; conservare ripetizioni legittime |
| Backup | SMB diretto, configurabile, mensile proposto come default; controllo scadenza all'apertura web e nelle finestre utili |
| Sicurezza | Rete fidata/autorizzata, amministrazione protetta; protezione anche delle operazioni se rete non isolata; credenziali e canale amministrativo da validare |
| Display | Stati leggibili, logo, LED, IP, sempre acceso o risparmio, luminosità, rotazione |
| Pulsante | Breve: display; da 3 a meno di 10 s: ritorno sicuro senza archiviazione; >=10 s: setup Wi-Fi; azione al rilascio |
| Web | Top bar persistente, due soli tab Misurazioni e Archivio, impostazioni via ingranaggio, italiano e tema chiaro/scuro |
| Spazio | Solo avvisi nella V1; nessuna pulizia automatica |
| Riutilizzo | Impostazioni essenziali, senza motore di profili universali nella V1 |

### Regole particolarmente importanti

1. **Ownership esclusiva della microSD:** USB_HOST oppure FIRMWARE oppure NONE. Nessun mount FAT concorrente, nemmeno per letture. Durante acquisizione la web UI non legge il filesystem condiviso; espone soltanto stato tecnico e configurazione da memoria interna.
2. **Handoff:** inattività USB non dimostra flush delle cache host; il ritorno positivo di una API non dimostra mount effettivo. Validare gli eventi, l'esclusività e la procedura applicabile al TL2310. Se non sicuro, bloccare la funzione e rivedere il design.
3. **Archivio:** originali conservati byte per byte; rimozione da logger solo dopo copia verificata e stato recuperabile. Journal unico e minimo, nessuna formattazione automatica, recupero idempotente.
4. **Mensili:** dati grezzi, non report. Non ordinare globalmente sul dongle. Distinguere date di misura, archiviazione e scadenza backup. Includere correttamente sessioni cross-month e SenzaData. Errori di parsing non devono far perdere gli originali o marcare come valido un mensile incompleto.
5. **SMB:** una copia/file alla volta, temporaneo remoto e verifica in lettura del contenuto, timeout espliciti, retry dell'intero file non completato, niente sincronizzazione bidirezionale. Un mese chiuso modificato torna subito pendente. Il ritorno in acquisizione non deve essere trattenuto indefinitamente da un server irraggiungibile.
6. **Niente dati reali nel repository:** usare fixture sintetiche/anonymizzate. Non committare credenziali, nomi/path aziendali effettivi, file analitici riservati o loghi non autorizzati.

## 5. Vincoli embedded e anti-overengineering

La scheda di riferimento è la standard. La SPEC riporta 16 MB flash, 512 KB SRAM nominale, assenza di PSRAM e display 160 x 80; verificare sulla revisione fisica prima di dimensionare il firmware. La SRAM nominale non equivale alla memoria allocabile. Wi-Fi, RTOS, USB, HTTP, driver, stack e SMB competono per le risorse.

Stack candidato, da fissare dopo i gate: ESP-IDF/C++, esp_tinyusb/TinyUSB MSC, FAT32/microSD, NVS, HTTP server ESP-IDF, libsmb2, SNTP, driver display e LED LILYGO. Riferimenti e precisazioni nella SPEC §11. Verificare API, versioni, pin, licenze e compatibilità effettiva; non assumere che un esempio per un'altra scheda sia utilizzabile senza modifiche.

Architettura: **quattro responsabilità logiche e un unico coordinatore operativo**, non quattro servizi o necessariamente quattro task:
- USB Manager: MSC e ownership.
- File Manager: archivi, journal minimo e mensili.
- Network Manager: Wi-Fi, HTTP, SMB, SNTP.
- Device Manager: NVS, display, LED, pulsante e stato.

Operazioni lunghe serializzate con un worker, buffer limitati/riutilizzabili, streaming dei file, rilascio delle risorse non necessarie. Le librerie gestiscono i task propri. Un operatore attivo; gli altri browser possono leggere stato, senza introdurre sistemi complessi di sessioni/lock. Polling HTTP semplice e UI statica. Il browser si occupa di presentazione, ordinamento, elaborazione analitica e conversione del logo.

**Esclusioni esplicite V1:** database, event bus generalista, pool di worker, driver MSC proprietario non motivato, accessi FAT concorrenti, virtualizzazione delle partizioni preventiva, external sort, ZIP annuali, parser universale, WebSocket non necessari, cloud, sync bidirezionale, trasferimenti SMB paralleli, ripresa per offset, retention automatica. Se una funzione richiede complessità aggiuntiva, motivarla con un requisito o una misurazione concreta.

Integrità dei dati, protezione delle credenziali, recovery minimo e serializzazione non sono overengineering: sono requisiti essenziali. Non eliminarli per risparmiare codice.

## 6. Prossimo lavoro: esecuzione del piano di implementazione

Il [piano di implementazione incrementale](plans/2026-12-02-smart-usb-manager-implementation.md) è stato redatto. Rileggerlo contro SPEC 01 v1.1 e iniziare i task A1–A5 (PRE-HARDWARE) dopo eventuale revisione/approvazione del piano; non dichiarare completate build o prove non eseguite. Non iniziare implementazione completa prima della validazione dei gate. Non aprire un nuovo filone di redesign UI: l'utente ha scelto di lasciare il mockup com'è e affinarlo successivamente.

### Attività PRE-HARDWARE e HARDWARE REQUIRED

Decisione successiva approvata dall'utente: predisporre il software nella repository mentre si attende la consegna del T-Dongle-S3 standard. Il piano deve distinguere esplicitamente le attività eseguibili prima della consegna da quelle che richiedono hardware o rete aziendale reali.

| Fase | Attività |
|---|---|
| PRE-HARDWARE | Predisporre struttura firmware, toolchain ESP-IDF e dipendenze versionate, build riproducibile, compilazione automatica GitHub Actions e firmware minimo delle PoC. Preparare integrazioni iniziali MSC, Wi-Fi/HTTP, NVS, SD, display e SMB sulla base delle API e del pinout documentati, marcando le assunzioni da verificare. Testare la logica pura con fixture sintetiche e test software mirati, senza introdurre un simulatore generalista. |
| HARDWARE REQUIRED | Caricare il firmware, verificare la revisione della scheda e misurare risorse/alimentazione; eseguire i cinque gate sul dispositivo, sul TL2310 e sulla rete SMB autorizzata. |
| POST-GATE | Dopo superamento dei gate, completare configurazione, archivio e mensili, backup schedulato, interfaccia e collaudo; riutilizzare il codice preparato quando compatibile con le evidenze reali. |

Prima della consegna si possono predisporre anche contratti minimi degli endpoint, test della macchina operativa, logica di archiviazione/recupero e adattamento preliminare delle risorse web, ma senza implementare integralmente il prodotto o cristallizzare le parti dipendenti dal comportamento USB, dal formato CSV reale e dalle risorse SMB. Privilegiare codice delle PoC compilabile e direttamente flashabile, senza credenziali reali o configurazioni aziendali nel repository.

Una build riuscita o un test software riuscito non equivale a un gate hardware superato. Registrare separatamente lo stato di compilazione/test software e la validazione fisica. Non dichiarare compatibilità TL2310, sicurezza dell'handoff, stabilità elettrica o funzionamento SMB prima delle prove corrispondenti.

### Sequenza dei gate

| Gate | Prova minima | Condizione per proseguire |
|---|---|---|
| 1 — Hardware | Identificazione scheda/pinout, SD, alimentazione USB TL2310, barcode + Wi-Fi, baseline memoria/stack/flash | Risorse e stabilità sufficienti; budget motivati |
| 2 — MSC | Enumerazione su PC di prova e TL2310, logger, CSV incrementale, persistenza; verifica che host non alteri gli archivi | Misure di prova correttamente conservate, nessuna alterazione inattesa |
| 3 — Handoff + nuova sessione | Commutazione esclusiva, gestione cache host, lettura, ritorno, continuazione e ricreazione CSV | Procedura verificabile senza riavvio TL2310 e senza perdita/duplicazione imputabile al sistema |
| 4 — SMB | Accesso a server autorizzato con le sue politiche, scrittura, lettura/hash, timeout/interruzione/retry, misure RAM | Copia verificabile senza indebolire la sicurezza della rete |
| 5 — Integrazione | MSC, Wi-Fi, SD, display, HTTP, SMB nello stesso firmware, rispettando le fasi | Stabilità, margini heap/stack, ritorno in acquisizione, nessun accesso concorrente |

Sono gate di fattibilità, non cinque prodotti separati. Riutilizzare ed estendere un firmware di prova minimo. Non realizzare subito tutte le impostazioni, la grafica finale, i mensili e il backup schedulato per validare i primi gate.

Per ogni fase il piano dovrà specificare:
- Obiettivo, prerequisiti, file/componenti da creare e comando di build/flash/test riproducibile, appena toolchain e scheda sono verificate.
- Criteri di uscita misurabili, evidenze da conservare e condizioni di arresto/revisione.
- Test eseguibili senza hardware vs test obbligatori sul TL2310 e rete reale.
- Impatto RAM/flash/stack, tempi di I/O e timeout, da definire a partire dalle misurazioni.
- Requisiti di integrità, failure injection e passaggio incrementale alla fase successiva.

Una volta superati i gate, proseguire con V0.1 MSC/ownership/commutazione web, V0.2 archivio/mensili, V0.3 backup SMB, V0.4 UI/display/configurazione/diagnostica/avvisi spazio, V1.0 collaudo SPEC 01. Le versioni sono indicative, non un vincolo architetturale.

## 7. Collaudo obbligatorio e gate di rilascio

- Almeno 20 cicli consecutivi proposti di misura/scrittura/consultazione/ritorno, includendo archiviazione, più CSV e più accensioni. Confronto con un elenco indipendente delle misure attese e con originali di riferimento.
- Zero misure attese mancanti nelle condizioni supportate, duplicati introdotti dal sistema, originali alterati, CSV danneggiati, riavvii TL2310 necessari per handoff normale e accessi concorrenti FAT.
- I 20 cicli non dimostrano assenza assoluta di rischi: includere prova cache host, interruzione alimentazione e ricreazione CSV.
- Recovery interrompendo copia locale, rimozione della sorgente, pubblicazione mensile e trasferimento remoto. Riprendere la stessa sessione senza duplicazioni.
- Wi-Fi assente, errore SMB, clock non attendibile, SD piena/assente, file non riconosciuto, sessioni a cavallo dei mesi, cambio ID/path, timeout, pulsante e comandi concorrenti.
- Verificare recupero manuale di originali e mensili dal backup. Nessuna cancellazione automatica nella V1.
- Misure durante USB indisponibile: test separato; eventuale procedura di riconciliazione da concordare. Non garantire recupero automatico senza prova.

Il piano deve esplicitare dipendenze dai test dell'utente in laboratorio. Non marcare superato un gate se l'agente non ha accesso al dispositivo, al TL2310 o al server autorizzato. Chiedere soltanto le evidenze necessarie al gate corrente. Se un gate fallisce, documentare causa, esito e alternative; non cambiare hardware, introdurre script PC o abbassare la sicurezza SMB senza nuova decisione.

## 8. SPEC 02 e mockup

Non creare la SPEC 02 definitiva da esempi di CSV. Prima acquisire un campione reale anonimizzato dello strumento e il formato di destinazione della refertazione; verificare lo schema e definire le regole analitiche con l'utente. Il parser minimo per mese/archiviazione resta responsabilità della SPEC 01.

Il mockup HTML è un artefatto di design autonomo e contiene simulazioni, non API, autenticazione reale o logica firmware. Le intestazioni ridondanti nelle schermate Misurazioni e Archivio sono state rimosse su richiesta. L'utente ha deciso di non affinarlo ulteriormente ora. Se visualizza funzionalità rinviate, ad esempio pulizia automatica, applicare la SPEC 01 v1.1 all'implementazione.

## 9. Stato da non confondere con avanzamento operativo

- [x] Requisiti funzionali SPEC 01 approvati.
- [x] Mockup HTML approvato come riferimento.
- [x] Revisione tecnica e anti-overengineering integrata nella SPEC 01 v1.1.
- [x] Piano di implementazione redatto, da eseguire.
- [ ] PoC e validazione del dispositivo reale.
- [ ] Firmware.
- [ ] Test di sicurezza, recovery e collaudo reale.
- [ ] SPEC 02.

Lavorare nel branch corrente per la documentazione salvo nuova istruzione dell'utente. Non effettuare merge in main, cambiare visibilità del repository o aggiungere licenza senza richiesta esplicita. Prima di ogni modifica leggere i file effettivamente presenti, poi verificare il commit e riportare link e limiti del lavoro svolto.

**Prima attività consigliata al prossimo agente:** leggere SPEC 01 v1.1 e il piano redatto, quindi iniziare A1–A5 quando autorizzato: toolchain, build riproducibile, CI, test software e firmware PoC minimo. Fermarsi alle verifiche fisiche non eseguibili prima della consegna. Conservare il mockup invariato e non anticipare lo sviluppo completo.
