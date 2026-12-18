# Piano di realizzazione — SPEC 10: backup SMB diretto semplice

Data: 17/12/2026.
Stato: piano proposto, nessuna implementazione avviata. Documento di solo progetto da approvare insieme alla [SPEC 10](../specs/10-backup-smb-giornaliero.md) (`v0.1-design`).
Baseline: `feature/webapp-display-refinement`, commit `5225ce38940c87b3f73d8cdbfc2e6ebabc5d07db`. Branch documentale: `docs/spec-10-backup-smb-giornaliero`.
Ambito: firmware C3 integrato, configurazione NVS, API amministrative e pannello Report Manager. Nessuna modifica a schema CSV, analisi, PDF, OTA, partizioni, bootloader o configurazione della microSD.

## 1. Risultato da ottenere

Un backup diretto SMB configurabile dall'amministratore che, alla scadenza scelta e alla prima finestra sicura:

1. esamina gli archivi mensili presenti in `/sd/Backup`, incluso il mese corrente;
2. copia una sola volta i grezzi mancanti, senza mai sovrascriverli;
3. mantiene sul remoto **un solo cumulativo ufficiale per mese** e lo aggiorna con un nuovo file verificato, mettendo da parte il vecchio solo per il tempo tecnico necessario;
4. elimina la copia di servizio del vecchio solo dopo che il nuovo cumulativo ufficiale è stato riletto e verificato;
5. non conserva storico remoto, non cancella grezzi e non modifica l'archivio locale;
6. espone una pianificazione semplice: disattivato, giornaliero, settimanale o mensile, con esito e ultimo successo comprensibili.

Il principio guida è **semplificare il governo del backup, non la protezione dei dati**. Spariscono modalità e vincoli non più necessari; restano SMB3 firmato/cifrato, finestra sicura, temporanei verificati e nessuna cancellazione dell'ultima copia integra.

## 2. Assunzioni del piano

Sono le proposte della SPEC 10 §10. Un'eventuale diversa decisione dell'operatore si applica in P0 senza cambiare l'architettura.

- A1. Le sorgenti sono solo `/sd/Backup/AAAA/MM/Originali/*.csv` e `/sd/Backup/AAAA/MM/AAAA-MM.csv` già finalizzati dal flusso locale. Non si legge `/sd/logger`.
- A2. Il cumulativo è prodotto dal Report Manager durante l'archiviazione locale. Il firmware non interpreta righe né calcola valori. Se non ci sono nuovi file locali, il backup non ha nulla di nuovo da caricare.
- A3. Sono supportate tutte e tre le frequenze. Il valore iniziale proposto nella UI quando si abilita è `Ogni giorno`; il backup automatico nasce disattivato su un dispositivo senza configurazione precedente.
- A4. La destinazione produttiva è la radice SMB configurata, dedicata al singolo dongle, senza suffissi di collaudo automatici. Nessun indirizzo, share o account reale entra nel repository.
- A5. Il percorso v1 continua a funzionare finché l'amministratore non salva esplicitamente il nuovo piano. Non si effettuano migrazioni silenziose dell'automatico.
- A6. Il collaudo su hardware e share reale è un gate separato successivo alla CI. Questo piano non autorizza flash, modifiche di configurazione su dispositivi esistenti o upload su share aziendali.

## 3. Cosa si riusa e cosa si ritira

| Componente attuale | Evoluzione prevista |
| --- | --- |
| `c3_backup_policy.hpp`: `BackupSchedule`, `backup_due`, ricevute e boundary | Conservato per il percorso legacy v1. Le nuove regole nascono in un header separato; non si ridefiniscono i bit di `backup_sched_v1`. |
| `c3_backup.inc`: tick, NTP, scansione mesi, impostazioni, endpoint di prova | Il nuovo servizio ha un proprio ciclo. Restano riusabili i predicati di finestra sicura e la valutazione dell'ora locale. Gli endpoint `backup-test`/`smb-test`/`smb-config-test` non sono il contratto di produzione. |
| `field_smb.inc`: adapter libsmb2, `remote_equal`, creazione directory | Si riusano le impostazioni SMB3 pinned, la lettura a blocchi e il confronto byte. La pubblicazione evolve in una transazione con recupero dei temporanei; il marker di collaudo non entra nel nuovo motore. |
| `c3_backup_boundary_nvs.hpp`, `c3_backup_receipt_nvs.hpp` | Solo legacy. Il nuovo flusso non li scrive e non li usa come autorizzazione. Nessuna cancellazione NVS. |
| `c3_smb_record.hpp`, `c3_config_store.hpp` | Riusati per destinazione e credenziali `smb_v1`; aggiunta la verifica applicativa del percorso dedicato non vuoto per il nuovo piano. |
| `c3_ntp_*`, `c3_local_date` | Riusati per data locale Europe/Rome e freschezza NTP. Nessun orologio PC. |
| `field_archive.hpp`, chiusura locale, Report Manager | Nessuna modifica al motore di archivio o al calcolo. Si rimuovono solo i blocchi di chiusura dovuti al vecchio watermark quando v2 governa il backup. |
| UI `device.js` e mockup allineato | Il pannello Backup diventa uno solo: destinazione, attivazione, frequenza, stato, Esegui ora. Spariscono storico SMB, mese di collaudo e messaggi legacy quando v2 è attivo. |

## 4. Architettura dei componenti

### 4.1 Policy pura della pianificazione — `c3_backup_plan_policy.hpp`

Tipi proposti:

```cpp
enum class BackupFrequency : uint8_t { DAILY = 1, WEEKLY = 2, MONTHLY = 3 };
struct BackupPlanV2 { bool enabled; BackupFrequency frequency; uint8_t weekday; uint8_t day; };
```

- `weekday`: 1 = lunedì … 7 = domenica, significativo solo per `WEEKLY`.
- `day`: 1–28, significativo solo per `MONTHLY`; i giorni 29–31 non sono ammessi per evitare ambiguità di fine mese.
- Codifica canonica in una `uint32_t` con magic e versione propri; bit non previsti o campi non canonicali rifiutati. Il campo non pertinente viene normalizzato a un valore fisso, così ogni piano ha una sola codifica valida.
- Decodifica del piano v2 distinta da `decode_schedule` legacy. Un record v2 invalido sospende l'automatico nuovo e lo segnala; non viene interpretato come piano di default.

Funzioni pure, senza NVS o apparato:

- `valid_plan_v2`, `encode_plan_v2`, `decode_plan_v2`;
- conversione data civile ↔ giorno della settimana e aritmetica di calendario mesi/anni, compreso anno bisestile;
- `next_due_v2(plan, last_success, today, out_next)` e `backup_due_v2(...)`.

Semantica della scadenza:

- piano disattivato: mai dovuto automaticamente;
- piano valido senza alcun successo registrato: dovuto alla prima finestra sicura, anche se attivato in un giorno diverso da quello settimanale/mensile scelto;
- dopo un successo, prossima scadenza:
  - `DAILY`: giorno civile successivo all'ultima data di successo;
  - `WEEKLY`: primo giorno con `weekday` scelto strettamente successivo all'ultima data di successo; un recupero tardivo non sposta il giorno della settimana;
  - `MONTHLY`: prima data con `day` scelto strettamente successiva all'ultima data di successo, con passaggio all'anno successivo quando serve; un recupero tardivo non sposta il giorno del mese;
- dovuto quando `today >= next_due`; un successo registra `last_success = today`;
- `last_success` futuro rispetto a `today` non rende il piano dovuto: stato anomalo da segnalare, manuale disponibile.

### 4.2 Persistenza minima — `c3_backup_plan_nvs.hpp`

Namespace `c3_config`, chiavi nuove:

- `backup_plan_v2`: piano codificato; assente = nuovo backup automatico non configurato; invalido = guasto da segnalare;
- `backup_run_v2`: piccolo record dell'ultimo successo (data locale e, se utile per la visualizzazione, epoch del dispositivo). Niente elenco per mese, niente watermark, niente ricevute.

Ogni scrittura: `nvs_set_*` → `nvs_commit` → riapertura/lettura di verifica → confronto col valore atteso. In caso di commit, readback o record corrotto lo stato automatico è sospeso e l'errore è visibile. Lo stato RAM dell'ultimo tentativo/errore può non essere persistente.

La data dell'ultimo successo viene scritta una sola volta per esecuzione riuscita, quindi al massimo una volta al giorno nella modalità più frequente. Non si scrive a ogni tick o a ogni blocco.

### 4.3 Direttiva di compatibilità e rollback

Il vecchio firmware legge `backup_sched_v1`, quindi il nuovo firmware non deve lasciargli un valore enabled dopo aver adottato v2, altrimenti un downgrade potrebbe riavviare upload automatici legacy.

Procedura proposta per il primo salvataggio esplicito del piano:

1. validare e verificare che la destinazione sia configurata e dedicata;
2. **neutralizzare prima la v1**: scrivere `backup_sched_v1` come pianificazione valida con `enabled=false` e giorno valido, commit e readback;
3. scrivere `backup_plan_v2`, commit e readback;
4. aggiornare lo stato RAM solo dopo entrambe le conferme.

Se il passo 2 riesce e il 3 fallisce, l'automatico resta spento in modo sicuro; l'amministratore ripete il salvataggio. Se il passo 2 fallisce, non si tenta il 3. Un firmware precedente che legga dopo il passo 2 vede `enabled=false`. La nuova logica, quando `backup_plan_v2` è valido, ignora la v1. Se trova solo v1 valida continua il comportamento legacy; se trova v2 invalida sospende il nuovo automatico e non ripiega silenziosamente sulla v1.

Questa sequenza a due scritture è un punto critico: richiede test con guasti simulati dopo ogni commit/readback e prova dei casi misti. In alternativa, solo se `nvs_commit` su più `nvs_set` nella stessa transazione viene dimostrato applicabile e testato su hardware/IDF, potrà essere valutata una scrittura unica; il piano non la presume.

### 4.4 Convivenza con il percorso legacy e chiusure locali

- `backup_max_v1`, `backup_review_v1`, `backup_last_v1` restano leggibili/scrivibili solo dal percorso legacy. Il nuovo motore non chiama `BoundaryNvs::begin_publication`, `ReceiptNvs::save` o `reconcile`.
- Quando `backup_plan_v2` valido è presente, il server non applica più il vincolo `new_closure_after_boundary` alla chiusura locale. La UI non mostra più i blocchi `backup_history_known`/`backup_through` in modalità v2; il controllo server resta autoritativo per richieste costruite a mano.
- Con v1 ancora attiva, i controlli legacy restano invariati. Adottare v2 non cancella il vecchio watermark; un eventuale downgrade può richiedere la riconciliazione legacy e va documentato.
- La validazione locale del cumulativo e dei grezzi resta obbligatoria prima di qualsiasi copia.

### 4.5 Transazione SMB — nuovo modulo separato

Per non rendere più fragile il percorso legacy, la nuova transazione nasce in file dedicati, ad esempio:

- `c3_backup_transaction.hpp`: regole e macchina a stati testabile su host tramite piccolo backend di operazioni remote;
- `c3_backup_smb.hpp/.inc` o adapter equivalente: implementazione libsmb2 e bridge con `ConfigStore`, credenziali, tick HTTP.

Operazioni minime del backend: `stat`, `open_exclusive`, `write`, `read`, `fsync`, `close`, `rename_no_replace`, `unlink`, `mkdir`. Il backend di test su host può usare una directory temporanea o un modello in memoria con iniezione di guasto tra ogni operazione; l'adapter reale usa libsmb2 pinnata 6.2 con SMB3, firma e cifratura già attive e timeout di socket invariati salvo misura.

Nomi di servizio riservati accanto al file finale:

- grezzo: `<finale>.smartusb-part`, coerente con l'attuale;
- cumulativo nuovo: `<AAAA-MM.csv>.smartusb-new`;
- cumulativo vecchio messo da parte: `<AAAA-MM.csv>.smartusb-old`.

Non sono file d'archivio, non terminano in `.csv`, non sono mostrati come versioni e non vengono mai promossi se non verificati.

#### 4.5.1 Transazione grezzo

1. Se il finale esiste: confronto completo. Identico → completato; differente → conflitto, nessuna scrittura.
2. Se il finale non esiste: eventuale `.smartusb-part` lasciato da un tentativo precedente viene riletto. Se identico al locale → promozione; altrimenti è un parziale nostro → rimosso e ricreato.
3. Scrittura a blocchi con controllo di dimensione, `fsync`, `close`; rilettura completa del temporaneo e confronto col locale.
4. `rename_no_replace` del temporaneo al finale; rilettura del finale e confronto.
5. Qualsiasi errore lascia il finale assente o invariato; il parziale non è mai dichiarato riuscito e al tentativo successivo viene ricreato.

#### 4.5.2 Transazione cumulativo

Stati osservabili all'inizio di un tentativo: finale `F`, nuovo `N`, vecchio `O`.

| Stato remoto | Azione |
| --- | --- |
| `F` esiste e coincide col locale | Nulla da caricare. Se `N`/`O` sono residui di servizio del dongle, ripulirli dopo aver verificato `F`. |
| `F` esiste, differisce dal locale, nessun temporaneo | Caricare `N`, verificarlo, poi avviare la sostituzione. |
| `F` esiste, differisce, `N` esiste | Se `N` è completo e identico al locale, riusarlo; se parziale/differente, ricrearlo. |
| `F` assente, `O` assente, `N` valido | Promuovere `N` a `F` senza sostituzione e verificare. Caso di primo caricamento o ripresa dopo promozione mancata. |
| `F` assente, `O` esiste | Il vecchio ufficiale è in `O`. Promuovere `N` solo se completo e identico; altrimenti ripristinare `O` a `F` e ricominciare. Non eliminare `O` finché `F` non è verificato. |
| `F` esiste, `O` esiste | `F` è il nuovo ufficiale già promosso; dopo verifica di `F` eliminare `O`. Se `F` non coincide col locale, `O` è una copia di servizio più vecchia: riconciliare secondo la tabella senza usare `O` come destinazione di un nuovo spostamento finché esiste. |

Passi normali con finale precedente differente:

1. upload completo in `N` (creazione esclusiva; se esiste un residuo gestito dalla tabella);
2. verifica di `N` per dimensione e contenuto;
3. `rename_no_replace(F, O)`; il vecchio ufficiale è ancora integro, solo con altro nome;
4. `rename_no_replace(N, F)`; il nuovo ufficiale è ora presente;
5. rilettura completa di `F` e confronto col locale;
6. solo dopo il passo 5, `unlink(O)`.

Regole di sicurezza della transazione:

- non si usa mai una sostituzione con overwrite alla cieca;
- ogni rinomina è senza sostituzione e il fallimento di una rinomina non autorizza a cancellare la sorgente;
- se la promozione non riesce, si tenta di ripristinare `O` come `F`; se non è possibile, `O` resta intatto e lo stato diventa recupero necessario, mai "completato";
- l'eliminazione di `O` avviene solo dopo `F == locale` verificato; un errore di pulizia lascia `F` ufficiale corretto e produce stato di pulizia residua da ritentare, non un nuovo upload né una seconda versione;
- i file di servizio appartenenti a nomi non riconosciuti o a terzi non vengono mai cancellati; con root dedicata al dongle, solo i tre nomi riservati sono di pertinenza del motore;
- ogni operazione di lettura/scrittura controlla timeout e dimensione; i buffer restano a dimensione fissa come oggi (2 KiB per blocco, al più due buffer di confronto), senza caricare file interi in RAM.

### 4.6 Selezione dei mesi e ordine delle operazioni

Dentro la finestra sicura, sotto `ownership.begin_io()` e con gli stessi criteri di stabilità dell'archivio locale:

1. leggere il profilo SMB valido e verificare rete/IP;
2. elencare in modo limitato i mesi presenti in `/sd/Backup/AAAA/MM`, ordinati; sono ammessi anno/mese corrente e passati;
3. per ogni mese validare elenco `Originali` (limite 256), almeno un originale e intestazione del cumulativo locale riconosciuta. Archivio locale incompleto o illeggibile → errore del mese, nessuna mutazione remota su quel mese;
4. connettere la share e creare solo le directory necessarie sotto la radice configurata;
5. per il mese, pubblicare **prima tutti i grezzi** e verificarli; solo se tutti sono allineati passare al cumulativo;
6. il cumulativo segue la transazione §4.5.2;
7. passare al mese successivo solo se il precedente è allineato e resta tempo utile; altrimenti fermarsi con stato parziale e riprendere al tentativo successivo;
8. un esito complessivo positivo richiede che tutti i mesi locali esaminati siano allineati e non vi siano conflitti. Un conflitto su un grezzo non viene mascherato da un cumulativo aggiornato.

La scansione usa limiti espliciti (nessuna ricorsione illimitata, nessun path costruito da input client). Il percorso remoto deriva da anno/mese validati con `valid_month` e da nomi `csv_name`; niente traversal o nomi arbitrari.

### 4.7 Budget di tempo, memoria e concorrenza

- Il limite attuale di 60 s per l'intero mese non è adatto a un archivio che cresce durante il mese. In P2 si misura il tempo reale per file da 8 MiB sulla rete autorizzata e si sceglie un budget di tentativo/singolo file con margine, mantenendo il timeout di inattività SMB.
- Se il budget scade durante un file, quel file resta un temporaneo parziale ricreato al tentativo successivo; i file già verificati restano completati. Non si promuove nulla di incompleto e il finale ufficiale precedente resta intatto.
- Il servizio continua a girare nel contesto HTTP serializzato del tick C3. Non si introduce un secondo task che tocchi FAT/NVS, né accesso concorrente alla SD. Le operazioni lunghe devono lasciare il watchdog e la rete in stato sano, verificato in collaudo.
- Heap/stack: misure con `heap_free`, `heap_min`, stack HWM esistenti durante caricamento e confronto; nessun aumento di buffer proporzionale al numero di file. Se il budget di RAM non basta, il piano si ferma e si riduce il lotto, non si alloca l'intero file.

### 4.8 Finestra sicura e pianificazione runtime

Nuovo servizio `c3_backup_v2_tick()` chiamato dal tick C3:

- se piano v2 non valido/disattivato: nessuna azione;
- richiede storage consentito, owner `FIRMWARE`, non busy, nessuna prova/OTA/recovery incompatibile, archivio locale non pendente; altrimenti attesa senza toccare la SD;
- per l'automatico richiede data locale valida e `backup_due_v2`; per il manuale no;
- rispetta un backoff dopo un tentativo fallito nella stessa finestra e non ripete ogni tick;
- dopo un esito positivo registra `last_success` con commit/readback; se la persistenza fallisce, il file remoto è verificato ma lo stato di pianificazione è incerto: non si dichiara una ricevuta persa né si riavvia un ciclo aggressivo; retry controllato;
- se l'esito è negativo o parziale non aggiorna `last_success`, salva solo eventuale stato RAM e ritenta secondo backoff;
- `Esegui ora` richiede admin, destinazione configurata, finestra sicura e concede un tentativo anche se non dovuto o pianificazione spenta.

La decisione "dovuto" è presa dal firmware con data locale NTP; la UI non invia date di pianificazione. Il server non si fida di campi client per saltare controlli.

## 5. API e interfaccia

### 5.1 Contratto HTTP proposto

- `GET /api/admin/backup/settings` (admin read): restituisce schema/versione, validità, piano v2 se presente, eventuale stato legacy attivo, destinazione configurata (senza password) e stato sintetico. Nessun segreto.
- `POST /api/admin/backup/settings` (admin write): accetta il nuovo documento di pianificazione `{enabled, frequency, weekday?, day?}` validato in modo stretto; esegue la procedura di adozione §4.3. Le richieste del vecchio formato `{enabled, day}` restano solo per il percorso legacy finché necessario, senza ambiguità con il nuovo schema. La riconciliazione storico non è più esposta nel pannello ordinario quando v2 è attivo.
- Configurazione destinazione/credenziali: nuovo endpoint amministrativo produttivo, ad esempio `POST /api/admin/backup/destination`, con corpo validato dal record `SmbProfile`; riusa `ConfigStore::save_smb`, wipe dei segreti e risposta senza password. In alternativa si promuove l'attuale rotta di configurazione con nome definitivo; le vecchie rotte `*-test` restano solo per i test legacy o vengono ritirate quando non più necessarie.
- `POST /api/admin/backup/run` (admin write): tentativo manuale nella finestra sicura; esito esplicito. Se sincrono, il timeout lato UI e la durata massima devono essere coerenti col budget misurato; in caso contrario restituisce "avviato" e la UI osserva lo stato, senza simulare il risultato.
- `/api/status` (operatore): aggiunge campi non segreti per pianificazione v2, fase/esito sintetico, ultimo successo. I campi legacy possono restare durante la transizione, chiaramente distinti.

Aggiornare `c3_access_policy.hpp`, il dispatcher C3 durante OTA attivo e i test di autorizzazione. Le azioni di scrittura continuano a richiedere sessione admin/CSRF esistenti; nessun CORS permissivo, nessun endpoint generico di scrittura filesystem.

### 5.2 Pannello `device.js`

In **Impostazioni → Backup SMB**:

- destinazione e credenziali (form esistente, senza cambiare il trattamento dei segreti);
- `Backup automatico SMB` sì/no;
- `Frequenza` con `Ogni giorno`, `Ogni settimana`, `Ogni mese`; campo giorno della settimana o giorno del mese mostrato solo quando pertinente;
- salvataggio con esito reale e ricarica dello stato dal server;
- `Esegui ora` senza richiesta di un mese: sincronizza gli archivi presenti; messaggio che può richiedere tempo;
- stato leggibile: pianificazione, ultimo successo, ultimo tentativo, eventuale attesa/errore.

Quando è attivo un piano v2:

- il titolo non è più "Backup SMB mensile" ma backup SMB; la descrizione dice che vengono copiati i dati già archiviati e che senza nuove archiviazioni non cambia nulla;
- non si mostrano checkbox "Backup mensile automatico", campo mese di collaudo, storico SMB legacy o avviso di riconciliazione;
- il flusso di archiviazione/ritorno non chiede `backup_history_known` e non confronta `month` con `backup_through`;
- gli errori `BACKUP_HISTORY_REQUIRED`/`BACKUP_MONTH_CONFLICT` non vengono generati né suggeriti in modalità v2.

Con v1 legacy attiva la UI mantiene il comportamento precedente per non cambiare d'improvviso il significato dei dati; può mostrare un avviso che il salvataggio adotta il nuovo backup. La rimozione del codice legacy dalla UI e dal firmware avviene solo dopo collaudo del nuovo percorso e con una decisione separata.

### 5.3 Mockup e bundle

Aggiornare `device.js`, poi rigenerare il mockup/preview allineato con gli strumenti esistenti (`tools/build_field_report.py --preview`) e verificare la build del bundle offline. Non ridisegnare il pannello Impostazioni oltre il necessario.

## 6. Fasi di realizzazione e gate

Ogni fase produce commit separati e test verdi prima della successiva. Il codice si svilupperà su un branch funzionale dedicato derivato dalla base approvata; il presente branch documentale resta di sola documentazione.

### P0 — Revisione, decisioni e baseline

Attività:

- approvare/modificare A1–A6 e i punti aperti della SPEC 10 §10;
- verificare che `feature/webapp-display-refinement` non abbia nel frattempo cambiato i file coinvolti; registrare commit di partenza;
- preparare una matrice di tracciabilità requisito → test → evidenza.

Gate: specifica e piano approvati dall'operatore; nessuna modifica di codice prima dell'approvazione. Il lavoro può proseguire in parallelo su test/policy solo se esplicitamente autorizzato.

### P1 — Policy pura, calendario e stato durevole

File:

- nuovo `firmware/main/c3_backup_plan_policy.hpp`;
- nuovo `firmware/main/c3_backup_plan_nvs.hpp`;
- nuovi test nativi dedicati, integrazione in `firmware/tests/run.sh`.

Contenuto:

- tipi e codec canonico v2;
- giorni della settimana, anni bisestili, rollover mese/anno, casi 1–28;
- `next_due` e casi di recupero;
- store NVS con commit/readback e stati assente/valido/invalido;
- sequenza di adozione v1→v2 e readback, senza ancora toccare il motore SMB.

Test minimi:

- round-trip di tutti i piani validi; rifiuto magic/versione/bit/campi non canonicali;
- ogni frequenza: prima esecuzione, stesso giorno, giorno dopo, salto di più giorni, recupero tardivo, cambio frequenza, anno bisestile e cambio anno;
- ultimo successo assente, oggi uguale, passato, futuro; piano disattivato;
- NVS: assente, valido, invalido, errori di set/commit/readback/lettura, valori estremi;
- adozione: successo; fallimento alla neutralizzazione v1 (v2 non scritto); fallimento alla scrittura v2 (v1 resta disabilitata); riavvio dopo ogni punto; simulazione firmware vecchio che legge solo v1.

Gate: test nativi P1 verdi in CI. Vecchi test `c3_backup_*` invariati e verdi.

### P2 — Transazione SMB e adapter

File:

- `c3_backup_transaction.hpp` con backend astratto e regole pure;
- adapter libsmb2 dedicato (`c3_backup_smb.*`), riuso funzioni di confronto o estrazione da `field_smb.inc` senza regressione legacy;
- test nativi della transazione con backend simulato e fault injection;
- eventuale spike su share di prova per rename senza sostituzione, semantica `O_EXCL`, fsync, rename con destinazione esistente, lock di Windows/antivirus, latenza.

Ordine interno:

1. spike libsmb2/server: conferma che `rename_no_replace` si comporta come atteso e non sovrascrive; verifica delle operazioni su file aperti/condivisi; nessuna assunzione dalla sola compilazione;
2. adapter grezzi: upload, verifica, promozione, recupero `.smartusb-part` parziale;
3. adapter cumulativo: tutti gli stati della tabella §4.5.2;
4. budget, gestione errori e reset delle risorse per ogni percorso;
5. integrazione opzionale solo dopo test host verdi.

Test minimi con fault injection dopo ogni chiamata del backend:

- primo upload grezzo; interruzione prima/durante/dopo scrittura, fsync, verifica, rename;
- grezzo già identico, grezzo differente, finale che compare in gara durante la promozione;
- cumulativo primo upload, aggiornamento con vecchio presente, interruzione a ogni punto dei sei passi;
- riavvio su ciascuno stato parziale e verifica di convergenza idempotente;
- `N` completo riusato; `N` parziale ricreato; `O` unica copia integra mai cancellata;
- errore di `unlink(O)` → finale nuovo corretto e pulizia residua ritentata;
- errore di promozione → ripristino del vecchio o stato recupero con vecchio conservato;
- nomi inattesi/terzi mai cancellati; dimensione oltre limite; file locale illeso;
- nessun overwrite implicito: un fake server che rifiuta rename con destinazione esistente deve funzionare correttamente.

Gate: suite transazione verde; spike documentato su share di test autorizzata. Nessuna credenziale reale nei log/commit.

### P3 — Integrazione firmware e rimozione dei vincoli incompatibili

File/aree:

- `main/CMakeLists.txt`, `firmware/CMakeLists.txt`, workflow: nuova opzione di build per il backup SMB produttivo, mantenendo separato il flag legacy di collaudo;
- `c3_http_setup.inc`: chiamata tick nuovo motore quando v2 attivo, init nella fase C3 esistente;
- `c3_backup.inc` o nuovo modulo di servizio: enumerate mesi, finestra, backoff, esito, persistenza ultimo successo;
- `c3_field_routes.inc` e `device.js`: guardie di chiusura legate al watermark solo per legacy;
- `c3_operator_status`/status pubblico: campi v2 non segreti;
- `c3_technical_local_check`: verificare che un piano backup invalido sospenda solo il backup e non blocchi funzioni nucleo non correlate, salvo diversa decisione esplicita;
- nessuna modifica a `field_archive.hpp` salvo eventuale astrazione minima necessaria a riusare i predicate di sicurezza, con regressioni complete.

Gate:

- build native e firmware C3 integrato con SMB verdi;
- simboli libsmb2 presenti nella variante abilitata, build senza opzione SMB ancora compilabile senza riferimenti;
- test di chiusura locale nello stesso mese dopo un backup v2 riuscito, sia lato server sia UI;
- build v1 legacy ancora funzionante e test legacy verdi;
- dimensione immagine, heap/stack static analysis e review del consumo RAM.

### P4 — API amministrative e pannello utente

File/aree:

- nuova logica route in modulo backup e `c3_access_policy.hpp`;
- `report-manager/field/device.js`;
- `docs/mockups/smart-usb-manager-aligned.html` e bundle generato;
- test `report-manager/tests/browser.mjs`, test statici Python e, se necessario, fixture.

Attività:

- GET/POST impostazioni v2 con validazione stretta e risposte senza segreti;
- endpoint destinazione produttivo e manuale;
- UI con frequenza contestuale, salvataggio, stato, assenza dei controlli legacy in v2;
- compatibilità di presentazione con v1 legacy;
- gestione errori: configurazione non valida, pianificazione non confermata, destinazione assente, attesa orologio/rete/finestra, copia in corso, successo, nessuna modifica, conflitto, errore.

Gate: test browser standard e field verdi, test statici UI aggiornati, mockup allineato identico alla preview generata, build report offline verde. Verificare con browser reale almeno il percorso principale e mobile del pannello.

### P5 — Verifica integrata, documentazione e collaudo fisico

1. Eseguire CI completa su branch funzionale: `native-tests`, `browser-core`, build C3 integrato/SMB e controlli artefatti previsti.
2. Preparare un candidato di collaudo con modalità di isolamento ancora appropriate; nessuna credenziale compilata nel BIN e nessun uso di dati insostituibili.
3. Su rete e share autorizzate, SD sacrificabile con CSV sintetici, eseguire matrice fisica:
   - primo backup manuale del mese in corso con grezzi e cumulativo;
   - ripetizione senza modifiche;
   - nuova archiviazione locale nello stesso mese e nuovo backup: un solo cumulativo ufficiale sul remoto;
   - verifica indipendente dal PC dei file finali e assenza di cartelle storico;
   - interruzione di rete/alimentazione durante upload cumulativo e ripresa;
   - conflitto su grezzo modificato fuori dal dongle;
   - frequenza giornaliera osservata su giorni reali o condizione di data controllata approvata; settimanale/mensile almeno su policy host e, se possibile, sul dispositivo senza attendere settimane;
   - assenza NTP/rete, ownership USB_HOST, busy, OTA/maintenance: attesa senza accesso FAT concorrente né interruzione acquisizione;
   - misure tempo, heap/stack, temperatura/energia se disponibili e watchdog.
4. Aggiornare HANDOFF e documento di evidenza con commit, build, dati sintetici usati, esiti e limiti. Nessun PASS per soli test host/CI.

Gate finale: tutti i criteri di accettazione SPEC10 §9 hanno evidenza; eventuali deroghe sono esplicite e approvate. Merge/release solo con decisione separata dell'operatore.

## 7. Matrice dei test trasversali

| Livello | Strumento previsto | Copre |
| --- | --- | --- |
| Policy pura C++ | compilazione nativa `-Wall -Wextra -Werror -pedantic`, sanitizer UBSan come `run.sh` | codec piano, calendario, scadenze, casi limite |
| Store NVS | `tests/c3_nvs_mock` esteso se serve | commit/readback, corruzione, v1/v2, rollback, guasti |
| Transazione | backend simulato + fault injection dopo ogni operazione | upload, verifica, rinomine, cancellazioni, recupero, conflitti |
| Integrazione firmware | build ESP-IDF C3 e test statici/contratto | simboli, guardie, status, access policy, compilazione condizionale |
| Browser/DOM | `report-manager/tests/browser.mjs`, `tests/run.mjs`, script Python | frequenza, salvataggi, stati, assenza guardie legacy, mockup |
| Share reale | account e share di test autorizzati, PC di verifica indipendente | protocollo SMB reale, lock, rename, tempi, interruzioni |
| Dispositivo | SD sacrificabile, dati sintetici, procedura approvata | RAM/stack, watchdog, frequenze, sicurezza storage, alimentazione |

Ogni difetto trovato in una fase aggiunge un test di regressione al livello più basso che lo può riprodurre.

## 8. Rischi e mitigazioni

| Rischio | Impatto | Mitigazione |
| --- | --- | --- |
| libreria/server non supportano il rename sostitutivo nella forma sperata | sostituzione cumulativo non affidabile | La transazione usa solo rename senza sostituzione e stati `.new/.old`; verifica sulla share reale prima di integrare. |
| Crash tra rinomina vecchio e nuovo | cumulativo temporaneamente assente | Vecchio conservato in `O`; al riavvio nuova promozione o ripristino di `O`; mai cancellare l'unica copia. |
| Timeout troppo corto su file grandi o rete lenta | upload mai completati | Misura reale, budget adeguato, restart sicuro del singolo file, nessun impatto sul finale precedente. |
| Temp parziale di un tentativo precedente | blocco definitivo come nel codice attuale | Stato di servizio riconosciuto e ricreato se parziale; test dedicati. |
| Upload del cumulativo senza grezzi aggiornati | backup incoerente | Prima tutti i grezzi, poi il cumulativo; conflitto su un originale blocca la dichiarazione di successo. |
| Migrazione v1/v2 interrotta | upload legacy inattesi o backup spento | Neutralizzare v1 prima, leggere/verificare, v2 prevale; test di ogni punto di guasto; fail-closed. |
| Guardia watermark usata ancora in v2 | nuove chiusure dello stesso mese rifiutate | Rimuovere solo il controllo condizionatamente a v2 valido; test server/UI di chiusura ripetuta nello stesso mese. |
| Crescita codice/RAM con legacy+nuovo | superamento limiti immagine o heap | Moduli separati, buffer fissi, misurazione significativa; ritiro legacy solo dopo gate, non durante il primo incremento. |
| Aspettativa utente di cumulativo aggiornato ogni giorno | percezione di backup fermo | UI e documentazione dichiarano che il cumulativo cambia con l'archiviazione locale; eventuale calcolo automatico è un progetto separato. |
| Credenziali o dati reali esposti | rischio sicurezza/privacy | Nessun segreto in repo/log; share e CSV solo di test; wipe buffer; SMB3 firmato/cifrato obbligatorio. |
| Regressioni su flusso ordinario e OTA | impatto operativo | Non toccare OTA/firma/storage; suite completa, test statici legacy, collaudo separato. |

## 9. Ordine dei commit e criteri di "finito"

Sequenza indicativa di commit/PR sul branch funzionale futuro:

1. `test(backup): define SPEC10 schedule policy vectors` — header policy e test.
2. `feat(backup): persist v2 plan with rollback-safe adoption` — store NVS e test.
3. `test(backup): model single-cumulative SMB transaction and recovery` — transazione/fault injection.
4. `feat(backup): add direct SMB adapter for staged publication` — adapter e build option.
5. `feat(backup): schedule simplified SMB backup in C3 service` — integrazione, guardie, stato.
6. `feat(backup): expose v2 settings and manual run` — API.
7. `feat(ui): simplify SMB backup settings and frequency` — device.js, mockup, test.
8. `docs: record SPEC10 validation evidence` — HANDOFF/evidenze dopo collaudo.

Il primo incremento è considerato finito solo quando:

- tutti i test nativi nuovi e le regressioni esistenti passano in CI;
- build C3 integrata con SMB e build senza SMB compilano; dimensione e simboli sono verificati;
- test browser/DOM e mockup allineato passano;
- la matrice fisica concordata è eseguita e registrata senza trasformare CI o prove parziali in PASS fisico;
- nessun segreto, configurazione reale o dato di laboratorio è nel repository;
- è chiaro che il cumulativo è l'ultimo prodotto dall'archiviazione locale e il backup non lo genera.

## 10. Fuori piano

- calcolo automatico giornaliero del cumulativo nel firmware o agente PC;
- lettura/snapshot di `/sd/logger` durante l'acquisizione;
- storico/versionamento remoto dei cumulativi;
- backup multimodale o aggiornamento dell'agente Windows;
- retention/rotazione remota dei grezzi;
- modifiche a OTA, integrità firmware, partizioni, formattazione o cancellazione dati locali;
- esecuzione di flash, upload o modifiche su share reali nell'ambito di questo documento.
