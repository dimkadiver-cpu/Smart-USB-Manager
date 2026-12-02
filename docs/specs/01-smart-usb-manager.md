# SPEC 01 — Smart USB Manager

- Data: 2026-12-02
- Versione: 1.0-design (baseline funzionale)
- Stato: requisiti funzionali concordati; implementazione e compatibilità hardware non ancora validate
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
- Backup SMB diretto, politiche temporali, diagnostica, recupero e gestione dello spazio.
- PoC e criteri di accettazione.

### 1.2 Perimetro rinviato alla SPEC 02 — Report Manager

Interpretazione analitica dei CSV, estrazione/normalizzazione ID, filtri e selezione delle misure, gestione ripetizioni, eventuali limiti e arrotondamenti, tabella semplificata pronta per copia e incolla, esportazione elaborata e stampa. Il Report Manager VBA esistente è un riferimento funzionale, non un vincolo implementativo.

La SPEC 02 potrà utilizzare il browser per l'elaborazione, senza modificare gli originali. Le colonne e la grafica della vista analitica non sono ancora definite. La navigazione Misurazioni rimane il punto d'integrazione. La validazione minima della struttura CSV, la data della misura e l'accorpamento grezzo sono invece responsabilità della SPEC 01.

Non sono previsti controllo remoto delle misurazioni del torbidimetro, intercettazione stampante, acquisizione barcode esterna o modifiche al firmware Hach.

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
| Spazio | Soglie di avviso, eliminazione automatica opzionale (default OFF) |
| Amministrazione | Password, import/export configurazione, diagnostica, riavvio |

Hostname suggerito: tl2310.local, se risolvibile in rete; IP visibile come alternativa. DHCP raccomandato come partenza, indirizzo statico disponibile. La risoluzione mDNS non è un prerequisito.

Produttore, modello e prefisso mensile non sono campi separati: il nome strumento identifica il modello e il nome dei mensili deriva dall'ID. Nessun gestore multi-profilo nella V1. La cartella è configurabile anche per eventuali cambiamenti del firmware dello stesso strumento.

### 4.3 Validazione e modifiche

Configurazione persistente in memoria interna, versionata e salvata in modo recuperabile. Import con validazione prima dell'applicazione; nessun segreto in chiaro nell'export, nessuna credenziale nei log. Ripristino impostazioni senza cancellazione dei dati; riavvio soltanto quando sicuro.

La cartella di acquisizione è un percorso locale assoluto normalizzato, distinto da Backup e dalle directory tecniche; sono vietati traversal, sovrapposizioni e percorsi non validi. Le estensioni sono confrontate senza distinzione di maiuscole/minuscole. Un cambio di cartella/estensioni richiede controllo dei file pendenti, senza abbandonarli nel vecchio percorso.

Un cambio di ID strumento richiede la conclusione delle sessioni pendenti e non rinomina gli archivi esistenti. I dati precedenti rimangono consultabili e distinti per ID. Una destinazione SMB nuova non eredita automaticamente il precedente stato di backup verificato. Se il formato del nuovo strumento non è supportato, gli originali possono essere conservati ma l'accorpamento automatico è sospeso e segnalato.

## 5. Stati operativi e ownership della memoria

Lo stato operativo e lo stato di rete sono separati. Lo stato USB effettivo non si deduce soltanto dal colore del display o dalla presenza dell'alimentazione.

| Stato | Funzione |
|---|---|
| STARTUP | Inizializzazione, caricamento impostazioni e verifica iniziale |
| SETUP | Configurazione iniziale/riconfigurazione della rete |
| ACQUISITION | microSD esposta allo strumento; firmware senza accesso al filesystem condiviso |
| CONSULTATION | Host USB non ha accesso alla SD; firmware può consultare e gestire file |
| ARCHIVING | Operazione esclusiva di archiviazione e aggiornamento mensile |
| RECOVERY | Recupero transazioni interrotte e verifica integrità |
| ERROR | Condizione che impedisce l'operazione sicura |

BACKUP è un'attività tracciata durante la disponibilità esclusiva del filesystem al firmware, non una seconda modalità concorrente con ACQUISITION. SETUP e stato Wi-Fi non devono concedere accesso al filesystem quando è assegnato all'host.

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

Durante una transizione, l'interfaccia mostra un'attesa esplicita, disabilita i comandi concorrenti e riporta il risultato effettivo. Il firmware serializza tutte le operazioni mutative, anche quando sono presenti più browser.

### 5.2 Vincolo di esclusività

Non è consentito montare/leggere/scrivere lo stesso volume FAT in firmware mentre il TL2310 lo usa come USB Mass Storage, anche se il firmware effettua soltanto letture.

Il passaggio deve garantire, nell'ordine logico:

- Fine delle operazioni host e gestione sicura della cache, nei limiti del protocollo e del comportamento dello strumento.
- Revoca dell'accesso host e conferma della disconnessione/non disponibilità della memoria USB.
- Mount esclusivo lato firmware, verifica del volume e avvio consultazione.
- Al ritorno, completamento delle operazioni, flush/close, unmount firmware e restituzione dell'accesso host.
- Conferma dello stato effettivo della periferica, evitando di indicare USB pronta durante una commutazione fallita.

Una finestra di inattività USB, da sola, non dimostra lo svuotamento della cache dell'host. La sequenza concreta di detach/eject/attach è una scelta bloccata dalla PoC. Se non è possibile verificare un handoff sicuro, la modalità deve fallire in sicurezza, senza accessi concorrenti: il progetto richiede revisione tecnica prima dell'uso reale.

Durante ACQUISITION l'interfaccia web usa soltanto configurazione e stato hardware/cache tecnica in memoria interna; non legge la SD per aggiornare contatori o elenchi. Un dato cached deve essere marcato come non aggiornato. L'host potrebbe vedere anche le cartelle d'archivio se viene esposto tutto il volume: la V1 non presume che FAT offra protezione degli originali dagli accessi dell'host; la PoC deve verificare che lo strumento non li modifichi.

### 5.3 Consultazione abbandonata

Scelta approvata: manuale o ritorno automatico per inattività, configurabile. Il default del timeout proposto è 5 minuti. L'attività pertinente di consultazione rinnova il timeout; il semplice polling dello stato non lo rinnova. Esportazioni, archiviazioni, scritture, backup e recuperi in corso non vengono interrotti dal timer. In presenza di più client la politica deve considerare tutte le operazioni attive.

Il ritorno automatico non archivia. In caso di perdita Wi-Fi durante consultazione si applica la stessa politica, con recupero locale tramite pulsante fisico quando sicuro.

### 5.4 Rete indipendente

Stati di rete: connesso, disconnesso, riconnessione, AP setup. Tentativi di riconnessione non bloccanti. L'acquisizione deve rimanere possibile offline se SD e USB sono disponibili.

## 6. Display, LED e pulsante

Il display orizzontale 160 x 80 (hardware da confermare sulla revisione effettiva) deve essere leggibile a colpo d'occhio, con fondo scuro, testo ad alto contrasto e colori coerenti. Il logo aziendale è opzionale, caricato via web, convertito/ridimensionato a un formato compatto e memorizzato fuori dalla SD condivisa. Può apparire all'avvio, nella schermata operativa se leggibile e nella web UI. Non modifica i CSV.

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

Applicazione locale, leggera, in italiano, principalmente per desktop, utilizzabile anche da telefono per setup. Risorse HTML/CSS/JS locali, nessuna dipendenza da Internet.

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

Stile compatto, top bar blu scuro e area di lavoro neutra; tema chiaro/scuro, branding configurabile. Niente pagina Panoramica separata. Il solo cambio tab non cambia modalità.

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

Poiché anche i comandi ordinari possono sospendere l'acquisizione, la messa in esercizio richiede una rete autorizzata e isolata, non accesso Internet o port forwarding. Se tale precondizione non è soddisfatta, proteggere anche le funzioni operative prima dell'uso reale. Convalida server-side, protezione contro richieste cross-origin/CSRF, nessun accesso a percorsi arbitrari o divulgazione di segreti. La scelta HTTP/HTTPS, il provisioning e le modalità di protezione delle credenziali devono essere concretizzati in sede tecnica con le risorse disponibili e le politiche aziendali.

### 7.4 Sezione Misurazioni

Mostra stato, file correnti e accesso alla sessione grezza durante consultazione; permette ritorno in acquisizione o archiviazione completa. In acquisizione mostra un messaggio e un comando esplicito di consultazione. La vista analitica definitiva, i filtri, la selezione e gli output appartengono alla SPEC 02. Nessun layout provvisorio delle colonne è vincolante.

### 7.5 Sezione Archivio

Navigazione per strumento, anno, mese e sessioni archiviate. Mostra il registro mensile con stato/numero di misure quando disponibile e gli originali delle sessioni. Permette download di originali, mensili e raccolte di sessione/mese/anno, se tecnicamente sostenibile (per raccolte: streaming o elenco di download, non obbligo ZIP in RAM). Permette rigenerazione del mensile. Non permette alterazioni analitiche o cancellazioni ordinarie. Rielaborazione storica demandata alla SPEC 02.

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

Il percorso di input /logger è configurabile. Backup è l'archivio locale, non una copia di sicurezza indipendente. L'ID strumento è validato e adatto al filesystem. Gli originali sono raggruppati per data di archiviazione e identificativo sessione univoco; mantengono il nome originale e il contenuto byte per byte. Non usare solo timestamp come identificativo. La struttura tecnica di journal, manifest e temporanei non è vincolata a nomi specifici.

### 8.2 Archiviazione completa

Scelta approvata A: il comando **Termina sessione e archivia** riguarda tutti i CSV ammessi nella cartella di acquisizione, anche se non selezionati per refertazione e anche se prodotti in diverse accensioni. Non coinvolge indiscriminatamente altri file presenti sulla SD. I file inattesi sono segnalati e conservati.

Sequenza logica, con ownership esclusiva:

1. Congelare la sessione e inventariare i file; se vuota, nessuna sessione fittizia.
2. Verificare leggibilità, struttura e disponibilità di spazio; non scartare file solo perché il parser non li riconosce.
3. Assegnare un session-id stabile, creare il journal recuperabile e le destinazioni.
4. Trasferire gli originali mediante rename sicuro se validato oppure copia verificata + rimozione; la rimozione dal percorso di lavoro è consentita soltanto quando l'originale completo è conservato e il suo stato recuperabile. Non sovrascrivere file esistenti.
5. Aggiornare/rigenerare in streaming i mensili interessati, con temporaneo verificato e pubblicazione sicura. Se un formato è sconosciuto o ambiguo, conservare l'originale e segnalare l'accorpamento non riuscito; non pubblicare silenziosamente un mensile incompleto come valido.
6. Verificare integrità e conteggi, registrare gli esiti e chiudere la sessione. Rimuovere dal percorso di acquisizione soltanto file già messi in sicurezza.
7. Effettuare eventuale backup dovuto durante la finestra utile; un backup fallito non invalida l'archiviazione locale.
8. Restituire la memoria allo strumento quando lo stato locale lo consente. Se necessario, recupero guidato; nessun falso OK.

La scelta tra rename e copia verificata è tecnica e dipende dal comportamento FAT, dalla gestione dei guasti e dallo spazio. L'obiettivo è lo spostamento logico, non la cancellazione dei dati.

Se un errore impedisce la chiusura, il journal permette di riprendere la stessa transazione senza creare una seconda sessione. Originali e registro mensile hanno esiti distinguibili: un errore di parsing non equivale a perdita dell'originale. Nel caso di file non accorpabile, l'originale deve restare accessibile e l'archivio essere marcato con avviso finché non viene risolto.

### 8.3 Registro mensile grezzo

- Un file per ID strumento e mese di misura, intestazione una sola volta, struttura originale Hach supportata.
- Nessuna normalizzazione analitica, nessun arrotondamento, nessuna sostituzione di valori.
- Ordine cronologico, con criterio stabile per pari data/ora (sessione, file, posizione).
- Tutte le ripetizioni legittime conservate, anche se ID, valore e timestamp coincidono.
- Il mese è attribuito alla data effettiva della misura secondo il formato verificato dello strumento, non alla data di archiviazione o alla modifica del file.
- Una sessione che attraversa due mesi rimane intera negli originali; ogni riga entra nel registro del proprio mese. La consultazione deve distinguere mese di misura da mese di archiviazione.
- Rigenerazione deterministica dai file originali e dal relativo inventario, a ogni nuova archiviazione e su richiesta. Il registro precedente valido rimane disponibile fino a quando il sostituto è completo e verificato.
- Intestazioni, codifiche o schemi incompatibili non vengono combinati senza regola esplicita validata. Originali sempre conservati. Date invalide/ambigue rendono necessario un avviso e impediscono una classificazione inventata.

La V1 non introduce un database dedicato. Manifest/journal leggeri possono indicizzare sessioni, file, checksum, record e mesi interessati. Elaborazione a blocchi; per l'ordinamento utilizzare una strategia bounded-memory da validare sul dispositivo. I mensili sono derivati, non la fonte autorevole.

L'idempotenza riguarda la ripetizione del lavoro del dispositivo (stessa sessione/file/posizione), non un dedup indiscriminato per contenuto. Se Hach riesporta misure già presenti quando ricrea il CSV, la strategia di riconciliazione richiede evidenze del formato e della PoC; non eliminare presunti duplicati senza un'identità affidabile. La V1 non è accettabile se la normale archiviazione causa riesportazioni ambigue non gestite.

### 8.4 Archivi e spazio

Soglie di avviso configurabili; non stimare lo spazio leggendo la SD durante ownership host. È ammessa una stima precedente esplicitamente marcata. Eliminazione automatica opzionale, default OFF, soltanto di dati archiviati, mai di logger o transazioni incomplete.

Una politica attiva deve selezionare i mesi più vecchi chiusi, con backup esterno verificato della revisione effettiva, inclusi gli originali necessari. Non è sufficiente un esito SMB generico. Sessioni a cavallo di mesi non vanno cancellate se contengono ancora dati necessari a mesi non eleggibili. L'eliminazione non può impedire la rigenerazione corretta: conservare catalogo e provenienza e recuperare gli originali dal backup verificato prima di modificare un mensile storico parzialmente rimosso; in caso contrario bloccare l'eliminazione/rigenerazione e segnalare. Nessuna pulizia remota automatica implicita.

La politica quantitativa (soglie iniziali, quantità di spazio da liberare e protezione dalla perdita della destinazione) è da precisare nel piano e verificare. Finché non è validata, resta disabilitata.

## 9. Backup esterno SMB diretto

### 9.1 Obiettivo

Scelta approvata: il T-Dongle-S3 effettua direttamente il backup su cartella SMB configurabile. Non richiede script VBA/PowerShell, agenti o servizi sul PC. Il browser è solamente un punto di controllo. La soluzione deve poter essere riconfigurata per un altro strumento o destinazione.

### 9.2 Impostazioni

- Abilitazione backup automatico.
- Server/condivisione/percorso SMB, ad es. \\SERVER\Laboratorio\Torbidimetria (segnaposto).
- Utente, password e dominio/workgroup se richiesto.
- Periodicità: giornaliera, settimanale, mensile (default proposto), a ogni archiviazione.
- Contenuto: originali di sessione e registri mensili, entrambi raccomandati; configurabili. L'esclusione degli originali rende non eleggibili i relativi dati per la pulizia automatica.
- **Verifica connessione**, **Esegui backup ora**, esito ultimo trasferimento, periodi pendenti.

La verifica connessione deve distinguere raggiungibilità, autenticazione e permessi effettivi di scrittura; eventuale file di prova è isolato e rimosso. Non downgrade a SMB1 o disattivazione delle protezioni aziendali per aggirare incompatibilità. Versione SMB2/3, signing, autenticazione, eventuale cifratura e risorse RAM sono da validare.

### 9.3 Scadenze e attivazione

All'apertura dell'interfaccia controllare se il periodo di backup è maturato. Se l'unità è in acquisizione, registrare la necessità del backup senza sospendere la USB; eseguire alla prima finestra di consultazione/archiviazione utile. Ricontrollare anche in occasione dell'archiviazione e del ritorno a uno stato idoneo. La sola apertura della pagina non cambia ownership. Il backup non richiede che il browser rimanga aperto una volta avviato.

Per periodicità mensile trasferire i mesi conclusi e non sincronizzati, non soltanto l'ultimo; se a inizio mese lo strumento è spento, recuperare il lavoro alla prima occasione utile. Esempio: prima consultazione di gennaio dopo la chiusura di dicembre, backup automatico del periodo precedente. Se arrivano originali tardivi o mensili rigenerati dopo il backup, invalidare la conferma precedente per la revisione modificata e ritrasferire alla successiva occasione prevista. Giornaliera/settimanale seguono periodi di calendario (settimana lunedì-domenica proposta); a ogni archiviazione sincronizza la nuova sessione e i registri modificati senza attendere la chiusura del mese. Backup manuale consente sincronizzazione anche del periodo corrente.

La scadenza riguarda i dati già archiviati; non sposta automaticamente logger. Un orologio non attendibile sospende la valutazione temporale; gli originali sono conservati. Fuso orario configurato e SNTP/NTP aziendale ove disponibile.

### 9.4 Trasferimento e integrità

La destinazione riproduce la gerarchia per strumento/anno/mese, distinguendo gli originali dai mensili. Gli originali cross-month rimangono integri nella loro posizione archivistica, e il backup del mese deve includere o riferire in modo verificabile tutti gli originali necessari per ricostruirlo, anche se archiviati sotto un mese diverso.

- Inventario persistente per destinazione, percorso, dimensione e checksum (hash forte, algoritmo da fissare nel piano).
- Copia a blocchi verso un temporaneo remoto e verifica dell'effettivo contenuto remoto prima di pubblicare il file; non basta il risultato della chiamata write.
- Non riscrivere originali identici; se un originale remoto differisce, non sovrascriverlo silenziosamente: segnalare conflitto.
- Aggiornare il mensile solo dopo verifica, con sostituzione sicura della revisione precedente secondo le garanzie disponibili sul server.
- Conservare esito per file, revisione, destinazione e periodo. Nessun backup completo finché mancano elementi obbligatori; non confondere archivio locale con backup remoto.
- Timeout di rete e retry limitati per singola finestra; errori non bloccano indefinitamente il ritorno in acquisizione.
- Ripresa idempotente alla successiva occasione utile, senza duplicare file verificati.
- Nessuna cancellazione locale in conseguenza del semplice trasferimento, salvo politica di retention separata ed esplicitamente attivata.

Il backup usa la SD solo in ownership firmware; non parte da solo durante acquisizione e non provoca disconnessione autonoma. È possibile rientrare in acquisizione dopo l'interruzione controllata di un backup, una volta chiusi i file e registrato lo stato pendente.

## 10. Errori, diagnostica e recupero

### 10.1 Classificazione

| Evento | Risposta |
|---|---|
| Wi-Fi assente | Avviso, acquisizione continua se disponibile |
| SMB non raggiungibile / autenticazione errata | Backup pendente, retry alla prossima occasione, acquisizione non bloccata |
| Ora non attendibile | Sospendere scadenze e operazioni dipendenti dalla data; non perdere dati |
| CSV sconosciuto / data non valida | Conservare originale, segnalare mensile incompleto/non aggiornato |
| Errore archiviazione | Conservare origine o copia verificata, journal e recupero |
| SD quasi piena | Avviso e gestione spazio in finestra sicura |
| SD piena | Errore di disponibilità scrittura; non promettere nuovi salvataggi |
| SD assente/danneggiata | Errore critico, nessuna formattazione automatica |
| Handoff USB fallito | Bloccare accessi concorrenti e mostrare stato reale |
| Configurazione non valida | Ultima configurazione valida o setup controllato |

### 10.2 Diagnostica

Top bar con notifiche attive e indicazione di backup/stato. Dettagli e registro scaricabile nelle impostazioni; registro persistente con dimensione limitata e rotazione, senza password, token o dati analitici inutili. Deve essere consultabile in acquisizione usando memoria interna, senza accesso alla SD condivisa.

Registrare almeno avvio, connessione rete, richieste/esiti commutazione, operazioni di archiviazione, aggiornamenti mensili, backup, spazio, recupero e modifiche amministrative. Quando l'ora è sconosciuta, indicarla esplicitamente.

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
| Supporto dati | microSD, FAT32 |
| Configurazione e stato tecnico essenziale | NVS / flash interna |
| Web server | ESP-IDF HTTP Server |
| UI | HTML/CSS/JavaScript leggeri in flash |
| Backup | libsmb2, port ESP-IDF da verificare |
| Ora | SNTP |
| Display e LED | Driver per scheda T-Dongle-S3, ST7735 e APA102 da confermare |

La versione esatta di ESP-IDF, componenti, driver, API MSC, configurazione pin e memoria verrà fissata dopo verifica sulla scheda acquistata e sui risultati PoC. Il supporto di una API di mount/unmount non certifica la gestione delle cache del TL2310. La scheda standard non va confusa con la Plus; verificare flash, RAM, assenza/presenza PSRAM e pin reali prima del dimensionamento.

Separazione logica:

- USB/ownership manager: controllo esclusivo dello storage e stato di disponibilità.
- Gestione file/archivio: file grezzi, inventario, journal, mensili.
- Backup SMB: scadenze, trasferimenti e verifiche.
- Configurazione, rete, display, LED, input e web UI.
- Report Manager: SPEC 02; non necessario per l'archiviazione dei file grezzi.

Interfaccia, logo compresso, configurazione, stato sintetico, registro leggero e metadati indispensabili al coordinamento risiedono fuori dalla SD condivisa. Dati, manifest di archivio, temporanei e journal voluminosi possono risiedere sulla SD; un marker persistente in memoria interna consente di sapere che occorre recuperare prima del mount USB.

No database dedicato, framework complessi, cloud, accesso concorrente FAT, installazione obbligatoria sul PC, API generiche non motivate o profili multipli nella V1. File e backup elaborati a blocchi, con limiti di RAM e dimensioni; non caricare interi mensili o archivi ZIP in memoria. Misurare risorse realmente disponibili con USB/Wi-Fi/SMB e visualizzazione attivi. Pinning delle versioni e verifica licenze prima della distribuzione.

Riferimenti tecnici da consultare e verificare nel piano:
- LILYGO T-Dongle-S3: https://wiki.lilygo.cc/products/t-dongle-series/t-dongle-s3/
- ESP-IDF: https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/
- TinyUSB: https://github.com/hathach/tinyusb
- libsmb2: https://github.com/sahlberg/libsmb2
- Esempio ESP-IDF SMB client: https://github.com/nopnop2002/esp-idf-smb-client
- Manuale Hach TL2310: https://cdn.hach.com/7FYZVWYB/at/5x7x3mftpkpqnbq7rm3hx53m/DOC3425380534.pdf

## 12. PoC e criteri di accettazione

Sviluppare prima prove tecniche minime, con misure di test e confronto con una chiavetta normale. Non introdurre il sistema nella routine del laboratorio finché le prove bloccanti non sono superate.

| PoC | Verifica minima | Evidenza richiesta |
|---|---|---|
| 1 — MSC | Riconoscimento TL2310, creazione cartella, CSV incrementale, persistenza | File reali e log del test |
| 2 — Handoff | Detach/attach controllati, esclusività mount, riconnessione senza riavvio, prova cache e continuazione | Tracce USB/stati e confronto dati |
| 3 — Nuova sessione | Spostamento CSV, restituzione, ricreazione; nome e contenuto del file | Inventario prima/dopo e riconciliazione di tutte le misure |
| 4 — SMB | Autenticazione, scrittura, verifica file, timeout, interruzione e retry | Test su server autorizzato e checksum |
| 5 — Risorse | USB + Wi-Fi + display, alimentazione, RAM, SD e stabilità prolungata | Misure di heap, errori, reset e profilo operativo |

PoC 2 e 3 sono bloccanti per l'architettura prevista. PoC 4 è bloccante per la funzione di backup diretto. Se falliscono, documentare i risultati e rivedere il design; non sostituire automaticamente con script PC senza nuova decisione. La disponibilità di un esempio software non equivale a validazione sul dispositivo reale.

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

Non considerare il semplice conteggio righe sufficiente: verificare corrispondenza di contenuti, intestazioni, checksum degli originali e aggregazione per mese. Le misure effettuate mentre la USB è non disponibile vanno trattate separatamente: verificare il comportamento Hach e definire una procedura di riconciliazione se disponibile. Nessun requisito di recupero automatico può essere dichiarato soddisfatto senza prova.

### 12.2 Collaudo funzionale

| Area | Criteri |
|---|---|
| Prima configurazione | Setup AP, rete DHCP/statico, persistenza, cambio cartella e ID senza perdere sessioni, export/import senza segreti |
| Stati | Avvio acquisizione, consultazione solo esplicita, ritorno manuale e automatico, blocco delle operazioni concorrenti |
| Display / LED / pulsante | Stati coerenti, logo, luminosità, risparmio, rotazione, tre pressioni senza azioni intermedie |
| Web | Due tab, top bar persistente, impostazioni protette, tema, funzionamento offline da Internet |
| Archivio | Archiviazione completa, originali byte-identici, collisioni gestite, mensili deterministici, più mesi, rigenerazione e download |
| Backup | Periodicità, recupero arretrati, mesi tardivamente aggiornati, retry, verifica remota, cambio destinazione, backup manuale |
| Recupero | Interruzione durante ogni fase di archiviazione/mensile/backup, recupero senza duplicati, stato reale |
| Spazio | Avvisi, default non distruttivo, protezioni retention e verifica del backup della revisione corrente |

Testare inoltre Wi-Fi assente, server irraggiungibile, credenziali errate, clock non sincronizzato, SD assente/piena, filesystem corrotto, CSV sconosciuto, browser chiuso o più client, cambio mese/anno, pressione pulsante durante operazioni, riavvio improvviso, e misura effettuata durante consultazione. Per le interruzioni, verificare sia prima sia dopo il punto di commit locale. Verificare un percorso di ripristino dai backup SMB prima di attivare eliminazioni automatiche.

### 12.3 Sequenza di rilascio indicativa

- PoC: validazione hardware e integrazione.
- V0.1: MSC, ownership e commutazione web.
- V0.2: archiviazione e registri mensili.
- V0.3: backup SMB automatico.
- V0.4: UI, display, configurazione, diagnostica e gestione spazio.
- V1.0: SPEC 01 completata e collaudata.
- SPEC 02: definizione separata dell'elaborazione analitica.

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
| Spazio | C: pulizia opzionale, default OFF e solo su backup verificato |
| Configurazione strumento | Essenziale, cartella di acquisizione modificabile, ID e archivi separati |

Punti aperti da chiudere prima/durante il piano: prova effettiva del protocollo USB e dei file Hach, schema CSV con campioni reali, recupero delle misure non esportate, strategia sicura per power loss, date invalide e cache host, compatibilità SMB, risorse hardware, parametri quantitativi e sicurezza del provisioning. Default indicati come proposti (5 minuti, dettagli delle scadenze e delle soglie, nomi ed esempi) sono affinamenti da validare, non evidenze sperimentali. Le regole di sicurezza, consistenza e idempotenza esplicitate in questa consolidazione completano le decisioni funzionali senza presupporre che siano già implementate.

La repository resta privata durante lo sviluppo. Non committare file analitici reali, credenziali, percorsi aziendali effettivi o loghi non autorizzati. La licenza del progetto non è ancora scelta.
