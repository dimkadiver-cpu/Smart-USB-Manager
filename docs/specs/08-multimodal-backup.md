# SPEC 08 — Backup multimodale (SMB diretto e tramite PC)

Versione 0.1-design — 15/12/2026. Requisito funzionale approvato dall'operatore; proposta tecnica da revisionare prima del piano implementativo. Baseline funzionale `81d613d2568b35ba165246e019abaab85a3d46e9`, branch `feature/webapp-display-refinement`. Nessuna implementazione in questo documento.

Estende [SPEC 02](02-report-manager.md), [SPEC 04](04-local-network-deployment.md), [SPEC 05 §8.4](05-operational-simplification.md) e [SPEC 07](07-automatic-storage-recovery.md). Non cambia i contratti OTA di [SPEC 06](06-github-release-ota.md), il formato degli archivi o la logica analitica.

## 1. Problema e baseline verificata

Nelle sedi di laboratorio la condivisione Windows può essere già accessibile ai PC tramite credenziali di dominio memorizzate nella sessione. L'operatore non necessariamente conosce la password di quell'account e non vuole vincolare il backup a una singola postazione. Non leggere/esportare password da Windows, non indebolire le condivisioni e non richiedere un account SMB aggiuntivo per la modalità PC.

Il candidato corrente implementa soltanto il backup SMB diretto, ancora PC_TEST_ONLY:
- `firmware/main/field_smb.inc`: libsmb2, SMB 3 con firma e cifratura, configurazione persistente C3, copia originale e cumulativo con file temporaneo, fsync e confronto remoto; non sovrascrive un file finale differente. Percorso di prova con suffisso SmartUSB-C3-PC-Test.
- `c3_backup.inc`, `c3_backup_policy.hpp`: scansione dei mesi archiviati, pianificazione mensile (giorno 1–28), NTP, tentativo solo quando il firmware possiede la SD e può iniziare I/O. Non interrompe MSC/acquisizione. Nessun servizio automatico mentre il firmware non può leggere la memoria.
- `c3_backup_boundary_nvs.hpp`: limite durevole monotono del massimo mese di cui è iniziata una pubblicazione, anche parziale, da registrare e rileggere prima di scrivere sul remoto. Non è un elenco di mesi copiati.
- `c3_backup_receipt_nvs.hpp`: ultima ricevuta descrittiva, non prova dell'intero storico.
- `c3_smb_record.hpp`, `c3_config_store.hpp`: server/share/path/utente/password/dominio in smb_v1; modifica dei segreti da AP protetto. NVS non cifrata secondo SPEC 04.
- `report-manager/field/device.js`: Impostazioni → Backup SMB, destinazione, pianificazione, verifica manuale. Route correnti `/api/admin/backup/settings`, `/api/field/backup-test`, `/api/field/smb-config-test`. Le route esistenti di elenco/file non sono un contratto di esportazione archivio mensile per agenti: verificare scope e autorizzazioni prima di riutilizzarle.

Il backup SMB su disco condiviso non è ancora collaudato fisicamente. Prima di dichiararlo operativo effettuare il test indipendente su condivisione autorizzata. Non inserire nella specifica indirizzi, account o percorsi aziendali reali.

## 2. Obiettivo e perimetro

Una sola funzione Backup, con destinazione comune per ciascun dongle, due trasporti indipendenti e selezionabili. Qualunque PC Windows autorizzato può eseguire il secondo trasporto; non esiste un PC master obbligatorio. Anche un solo PC può gestire più dongle. La chiavetta mantiene gli archivi locali e coordina le pubblicazioni; la condivisione è la destinazione finale, non il motore di elaborazione.

| Modalità | Comportamento |
| --- | --- |
| Disattivato | Nessun nuovo trasferimento automatico o manuale; archivio SD invariato. |
| SMB diretto | Trasferimento eseguito dal dongle con credenziali SMB configurate. Nessun PC richiesto, quando la SD è leggibile in sicurezza. |
| Tramite PC | Trasferimento eseguito da un agente Windows, con accesso alla share del proprio contesto Windows. Nessuna credenziale SMB necessaria sul dongle. |
| Entrambi | Qualunque trasporto disponibile può completare lo stesso backup. Non due copie obbligatorie, non due destinazioni, nessuna duplicazione del mese. |

Manuale e automatico sono scelte distinte dal trasporto: pianificazione disabilitata lascia disponibili le operazioni manuali nelle modalità attive. In Entrambi non definire un master: il primo trasporto che ottiene autorizzazione può lavorare; gli altri non competono per lo stesso trasferimento. Un fallimento transitorio lascia possibile il retry con l'altro metodo, senza aggirare un conflitto o una protezione storage.

Non inclusi: sincronizzazione bidirezionale, cancellazione/pruning locale o remoto, accesso WAN, cloud, nuovi account di laboratorio, database centrale, servizio multisede, nuove funzioni report, riscrittura USB/OTA, backup live mentre lo strumento possiede MSC, installazione remota degli agenti. Non obbligare tutte le sedi a usare entrambi i metodi.

## 3. Configurazione e UI

Impostazioni → Backup (riutilizzare il pannello esistente):
- Modalità: Disattivato / SMB diretto / Tramite PC / Entrambi.
- Destinazione unica: server, share, percorso relativo (stesso contratto esistente). Mostrare il percorso UNC composto, ad esempio `\\\\SERVER\\Laboratorio\\Strumenti\\TURB-01`. Server/hostname ammesso, share con eventuale $, path relativo con slash. Nessun drive letter nella configurazione condivisa. Percorso dedicato per dispositivo, evitando sovrapposizioni di archivi di strumenti diversi; usare la configurazione effettiva, non cambiare implicitamente destinazione rinominando strumento/sede.
- Credenziali SMB (utente, password, dominio) solo quando necessario per diretto/entrambi. Non richiedere password fittizie per PC. Mostrare stato configurato/non configurato, mai password riletta, esportata o restituita all'agente. In modalità PC non usare credenziali SMB legacy anche se conservate per rollback; eventuale rimozione esplicita da AP separata dal cambio modalità.
- Pianificazione comune: attivazione, giorno 1–28. Riutilizzare policy mensile esistente (mese precedente eleggibile dal giorno scelto, mesi più vecchi recuperabili); senza NTP valido sul dispositivo, automatico sospeso. Non basarsi sull'orologio di un PC per aggirare il gate. Manuale: selezione mese concluso, metodo disponibile, verifica esplicita; mantenere i casi di test separati. Se il mese attuale non è dimostrabilmente concluso, non avviare nuova pubblicazione ordinaria.
- Stato comune: ultima copia verificata (mese, data/ora se nota, trasporto e destinazione attuale), ultimo tentativo, motivo di attesa/errore, archivi da copiare o da verificare. Azioni manuali del metodo attivo e indicazione di disponibilità agente senza attribuire la riuscita al solo collegamento.
- Configurazione persistente admin con readback, salvataggi coerenti e revisione. Mantenere modifica segreti SMB via AP protetto. Nessun cambiamento grafico generale. Non pubblicare dati di configurazione sensibili sullo status pubblico.

Destinazione cambiata: annullare/non accettare nuove autorizzazioni con revisione precedente, invalidare le ricevute riferite alla vecchia destinazione per lo stato corrente, preservare il watermark e le copie già eseguite. Non migrare o eliminare file remoti in automatico. Se entrambe le modalità sono abilitate ma una non è configurata o non è disponibile, indicare il motivo senza bloccare il metodo valido.

## 4. Agente Windows (MVP)

Piccolo programma standalone riutilizzabile, installabile o avviabile su qualsiasi PC autorizzato. Distribuzione iniziale semplice, senza servizio Windows privilegiato; esecuzione interattiva o tramite attività pianificata nel contesto dell'utente Windows già autorizzato (non presumere che SYSTEM o una sessione non interattiva erediti drive/credenziali). Nessun prompt di password SMB dell'app e nessuna lettura della Gestione credenziali: Windows deve accedere nativamente al percorso UNC con le credenziali disponibili nel contesto di esecuzione. Se accesso negato, segnalare; non tentare guest, SMB1, credenziali alternative automatiche o disattivazione delle protezioni IT.

Sul PC configurare solo gli indirizzi/identità dei dongle da servire e l'autorizzazione API di backup. Leggere destinazione, modo, giorno e lavori eleggibili dal dongle; nessuna duplicazione manuale del percorso di rete su ogni PC, nessun vincolo alla lettera Z:. Un elenco locale di dongle basta per l'MVP; niente discovery broadcast, registro centrale o associazione obbligatoria PC↔sede. L'agente può avviare manualmente una verifica autorizzata e, quando in esecuzione, interroga periodicamente i dispositivi con backoff e senza caricare la rete.

Se il PC è spento, disconnesso o senza autorizzazioni, il lavoro resta in attesa; qualunque altro PC autorizzato può completarlo. Nessuna promessa di backup alla data esatta in assenza di una finestra sicura e di un trasporto disponibile. Compatibilità Windows e modalità di esecuzione effettiva da collaudare con IT. Scelta definitiva del linguaggio e packaging nel piano, privilegiando la soluzione più semplice testabile e senza dipendenze amministrative non necessarie.

## 5. Contratto condiviso di backup

### 5.1 Sorgenti e manifest

Copiare solo archivi mensili già finalizzati/reconciliati dal motore esistente, non logger live, lavori di chiusura pendenti, configurazioni, chiavi o file arbitrari. Riutilizzare validazione archivio e limiti correnti. Originali e cumulativo invariati nella forma e nel contenuto. Definire manifest deterministico e limitato: identità dispositivo stabile, mese, revisione destinazione, elenco dei soli file attesi (path relativo canonico, dimensione, SHA-256), digest del manifest. Escludere directory non previste, traversal, nomi ambigui e collisioni case-insensitive Windows; non seguire link/reparse point fuori radice. Niente zip o intero mese in RAM; lettura e verifica streaming con limiti, eventualmente un file alla volta.

La struttura finale è identica per i due trasporti: sotto la destinazione specifica del dongle, anno/mese/Originali e YYYY-MM.csv. Durante il collaudo mantenere per entrambi lo stesso suffisso di isolamento SmartUSB-C3-PC-Test; non far convivere test e dati produttivi. Passaggio a struttura produttiva solo nel gate previsto dalle SPEC 04/05/07, con review dello storico e senza rinominare archivi precedenti.

### 5.2 Ownership, eleggibilità e coordinamento

Riutilizzare il coordinatore esistente, non creare una seconda macchina a stati per USB. Entrambi i metodi richiedono SD ammessa, owner FIRMWARE, assenza di busy/errore, archivio integro, lavoro di chiusura riconciliato, assenza di OTA/recovery incompatibili e configurazione coerente. Non simulare espulsione, non accedere a FAT mentre USB_HOST è proprietario, non aprire Consultazione in automatico, non interrompere misure. La UI deve spiegare l'attesa; il timer consultazione mantiene la priorità e non viene rinnovato indefinitamente dal polling dell'agente. Solo un'operazione effettiva in corso può differire il ritorno fino a un punto sicuro secondo SPEC 07.

Un unico permesso temporaneo di pubblicazione per dongle, condiviso con SMB diretto, è sufficiente; niente lock distribuiti fra PC o database. Per PC: richiesta lavoro, assegnazione esclusiva con identificativo opaco e scadenza, download dei file in streaming, verifica e ricevuta. Autorizzazione legata a sessione agente, identità dispositivo, mese, manifest e revisione destinazione; nessuna autorizzazione generica a scrivere sulla SD. Non mantenere busy FAT per tutta l'attesa di rete del PC: acquisirlo per le singole operazioni di lettura coerenti; bloccare pubblicazioni concorrenti, modifiche del mese e cambi configurazione durante il lavoro autorizzato. Se non più sicuro, sospendere accesso a nuovi file, invalidare il permesso e attendere termine della singola lettura/unmount sicuro. Rilascio, timeout e reboot non cancellano l'archivio. Leasetime e chunk/limiti numerici nel piano sulla base dei vincoli runtime; niente sessioni infinite.

Prima di concedere al PC una autorizzazione a pubblicare (e prima della prima mutazione remota per il diretto), commit e readback dello stesso watermark monotono esistente. Conservare il limite in caso di timeout, reset, trasferimento incompleto o cambio destinazione. Una volta autorizzata la pubblicazione, un PC può avere già ricevuto dati: la scadenza non può annullare materialmente file già scritti o in volo; perciò l'immutabilità del mese e il no-overwrite atomico sono necessari anche con lease. Non abbassare il limite, non riaprire un mese protetto, non attestare che non è stato pubblicato solo perché manca una ricevuta. Ripetizione di backup di mese protetto consentita. Storia ignota/incoerente: applicare review esistente; acquisizione e consultazione senza nuova chiusura non bloccate dal solo SMB.

### 5.3 Pubblicazione idempotente e verifica

Stessi nomi finali in entrambi i metodi. Per ogni file:
1. Se il finale esiste, confrontare byte/dimensione/hash atteso; identico = riutilizzare, differente = conflitto, nessuna sovrascrittura.
2. Altrimenti scrivere temporaneo dedicato con creazione esclusiva, flush/close, verifica contenuto. Usare convenzione temporanei compatibile con l'implementazione SMB attuale; non cancellare o sovrascrivere temporanei di un altro tentativo non riconciliato. Il recupero automatico di un temporaneo è ammesso solo se identico verificato e la pubblicazione finale rimane no-replace; temporaneo parziale/differente resta da riconciliare in modo esplicito, non cancellarlo silenziosamente.
3. Promuovere a finale tramite rename/move atomico **senza sostituzione**; se il finale compare nel frattempo, confrontarlo, riutilizzare se identico oppure conflitto. Non usare l'operazione Windows di copia con overwrite. Verificare che SMB server e API Windows offrano realmente tale semantica; testare la gara tra due PC e tra PC e dongle, anche dopo scadenza lease.
4. Rileggere la destinazione finale e verificare ogni file del manifest. Dichiarare completato il mese solo con tutti i file verificati. Non dichiarare successo solo dopo download, copia, rename, risposta HTTP o esistenza directory. File extra in directory non sono parte del backup; non rimuoverli. Nessuna cancellazione degli originali sulla SD, nemmeno dopo esito positivo.

Usare lo stesso algoritmo di riconciliazione, senza imporre che l'ESP rilegga SMB usando credenziali assenti in modalità PC. SMB diretto conserva il proprio readback effettivo. In modalità PC il readback è eseguito dall'agente Windows; la ricevuta è un'attestazione di un client autorizzato, non verifica remota indipendente da parte del dongle. Esplicitare tale distinzione nella diagnostica.

### 5.4 Ricevute e stato

Un solo storico logico per i due metodi: ricevuta per mese/manifest/destinazione, trasporto, risultato, data di verifica se disponibile. Riutilizzare ultima ricevuta durevole esistente e watermark, estendendo solo quanto necessario per distinguere i metodi e i mesi verificati. Per indicare con precisione più mesi già verificati, conservare un indice minimale di ricevute per mese e destinazione (preferire metadati SD separati dagli archivi, con scrittura verificata e coordinata; validare capacità, crash consistency e schema nel piano). Non trasformarlo in database o nuovo motore archiviazione. In mancanza di indice valido o accesso alla SD, indicare non verificato/da ricontrollare, mai dedurre completamento di tutti i mesi precedenti dal massimo mese o dall'ultima ricevuta. La ricevuta è descrittiva: non autorizza delete o skip permanente di verifica; file remoti potrebbero essere rimossi/modificati da terzi.

Per PC accettare ricevuta solo per permesso valido e manifest esatto, destinazione/revisione correnti, risultati per tutti i file previsti, senza path arbitrari; commit/readback prima del successo. Ack duplicato della stessa operazione idempotente; ricevuta vecchia/alterata/incompleta respinta. Se un PC completa la copia ma cade prima di inviare la ricevuta, un altro ripete confronto remoto senza ricopiare file identici. Se i file sono verificati ma persistenza incerta, esito distinto da successo registrato. A timeout, cambio SD o destinazione e reboot, ricalcolare solo quando la sorgente torna accessibile. Stato di attesa è normale e non deve trasformarsi in fault USB.

## 6. API e autorizzazione

Mantenere la distinzione operatore/admin di SPEC 04, policy socket/LAN, challenge, revisione, limiti richieste e CSRF per browser. L'abilitazione del metodo PC e la sua autorizzazione sono azioni admin. Nessun accesso anonimo agli archivi o endpoint generico filesystem, nessun CORS permissivo. Il piano deve censire route esistenti e introdurre soltanto il contratto ristretto necessario: configurazione/stato backup, richiesta/assegnazione lavoro, manifest, lettura file ammessi, completamento/annullamento. I nomi delle route non sono vincolanti in questa fase.

Proposta minima da revisionare: credenziale casuale revocabile, specifica del dongle e limitata al backup (non password admin né SMB), provisionata via AP protetto da admin, riutilizzabile sui PC autorizzati senza account individuali del firmware. Salvare la credenziale agente nel contesto utente Windows con protezione del sistema, non in chiaro nella configurazione condivisa, nei log o negli URL. Nessun segreto nelle risposte di status. Autorizzare ciascuna azione lato server, vincolare challenge/lease e impedire replay; rotazione revoca nuove azioni, non cancella file già copiati. Non riutilizzare sessioni browser o fingere login automatico admin. Accesso SMB finale resta governato dai permessi Windows/IT.

Il firmware corrente usa HTTP sulla LAN, non TLS: un token o dati transitanti possono essere osservati/manomessi da un soggetto con accesso al traffico. L'eventuale token non costituisce da solo autenticazione forte del dispositivo o protezione di trasporto; non dichiarare canale sicuro. Prima del gate reale stabilire con IT se segmentazione/ACL della LAN e rischio residuo sono accettabili per il trasferimento degli archivi e il meccanismo agente; in caso contrario definire un trasporto autenticato e cifrato in review separata. Non introdurre implicitamente PKI o obbligo di certificati, né autorizzare il bypass delle policy. La ricevuta PC non protegge da un agente autorizzato malevolo. Nessuna esposizione WAN.

## 7. Migrazione e compatibilità OTA

Mantenere record smb_v1 e pianificazione esistente leggibili dalle immagini precedenti; progettare versione supplementare minima per modalità, destinazione senza credenziali, autorizzazione e ricevute. Non inventare credenziali per adattarsi al vecchio schema che richiede utente. Una configurazione precedente valida conserva il comportamento SMB diretto e la pianificazione; assenza di profilo non abilita automaticamente PC. Record non valido o migrazione incerta sospende backup, non acquisizione. Il salvataggio admin deve essere atomico o fail-closed con readback e recupero; evitare configurazioni divergenti tra metodi.

Rollback a firmware che non conosce la modalità PC/Entrambi o l'indice nuovo: non perdere dati né abbassare watermark. Attenzione: il vecchio firmware potrebbe riattivare un profilo SMB e una pianificazione legacy anche dopo scelta PC/disattivato. Nel piano definire compatibilità e gate esplicito prima della selezione di un'immagine incompatibile: disabilitare in modo verificabile l'automatismo legacy o impedire il downgrade incompatibile secondo i contratti OTA esistenti, preservare percorso di recupero. Non dichiarare compatibilità prima dei test A→B→A→B e interruzioni NVS; non modificare slot/firma/bootloader né introdurre erase. Nessuna nuova funzione resa produttiva automaticamente dal solo OTA.

## 8. Criteri di accettazione

| Scenario | Risultato atteso |
| --- | --- |
| Aggiornamento da configurazione SMB esistente | Destinazione e pianificazione preservate; metodo diretto; nessun upload inatteso. |
| PC senza password SMB conosciuta dall'operatore | Copia tramite accesso UNC Windows già autorizzato, senza credenziali SMB sul dongle/agente. |
| Share non raggiungibile, accesso negato, PC spento | Attesa/errore comprensibile; nessuna perdita di dati; un altro PC autorizzato può riprendere. |
| Due PC sulla stessa chiavetta; PC e diretto contemporanei | Un solo permesso attivo; verifica di identità e no-overwrite anche per scritture in ritardo. |
| File già identico / file diverso | Identico non ricopiato; diverso conflitto esplicito; nessun overwrite/delete. |
| Caduta durante download, copia, rename, receipt; riavvio del dongle | Originali intatti, watermark conservato, retry verificabile; no falsa ricevuta. |
| Lease scaduto, destinazione cambiata, SD sostituita, manifest diverso, replay | Nessuna nuova lettura/pubblicazione autorizzata con stato obsoleto; ack respinto; conflitti gestiti. |
| Owner USB_HOST, busy, OTA, recovery, timeout consultazione | Nessun accesso FAT concorrente né sospensione automatica dell'acquisizione; ritorno sicuro. |
| NTP non confermato / giorno non raggiunto / mese corrente | Automatico sospeso o non eleggibile; nessuna riapertura di mesi protetti. |
| Disattivato / diretto / PC / entrambi | UI e server rispettano modalità anche in caso di richieste costruite a mano. |
| Storia legacy ignota, errore NVS, cambio destinazione | Nessun abbassamento del limite, nessun falso storico; acquisizione indipendente. |
| Più dongle e più PC | Destinazioni specifiche non si confondono; nessun master richiesto. |
| Autorizzazione mancante, revoca, path traversal, file fuori manifest | Rifiuto; niente accessi arbitrarî o esposizione di segreti. |
| Regressioni | PDF/cumulativo, USB, archiviazione, recupero, OTA, display/LED e backup SMB corrente invariati nei contratti. |

Test host e browser, integrazione agente con directory di test e share SMB reale autorizzata, test concorrenti e failure injection. Misurare RAM/stack e tempi di lettura/trasferimento sull'ESP32-S3, senza buffer integrali. Collaudo PC con SD sacrificabile qualificata per entrambi i trasporti, poi gate reale TL2310 soltanto secondo procedura storage approvata; automatico provato separatamente dal manuale. Verificare copie dal disco remoto con hash indipendente. Non dichiarare produttività, merge o release sulla sola base di CI.

## 9. Sequenza proposta (non piano implementativo)

1. P1 — Contratto comune, audit dei percorsi attuali, test SMB diretto di baseline, migrazione configurazione/receipt e rollback, scelta autorizzazione agente e budget. Chiudere decisioni aperte prima del codice.
2. P2 — Coordinatore comune e API di esportazione limitata, configurazione/UI e integrazione del diretto esistente, test host/browser e compatibilità.
3. P3 — Agente Windows minimo, integrazione Windows UNC, verifica concorrente/no-replace, test manuale e automatico con entrambi i metodi.
4. P4 — Test hardware, interruzioni, seconda postazione, regressione OTA e storage, approvazione operatore prima di build/release.

L'ordine non impone un nuovo progetto di orchestrazione. Nessuna dipendenza dalla rifinitura grafica generale; mantenere gli incrementi separabili.

## 10. Decisioni e limiti

Confermato dall'operatore: mantenere SMB diretto e PC come possibilità configurabili, anche insieme, senza vincolo di una postazione. Destinazione comune, riuso credenziali Windows, deduplicazione e integrità fanno parte del requisito. Scelte di design da revisionare: singolo lease per dongle, metadati ricevute minimi, credenziale agente limitata, packaging Windows e modalità di migrazione/rollback; sono proposte tecniche, non implementazioni approvate o prove eseguite. Verificare in particolare compatibilità con server SMB effettivo, semantica no-replace Windows, gestione della consultazione, autorizzazione IT e comportamento automatico con sessione Windows. Nessun endpoint, agente, formato persistente o firmware modificato da questa specifica.
