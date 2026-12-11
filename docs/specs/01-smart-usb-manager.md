# SPEC 01 — Smart USB Manager

- Data: 2026-12-07
- Versione: 1.7-design — schema cumulativo e operatore unico
- Stato: decisioni funzionali concordate; dettagli aperti esplicitati; nessuna validazione hardware
- Target: LILYGO T-Dongle-S3 standard (non Plus), Hach TL2310
- Interfaccia: italiano; [mockup interattivo aggiornato](../mockups/smart-usb-manager.html), dati dimostrativi e stile invariato

## 1. Obiettivo

Sostituire il trasferimento fisico della chiavetta tra torbidimetro e PC con l'accesso via browser. Il dongle rimane normalmente inserito nello strumento, riceve i CSV via USB, li rende disponibili via Wi-Fi, li archivia a fine lavoro e trasferisce gli archivi mensili sulla rete aziendale. Nessun agente PC, cloud o Internet richiesto nell'uso ordinario.

Il dispositivo gestisce file e modalità USB. Il browser gestisce i dati analitici ([SPEC 02](02-report-manager.md)). Non costruire un LIMS, un sistema documentale, un servizio di sincronizzazione generale o una gestione utenti.

## 2. Evidenze e limiti

Prove dell'operatore con chiavetta normale e Auto Send = Continue file, CSV:
- Ogni misura aggiorna il CSV corrente.
- Reinserire la chiavetta durante la stessa accensione non crea di per sé un nuovo CSV.
- Spegnere e riaccendere il TL2310 crea un nuovo CSV.
- Eliminare il CSV corrente permette allo strumento di ricreare un file senza riavvio; nome e contenuto del file ricreato non ancora verificati.
- La nota è associata alla singola misura. Nel flusso corrente, il campo ID campione identifica l'operatore e il barcode del campione è inserito nella nota.

Non sono ancora dimostrati: compatibilità MSC del dongle, persistenza delle scritture host e riconnessione virtuale, ricreazione con sole misure nuove, recupero delle misure effettuate senza USB, formato effettivo del CSV, alimentazione e risorse della scheda, accesso SMB aziendale. Non confondere le prove con chiavetta normale con il collaudo del dongle.

## 3. Flusso ordinario

1. Accensione: SD e USB disponibili; Wi-Fi indipendente. Lo strumento crea la propria cartella e i CSV, normalmente in Continue file.
2. L'operatore effettua le misure.
3. Dal PC apre l'indirizzo IP o hostname del dongle e preme **Consulta misure**. L'apertura della pagina da sola non cambia modalità.
4. In consultazione vengono elencati tutti i CSV non archiviati. SPEC 02 consente apertura di un file o vista complessiva, selezione, elaborazione, copia, stampa e PDF.
5. Con **Archivia e torna in acquisizione**, il browser invia i risultati elaborati confermati e le eventuali correzioni degli identificativi nei CSV sorgente; il dongle li aggiunge al cumulativo mensile, conserva integralmente tutti i CSV grezzi nella destinazione definitiva e svuota la cartella di acquisizione dai CSV archiviati.
6. Completata la chiusura locale, il dongle restituisce la USB allo strumento. La nuova misura deve poter generare un nuovo CSV, secondo comportamento da validare.
7. **Torna in acquisizione senza archiviare** conserva tutti i CSV correnti. Il ritorno automatico ha lo stesso effetto.

Non esistono sessioni applicative da creare, nominare o monitorare: una sessione è l'insieme dei CSV ammissibili presenti nella cartella di acquisizione. Se l'operatore dimentica di chiudere, può trovare più misure nello stesso CSV o più CSV a seguito di riaccensioni. Nessun riconoscimento automatico delle sessioni pregresse. La selezione del browser riguarda il report, non quali originali archiviare. Controlli, ripetizioni, bianchi e record esclusi restano negli originali.

## 4. Memoria USB e stato globale

### 4.1 Proprietà esclusiva

Un volume FAT32 sulla microSD. USB_HOST o FIRMWARE, mai entrambi; NONE durante transizioni non confermate. Vietato anche leggere il FAT lato firmware durante proprietà host. Il coordinatore unico ammette una sola attività SD alla volta (letture servite in sequenza se necessario); nessun lock per utente, nessun accesso diretto da browser al FAT.

Usare TinyUSB MSC / esp_tinyusb, con API ed eventi della versione fissata. Prima dell'accesso firmware: procedura di fine scritture host validata, revoca accesso USB, completamento reale mount. Al ritorno: chiusura file, flush, unmount firmware verificato e riattivazione MSC verificata. Bloccare I/O tardivi e mount automatici incompatibili. Non assumere che un detach iniziato dal dongle, un ritardo o l'assenza di traffico svuotino la cache Hach. Se non esiste una procedura affidabile, bloccare la consultazione e rivedere il design; non esporre dati a rischio.

Gli archivi sullo stesso volume sono visibili all'host: testare che il TL2310 non li modifichi. Non aggiungere partizioni virtuali o filtri blocchi in anticipo. Nessuna formattazione automatica.

### 4.2 Stati

| Stato | Significato |
|---|---|
| STARTUP / RECOVERY | Inizializzazione o recupero di un lavoro interrotto |
| ACQUISITION | USB disponibile al TL2310 |
| CONSULTATION | Host escluso, firmware legge i file |
| ARCHIVING | Chiusura locale in corso |
| ERROR | USB o operazione non sicura |

Commutazione e backup sono attività temporanee; SETUP e rete offline sono condizioni indipendenti dalla proprietà SD. Stato UI derivato dai fatti reali, non dall'ultimo comando. Wi-Fi/SMB assenti non impediscono la normale acquisizione se SD/USB sono sane. In acquisizione stato e impostazioni vengono serviti dalla memoria interna; spazio e contatori SD eventualmente cached, esplicitamente non aggiornati.

### 4.3 Accesso condiviso

Qualunque PC della rete autorizzata accede alla stessa applicazione tramite IP/hostname (non localhost). Stato globale aggiornato con polling HTTP semplice. Tutti vedono la stessa modalità e gli stessi file disponibili; selezione e anteprima sono locali a ciascun browser. Non servono account individuali, proprietario del browser, lease utente, WebSocket o sincronizzazione delle selezioni.

I comandi vengono serializzati e validati dal firmware. Due richieste contemporanee di archiviazione non possono entrambe riuscire. Per impedire che una pagina obsoleta archivi risultati di una sessione già chiusa, la vista dei file riceve un riferimento tecnico alla revisione corrente dell'input, invalidato a ogni ritorno alla USB, riavvio o chiusura. Verificare che il riferimento corrisponda ai file consultati prima di accettare risultati o mutare lo storage. Nessun ID di sessione utente: solo controllo di coerenza dell'operazione. Al cambio modalità le pagine aggiornano la vista; eventuali risultati già caricati possono essere visualizzati localmente ma non inviati come nuova chiusura.

### 4.4 Ritorno

Configurabile: manuale oppure automatico per inattività (5 minuti proposti). Polling passivo non rinnova il timeout; attività pertinente nel browser e I/O effettivi sì (selezione/elaborazione locale può segnalare attività con richieste limitate). Nessuna archiviazione automatica e nessuna interruzione distruttiva di scritture. Download e backup devono avere limiti temporali e rilascio risorse controllato. Il pulsante fisico permette il ritorno sicuro.

## 5. Archivi locali

Cartella di acquisizione configurabile, default /logger da verificare. Estensione CSV case-insensitive; file inattesi segnalati e non cancellati. La directory rimane disponibile per lo strumento. Archivio indicativo:

```text
/logger/
  Report.csv
/Backup/
  2026/
    12/
      Originali/
        Report.csv
        Report_002.csv
      2026-12.csv
```

Per un singolo strumento la gerarchia anno/mese è sufficiente; sede, nome, marca/modello e identificativo/cespite sono configurabili, ma non determinano automaticamente la destinazione SMB. Ogni dongle ha hostname e percorso completo di backup propri; il percorso deve essere assegnato dall'amministratore evitando sovrapposizioni. Il firmware aggiunge solo anno/mese. Non creare un catalogo o una cartella per ogni sessione. Conservare il nome originale quando possibile; in caso di collisione usare un suffisso univoco senza sovrascrivere. Contenuto originale byte-identico in assenza di correzioni esplicite dell'ID campione; in presenza di correzioni, conservare tutti i record, ordine, valori analitici e ogni altro campo, senza suddivisione, anche con più giorni o operatori.

### 5.1 Originali e cumulativo sono distinti

- Originali: tutti i CSV prodotti dallo strumento, con la sola eventuale correzione esplicita dell'identificativo campione (campo nota nel flusso Hach atteso, da verificare su CSV reale). Non alterare ID operatore, risultati, unità, timestamp o altri campi; non eliminare record. Modifiche manuali NTU, LOQ, arrotondamenti e scelta duplicati riguardano solo il dataset elaborato. Nessuna copia storica permanente o audit aggiuntivo.
- Cumulativo: un CSV mensile `YYYY-MM.csv` con i soli risultati selezionati ed elaborati dalla SPEC 02 §8 (schema v1). Non è un accorpamento grezzo.
- Il formato dei risultati è indipendente dallo schema Hach. Il browser produce righe, intestazione e dati finali secondo il contratto SPEC 02. Il firmware controlla limiti, versione/formato di scambio e coerenza, non interpreta le misure.
- Non deduplicare per ID, valore o timestamp; non ordinare o ricalcolare i risultati sul dongle. L'idempotenza riguarda esclusivamente la ripetizione tecnica della stessa chiusura.
- Un cumulativo elaborato non è ricostruibile automaticamente dai grezzi: la selezione e le trasformazioni non sono memorizzate nei CSV Hach. Proteggerlo come dato originale ai fini del backup.

**Attribuzione del mese (decisione confermata):** originali e cumulativo elaborato sono archiviati nello stesso anno/mese, determinato dalla data locale di avvio della chiusura accettata dal firmware. La destinazione viene fissata nel lavoro persistente e non cambia durante retry o recupero, anche a cavallo della mezzanotte. Tutti i CSV grezzi restano interi, byte-identici salvo correzioni esplicite dell'ID campione; tutti i risultati elaborati della chiusura confluiscono nel cumulativo di quel mese. La data effettiva della misura resta nel dato elaborato, ma non determina la destinazione. Esempio: misure del 30 novembre e del 1 dicembre archiviate il 1 dicembre finiscono tutte in Backup/2026/12, originali e risultati. Non occorre analizzare le date Hach nel firmware, dividere i file o riaprire i mesi precedenti nel flusso ordinario. In assenza di ora attendibile non inventare un mese: conservare i CSV correnti e consentire il ritorno senza archiviare; eventuale data manuale o archivio SenzaData da concordare prima dell'uso operativo. Il clock non blocca l'acquisizione.

### 5.2 Chiusura e recupero minimo

Comando unico, con esito esplicito, non collegato alla stampa o alla chiusura del browser. Accettare risultati confermati, compresa una selezione esplicitamente vuota (ad esempio soli controlli); non confondere assenza di payload/errore di elaborazione con zero risultati. Nella PoC un payload sintetico può sostituire SPEC 02; non dichiarare l'intero flusso pronto senza SPEC 02.

Sequenza logica, in proprietà FIRMWARE:
1. Validare revisione dei file, risultati, destinazioni e spazio necessario. Se nessun CSV, nessuna nuova chiusura.
2. Rendere persistente il minimo lavoro pendente, incluse le righe elaborate inviate, le eventuali correzioni ID e le destinazioni definitive, prima di modificare o rimuovere file. Un solo lavoro alla volta. Un marker interno può segnalare recupero al boot.
3. Conservare gli originali nella destinazione definitiva: per file non corretti preferire lo spostamento sullo stesso volume solo se il recupero è validato su FAT; altrimenti copia verificata e rimozione sorgente. Per file con ID corretti, il browser prepara sostituzioni puntuali del solo campo identificativo, associate al file e alla revisione/riscontro del contenuto di partenza. Contratto puntuale da fissare su CSV reale (offset byte, lunghezza, campo autorizzato e nuova sequenza codificata sono candidati). Il firmware verifica identità sorgente, limiti e validità delle sostituzioni; scrive in streaming un file temporaneo, verifica il risultato e pubblica prima di rimuovere la sorgente. Vietato accettare un CSV sostitutivo arbitrario senza verifica che le sole modifiche consentite siano agli ID. Validare il meccanismo prima di attivare correzioni persistenti; non introdurre parser analitico o storico permanente. Nessuna sovrascrittura. Temporanei tecnici solo se necessari all'integrità, non cartelle intermedie operative.
4. Accorpare le sole nuove righe al cumulativo con intestazione unica. Implementazione iniziale consigliata: costruire in streaming un temporaneo a partire dal cumulativo già esistente e dal payload persistito, verificare e pubblicare preservando la versione precedente fino a conferma. Non riscrivere lo storico dei grezzi. Un append diretto è ammesso solo con recupero verificato che impedisca perdita o duplicazione dopo reset.
5. Concludere il lavoro solo quando originali e risultati sono al sicuro; i CSV archiviati non sono più in logger. Restituire USB appena concluso il lavoro locale sicuro. Backup di rete separato, non prerequisito della chiusura.

Dopo interruzione riconciliare il lavoro con file, destinazioni e riscontri effettivi (dimensione/hash o equivalente verificato), completare lo stesso lavoro una sola volta. I risultati inviati non possono essere persi per chiusura browser o reset. Se impossibile provare l'integrità, conservare le copie e indicare errore, senza nuova archiviazione cieca. Non presumere atomicità durevole di rename FAT. Non serve un motore transazionale generale, database o identificativi per singole misure. Una stampa già eseguita non prova che i risultati siano stati archiviati.

## 6. Backup di rete e conservazione

Copia SMB diretta dal dongle verso percorso configurato, senza agente PC. Usare libsmb2 (SMB2/3) da validare con il server aziendale; non ereditare credenziali Windows. Account dedicato limitato alla cartella, se richiesto. Utente/password/dominio opzionali secondo policy server; non abbassare protezioni SMB.

Un solo criterio automatico: backup mensile dal giorno configurato (1–28, default proposto 5) dei mesi conclusi e dovuti. Controllo semplice all'accesso web e durante le finestre di consultazione/archiviazione; se la USB è in acquisizione, non interromperla automaticamente. Recuperare arretrati alla prima occasione utile. Comando **Esegui backup ora** per archivi conclusi, senza attendere la scadenza. Nessun servizio continuo o periodicità giornaliera/settimanale. Scadenza = eleggibilità, non promessa di completamento a una certa ora.

Copia della cartella mensile completa (originali e cumulativo), mantenendo la struttura. Un file per volta, buffer riutilizzabile, temporaneo remoto e verifica in lettura SHA-256 o equivalente affidabile, pubblicazione e riscontro. File identici non ritrasmessi inutilmente; conflitto remoto su contenuto differente non sovrascritto in silenzio. Riepilogo minimo per riconoscere mesi già verificati e modifiche locali; nessun catalogo per record o sync bidirezionale. Riconciliare temporanei in caso di interruzione. Timeout di DNS/connect/I/O e retry limitati; se non raggiungibile, avviso e ritentativo alla prossima finestra. Ritorno in acquisizione prioritario dopo punto sicuro. Nessuna attesa indefinita.

**Conservazione locale, configurabile:**
- Mantieni archivi (default).
- Elimina gli archivi dei mesi conclusi dopo backup completo verificato.

Eliminazione ammessa solo dopo verifica della copia di tutti i file della versione effettiva e pubblicazione remota riuscita; persistere l'evidenza minima prima di iniziare. Non eliminare logger, mese corrente, lavori pendenti, archivi parziali o file non verificati. Se interruzione durante pulizia, riconciliare i file rimasti e verificare la destinazione prima di continuare. Se destinazione non raggiungibile o contenuto in conflitto, fermarsi. Non cancellare mai file remoti in automatico. La data di archiviazione evita la riapertura di mesi precedenti per misure tardive. Se un'anomalia dell'orologio o un intervento manuale punta a un mese già trasferito e rimosso, bloccare la sovrascrittura automatica e segnalare il conflitto. Recupero storico dal PC accedendo alla cartella aziendale; niente restore automatico. Attivare la pulizia solo dopo collaudo dedicato del backup e del recupero.

Mostrare ultimo backup verificato, mese/i pendenti, errore, spazio residuo e avviso spazio insufficiente. Se SD piena, non promettere nuovi salvataggi, non eliminare dati arbitrariamente.

## 7. Unica interfaccia e configurazione amministrativa

Mantenere stile e struttura del mockup concordato, aggiornando Misurazioni e impostazioni secondo SPEC 02: top bar con stato USB/Wi-Fi/SD/backup, due tab **Misurazioni** e **Archivio**, impostazioni tramite ingranaggio. Misurazioni mostra stato, elenco file e accesso singolo/complessivo (elaborazione SPEC 02). Archivio naviga anno/mese, originali e cumulativo elaborato, apertura in sola lettura nel browser e download singoli. Ricerca per ID nei cumulativi del mese selezionato o di tutti i mesi locali, secondo SPEC 02; nessun database, accesso SMB remoto o indice persistente. Archivio rimosso accessibile dalla rete tramite PC, senza fingere disponibilità locale. Lettura esclusivamente durante consultazione e ownership firmware, con limiti di memoria, cancellazione e ritorno sicuro in acquisizione. HTML/CSS/JS statici in flash, senza CDN/framework pesanti.

Prima installazione mediante AP di setup protetto, poi STA; IP sul display. Disabilitare AP dopo configurazione, riattivarlo fisicamente quando necessario; perdita rete non apre AP non protetto. Configurazione condivisa persistente fuori dalla SD (NVS/flash), un solo pannello protetto da password:

| Sezione | Contenuto |
|---|---|
| Rete | SSID/password, DHCP o statico, hostname, fuso orario Europe/Rome, NTP |
| Strumento | Sede/laboratorio, nome, marca e modello, identificativo/cespite, cartella acquisizione, estensioni |
| Comportamento | Ritorno manuale/automatico, timeout |
| Backup | Abilitazione, percorso, credenziali opzionali, giorno del mese, verifica connessione (lettura/scrittura), esecuzione manuale, conservazione |
| Operatori (SPEC 02) | Mappa sigla → nome e cognome |
| Stampa e report (SPEC 02) | QC, LOQ, decimali, soglia valori elevati, ordinamento iniziale, intestazione, logo, firma e preferenze |
| Display/interfaccia | Luminosità, risparmio, LED, rotazione, tema e branding già concordati |
| Amministrazione | Password, diagnostica essenziale, import/export configurazione senza segreti, riavvio sicuro |

Non duplicare pannelli. Non costruire account individuali, integrazione Windows SSO, ruoli o registri degli utenti. Accesso ordinario condiviso solo su rete autorizzata e protetta; verificare con IT che ciò sia accettabile, altrimenti proteggere anche operazioni ordinarie prima del rilascio. Protezione admin lato server, CSRF/origin, validazione percorsi e payload, niente mutazioni GET, niente credenziali nei log o frontend. NVS cifrata e canale amministrativo protetto (HTTPS o procedura autorizzata equivalente) da collaudare. Nessuna eFuse irreversibile senza procedura di recupero. Cambio percorso/ID non abbandona CSV pendenti, cambio destinazione invalida riscontri non pertinenti. Nessuna configurazione può aggirare l'ownership. Personalizzazioni non bloccanti rispetto alla PoC.

### Comportamento del pannello dimostrativo

Il mockup applica le impostazioni non segrete con un unico salvataggio delle modifiche di tutte le categorie, conserva le bozze durante la navigazione e chiede conferma prima di scartarle. Persistenza locale browser best effort, esplicitamente segnalata se non disponibile; non equivale alla NVS del dispositivo. Import/export JSON di configurazione demo senza password, utente SMB o logo nell'export; ripristino dei valori iniziali solo dopo salvataggio, senza toccare i CSV. Il logo demo è opzionalmente persistito localmente. Password demo fissa; credenziali reali non richieste. Anteprima di luminosità, rotazione, attenuazione e LED, soglia SD su percentuale simulata; backup e rete restano simulati, nessuna connessione reale. Il firmware deve implementare persistenza condivisa e protezione amministrativa come sopra, non riutilizzare localStorage o la password demo in produzione.

### Manutenzione firmware OTA (incremento C5)

Aggiornamento manuale autenticato da browser, due slot applicativi e rollback sono previsti dal piano v1.9 dopo il primo collaudo TL2310. Il contratto tecnico candidato è in [SPEC 03 — OTA, migrazione flash e manutenzione](03-ota-migration.md), da revisionare prima del codice. Non modifica il gate di rilascio host, non autorizza eFuse, flash o uso produttivo. Restano valide le protezioni della presente SPEC.

### Display e pulsante

Display 160×80 da confermare, stato leggibile con IP, USB pronta/in pausa, offline, archiviazione/recupero/errore. LED coerente (verde acquisizione, blu consultazione, giallo attività, rosso errore; setup viola), nessuna indicazione falsa di USB pronta. Logo opzionale preparato dal browser in formato limitato RGB565. Pulsante valutato al rilascio: breve <3 s display; 3–<10 s ritorno senza archiviare; ≥10 s setup. Non interrompere scritture critiche; verificare BOOT sulla revisione reale.

## 8. Confine con SPEC 02 — Report Manager

Requisiti funzionali nella [SPEC 02 — Report Manager](02-report-manager.md); formato Hach, dettagli del contratto e collaudo da completare su CSV reale anonimizzato. Il browser interpreta il formato Hach, mostra file singoli o insieme, seleziona campioni, gestisce ripetizioni, controlli, mapping, calcoli, precisione, codifiche e campi aggiuntivi. Produce un dataset finale e un CSV con schema proprio; report grafico può differire. Il firmware salva senza conoscere semantica analitica.

La sigla della misura rimane immutabile nei grezzi; mappa amministrativa sigla/nominativo. Operatore del report proposto dal riconoscimento automatico, modificabile mediante selezione senza alterare identità della misura. Se più operatori o sigla ignota, scelta esplicita. Nel cumulativo si conserva esclusivamente l'operatore report (decisione confermata 07/12/2026); i campi Hach rimangono nei grezzi. Schema v1 in SPEC 02 §8.

Stampa A4 e PDF tramite browser/sistema operativo (window.print e CSS di stampa); nessun driver stampante, PowerShell o accesso Windows nel dongle. Stampante fisica configurata sul PC; eventuale stampa IP diretta solo dopo verifica della necessità e compatibilità, non bloccante. Copia negli appunti da validare nel contesto browser/HTTPS; alternativa manuale se limitata. Nessun parsing Hach definitivo nella SPEC 01.

Contratto tra specifiche da fissare prima dell'integrazione: revisione input, payload risultati confermati e correzioni ID puntuali, schema CSV v1 definito in SPEC 02, integrazione intestazione e delimitatori/codifica, data effettiva della misura conservata (mese di destinazione assegnato dal firmware), zero risultati esplicito, limiti dimensione, risposta di commit. Non costruire API di elaborazione generica.

## 9. Implementazione embedded

ESP-IDF/C++, esp_tinyusb/TinyUSB MSC, SDMMC FAT32, NVS, HTTP/HTTPS nativo, libsmb2, SNTP, driver display/LED LILYGO. Un solo progetto e coordinatore; responsabilità USB, file, rete, dispositivo, senza imporre quattro task. Un worker per operazioni lunghe se necessario; status non bloccato da I/O. Streaming a buffer limitati; non caricare interi file o mesi in RAM. T-Dongle-S3 standard: specifiche nominali di riferimento 16 MB flash, 512 KB SRAM, senza PSRAM; verificare revisione, pin, alimentazione e heap effettivo. Fissare versioni riproducibili, misurare heap minimo/blocco maggiore, stack, DMA, tempi e stabilità.

No database, cache analitica, parser universale, ordinamento globale, ZIP, cloud, OTA obbligatorio, partizioni virtuali, sync bidirezionale, gestione utenti o retention generalizzata. Log sintetici limitati, eventi critici persistiti, nessuna scrittura flash per polling.

Riferimenti tecnici da verificare con versioni fissate:
- https://wiki.lilygo.cc/products/t-dongle-series/t-dongle-s3/
- https://github.com/Xinyuan-LilyGO/T-Dongle-S3
- https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/
- https://components.espressif.com/components/espressif/esp_tinyusb
- https://github.com/sahlberg/libsmb2
- https://github.com/nopnop2002/esp-idf-smb-client

## 10. Collaudo e punti aperti

Prima PoC minima, poi estendere lo stesso firmware. Gate pertinenti bloccano le singole funzionalità; non bloccare il lavoro locale per sola indisponibilità SMB. Rilascio completo richiede gate e collaudo integrati.

| Gate | Evidenza |
|---|---|
| 1 — Hardware | Revisione, pin, SD, alimentazione con Wi-Fi/barcode, RAM e recupero flash |
| 2 — MSC | Riconoscimento TL2310, CSV incrementale, persistenza e archivi sentinella intatti |
| 3 — Handoff | Cache/persistenza host, ritorno senza riavvio, ricreazione CSV con sole nuove misure, prove senza USB |
| 4 — SMB | Autenticazione reale, scrittura/lettura verificata, timeout, copia e recupero |
| 5 — Integrazione | USB, Wi-Fi, HTTP, display, SMB e sicurezza nello stesso firmware; stabilità, risorse, interruzioni |

Minimo proposto 20 cicli con misure indipendentemente registrate: 0 mancanti, 0 duplicati introdotti dal sistema, 0 alterazioni non autorizzate dei grezzi, 0 corruzioni e 0 riavvii Hach necessari nell'handoff supportato. Non è una garanzia assoluta di assenza guasti. Testare dimenticanza, più CSV, più PC, revisione obsoleta, retry chiusura, zero risultati espliciti, reset a ogni fase critica, chiusura a cavallo di mese e retry con destinazione invariata, SD piena, clock e rete assenti, backup arretrati, conflitti, pulizia interrotta e recupero da rete. Nessuna cancellazione non verificata. Testare stampa reale con browser aziendale, e il contratto SPEC 02 prima di dichiarare il flusso completo.

Decisioni aperte: formato reale Hach, contratto correzioni ID e integrazione schema di output; comportamento senza USB e ricreazione; RAM/alimentazione; SMB e policy IT; data non attendibile; stampante fisica e dettagli report. Non inventare evidenze. I default proposti sono regolabili e non risultano misurati. Nessun dato di laboratorio reale, credenziale o log sensibile in GitHub; non cambiare visibilità o licenza del repository.
