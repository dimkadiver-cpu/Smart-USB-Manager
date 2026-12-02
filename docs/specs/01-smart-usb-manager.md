# SPEC 01 — Smart USB Manager

- Data: 2026-12-02
- Versione: 1.1-design (revisione tecnica e semplificazione embedded)
- Stato: requisiti funzionali concordati e revisione tecnica approvata; implementazione e compatibilità hardware non ancora validate
- Hardware di riferimento: LILYGO T-Dongle-S3 standard, non Plus
- Primo strumento: Hach TL2310
- Lingua iniziale dell'interfaccia: italiano

## 1. Obiettivo e perimetro

Realizzare una memoria USB intelligente, alimentata e normalmente collegata allo strumento analitico, capace di ricevere i file prodotti dallo strumento, renderli consultabili tramite browser, archiviare gli originali, generare registri mensili e trasferire autonomamente copie verificate in rete aziendale.

Il dispositivo deve funzionare senza PC durante le analisi e senza Internet. Il PC è utilizzato per la consultazione e la configurazione; non è necessario installare agenti, script o software specifici. La perdita del Wi-Fi o del server SMB non deve impedire una normale acquisizione già disponibile.

Il progetto deve essere riutilizzabile su altri strumenti USB compatibili tramite impostazioni essenziali, senza introdurre nella V1 un motore universale di profili o un framework di elaborazione generico.

### 1.1 Perimetro della SPEC 01

- Emulazione USB Mass Storage, microSD e proprietà esclusiva del filesystem.
- Configurazione iniziale, rete, configurazione persistente, display, LED e pulsante.
- Stati operativi e navigazione dell'interfaccia web.
- Acquisizione, accesso ai file grezzi, archiviazione completa e registro mensile grezzo.
- Backup SMB diretto, politiche temporali, diagnostica essenziale, recupero e avvisi sullo spazio. Pulizia automatica degli archivi rinviata oltre la V1.
- PoC e criteri di accettazione.

### 1.2 Perimetro rinviato alla SPEC 02 — Report Manager

Interpretazione analitica dei CSV, estrazione/normalizzazione ID, filtri e selezione delle misure, gestione ripetizioni, eventuali limiti e arrotondamenti, tabella semplificata pronta per copia e incolla, esportazione elaborata e stampa. Il Report Manager VBA esistente è un riferimento funzionale, non un vincolo implementativo.

La SPEC 02 utilizzerà prevalentemente il browser per elaborazione, ordinamento, filtri, rappresentazione, copia/incolla e stampa, senza modificare gli originali. L'ESP32 non esegue queste elaborazioni analitiche. Le colonne e la grafica della vista analitica non sono ancora definite. La navigazione Misurazioni rimane il punto d'integrazione. La validazione minima della struttura CSV, la data della misura e l'accorpamento grezzo sono invece responsabilità della SPEC 01.

Non sono previsti controllo remoto delle misurazioni del torbidimetro, intercettazione stampante, acquisizione barcode esterna o modifiche al firmware Hach. Non sono previsti nella V1 cancellazione automatica degli archivi, download ZIP di raccolte, sincronizzazione bidirezionale, database, motore transazionale generico o profili universali di parsing.

## 2. Evidenze e assunzioni

### 2.1 Comportamenti verificati dall'operatore sul TL2310

Con una normale chiavetta e Auto Send = Continue file, formato CSV:

| Evento | Comportamento osservato |
|---|---|
| Misura successiva | Aggiornamento incrementale del CSV corrente |
| Rimozione/reinserimento della chiavetta nella stessa accensione | Nessuna creazione di un nuovo CSV per il solo reinserimento |
| Spegnimento e riaccensione dello strumento | Creazione di un nuovo CSV |
| Eliminazione del CSV corrente | Lo strumento ricrea un file senza bisogno di riavvio |
| Nota/commento | Associato alla singola misurazione |

Flusso Hach corrente: ID campione usato come identificativo operatore; barcode del campione nel campo nota. La nota resta associata alla misura. Il dispositivo non cambia questo flusso.

### 2.2 Questioni non ancora verificate

- Nome e contenuto del CSV ricreato: non è ancora stabilito se recuperi misure precedenti.
- Recupero delle misure eseguite senza memoria USB; eventuale esportazione manuale dalla memoria interna.
- Struttura reale dei CSV: campi, codifica, separatore, intestazioni, data/ora, eventuali record multilinea e identificativi nativi.
- Compatibilità del TL2310 con la periferica MSC emulata, la disconnessione virtuale, la cache del filesystem e la riconnessione senza riavvio.
- Alimentazione, stabilità e risorse della scheda durante USB, Wi-Fi, display e SMB.
- Politiche di rete, disponibilità NTP e compatibilità dell'autenticazione SMB aziendale.

Le evidenze sulla chiavetta normale non dimostrano la compatibilità della soluzione emulata. Nessuna promessa di assenza di perdite è valida prima del collaudo.

## 3. Flusso di lavoro principale

1. Accensione dello strumento e del dispositivo.
2. Inizializzazione, recupero di eventuali operazioni interrotte, attivazione della memoria USB e connessione Wi-Fi indipendente.
3. Acquisizione: lo strumento genera/aggiorna i CSV. L'operatore usa normalmente nota, barcode e misura.
4. Terminata la misura, l'operatore si sposta al PC e apre l'interfaccia web. La sola apertura non sospende la memoria USB.
5. Premendo **Consulta misure** (oppure **Accedi all'archivio**) richiede esplicitamente la consultazione. La commutazione avviene soltanto se può essere eseguita in sicurezza.
6. Consultazione dei dati e, con SPEC 02, elaborazione, copia/incolla, esportazione e stampa.
7. L'operatore sceglie **Torna in acquisizione** senza archiviare oppure **Termina sessione e archivia**.
8. In caso di archiviazione, tutti i CSV ammissibili presenti nella cartella di acquisizione sono archiviati integralmente, sono aggiornati i registri mensili interessati ed è eseguito l'eventuale backup dovuto.
9. Il dispositivo restituisce la memoria al TL2310. Quando necessario, il TL2310 crea un nuovo CSV.

Una sessione di lavoro è l'insieme dei file non ancora archiviati, indipendente dal numero di accensioni, pause o file generati. Una sessione può contenere più CSV. L'apertura della pagina, la selezione di un tab, la stampa e l'esportazione non chiudono la sessione.

Durante la consultazione, il TL2310 potrebbe non riuscire a esportare le misure: l'operatore deve attendere la conferma di disponibilità USB prima di riprendere le analisi. Il dispositivo non deve mostrare come acquisito un dato che non ha ricevuto.

## 4. Prima configurazione e impostazioni

### 4.1 Prima configurazione

Alla prima accensione, se manca una configurazione valida, il dispositivo abilita un Access Point di setup. SSID proposto: TL2310-SETUP (nome derivabile dal dispositivo); indirizzo AP proposto: 192.168.4.1. Il display mostra come collegarsi.

Da PC o telefono l'operatore apre la pagina locale, configura rete e password amministrativa, salva e verifica il collegamento. A esito positivo il dispositivo utilizza la rete aziendale in modalità Station; l'AP di setup viene disabilitato. La perdita successiva della rete non apre automaticamente un AP non protetto. L'AP viene riattivato con il pulsante fisico o tramite un comando amministrativo sicuro.

Il setup deve essere protetto da accessi non autorizzati (credenziali iniziali per dispositivo o procedura equivalente da precisare). Le credenziali non devono essere hardcoded nel firmware. Il dispositivo non deve richiedere Internet, servizi cloud o CDN.

La prima configurazione non autorizza formattazione o cancellazione di una SD già contenente dati.

### 4.2 Parametri configurabili

| Gruppo | Parametri |
|---|---|
| Rete | SSID, password, DHCP/statico (IP, gateway, subnet e DNS ove applicabili), hostname, fuso orario Europe/Rome, server NTP/SNTP |
| Strumento | Nome visualizzato (Hach TL2310), identificativo univoco (es. TURB-01) |
| Strumento avanzate | Cartella di acquisizione (default /logger), estensioni ammissibili (default .csv) |
| Comportamento | Ritorno dalla consultazione manuale oppure automatico; timeout regolabile (5 min proposti) |
| Display | Sempre acceso o risparmio; luminosità normale/ridotta, timeout, rotazione 0°/180° |
| LED | Abilitazione e luminosità |
| Personalizzazione | Logo, nome azienda, sede/laboratorio, tema web chiaro/scuro |
| Backup | Abilitazione, destinazione SMB, credenziali, periodicità, contenuti, test connessione |
| Spazio | Soglie di avviso configurabili; eliminazione automatica rinviata, non attivabile nella V1 |
| Amministrazione | Password, import/export configurazione, diagnostica, riavvio |

Hostname suggerito: tl2310.local, se risolvibile in rete; IP visibile come alternativa. DHCP raccomandato come partenza, indirizzo statico disponibile. La risoluzione mDNS non è un prerequisito.

Produttore, modello e prefisso mensile non sono campi separati: il nome strumento identifica il modello e il nome dei mensili deriva dall'ID. Nessun gestore multi-profilo nella V1. La cartella è configurabile anche per eventuali cambiamenti del firmware dello stesso strumento.

### 4.3 Validazione e modifiche

Configurazione persistente in NVS, con versione di schema e salvataggio recuperabile mediante le funzionalità della piattaforma. Import con validazione prima dell'applicazione; nessun segreto in chiaro nell'export, nessuna credenziale nei log o nelle risposte di stato. Protezione delle credenziali in memoria interna mediante cifratura NVS e configurazione delle chiavi coerente con la piattaforma e le politiche aziendali, da validare prima dell'uso reale. Ripristino impostazioni senza cancellazione dei dati; riavvio soltanto quando sicuro. Non implementare un secondo database di configurazione.

La cartella di acquisizione è un percorso locale assoluto normalizzato, distinto da Backup e dalle directory tecniche; sono vietati traversal, sovrapposizioni e percorsi non validi. Le estensioni sono confrontate senza distinzione di maiuscole/minuscole. Un cambio di cartella/estensioni richiede controllo dei file pendenti, senza abbandonarli nel vecchio percorso.

Un cambio di ID strumento richiede la conclusione delle sessioni pendenti e non rinomina gli archivi esistenti. I dati precedenti rimangono consultabili e distinti per ID. Una destinazione SMB nuova non eredita automaticamente il precedente stato di backup verificato. Se il formato del nuovo strumento non è supportato, gli originali possono essere conservati ma l'accorpamento automatico è sospeso e segnalato.

## 5. Stati operativi e ownership della memoria

I nomi degli stati operativi approvati rimangono invariati nella UI, nel display e nel LED; non costituiscono altrettanti sottosistemi concorrenti.

Internamente utilizzare un solo coordinatore, con tre dimensioni indipendenti:

| Dimensione | Valori essenziali |
|---|---|
| Proprietà della memoria | NONE (nessun accesso), USB_HOST, FIRMWARE |
| Attività | Inizializzazione, inattivo, commutazione, archiviazione, backup, recupero |
| Rete | Connessa, offline/riconnessione, setup AP |

Le condizioni di errore, la presenza della SD, il mount e lo stato effettivo della periferica USB sono fatti osservabili; l'etichetta UI è derivata da questi e non autorizza accessi. Non costruire una macchina a stati per il prodotto cartesiano delle tre dimensioni. Il coordinatore autorizza una sola attività che utilizza lo storage per volta.

| Stato visualizzato | Funzione |
|---|---|
| STARTUP | Inizializzazione, configurazione e verifica |
| SETUP | Configurazione della rete; non cambia implicitamente la proprietà SD |
| ACQUISITION | USB disponibile al torbidimetro, nessun accesso FAT lato firmware |
| CONSULTATION | Host escluso, firmware proprietario della SD |
| ARCHIVING | Archiviazione e aggiornamento mensile serializzati |
| RECOVERY | Recupero dell'operazione interrotta |
| ERROR | Condizione che impedisce l'operazione sicura |

BACKUP e COMMUTAZIONE sono attività, visibili come stato/progresso quando necessario. Il backup opera soltanto con proprietà FIRMWARE e non crea una modalità concorrente con ACQUISITION. In caso di errore critico prevale l'indicazione di errore; SETUP non deve nascondere la reale disponibilità USB.

### 5.1 Transizioni

~~~mermaid
stateDiagram-v2
    [*] --> STARTUP
    STARTUP --> RECOVERY: operazione interrotta
    STARTUP --> SETUP: configurazione mancante
    STARTUP --> ACQUISITION: inizializzazione valida
    RECOVERY --> ACQUISITION: recupero riuscito
    RECOVERY --> ERROR: integrità non verificabile
    SETUP --> ACQUISITION: configurazione salvata
    ACQUISITION --> CONSULTATION: comando esplicito + handoff sicuro
    CONSULTATION --> ACQUISITION: ritorno manuale o timeout sicuro
    CONSULTATION --> ARCHIVING: termina sessione e archivia
    ARCHIVING --> ACQUISITION: archivio valido + restituzione sicura
    ARCHIVING --> RECOVERY: operazione incompleta
    ACQUISITION --> ERROR: errore critico
    CONSULTATION --> ERROR: errore critico
~~~

Il diagramma rappresenta le transizioni normali. L'attivazione locale del setup Wi-Fi da un dispositivo già configurato deve rispettare l'ownership corrente; se necessario, l'azione viene differita fino a una condizione sicura.

Durante una transizione l'interfaccia mostra un'attesa esplicita, disabilita i comandi concorrenti e riporta il risultato effettivo. Il coordinatore serializza accessi SD e operazioni mutative. La V1 è progettata per un solo operatore attivo: altri browser possono leggere lo stato, ma comandi o accessi incompatibili sono respinti come occupati. Non implementare sessioni operative distribuite, code di lavori per utente o lock multi-client complessi.

### 5.2 Vincolo di esclusività

Non è consentito montare/leggere/scrivere lo stesso volume FAT in firmware mentre il TL2310 lo usa come USB Mass Storage, anche se il firmware effettua soltanto letture.

Il passaggio deve garantire, nell'ordine logico:

- Fine delle operazioni host e gestione sicura della cache, nei limiti del protocollo e del comportamento dello strumento.
- Revoca dell'accesso host e conferma della disconnessione/non disponibilità della memoria USB.
- Mount esclusivo lato firmware, verifica del volume e avvio consultazione.
- Al ritorno, completamento delle operazioni, flush/close, unmount firmware e restituzione dell'accesso host.
- Conferma dello stato effettivo della periferica, evitando di indicare USB pronta durante una commutazione fallita.

Una finestra di inattività USB, da sola, non dimostra lo svuotamento della cache dell'host. Utilizzare TinyUSB MSC/esp_tinyusb, senza scrivere un driver MSC proprietario. Verificare la versione esatta delle API e degli eventi; l'esito della sola chiamata di cambio mount point (ad es. tinyusb_msc_set_storage_mount_point nelle versioni che la espongono) non basta a dimostrare mount/unmount riusciti. Attendere eventi di completamento pertinenti, verificare proprietà e mount reali, impedire I/O tardivi dell'host e disabilitare eventuali passaggi automatici incompatibili con il coordinatore. In una transizione la proprietà può essere NONE, mai contemporaneamente host e firmware.

La sequenza concreta di flush/eject/detach/attach è bloccata dalla PoC. Un detach avviato dalla periferica non garantisce il flush della cache lato host. Definire e validare la procedura applicabile al TL2310 dopo la conclusione delle misure, includendo il comportamento dell'host e i dati effettivamente persistiti; non promuovere un semplice ritardo o un test di inattività a garanzia di sicurezza. Se non si può stabilire una procedura affidabile per il flusso concordato, non concedere l'accesso firmware e non rilasciare la funzione: occorre rivedere il design. Un handoff parzialmente riuscito deve essere recuperato in uno stato sicuro, senza indicare USB pronta fino a verifica effettiva.

Durante ACQUISITION l'interfaccia web usa soltanto configurazione e stato hardware/cache tecnica in memoria interna; non legge la SD per aggiornare contatori o elenchi. Un dato cached deve essere marcato come non aggiornato. L'host vede potenzialmente anche le cartelle d'archivio perché nella V1 si espone un unico volume FAT32. FAT non protegge gli originali dalle scritture dell'host; la PoC deve verificare che il TL2310 non li modifichi durante avvio, misure e riconnessioni. Se questa condizione non è soddisfatta occorre rivedere lo storage prima dell'uso reale. Non introdurre preventivamente partizioni virtuali, filesystem sovrapposti o filtri di scrittura a livello blocchi.

### 5.3 Consultazione abbandonata

Scelta approvata: manuale o ritorno automatico per inattività, configurabile. Il default del timeout proposto è 5 minuti. L'attività pertinente di consultazione rinnova il timeout; il semplice polling dello stato non lo rinnova. Esportazioni, archiviazioni, scritture, backup e recuperi in corso non vengono interrotti dal timer. Il timer considera l'attività pertinente dell'operatore e qualsiasi operazione SD in corso. Non implementare timer individuali per più operatori; il polling dello stato non deve mantenere la consultazione aperta.

Il ritorno automatico non archivia. In caso di perdita Wi-Fi durante consultazione si applica la stessa politica, con recupero locale tramite pulsante fisico quando sicuro.

### 5.4 Rete indipendente

Stati di rete: connesso, disconnesso, riconnessione, AP setup. Tentativi di riconnessione non bloccanti. L'acquisizione deve rimanere possibile offline se SD e USB sono disponibili.

## 6. Display, LED e pulsante

Il display orizzontale 160 x 80 (hardware da confermare sulla revisione effettiva) deve essere leggibile a colpo d'occhio, con fondo scuro, testo ad alto contrasto e colori coerenti. Il logo aziendale è opzionale, caricato via web, ridimensionato e convertito preferibilmente dal browser prima dell'invio, con dimensione massima validata dal firmware e memorizzazione fuori dalla SD condivisa. Nessun decoder di immagini generico nel firmware: un'immagine RGB565 da 160 x 80 richiede 25.600 byte (160 x 80 x 2); utilizzare un formato limitato e buffer/trasferimento adeguati. Può apparire all'avvio, nella schermata operativa se leggibile e nella web UI. Non modifica i CSV.

| Stato | Testo principale | Informazioni secondarie | LED proposto |
|---|---|---|---|
| Avvio | AVVIO / Inizializzazione | Nome/logo | Neutro |
| Setup | SETUP | SSID AP, indirizzo configurazione | Viola fisso |
| Acquisizione | USB PRONTA | IP, Wi-Fi, SD OK | Verde fisso |
| Acquisizione offline | USB PRONTA | Wi-Fi assente, SD OK | Verde fisso |
| Consultazione | USB IN PAUSA | IP, gestione da PC | Blu fisso |
| Archiviazione / recupero | ARCHIVIAZIONE / RIPRISTINO | Non scollegare | Giallo lampeggiante |
| Errore critico | ERRORE / USB non pronta | Motivo sintetico | Rosso lampeggiante |

Per il backup mostrare attività/esito senza nascondere la reale disponibilità USB. Un avviso non critico non deve essere confuso con un errore bloccante. La semantica dei colori deve essere accompagnata da testo. Non mostrare il numero delle misure durante acquisizione se richiede lettura della SD; USB PRONTA non certifica ogni singola scrittura.

Esempio grafico indicativo (dimensione effettiva 160 x 80):

~~~
┌────────────────────────┐
│ ACQUISIZIONE       WiFi│
│       USB PRONTA       │
│      192.168.1.45      │
│ Laboratorio      SD OK │
└────────────────────────┘
~~~

Display sempre acceso oppure risparmio configurabile; default proposto sempre acceso, timeout e luminosità regolabili. Risveglio al cambio di stato rilevante o pressione breve; gli stati critici restano riconoscibili. Rotazione 0°/180°; LED abilitabile/disabilitabile e intensità regolabile.

### 6.1 Pulsante fisico

| Pressione, valutata al rilascio | Azione |
|---|---|
| Inferiore a 3 s | Risveglia il display oppure cambia schermata informativa |
| Da 3 s inclusi a meno di 10 s | Ritorno sicuro in acquisizione senza archiviare |
| Da 10 s inclusi | Richiesta attivazione setup Wi-Fi |

Visualizzare durante la pressione l'azione che verrebbe eseguita al rilascio; debounce e intervalli non sovrapposti. Una pressione lunga non esegue prima quella intermedia. Le azioni non possono interrompere una transazione, cancellare o archiviare dati, né aggirare l'ownership. Il comportamento elettrico del pulsante BOOT durante reset/accensione deve essere validato; le funzioni indicate valgono a firmware operativo.

## 7. Interfaccia web

Applicazione locale, leggera, in italiano, principalmente per desktop, utilizzabile anche da telefono per setup. Risorse HTML/CSS/JS statiche in flash, nessuna dipendenza da Internet. Il browser renderizza l'interfaccia e svolge le elaborazioni di presentazione; il firmware espone un numero limitato di endpoint HTTP per stato, configurazione, elenco/download file e comandi. Aggiornamento dello stato tramite polling HTTP semplice e sospendibile; niente WebSocket, framework frontend pesanti o bus di eventi. Le risposte file/elenco sono limitate o trasmesse in streaming, senza caricare tutto l'archivio in RAM.

### 7.1 Layout concordato

- Top bar fissa: logo/nome azienda, nome strumento/dispositivo, stato operativo, USB, Wi-Fi, microSD, backup, avvisi e comando esplicito di cambio modalità. Icone con descrizioni comprensibili.
- Navigazione principale con soli due tab: **Misurazioni** (iniziale) e **Archivio**.
- Impostazioni aperte dall'icona ingranaggio in alto a destra, non da un terzo tab.
- Area centrale dedicata alla sezione selezionata.
- Footer discreto: versione firmware, IP e capacità SD (dato aggiornato soltanto quando sicuro).

~~~
┌───────────────────────────────────────────────────────────────┐
│ [Logo] Smart USB Manager / Hach TL2310             [!] [⚙]   │
│ Acquisizione  | USB pronta | Wi-Fi | SD | Backup | [Consulta] │
├───────────────────────────────────────────────────────────────┤
│ Misurazioni  |  Archivio                                      │
├───────────────────────────────────────────────────────────────┤
│                                                               │
│                     Contenuto della sezione                   │
│                                                               │
├───────────────────────────────────────────────────────────────┤
│ Firmware v…                                  IP … | SD …     │
└───────────────────────────────────────────────────────────────┘
~~~

Stile compatto, top bar blu scuro e area di lavoro neutra; tema chiaro/scuro, branding configurabile. Niente pagina Panoramica separata. Il solo cambio tab non cambia modalità. Riferimento grafico approvato: [mockup HTML autonomo](../mockups/smart-usb-manager.html). Il mockup resta invariato; rappresenta il comportamento e lo stile, non una specifica di implementazione o di sicurezza. Elementi rinviati (in particolare pulizia automatica e vista analitica definitiva) non diventano requisiti della V1 solo perché presenti nel mockup.

### 7.2 Disponibilità funzioni

| Funzione | Acquisizione | Consultazione |
|---|---|---|
| Top bar, notifiche, impostazioni in memoria interna | Sì | Sì |
| Richiesta cambio modalità | Sì | Sì |
| Lettura dati grezzi e archivio SD | No | Sì |
| Download originali/mensili | No | Sì |
| Archiviazione, rigenerazione, backup da SD | No | Sì |
| Elaborazione analitica | SPEC 02 | SPEC 02 |

Impostazioni che incidono su USB/SD o operazioni in corso si applicano solo in una condizione sicura. Nessuna azione mutativa tramite semplice GET, caricamento pagina o navigazione; il controllo scadenze backup è indipendente.

### 7.3 Accesso

Scelta approvata C: gestione ordinaria disponibile sulla rete locale fidata; configurazione, credenziali, diagnostica sensibile, cancellazioni, ripristino e riavvio protetti da autenticazione amministrativa.

Poiché anche i comandi ordinari possono sospendere l'acquisizione, la messa in esercizio richiede una rete autorizzata e isolata, non accesso Internet o port forwarding. Se tale precondizione non è soddisfatta, proteggere anche le funzioni operative prima dell'uso reale. Convalida server-side, protezione contro richieste cross-origin/CSRF, nessun accesso a percorsi arbitrari o divulgazione di segreti. Il provisioning e il trasporto delle credenziali devono rispettare le politiche aziendali: HTTP non protegge password e dati da intercettazione sulla rete. Validare un canale amministrativo protetto (HTTPS o procedura equivalente autorizzata) e il suo costo in RAM prima del rilascio, senza presumere che la cifratura NVS protegga il traffico. Nessun sistema di ruoli o gestione utenti generalizzato.

### 7.4 Sezione Misurazioni

Mostra stato, file correnti e accesso alla sessione grezza durante consultazione; permette ritorno in acquisizione o archiviazione completa. In acquisizione mostra un messaggio e un comando esplicito di consultazione. La vista analitica definitiva, i filtri, la selezione e gli output appartengono alla SPEC 02. Nessun layout provvisorio delle colonne è vincolante.

### 7.5 Sezione Archivio

Navigazione per strumento, anno, mese e sessioni archiviate, con area SenzaData se l'ora di archiviazione non era attendibile. Mostra il registro mensile con stato/numero di misure quando disponibile e gli originali delle sessioni. Nella V1 download dei singoli originali e mensili; eventuale elenco di file scaricabili, non creazione ZIP o pacchetti annuali. Permette rigenerazione del mensile. Non permette alterazioni analitiche o cancellazioni automatiche/ordinarie. Rielaborazione storica demandata alla SPEC 02.

## 8. Archivio locale e mensili

### 8.1 Struttura

Esempio, nomi sessione e file puramente illustrativi:

~~~
/logger/
  <CSV prodotti dallo strumento>
/Backup/
  TURB-01/
    2026/
      11/
        Originali/
          2026-11-27_103000_<session-id>/
            <nome originale Hach>.csv
        TURB-01_2026-11.csv
      12/
        Originali/
          2026-12-02_164500_<session-id>/
            <nome originale Hach>.csv
        TURB-01_2026-12.csv
~~~

Il percorso di input /logger è configurabile. Backup è l'archivio locale, non una copia di sicurezza indipendente. L'ID strumento è validato e adatto al filesystem. Gli originali sono raggruppati per data di archiviazione e identificativo sessione univoco; mantengono il nome originale e il contenuto byte per byte. Non usare solo timestamp come identificativo: assegnare un identificativo stabile con verifica delle collisioni sul volume.

Tre date non vanno confuse: data misura dal CSV, data archiviazione dall'orologio attendibile del dongle, scadenza backup dall'orologio attendibile del dongle. In assenza di ora attendibile (es. riavvio senza NTP), conservare la sessione in /Backup/<ID>/SenzaData/Originali/<session-id>/, senza inventare timestamp né richiedere rete per salvare gli originali. Non è obbligatorio ricollocarla dopo la sincronizzazione: resta identificabile e consultabile. I mensili si ricavano comunque dalle date valide delle misure. La struttura tecnica dei pochi metadati e temporanei non è vincolata a nomi specifici.

### 8.2 Archiviazione completa

Scelta approvata A: **Termina sessione e archivia** riguarda tutti i CSV ammissibili nella cartella di acquisizione, anche se non selezionati per refertazione e anche se prodotti in diverse accensioni. Non coinvolge indiscriminatamente altri file presenti sulla SD. I file inattesi sono segnalati e conservati.

Con proprietà FIRMWARE, eseguire un'unica operazione serializzata:

1. Individuare i file e controllare leggibilità, spazio e destinazione; se vuoto, non creare una sessione fittizia. Un CSV non riconosciuto è comunque un originale da conservare.
2. Assegnare una cartella di sessione stabile e registrare prima di qualsiasi modifica distruttiva una sola operazione pendente persistente (origine, destinazione, file previsti, identità/riscontro essenziale).
3. Trasferire un file alla volta. Strategia preferita per i file piccoli: copia a blocchi, flush/close, verifica di dimensione e contenuto mediante hash streaming, quindi rimozione dell'originale da logger soltanto dopo conferma della copia integra e stato recuperabile. Non sovrascrivere. Un rename sullo stesso volume è un'alternativa solo se la PoC ne valida il recupero dopo interruzioni.
4. Registrare gli originali conservati e i mesi interessati; aggiornare i soli registri mensili interessati. Un errore di accorpamento non giustifica cancellazioni degli originali.
5. Concludere l'operazione locale, distinguendo esito originali e mensili, e rimuovere i file temporanei esclusivamente quando sicuro. Un mensile non aggiornato deve rimanere esplicitamente marcato come tale.
6. Se dovuto, eseguire il backup nella finestra utile, con budget di tempo e uscita controllata. Un fallimento SMB non invalida l'archiviazione locale. Restituire la memoria allo strumento appena lo stato locale lo consente.

Utilizzare un solo piccolo journal/record di lavoro per l'archiviazione in corso, con scritture persistenti e riscontri sufficienti al recupero; un marker in NVS può segnalare la necessità di recupero prima di esporre la SD. Dopo un'interruzione riconciliare origine/destinazione/hash e riprendere la stessa sessione. Non introdurre un database, event sourcing, una cronologia transazionale per ogni record CSV o manifest duplicati. Le cartelle sono la fonte dell'inventario; conservare solo metadati minimi non derivabili (es. stato di completamento e mensili pendenti).

La verifica e il recupero devono essere collaudati anche se FAT non fornisce transazioni multi-file. Non presumere atomicità durevole di rename o flush; in presenza di un conflitto non risolvibile automaticamente conservare entrambe le copie, fermare l'operazione rischiosa e richiedere una verifica. Nessun falso OK e nessuna nuova sessione creata come retry.

### 8.3 Registro mensile grezzo

- Un file per ID strumento e mese di misura, intestazione una sola volta, struttura CSV Hach supportata.
- Nessuna normalizzazione analitica, nessun arrotondamento, nessuna sostituzione di valori.
- Ordine stabile di sessione/file/posizione nel file; **non è richiesto un ordinamento cronologico globale del CSV mensile sul dongle**. Ordinamento della vista per data, ID, risultato e altre colonne demandato al browser (SPEC 02). Non introdurre external merge sort, indici di record o ordinamento dell'intero mese in RAM.
- Tutte le ripetizioni legittime conservate, anche se ID, valore e timestamp coincidono.
- Il mese è attribuito alla data effettiva della misura secondo il formato verificato dello strumento, non alla data di archiviazione o di modifica del file.
- Una sessione che attraversa due mesi rimane intera negli originali; ogni riga entra nel registro del proprio mese. La consultazione distingue mese di misura da mese di archiviazione.
- Rigenerare solo i mesi modificati (e quelli richiesti esplicitamente) a partire dagli originali archiviati, includendo sessioni a cavallo dei mesi e SenzaData. Scorrere le cartelle e leggere i CSV progressivamente, con buffer riutilizzabili e una dimensione massima di record esplicita; non caricare interi file o elenchi illimitati in RAM. L'ordine di visita deve essere riproducibile, non dipendere dall'ordine casuale di enumerazione FAT.
- La strategia iniziale può effettuare una scansione sequenziale per ogni mese interessato; misurare prima di introdurre ottimizzazioni o un indice. Un eventuale semplice riepilogo dei mesi di misura per sessione serve solo se necessario, non è un database di record.
- Generare un temporaneo, verificare intestazione, conteggio dei record e contenuto; pubblicare in modo recuperabile, preservando la versione precedente valida fino al completamento. Se fallisce, mantenere il mese pendente e ritentare senza duplicare righe.
- Intestazioni, codifiche o schemi incompatibili non vengono combinati senza regola esplicita validata. Originali sempre conservati. Date invalide/ambigue rendono necessario un avviso e impediscono una classificazione inventata. Un registro parziale o non aggiornato non è indicato come completo.

Il registro mensile è derivato, non la fonte autorevole. Un mese viene rigenerato dagli originali una sola volta per operazione, non da un altro mensile o tramite append non idempotente. Il parser si limita alle esigenze di archiviazione del formato verificato; nessun motore di profili universale nella V1. Stabilire formato, record multilinea e limiti da CSV reali prima di implementarlo.

L'idempotenza riguarda la ripetizione del lavoro del dispositivo (stessa sessione/file/posizione), non un dedup indiscriminato per contenuto. Se Hach riesporta misure già presenti quando ricrea il CSV, la strategia di riconciliazione richiede evidenze del formato e della PoC; non eliminare presunti duplicati senza un'identità affidabile. La V1 non è accettabile se la normale archiviazione causa riesportazioni ambigue non gestite.

### 8.4 Archivi e spazio

Nella V1: soglie di avviso configurabili, spazio disponibile misurato esclusivamente durante proprietà FIRMWARE e ultimo valore noto esplicitamente marcato durante acquisizione. Verificare anche lo spazio necessario per copie temporanee e rigenerazione mensile. In caso di spazio insufficiente conservare gli originali e segnalare l'operazione non eseguibile; mai formattare o cancellare automaticamente.

**Pulizia automatica rinviata oltre la V1**, come approvato nella revisione tecnica: non esporre un comando attivabile, non implementare retention, cataloghi di dati rimossi o recupero automatico da SMB per la rigenerazione. Il requisito di futura configurabilità resta nel backlog, non è un criterio di rilascio della V1.

Motivazione: il costo di retention sicura (sessioni cross-month, revisione remota verificata, ripristino degli originali, riconciliazione) è sproporzionato prima di misurare i volumi effettivi. Stima illustrativa, da sostituire con CSV reali: volume annuale di originali + mensili ≈ misure/giorno x giorni/mese x byte/record x 12 x 2; escluse intestazioni, overhead, temporanei e metadati.

Per una versione successiva, nessuna pulizia potrà coinvolgere logger, operazioni incomplete o dati privi di copia esterna verificata della revisione effettiva; servirà una specifica separata per la conservazione e il ripristino. Nella V1 gli originali archiviati restano tutti localmente.

## 9. Backup esterno SMB diretto

### 9.1 Obiettivo

Scelta approvata: il T-Dongle-S3 effettua direttamente il backup su cartella SMB configurabile. Non richiede script VBA/PowerShell, agenti o servizi sul PC. Il browser è solamente un punto di controllo. La soluzione deve poter essere riconfigurata per un altro strumento o destinazione.

### 9.2 Impostazioni

- Abilitazione backup automatico.
- Server/condivisione/percorso SMB, ad es. \\SERVER\Laboratorio\Torbidimetria (segnaposto).
- Utente, password e dominio/workgroup se richiesto.
- Periodicità: giornaliera, settimanale, mensile (default proposto), a ogni archiviazione.
- Contenuto: originali di sessione e registri mensili, entrambi raccomandati; configurabili. Un backup dei soli mensili non equivale a backup degli originali.
- **Verifica connessione**, **Esegui backup ora**, esito ultimo trasferimento, periodi pendenti.

La verifica connessione deve distinguere raggiungibilità, autenticazione e permessi effettivi di scrittura/lettura; eventuale file di prova è isolato e rimosso. Usare libsmb2 con SMB2/3, server e condivisione espliciti. Non implementare discovery, Kerberos o modalità aggiuntive preventivamente: verificare subito i requisiti reali del server (autenticazione, signing ed eventuale cifratura) e la disponibilità di RAM. Se la configurazione richiesta non è supportata non effettuare downgrade a SMB1 o disattivare protezioni aziendali; il backup diretto resta bloccato fino a revisione tecnica.

### 9.3 Scadenze e attivazione

All'apertura dell'interfaccia controllare se il periodo di backup è maturato. Se l'unità è in acquisizione, registrare la necessità del backup senza sospendere la USB; eseguire alla prima finestra di consultazione/archiviazione utile. Ricontrollare anche in occasione dell'archiviazione e del ritorno a uno stato idoneo. La sola apertura della pagina non cambia ownership. Il backup non richiede che il browser rimanga aperto una volta avviato.

Per periodicità mensile trasferire i mesi conclusi e non sincronizzati, non soltanto l'ultimo; se a inizio mese lo strumento è spento, recuperare il lavoro alla prima occasione utile. Esempio: prima consultazione di gennaio dopo la chiusura di dicembre, backup automatico del periodo precedente. Se arrivano originali tardivi o mensili rigenerati dopo il backup, invalidare la conferma precedente per la revisione modificata. Un periodo già chiuso torna immediatamente pendente e viene ritrasferito alla prima finestra utile, senza attendere la scadenza del mese successivo. Se il contenuto è identico non serve ritrasmetterlo. Giornaliera/settimanale seguono periodi di calendario (settimana lunedì-domenica proposta); a ogni archiviazione sincronizza la nuova sessione e i registri modificati senza attendere la chiusura del mese. Backup manuale consente sincronizzazione anche del periodo corrente.

La scadenza riguarda i dati già archiviati; non sposta automaticamente logger. Un orologio non attendibile sospende la valutazione delle scadenze di calendario, non la conservazione locale; backup manuale e a ogni archiviazione possono operare senza attribuire una data di completamento fittizia. Fuso orario configurato e SNTP/NTP aziendale ove disponibile. Non trattare l'ultimo timestamp persistito come ora attuale dopo una perdita di alimentazione.

### 9.4 Trasferimento e integrità

La destinazione riproduce la gerarchia per strumento/anno/mese (o SenzaData), distinguendo originali e mensili. Gli originali cross-month rimangono integri nella loro posizione archivistica; se entrambi i contenuti sono abilitati, il backup del mese deve includere tutti gli originali necessari per ricostruirlo, anche se archiviati altrove. Si tratta di una copia unidirezionale, non di un sistema di sincronizzazione generale.

- Un solo trasferimento alla volta; apertura della connessione SMB soltanto quando utile, chiusura e rilascio delle risorse al termine. Buffer a blocchi riutilizzabili.
- Riepilogo persistente minimo di file/revisione/destinazione già verificati (percorso, dimensione e hash); periodi pendenti derivabili dal riepilogo e dai file archiviati. Nessun database delle sincronizzazioni. Un cambio destinazione o contenuto invalida le conferme pertinenti.
- Copiare verso un temporaneo remoto e verificare l'effettivo contenuto remoto in lettura mediante hash streaming prima della pubblicazione; controllare l'esito finale. Non basta il successo della write. Utilizzare l'implementazione hash della piattaforma, es. SHA-256, senza codice crittografico proprietario.
- Non ritrasmettere file invariati già verificati nella stessa destinazione se la copia è ancora presente; in caso di dubbio/conflitto verificare il contenuto. Un originale remoto differente non va sovrascritto silenziosamente; segnalare conflitto. Non effettuare un monitoraggio continuo della destinazione.
- Sostituire un mensile solo dopo verifica, con procedura di pubblicazione recuperabile coerente con le garanzie del server. Se interrotta, riconciliare il temporaneo e il file finale prima di dichiarare completato il backup.
- In caso di interruzione ripetere dall'inizio soltanto il file non completato/verificato; niente ripresa per offset, trasferimenti paralleli, sincronizzazione bidirezionale o rilevamento remoto in tempo reale.
- Impostare esplicitamente timeout SMB/rete e un limite di retry per finestra operativa; non affidarsi a default potenzialmente senza timeout. Il coordinatore deve poter concludere o interrompere in modo controllato il backup e restituire la USB entro un budget da stabilire e misurare nella PoC, registrando i file pendenti. Nessuna attesa indefinita per server non raggiungibile.
- Nessun backup completo finché mancano elementi obbligatori o la revisione corrente è non verificata. La conferma documenta la copia verificata al momento del trasferimento, non garantisce la futura disponibilità del server. Nessuna eliminazione locale o remota automatica nella V1.

Il backup usa la SD solo in proprietà FIRMWARE; non provoca disconnessione autonoma. È indipendente dal browser una volta avviato, ma non deve trattenere la memoria oltre la finestra utile: dare priorità alla richiesta di ritorno in acquisizione dopo chiusura file/connessione e salvataggio del minimo stato persistente. Le operazioni locali non interrompibili per integrità dei dati devono invece raggiungere un punto sicuro.

## 10. Errori, diagnostica e recupero

### 10.1 Classificazione

| Evento | Risposta |
|---|---|
| Wi-Fi assente | Avviso, acquisizione continua se disponibile |
| SMB non raggiungibile / autenticazione errata | Backup pendente, retry alla prossima occasione, acquisizione non bloccata |
| Ora non attendibile | Sospendere scadenze di calendario; archiviare gli originali in SenzaData, mensili da date misura valide |
| CSV sconosciuto / data non valida | Conservare originale, segnalare mensile incompleto/non aggiornato |
| Errore archiviazione | Conservare origine o copia verificata, journal e recupero |
| SD quasi piena | Avviso; nessuna pulizia automatica nella V1 |
| SD piena | Errore di disponibilità scrittura; non promettere nuovi salvataggi |
| SD assente/danneggiata | Errore critico, nessuna formattazione automatica |
| Handoff USB fallito | Bloccare accessi concorrenti e mostrare stato reale |
| Configurazione non valida | Ultima configurazione valida o setup controllato |

### 10.2 Diagnostica

Top bar con notifiche attive e indicazione di backup/stato. Dettagli e registro scaricabile nelle impostazioni. Utilizzare un buffer circolare RAM di dimensione limitata per diagnostica ordinaria; rendere persistenti soltanto eventi critici, esiti di lavori e dati necessari al recupero, con scritture raggruppate e limite di dimensione. Non scrivere continuamente in NVS/flash per polling, letture USB o singoli record CSV. Il registro sintetico deve essere consultabile in acquisizione senza accesso FAT.

Registrare almeno avvio, cambi di stato rete e USB, errori, esito archiviazione/mensile/backup, spazio, recupero e modifiche amministrative. Quando l'ora è sconosciuta, indicarla. Nessuna password, token o dato analitico inutile. Usare le funzioni diagnostiche ESP-IDF e log essenziali per le PoC, non una piattaforma di telemetria, monitoraggio distribuito o audit log illimitato.

### 10.3 Recupero

All'avvio verificare eventuali transazioni incomplete prima di esporre la SD all'host. Riprendere o mettere in sicurezza la stessa transazione; non ricreare una sessione indipendente.

- Interruzione in acquisizione: verificare volume/file quando possibile, conservare i CSV; non inventare dati non fisicamente scritti.
- Interruzione in consultazione: tornare in acquisizione dopo verifica.
- Archiviazione interrotta: riconciliare journal, origine, destinazione e checksum.
- Mensile interrotto: conservare ultima versione valida e rigenerare dagli originali.
- Backup interrotto: non confermare il completamento, riprendere alla prossima finestra.
- Impostazioni interrotte: ultima configurazione valida.

In caso di errore non recuperabile, evitare sia la formattazione automatica sia un'indicazione di falsa disponibilità USB. La procedura di recupero manuale e l'eventuale rimozione fisica devono essere documentate.

## 11. Architettura tecnica e scelte di semplicità

| Componente | Candidato tecnico |
|---|---|
| Firmware | ESP-IDF / C++ |
| USB Mass Storage | TinyUSB MSC / esp_tinyusb |
| Supporto dati | microSD, FAT32, un volume |
| Configurazione e stato tecnico essenziale | NVS / flash interna |
| Web server | ESP-IDF HTTP Server |
| UI | HTML/CSS/JavaScript leggeri in flash |
| Backup | libsmb2, port ESP-IDF da verificare |
| Ora | SNTP |
| Display e LED | Driver per T-Dongle-S3, ST7735 e APA102 da confermare |

Hardware target: T-Dongle-S3 standard, non Plus. La documentazione di riferimento indica 16 MB flash, 512 KB SRAM, assenza di PSRAM e display 160 x 80; verificare la revisione fisica, capacità realmente disponibili, pinout e alimentazione. La SRAM nominale non è heap disponibile: Wi-Fi, USB, RTOS, stack dei task, driver SD/display, HTTP e SMB condividono memoria e possono richiedere memoria contigua o DMA. Nessuna assunzione di compatibilità basata soltanto sulle capacità nominali.

Fissare versioni di ESP-IDF e librerie, configurazione pin e partizioni flash dopo le prime verifiche; usare driver e componenti esistenti, evitando implementazioni custom. Non sostituire preventivamente il dongle con hardware Plus o aggiungere periferiche: una modifica hardware va motivata da misure o da un gate fallito.

### 11.1 Quattro responsabilità logiche e un coordinatore

| Responsabilità | Compito |
|---|---|
| USB Manager | Emulazione MSC, proprietà esclusiva dello storage, handoff |
| File Manager | File grezzi, archiviazione, unico lavoro pendente, mensili |
| Network Manager | Wi-Fi, HTTP, SMB, scadenze backup e SNTP |
| Device Manager | Configurazione NVS, display, LED, pulsante e stato sintetico |

Un solo coordinatore operativo serializza passaggi USB, accessi FAT, download, archiviazione, rigenerazione e backup, autorizzando i soli accessi compatibili. Quattro responsabilità non implicano quattro task FreeRTOS: riutilizzare i task forniti dalle librerie e un worker per le operazioni lunghe, senza bloccare il server HTTP o il task USB con un trasferimento SMB. Niente pool di worker, servizi/event bus generici o operazioni SD parallele non necessarie.

L'interfaccia, il logo limitato, la configurazione, il minimo stato tecnico e la diagnostica sintetica risiedono fuori dalla SD condivisa. Sulla SD rimangono dati, temporanei, un journal essenziale e le informazioni minime per riconoscere file e backup. Non mantenere inventari ridondanti di ogni record. Le cartelle e gli originali sono la fonte autorevole.

### 11.2 Budget di risorse e separazione delle fasi

- Misurare prima heap libero, minimo storico e maggiore blocco allocabile (anche con capacità DMA dove pertinente), stack dei task, spazio flash e stabilità elettrica. Usare heap_caps_get_free_size, heap_caps_get_minimum_free_size, heap_caps_get_largest_free_block o API equivalenti della versione scelta.
- Riutilizzare buffer di dimensione limitata, leggere/scrivere/validare in streaming, limitare numero di file aperti e concorrenza. Niente interi mesi, interi archivi o payload illimitati in RAM.
- Acquisizione: USB e Wi-Fi/stato web, senza parser e libreria SMB attiva per trasferimenti. Consultazione/archiviazione: accesso FAT esclusivo; backup: una connessione e un file alla volta, rilascio dei buffer non necessari. Non serve eseguire tutte le attività pesanti contemporaneamente.
- Il browser esegue rendering, ordinamenti e tutta la parte analitica della SPEC 02. Il dispositivo effettua solo parsing minimo per struttura/data e accorpamento, hashing, I/O e stato operativo. Logo elaborato lato browser.
- Misurare il comportamento anche con risorse web aperte, display/LED attivi, Wi-Fi in riconnessione, trasferimenti SMB e ripetuti handoff. Definire nel piano margini minimi di heap, blocchi allocabili, stack e budget temporali in funzione delle misure, non della sola SRAM nominale.
- Nessuna formattazione automatica per risolvere errori di mount. Nessuna semplificazione può rimuovere le protezioni di integrità, esclusività e credenziali.

Non introdurre database, framework frontend pesanti, cloud, accesso concorrente FAT, installazione obbligatoria sul PC, motore transazionale generico, profili multipli, external sort, ZIP annuali, sincronizzazione bidirezionale o retention automatica nella V1. Verificare licenze e dipendenze prima della distribuzione.

Riferimenti tecnici (verificare le API nella versione effettivamente utilizzata):
- LILYGO T-Dongle-S3: https://wiki.lilygo.cc/products/t-dongle-series/t-dongle-s3/
- ESP-IDF: https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/
- Componenti Espressif: https://components.espressif.com/components/espressif/esp_tinyusb
- TinyUSB: https://github.com/hathach/tinyusb
- libsmb2: https://github.com/sahlberg/libsmb2
- Esempio ESP-IDF SMB client: https://github.com/nopnop2002/esp-idf-smb-client
- Manuale Hach TL2310: https://cdn.hach.com/7FYZVWYB/at/5x7x3mftpkpqnbq7rm3hx53m/DOC3425380534.pdf

## 12. PoC e criteri di accettazione

Sviluppare prima un firmware di prova minimo, con misure di test e confronto con una chiavetta normale. I gate hardware precedono lo sviluppo completo della UI, dell'archiviazione e della configurazione. Il mockup approvato resta il riferimento grafico, non richiede una prima implementazione completa.

| Gate | Verifica minima | Evidenza richiesta |
|---|---|---|
| 1 — Hardware e memoria | Revisione scheda, pinout, SD, risorse reali, alimentazione TL2310 durante Wi-Fi/scrittura SD, anche con lettore barcode collegato | Baseline heap/minimo/blocco maggiore, flash, assorbimento/tensione ove misurabili, errori e reset |
| 2 — MSC | Riconoscimento TL2310, creazione cartella, CSV incrementale, persistenza; verifica assenza di modifiche alle cartelle di archivio | CSV reali, log e confronto byte/hash prima/dopo |
| 3 — Handoff e nuova sessione | Commutazione esclusiva, eventi mount/unmount reali, cache host, riconnessione senza riavvio; continuazione sullo stesso file e ricreazione dopo spostamento | Tracce USB/stati, CSV prima/dopo, verifica di nome e contenuto e riconciliazione misure |
| 4 — SMB diretto | Accesso al server autorizzato con le sue politiche, scrittura/lettura verificata, timeout, interruzione e retry per file | Esiti autenticazione, checksum remoto, risorse e tempi |
| 5 — Integrazione minima | MSC, Wi-Fi, SD, display, HTTP e SMB nello stesso firmware, rispettando le fasi serializzate; ripetuti handoff e trasferimenti | Heap libero/minimo/blocco maggiore e stack, stabilità alimentazione, tempi, assenza reset/leak/errori e recupero |

I gate 1–5 devono essere risolti prima dello sviluppo funzionale completo. Non occorre realizzare cinque prodotti separati: si può estendere la stessa PoC minima. Gate 3 bloccante per la consultazione senza rimozione fisica; gate 4 bloccante per il backup diretto; gate 1 e 5 bloccanti per l'hardware scelto. Un esito negativo richiede una decisione di revisione (non passare automaticamente a hardware diverso, script PC, SMB1 o accessi concorrenti).

Le PoC utilizzano il TL2310, il dongle e la rete autorizzata reali. Disponibilità di librerie, successo di una chiamata MSC o test su PC non dimostrano funzionamento sullo strumento. Non introdurre il sistema nella routine del laboratorio prima del superamento dei gate e del collaudo funzionale.

### 12.1 Integrità end-to-end

Eseguire almeno 20 cicli consecutivi proposti di misura → scrittura → consultazione → archiviazione (o ritorno senza archiviare) → acquisizione. Il riferimento deve essere un elenco indipendente delle misure attese, eventualmente confrontato con memoria interna TL2310/esportazione manuale. Testare più accensioni e almeno una sessione contenente file multipli.

Criteri di superamento durante le condizioni supportate:

| Indicatore | Esito |
|---|---|
| Misure attese mancanti | 0 |
| Duplicati introdotti dal sistema | 0 |
| Originali alterati | 0 |
| CSV danneggiati | 0 |
| Riavvii TL2310 richiesti dopo normale handoff | 0 |
| Accessi contemporanei allo stesso filesystem | 0 |

Non considerare il semplice conteggio righe sufficiente: verificare corrispondenza di contenuti, intestazioni, checksum degli originali e aggregazione per mese. Includere handoff subito dopo il termine della misura secondo la procedura supportata, ritorno senza archiviare, archiviazione e ricreazione del CSV, confronto con file di riferimento e memoria interna dello strumento, e verifica delle cartelle archiviate esposte all'host. Venti cicli sono un minimo proposto di collaudo preliminare, non una dimostrazione di assenza assoluta di rischi di cache o perdita di alimentazione.

Le misure effettuate mentre la USB è non disponibile vanno trattate separatamente: verificare il comportamento Hach e definire una procedura di riconciliazione se disponibile. Nessun requisito di recupero automatico può essere dichiarato soddisfatto senza prova.

### 12.2 Collaudo funzionale

| Area | Criteri |
|---|---|
| Prima configurazione | Setup AP, rete DHCP/statico, persistenza, cambio cartella e ID senza perdere sessioni, export/import senza segreti |
| Stati | Avvio acquisizione, consultazione solo esplicita, ritorno manuale e automatico, proprietà reale verificata, coordinatore unico e rifiuto comandi incompatibili |
| Display / LED / pulsante | Stati coerenti, logo, luminosità, risparmio, rotazione, tre pressioni senza azioni intermedie |
| Web | Due tab, top bar persistente, impostazioni protette, tema, funzionamento offline da Internet |
| Archivio | Archiviazione completa, originali byte-identici, collisioni gestite, mensili deterministici senza sort globale, più mesi, SenzaData, rigenerazione dei mesi interessati e download singoli |
| Backup | Periodicità, recupero arretrati, mesi tardivamente aggiornati subito pendenti, retry del singolo file, verifica remota, cambio destinazione, timeout e ritorno in acquisizione |
| Recupero | Interruzione durante ogni fase di archiviazione/mensile/backup, recupero senza duplicati, stato reale |
| Spazio | Avvisi, misura solo con ownership firmware, spazio per temporanei, nessuna eliminazione automatica nella V1 |

Testare inoltre Wi-Fi assente, server irraggiungibile, credenziali errate, clock non sincronizzato, SD assente/piena, filesystem corrotto, CSV sconosciuto, browser chiuso o secondo client con comando incompatibile, cambio mese/anno, pressione pulsante durante operazioni, riavvio improvviso, e misura effettuata durante consultazione. Per le interruzioni, verificare i punti critici prima/dopo copia verificata, rimozione sorgente, pubblicazione mensile e pubblicazione remota. Verificare il recupero manuale di originali e registri dal backup SMB; la pulizia automatica non è una funzione della V1.

### 12.3 Sequenza di rilascio indicativa

- PoC: cinque gate anticipati su hardware, MSC, handoff/ricreazione, SMB e integrazione minima, prima dello sviluppo funzionale completo.
- V0.1: MSC, ownership e commutazione web.
- V0.2: archiviazione e registri mensili.
- V0.3: backup SMB automatico.
- V0.4: UI, display, configurazione, diagnostica essenziale e avvisi spazio.
- V1.0: SPEC 01 completata e collaudata.
- SPEC 02: definizione separata dell'elaborazione analitica principalmente nel browser.
- Backlog post-V1: eventuale pulizia automatica su backup verificato; specifica e collaudo separati.

La numerazione è indicativa e non impone un'architettura a fasi artificiale. Le protezioni minime di integrità, ownership e recupero sono obbligatorie sin dalle prime PoC che scrivono dati.

## 13. Decisioni approvate e punti aperti

| Tema | Decisione concordata |
|---|---|
| Passaggio consultazione | B: comando esplicito web |
| Rete | STA normalmente, AP solo setup/riconfigurazione |
| Consultazione abbandonata | C: manuale o timeout configurabile |
| Display | C: sempre acceso o risparmio configurabile; branding |
| Pulsante | Breve display, 3 s ritorno acquisizione, 10 s setup |
| UI | Misurazioni + Archivio, top bar con panoramica, impostazioni via ingranaggio |
| Accesso | C: operativo rete fidata, amministrazione protetta |
| Elaborazione analitica | SPEC 02 separata |
| Archiviazione | A: tutti i CSV di lavoro, originali immutati, mensile grezzo |
| Backup | SMB diretto, periodicità/percorso configurabili, controllo all'apertura |
| Spazio | Revisione approvata: V1 solo avvisi; precedente requisito C (pulizia configurabile con backup verificato) rinviato al backlog post-V1 |
| Configurazione strumento | Essenziale, cartella di acquisizione modificabile, ID e archivi separati |
| Revisione embedded | Coordinatore unico, quattro responsabilità logiche, buffer riutilizzabili, singolo operatore attivo, nessuna elaborazione analitica sul dongle |
| Mensili | Rigenerazione dei soli mesi interessati in ordine deterministico, ordinamento di presentazione nel browser |
| Backup | Trasferimento sequenziale per file, verifica remota, retry senza ripresa per offset, timeout e mesi chiusi modificati immediatamente pendenti |
| Mockup | Riferimento grafico invariato; non determina l'architettura interna |
| Gate tecnici | Hardware/RAM/alimentazione, MSC, handoff/ricreazione, SMB, integrazione prima dello sviluppo completo |

Punti aperti da chiudere con il piano e i gate: alimentazione effettiva con barcode/Wi-Fi, revisione hardware e budget RAM/flash/stack, protocollo USB e cache host, ricreazione dei CSV, schema CSV reale e riconciliazione misure non esportate, comportamento FAT dopo power loss, compatibilità SMB con le protezioni aziendali, budget di timeout e dimensione buffer/record, sicurezza del provisioning e del canale amministrativo. Default indicati come proposti (5 minuti, dettagli delle scadenze e delle soglie, nomi ed esempi) sono affinamenti da validare, non evidenze sperimentali. L'architettura semplice non riduce i requisiti di integrità. Le modifiche della v1.1 sono decisioni di design, non risultati di prove fisiche.

La repository resta privata durante lo sviluppo. Non committare file analitici reali, credenziali, percorsi aziendali effettivi o loghi non autorizzati. La licenza del progetto non è ancora scelta.
