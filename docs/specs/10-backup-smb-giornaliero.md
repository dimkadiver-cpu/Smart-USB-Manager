# SPEC 10 — Backup SMB diretto semplice, con pianificazione giornaliera

Versione 0.1-design — 17/12/2026.
Stato: proposta redatta su richiesta dell'operatore, da revisionare e approvare prima di qualsiasi implementazione. Questo documento non modifica il firmware, la configurazione persistente o la share SMB e non attesta collaudi fisici.
Baseline: branch `feature/webapp-display-refinement`, commit `5225ce38940c87b3f73d8cdbfc2e6ebabc5d07db`.

Riferimenti: [SPEC 01](01-smart-usb-manager.md), [SPEC 02](02-report-manager.md), [SPEC 05](05-operational-simplification.md) e [SPEC 07](07-automatic-storage-recovery.md) restano validi per archivio locale, report, ownership e recupero. Questa specifica sostituisce, per il nuovo flusso, le regole di pianificazione e di backup SMB diretto delle SPEC 01/05 e non riattiva la [SPEC 08](08-multimodal-backup.md), che resta ON HOLD e fuori ambito.

## 1. Decisioni recepite e obiettivo

L'operatore vuole un backup semplice: il dongle invia periodicamente via SMB il cumulativo e i grezzi del mese; sul remoto resta un solo cumulativo ufficiale per mese, aggiornato sostituendo quello precedente; i grezzi già copiati non vengono riscritti; la frequenza è configurabile. L'operatore ha accettato di non conservare sul remoto lo storico dei cumulativi e ha chiesto di valutare la semplificazione dell'esistente.

Obiettivo:

- un solo trasporto: **SMB diretto dal dongle**;
- una sola destinazione per dispositivo;
- un solo cumulativo ufficiale per mese sul remoto, sempre l'ultimo caricato con successo;
- grezzi immutabili e copiati una sola volta;
- pianificazione configurabile: disattivata, giornaliera, settimanale o mensile;
- meno stati, meno gate e meno passaggi manuali rispetto al backup attuale.

Non obiettivi:

- backup tramite agente Windows o modalità multimodale;
- copia di `/sd/logger` mentre i dati sono in acquisizione o non finalizzati;
- calcolo del cumulativo nel firmware: il cumulativo continua a essere prodotto dal Report Manager;
- archivio giornaliero immutabile con una copia per ogni giorno;
- storico remoto, rotazione, cancellazione o deduplicazione dei grezzi;
- modifiche allo schema dei CSV, alla logica analitica, al PDF, all'OTA, alle firme, allo slot/bootloader o alla formattazione della microSD;
- cancellazione automatica di dati locali o di grezzi remoti.

## 2. Cosa viene copiato e quando cambia

Il backup considera esclusivamente l'archivio locale finalizzato:

```
/sd/Backup/AAAA/MM/Originali/<nome>.csv
/sd/Backup/AAAA/MM/AAAA-MM.csv
```

Le sorgenti sono gli stessi file già pubblicati e verificati dal flusso di chiusura locale esistente. Il backup non legge `/sd/logger`, non sposta grezzi e non modifica l'archivio sulla microSD.

Conseguenze da tenere presenti:

1. I dati diventano visibili al backup solo quando il flusso esistente di archiviazione locale (Report Manager) produce i file. Il backup non esegue chiusure e non aggiorna da solo il cumulativo.
2. Se tra un'esecuzione e la successiva non vi sono nuove archiviazioni locali, i file sono identici: il backup non ricarica nulla. La frequenza giornaliera è la frequenza dei controlli e dei tentativi, non la garanzia di un nuovo cumulativo ogni giorno.
3. Se in giornata vengono archiviati nuovi grezzi o un nuovo cumulativo, il backup successivo li rileva: carica i nuovi grezzi e sostituisce il cumulativo sul remoto.
4. Sono ammessi anche il mese corrente e più chiusure nello stesso mese, secondo il flusso locale esistente. Il vecchio backup mensile considera solo i mesi precedenti; il nuovo flusso copia ogni mese localmente archiviato che presenta contenuto nuovo o modificato, compreso quello corrente.
5. Un cumulativo che non è stato ancora rigenerato localmente non può essere inventato né aggiornato dal dongle: sul remoto resta l'ultima versione caricata con successo.

## 3. Struttura remota

La radice è il percorso dedicato configurato per il singolo dongle:

```
<radice-dispositivo>/AAAA/MM/Originali/<nome>.csv
<radice-dispositivo>/AAAA/MM/AAAA-MM.csv
```

Esempio:

```
SmartUSB/TURB-01/2026/12/Originali/20261217-0900.csv
SmartUSB/TURB-01/2026/12/2026-12.csv
```

Regole:

- la radice effettiva è il percorso relativo già configurato nel profilo SMB del dispositivo; in produzione non si aggiungono i suffissi di collaudo `SmartUSB-C3-PC-Test` o `SmartUSB-FieldTest`;
- per abilitare il backup automatico la destinazione deve essere dedicata al dispositivo e il percorso non vuoto; due dongle non devono condividere la stessa radice. La UI mostra il percorso completo composto;
- il nome del cumulativo e la struttura anno/mese/originali restano quelli dell'archivio locale; il formato dei file non cambia;
- non esiste alcuna cartella `Storico` o `Versioni` sul remoto;
- file temporanei con nomi riservati possono esistere solo durante un aggiornamento o per un'interruzione da recuperare; non sono versioni dell'archivio e vengono rimossi dopo il completamento.

## 4. Regole di copia

### 4.1 Grezzi: copiati una volta, mai sovrascritti

Per ogni file in `Originali/`:

1. se il file finale remoto non esiste, viene caricato su un temporaneo dedicato, verificato e promosso al nome finale senza sostituzione;
2. se esiste identico al locale (dimensione e contenuto), non viene ricaricato;
3. se esiste differente, è un conflitto esplicito: nessuna sovrascrittura, nessuna cancellazione, errore osservabile. Non si presume che il remoto sia corretto solo perché il nome coincide;
4. dopo la promozione il finale viene riletto e confrontato con il locale.

I grezzi archiviati sono immutabili. Un cambiamento remoto provocato da terzi non viene corretto d'ufficio sovrascrivendo: viene segnalato.

Un temporaneo parziale lasciato da un tentativo interrotto non blocca per sempre i tentativi successivi. Essendo un file di servizio del dongle, al tentativo successivo viene riconciliato: riutilizzato solo se completo e identico all'atteso, altrimenti scartato e ricreato. Non viene mai promosso un parziale e non viene mai toccato un file finale differente.

### 4.2 Cumulativo: un solo file ufficiale, sostituzione verificata

Per `AAAA-MM.csv` vale una regola diversa, perché il contenuto è destinato a cambiare con nuove archiviazioni:

1. se il cumulativo locale è identico al finale remoto, non si carica nulla;
2. se il finale remoto non esiste, si carica il nuovo su un temporaneo, si verifica e si promuove;
3. se il finale remoto esiste ma è differente, il nuovo viene prima caricato per intero su un temporaneo dedicato e riletto per verificarlo;
4. solo dopo la verifica del nuovo, il vecchio finale viene messo da parte come copia di servizio e il nuovo viene promosso a `AAAA-MM.csv`;
5. il nuovo finale viene riletto e confrontato con il locale; solo dopo questo controllo la copia di servizio del vecchio viene eliminata.

Sequenza illustrativa (i nomi esatti dei file di servizio saranno fissati nel piano attuativo):

```
1. upload   AAAA-MM.csv  ->  AAAA-MM.csv.smartusb-new   (nuovo)
2. verifica il nuovo temporaneo (lettura completa, dimensione e byte)
3. rinomina AAAA-MM.csv  ->  AAAA-MM.csv.smartusb-old   (vecchio, ancora integro)
4. rinomina AAAA-MM.csv.smartusb-new -> AAAA-MM.csv     (nuovo, senza sostituzione)
5. rilegge e verifica AAAA-MM.csv
6. elimina AAAA-MM.csv.smartusb-old
```

Proprietà richieste:

- **un solo cumulativo ufficiale a riposo**: dopo un esito positivo esiste solo `AAAA-MM.csv`; la copia `.smartusb-old` è temporanea e non è uno storico;
- **nessuna perdita del vecchio durante il caricamento**: finché il nuovo non è stato caricato e verificato, il finale precedente resta al suo posto;
- **nessun finale troncato o parziale**: solo un file verificato viene promosso;
- **recupero idempotente**: se alimentazione o rete cadono in un punto qualsiasi della sequenza, il tentativo successivo riconosce gli stati lasciati (vecchio ancora al suo posto, nuovo temporaneo completo, vecchio messo da parte, nuovo promosso ma non ancora verificato) e riporta la situazione a un cumulativo ufficiale completo. Non si elimina l'unica copia integra conosciuta;
- **nessuna sostituzione alla cieca**: non si assume che il server o libsmb2 sostituiscano atomicamente un file esistente. Il piano attuativo deve verificare la semantica offerta da libreria e server e usare rename senza sostituzione con gli stati di servizio descritti, oppure una primitiva di sostituzione atomica solo se realmente disponibile e collaudata;
- **nessuno storico remoto**: dopo il successo la copia di servizio del vecchio viene rimossa. Se la pulizia fallisce, il nuovo verificato resta ufficiale e il file di servizio viene ritentato; non diventa mai una seconda versione ufficiale.

Il vecchio cumulativo sostituito viene quindi eliminato dal remoto dopo che il nuovo è verificato. È l'unica cancellazione remota automatica ammessa, oltre ai propri file temporanei di servizio. I grezzi non vengono mai eliminati dal backup.

### 4.3 Verifica e limiti

- La copia di un file procede a blocchi, senza caricare l'intero file in RAM; restano i limiti correnti di 8 MiB per file e la lettura completa per il confronto.
- Un esito positivo richiede che ogni file nuovo o modificato previsto sia stato letto e verificato sul remoto. Non bastano risposta SMB, presenza del nome o dimensione.
- Gli errori di rete, timeout o risposta incerta non producono mai stato di successo.
- Il timeout complessivo del tentativo tiene conto dei file effettivamente da trasferire. Un mese già allineato costa solo il confronto; un caricamento grande può richiedere tentativi successivi. Se si adotta un limite di tempo per singola esecuzione, il trasferimento deve poter riprendere o ripartire in modo sicuro senza corrompere i finali.
- Non si introducono nuovi hash, certificati o firme applicative per i CSV. Il confronto byte a byte previsto dal percorso esistente è sufficiente; SMB3 con firma e cifratura della sessione resta obbligatorio. Le firme OTA non sono toccate.

## 5. Frequenza e finestre di esecuzione

### 5.1 Configurazione

Nella sezione **Impostazioni → Backup SMB**:

- interruttore **Backup automatico SMB** attivo/disattivo;
- tendina **Frequenza**: `Ogni giorno`, `Ogni settimana`, `Ogni mese`;
- se settimanale: giorno della settimana;
- se mensile: giorno del mese 1–28;
- pulsante **Esegui ora** per un tentativo manuale.

Proposta: all'abilitazione la frequenza preselezionata è `Ogni giorno`; una frequenza diversa resta una scelta esplicita. Se si desidera la massima semplicità, il piano attuativo può ridurre inizialmente le opzioni a `Disattivato` e `Ogni giorno`; il modello dati qui definito le supporta comunque tutte.

Un salvataggio riuscito deve rendere persistente la scelta con readback. Un salvataggio incerto non deve attivare una pianificazione diversa da quella confermata.

### 5.2 Significato della scadenza

- **Giornaliera:** una volta per data locale del dispositivo.
- **Settimanale:** una volta per settimana, dal giorno scelto in poi; se quel giorno non è disponibile, il tentativo avviene nel primo giorno utile successivo della stessa settimana.
- **Mensile:** una volta dal giorno scelto del mese in poi; se il giorno non è disponibile si recupera nei giorni successivi.
- Un piano appena abilitato, senza alcun successo registrato, è dovuto alla prima finestra sicura utile anche se il giorno di attivazione non coincide con quello scelto.
- Dopo un successo, la scadenza successiva è la successiva occorrenza del calendario locale strettamente posteriore. Un recupero non sposta la cadenza settimanale o mensile.
- La data/ora valida deriva esclusivamente dall'orologio del dispositivo sincronizzato via NTP, con la regola esistente di freschezza e il fuso Europe/Rome. Non si usa l'orologio del PC. Senza ora valida l'automatico è sospeso e lo dichiara.
- L'esecuzione automatica parte alla **prima finestra sicura utile**: storage consentito, firmware proprietario della microSD, nessun lavoro di archivio locale in corso o non riconciliato, nessuna operazione incompatibile in corso, rete STA e SMB disponibili. Non esiste un'ora fissa garantita e il backup non interrompe l'acquisizione né forza il passaggio da USB_HOST a FIRMWARE.
- Se la scadenza è raggiunta ma la finestra non è sicura o manca la rete, resta dovuta e viene ritentata nelle finestre successive. Se più scadenze si accumulano, basta un successo per allinearle: non si creano code di copie duplicate.
- Un tentativo fallito non è un successo: si ritenta con attesa crescente o comunque senza martellare rete e server; il limite numerico sarà scelto nel piano attuativo in base a misure reali.
- Il comando manuale **Esegui ora** è disponibile quando la destinazione è configurata e la finestra è sicura, anche con pianificazione disattivata o orologio non sincronizzato. Non modifica la frequenza e non dichiara un successo senza verifica.

### 5.3 Cambi di configurazione

- Disattivare la pianificazione ferma solo i nuovi tentativi automatici; non cancella file locali o remoti.
- Cambiare frequenza o giorno riprogramma le scadenze future; non riscrive file.
- Cambiare destinazione invalida l'ultimo successo riferito alla vecchia radice. I dati già presenti sulla vecchia destinazione restano dove sono; il nuovo flusso non li migra e non li cancella.
- Modificare le credenziali SMB non autorizza accessi alternativi e non indebolisce la connessione: SMB3 con firma e cifratura restano richiesti, nessun fallback SMB1 o guest.

## 6. Configurazione persistente, compatibilità e rollback

La pianificazione nuova usa un record versionato separato, indicativamente `backup_plan_v2`, nel namespace `c3_config`. Non si ridefiniscono i bit di `backup_sched_v1`: un firmware precedente deve continuare a leggere un valore valido e comprensibile.

Regole proposte:

1. **Nuovo dispositivo**: nessun record v2 valido significa backup automatico nuovo disattivato. Abilitarlo è sempre una scelta esplicita dell'amministratore.
2. **Aggiornamento da configurazione v1 valida**: il firmware nuovo non riattiva né migra silenziosamente l'automatico. Finché l'amministratore non salva il nuovo pannello, la v1 continua a valere con il comportamento legacy; al primo salvataggio esplicito del nuovo piano si scrive v2 con readback e si neutralizza la v1 in modo che un firmware precedente la legga come pianificazione disattivata. La precedenza e i casi di interruzione fra le due scritture devono essere definiti e testati nel piano attuativo.
3. **Rollback a firmware precedente**: non deve nascere un upload automatico inatteso. La v1 neutralizzata impedisce l'automatico legacy; eventuali dati v2 restano ignorati. Il vecchio firmware può richiedere la riconciliazione conservativa dello storico SMB che conosce: è un limite di downgrade da documentare, non da aggirare con cancellazioni NVS.
4. Non si cancellano namespace o record NVS esistenti in blocco. I segreti SMB restano dove sono e non compaiono mai in stato, log o risposte.

### 6.1 Watermark, ricevute e vecchio motore

Il vincolo monotono `backup_max_v1` nasce per pubblicazioni mensili immutabili: dopo aver iniziato la pubblicazione di un mese impedisce nuove chiusure sullo stesso mese. Il nuovo flusso ammette invece che il cumulativo del mese corrente cambi più volte e che il remoto venga aggiornato di conseguenza. Quindi:

- il nuovo motore non scrive, non abbassa e non usa `backup_max_v1` come autorizzazione o limite;
- quando il piano v2 valido governa il backup, la chiusura locale di un nuovo archivio nello stesso mese resta possibile anche se il backup ha già copiato quel mese;
- la protezione dei grezzi non dipende più dal watermark: i grezzi remoti sono write-once e il cumulativo viene sostituito solo con verifica e copia di servizio;
- non si aggiungono nuove ricevute per mese né uno storico persistente dei mesi verificati. Resta al massimo un piccolo stato durevole dell'ultimo successo necessario alla pianificazione (data locale/epoch del dispositivo) e, se utile, l'esito dell'ultimo tentativo. Lo stato è descrittivo: non salta la verifica dei file e non autorizza cancellazioni;
- la riconciliazione legacy resta confinata al percorso v1 finché quello è attivo. Il passaggio a v2 non deve ereditare blocchi di chiusura incompatibili col nuovo modello. Il piano attuativo deve mappare ogni stato legacy possibile e dimostrare che nessun downgrade può riattivare upload o cancellazioni non voluti.

## 7. Interfaccia e stati osservabili

Il pannello amministrativo esistente viene semplificato, non moltiplicato.

Configurazione:

- destinazione SMB e credenziali secondo il profilo esistente, con password mai restituita o registrata;
- attivazione automatica, frequenza e giorno pertinente;
- pulsante di salvataggio e comando manuale.

Stato sintetico:

- pianificazione attiva/disattiva e frequenza;
- ultimo backup riuscito: data/ora locale se disponibile;
- ultimo tentativo/errore comprensibile;
- eventuale lavoro in corso;
- per il controllo manuale, esito per l'archivio selezionato o per i mesi sincronizzati.

Esempi di condizioni da distinguere: disattivato; destinazione non configurata; orologio non confermato; rete non disponibile; in attesa di una finestra sicura; in corso; nessuna modifica da copiare; copia verificata; conflitto su un originale; errore di copia/verifica. Non si mostra "completato" per un fallimento parziale né per il solo collegamento riuscito.

Le azioni amministrative mantengono autenticazione e protezioni già esistenti; non si aggiungono nuovi requisiti di firma manuale per l'operatore. Le risposte pubbliche non espongono configurazione SMB o segreti.

## 8. Simplificazioni rispetto all'esistente

Il nuovo flusso sostituisce, quando il piano v2 è attivo:

- la pianificazione legata solo al mese precedente e al giorno 1–28;
- il divieto di pubblicare il mese corrente;
- il watermark monotono, le ricevute per mese, la riconciliazione dello storico e il controllo `backup_max_v1` sulle chiusure;
- il requisito del marker `C3-PC-TEST.txt` e del suffisso di collaudo per il backup configurato;
- il divieto di sostituire il cumulativo remoto;
- il limite che rende permanente un temporaneo parziale;
- le modalità e i percorsi di collaudo FieldTest come strada per il backup di produzione.

Restano perché proteggono i dati o il dispositivo, non perché siano formalità:

- SMB3 autenticato, firmato e cifrato;
- nessun accesso FAT mentre il bus USB appartiene allo strumento;
- attesa se la microSD non è stabile o un'archiviazione locale non è riconciliata;
- caricamento su temporaneo, verifica, promozione senza troncamenti e nessuna cancellazione dell'unica copia integra;
- nessuna cancellazione dei grezzi locali o remoti;
- configurazione validata e persistenza verificata;
- compatibilità fail-safe con il firmware precedente;
- registrazione chiara degli errori, senza segreti.

## 9. Criteri di accettazione

| Scenario | Risultato atteso |
| --- | --- |
| Mese senza archivio locale | Nessun upload, stato "nessuna modifica"; nessuna lettura del logger. |
| Primo backup di un mese con grezzi e cumulativo | Grezzi e cumulativo caricati e verificati nella radice dispositivo; un solo cumulativo finale. |
| Esecuzione successiva senza cambi | Nessun nuovo upload; stato aggiornato a successo senza modifiche. |
| Nuova chiusura locale nello stesso mese | Nuovi grezzi aggiunti; cumulativo locale aggiornato; il backup sostituisce il remoto mantenendo un solo ufficiale. |
| Cumulativo modificato due volte | Dopo ogni successo esiste un solo `AAAA-MM.csv`; nessuna cartella storico; la copia di servizio vecchia viene rimossa. |
| Interruzione durante upload del nuovo cumulativo | Il vecchio finale resta ufficiale e integro; il parziale non viene mai promosso; il tentativo successivo recupera. |
| Interruzione durante la promozione | Il successivo avvio riconosce gli stati di servizio e ripristina un cumulativo ufficiale completo; nessuna perdita dell'unica copia integra; il grezzo non viene toccato. |
| Conflitto su grezzo remoto differente | Errore esplicito, nessuna sovrascrittura o cancellazione; gli altri file non vengono dichiarati tutti verificati. |
| Server offline o timeout | Stato di errore/attesa; nessuna ricevuta di successo; retry nelle finestre successive. |
| Dongle in acquisizione, USB_HOST, busy o archivio locale pendente | Nessun accesso FAT concorrente; backup rimandato fino alla finestra sicura; acquisizione non interrotta. |
| Frequenza giornaliera | Un successo per data locale; nei giorni successivi senza modifiche il controllo è leggero; nuovo controllo il giorno dopo. |
| Frequenza settimanale o mensile | Una sola esecuzione per periodo; recupero entro il periodo se il giorno scelto è perso; dopo il successo prossima occorrenza calendariale. |
| Orologio non sincronizzato | Automatico sospeso con motivo; manuale disponibile nella finestra sicura. |
| Disattivato / modifica frequenza / cambio destinazione | Nessun upload inatteso; dati locali e vecchi remoti intatti; ultimo successo non attribuito alla nuova destinazione. |
| Aggiornamento da v1, rollback a firmware precedente, NVS incerta | Nessuna riattivazione o migrazione silenziosa; fail-closed; test A→B→A e interruzioni allegati al piano attuativo. |
| Segreti e rete | Password mai esposta; SMB3 con firma/cifratura; nessun fallback debole. |

Test host e browser, mock NVS, fault injection sui punti della sequenza, build CI e collaudo su share SMB autorizzata con account dedicato. La sola compilazione o i test automatici non equivalgono a prova fisica. Le credenziali reali non vanno nel repository.

## 10. Punti da confermare e sequenza proposta

Decisioni ancora da confermare con l'operatore prima del piano attuativo:

1. Il cumulativo aggiornato viene prodotto solo dalle archiviazioni locali del Report Manager; il backup giornaliero copia l'ultimo cumulativo esistente e non lo calcola. Se si desidera un cumulativo nuovo ogni giorno senza operazioni manuali, serve un incremento separato sul calcolo/PC.
2. Va bene che i grezzi copiati giornalmente siano quelli già archiviati localmente, e non i file attivi in `/sd/logger`?
3. Le frequenze necessarie sono tutte e tre (`giornaliera`, `settimanale`, `mensile`) o basta acceso/spento = giornaliera?
4. La radice dedicata per dispositivo è il percorso configurato senza suffissi di collaudo; conferma del percorso reale solo in configurazione locale, mai nel repository.

Sequenza indicativa, da dettagliare solo dopo approvazione:

1. **P0** revisione di questa specifica e scelta dei punti aperti.
2. **P1** policy pura di pianificazione e stato durevole minimo, test nativi.
3. **P2** transazione SMB per grezzi e cumulativo singolo, con recupero di ogni interruzione e test su directory/share di prova.
4. **P3** integrazione nel coordinatore C3, rimozione dei gate legacy dal nuovo percorso, migrazione v1/v2 e rollback.
5. **P4** UI/API semplificate, mockup e test browser/DOM.
6. **P5** CI completa, collaudo fisico su rete e share autorizzate, verifica indipendente dei file e prova di ogni frequenza; solo dopo approvazione rilascio.

Nessun merge, release, modifica di configurazione o upload su destinazioni reali è compreso in questa proposta documentale.
