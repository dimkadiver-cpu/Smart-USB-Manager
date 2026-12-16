# SPEC 02 — Report Manager

- Data: 2026-12-07
- Versione: 0.7-design (15/12/2026, conferma mapping operatore misura)
- Stato: requisiti funzionali concordati; formato osservato su un CSV reale, NTU fissa; schema cumulativo v1 e operatore unico concordati; contratto chiusura, casi non osservati e collaudo hardware ancora aperti
- Infrastruttura: [SPEC 01 v1.7](01-smart-usb-manager.md)
- Unico prodotto, unica interfaccia e [piano coordinato](../plans/2026-12-02-smart-usb-manager-implementation.md).

## Incremento 13/12/2026 — configurazione analitica c3 facoltativa

Decisione utente: nessun blocco dell'elaborazione o dell'output valido per assenza di parametri analitici. Nessuna soglia/target inventati. In c3 configurazione condivisa per dispositivo caricata automaticamente da operatore locale (sola lettura non segreta) all'apertura e nuova lettura CSV, e all'apertura Impostazioni. Scrittura solo admin con revisione NVS, rilettura e applicazione automatica dopo successo; un solo pulsante Salva configurazione nelle categorie Strumento, Personalizzazione e Report Manager. Modifiche non salvate non alterano parametri applicati; conflitto richiede riapertura, nessun overwrite automatico. Configurazione assente: ordine originale, precisione numerica originale senza arrotondamento, niente QC se ID assente, QC10 senza target prima misura valida, min/max indipendenti solo se presenti, LOQ/soglia elevata solo se abilitate e valorizzate. Avvisi non bloccanti in italiano per ID QC assente o altri parametri non configurati; dal 16/12/2026 nessun avviso di criteri parziali QC quando l'ID è definito: target e limiti facoltativi mancanti sono configurazione ammessa. Parametri espliciti non validi rifiutati al salvataggio, lettura non verificata distinta dall'assenza (ultima configurazione confermata disponibile, nessuna soglia inventata). Non alterare i grezzi. Mantenere anomalie strutturali, duplicati cross-file/giorno non confermati, log non riconosciuti, operatore/data obbligatori per chiusura e interlock USB/OTA. Standalone e profili precedenti conservano contratto storico. Data e operatore rimangono temporanei. Dal 16/12/2026 logo C3 persistente come blob JPEG indipendente dal report JSON in NVS (max 8 KiB, max 256 px, ridimensionamento/compressione nel browser, anteprima e salvataggio/rimozione admin con revisione e rilettura; lettura operatore automatica, senza microSD). Nessuna nuova partizione, nessuna cancellazione di altre configurazioni. In caso di spazio insufficiente rifiutare prima di scrivere e conservare il logo precedente; nessuna promessa sulla capacità effettiva senza prova hardware. Il selettore ordine della vista resta immediato. Test mancanti/partial, persistenza/nuovo accesso, revisione e regressioni core.

## 1. Obiettivo e perimetro

Consultare e preparare i risultati di torbidità per il trasferimento nel gestionale, stampa/PDF e cumulativo mensile. Elaborazione in JavaScript nel browser; il firmware conserva i file, coordina la USB, la chiusura e il backup. Nessun software PC, collegamento diretto al gestionale, database, audit delle modifiche, motore universale, calcoli statistici, gestione diluizioni o profili complessi.

Il Report Manager VBA è un riferimento concettuale, non un requisito di replica. Il [mockup HTML aggiornato](../mockups/smart-usb-manager.html) mostra le funzionalità con dati sintetici e simulazione locale; non dimostra l'implementazione produttiva.

## 2. Importazione e identificativi

Accesso durante consultazione ai CSV disponibili: singolo file o insieme. Il browser interpreta il formato Hach reale. **ID campione del report = campo `Commento:` del TL2310 (barcode)**, come confermato dall'utente. Il campo Hach `ID campione:` non è l'ID del campione analitico del report.

### 2.1 Formato osservato (CSV TL2310 reale del 02/12/2026, esaminato il 07/12/2026)

File ricevuto direttamente dall'utente, analizzato localmente; il CSV originale, seriale, identificativi e sigle reali non sono inseriti nel repository. Questo è il formato di un esemplare, non una garanzia per ogni versione firmware/lingua dello strumento.

- UTF-8 con BOM, delimitatore virgola, decimale punto, CRLF; usare un parser CSV che rispetti quoting ed escaping, senza split ingenuo sulle virgole.
- Quattro righe iniziali di metadati: modello TL2310, `Numero di serie`, `Location:`, `Versione strumento:`. Intestazione sulla quinta riga; 33 colonne nominate e una colonna finale senza nome, vuota nell'esemplare. Tutti i 31 record hanno 34 campi. Associare posizioni e intestazioni al formato validato; non usare un dizionario indicizzato soltanto per nome perché `Unità` compare tre volte.
- Timestamp osservato `YYYY/MM/DD HH:mm:ss`, senza offset esplicito; non inventare fuso o timestamp. Precisione numerica variabile, da preservare prima della formattazione.

| Posizione (base 1) | Intestazione reale | Significato per il Report Manager |
|---:|---|---|
| 1 | Data: | Data/ora misura |
| 2 | Log: | Tipo record; nell'esemplare solo Reading Log |
| 3 | Risultato | Valore numerico originale |
| 4 | Unità | Unità del risultato, controllo NTU |
| 10 | Errore | Campo errore strumentale; vuoto nell'esemplare |
| 11 | ID operatore: | Sigla dell'operatore della misura, fonte esclusiva confermata dall'utente il 15/12/2026; vuoto nell'esemplare del 02/12 |
| 12 | ID campione: | Campo Hach originale; non utilizzato per identificare l'operatore né come fallback |
| 22 | Unità | Unità degli standard, non del risultato |
| 23 | Commento: | ID campione/barcode; unico campo correggibile nel grezzo |
| 33 | Unità | Unità degli standard, non del risultato |

Il file contiene 31 record Reading Log, tutti con unità NTU, risultato numerico e campo Errore vuoto; 26 commenti non vuoti (23 ID distinti: 21 ordinari e 2 QC). Cinque commenti vuoti da mostrare separatamente come anomalie. QC osservati `QC_10` (3 record) e `QC_02` (1 record); utilizzare sigle QC configurabili, non dedurre valori di target/limiti. Un ID ordinario ripetuto. Cinque record hanno `ID campione:` valorizzato. Non è presente un campo operatore nei quattro metadati iniziali: non dedurre automaticamente l'operatore report da essi. L'operatore report resta quello selezionato/mostrato nell'intestazione del report (§7); la sigla della singola misura proviene esclusivamente da `ID operatore:` (posizione 11, indice zero-based 10, già letto dal parser come `hachOperatorId`), come confermato dall'utente il 15/12/2026. `ID campione:` (posizione 12, indice 11) non è un fallback; `Commento:` (posizione 23, indice 22) resta l'ID del campione analitico. Il campo operatore vuoto nell'esemplare storico non modifica il requisito.

Prima dell'integrazione reale verificare altri tipi di log, semantica degli errori, varianti di formato/lingua e casi non rappresentati. Intestazione incompatibile o formato non riconosciuto: errore esplicito, non importare campi a posizioni sbagliate.

### 2.2 Unità fissa

**NTU è l'unica unità ammessa nel Report Manager**, confermata il 07/12/2026. Non configurabile, nessuna conversione. Leggere il risultato numerico dal campo `Risultato` e verificare la prima colonna `Unità` (posizione 4), non quelle di calibrazione. Unità diversa da NTU o assente: anomalia strutturale, esclusa per default; non trattare numericamente un dato con unità non verificata come NTU. Non correggere l'unità nel grezzo né rendere valido un dato originale non NTU tramite semplice modifica dell'ID o del risultato. Eventuali nuovi requisiti per sostituzione di misure con unità incompatibile richiedono decisione esplicita, non una conversione implicita.

UI: Torbidità (NTU) o Risultato (NTU); stampa: NTU fissa; cumulativo: colonna `NTU`; copia valori/TSV senza aggiungere l'unità come previsto al §6. Nessun selettore di unità nelle impostazioni. Il firmware non interpreta né converte unità.

Conservare identificativi come stringhe, inclusi zeri iniziali e QC; non generare ID per intervalli mancanti. Mantenere associazione stabile di ogni misura con file e posizione originale; non usare il numero di riga della tabella ordinata come riferimento sorgente. Per vista di più file, definire ordine dei file deterministico e conservare ordine interno; proposta: ordine cronologico verificabile, altrimenti ordine stabile dei nomi. Non inventare timestamp.

Misure non registrate dallo strumento non generano righe. Non è richiesta la creazione manuale di nuovi campioni. Se una misura non stabile non compare nel CSV non serve una gestione speciale; se compare, classificare secondo il formato effettivo.

## 3. Regole di scelta delle misure

Una riga elaborata per ID campione ordinario nel materiale consultato, anche su più giorni/file; per QC una riga per ID e giorno di analisi. Un duplicato non è un errore, nessuna media automatica.

| Tipo | Selezione iniziale |
|---|---|
| Campione ordinario | Prima misura valida disponibile (proposta di default semplice) |
| QC10 | Misura valida con minima distanza assoluta dal target configurato |
| QC02 | Prima misura valida disponibile |

A parità di distanza QC10 scegliere la prima in ordine originale (regola tecnica proposta). Se più misure, l'operatore può sempre scegliere un'altra candidata, con valori originali visibili e riferimento alla misura. Confronti prima di arrotondamento; non scegliere un valore non valido. Se nessuna valida, anomalia. I QC sono identificati tramite sigle configurabili. Decisione 16/12/2026: QC10/QC02 raggruppati soltanto per ID e data verificata; mai selezione automatica tra giornate diverse. Campioni ordinari raggruppati per ID anche tra file/giorni; la candidata selezionata determina valore, data, ora e operatore misura. Nessun blocco per tale raggruppamento. QC con timestamp non verificabile: righe separate e avviso, nessuna data inventata. Nessuna entità sessione applicativa.

## 4. Validità, modifiche e formattazione

- ID assente, risultato assente/non interpretabile, unità non NTU/assente o errore Hach: anomalia strutturale visibile, esclusa per default dai risultati finali; mai sostituita da zero. Nessuna deduzione automatica del valore mancante.
- Valore numerico valido elevato: evidenziazione visiva, non esclusione. Limite configurabile per campioni ordinari. Valore sotto LOQ è valido.
- QC10: target, limite minimo/massimo configurabili; QC02: limite massimo, minimo opzionale. Fuori limite evidenziazione rossa, nessun blocco o esclusione automatica. Mostrare le alternative nei duplicati. Confronto sui valori non arrotondati; proposta: limiti inclusivi, soglia alta superata solo se valore maggiore.
- LOQ configurabile e disattivabile, per campioni ordinari; se valore < LOQ, visualizzare/esportare ad es. <0.10. Non applicarlo ai QC. Confronto prima del rounding. Decimali configurabili, punto decimale; stessa formattazione per UI, copia, stampa e cumulativo.
- Valori effettivi di LOQ, target, limiti, decimali e soglia da confermare in laboratorio; gli esempi non sono criteri metrologici approvati.

L'operatore può correggere/inserire ID in una riga esistente, inserire o modificare NTU, svuotare un valore, scegliere un duplicato ed escludere/includere una riga. Doppio click per editing, non input sempre aperti. Al termine della modifica ricalcolare validità, formattazione e ordinamento; correggere ID può far confluire la riga in un gruppo di duplicati. Non perdere le alternative. I record senza ID non sono raggruppati tra loro. Dal 16/12/2026 menu ⋮ per riga: Elimina con conferma rimuove la riga elaborata e tutte le sue candidate dalla vista/output, senza cancellare record grezzi; Duplica crea una riga elaborata indipendente, inizialmente con ID/NTU della candidata selezionata e riferimento data/operatore originari. Le copie non si raggruppano automaticamente con misurazioni reali; ID e NTU modificabili senza produrre correzioni grezze. Le modifiche restano nella sessione corrente; nuova importazione le azzera. Nessuna colonna tecnica negli output. Una correzione ID riguarda il record sorgente effettivamente modificato; se un gruppo contiene più record, rendere esplicito il record o i record interessati, senza aggiornare in silenzio identificativi non selezionati.

### Persistenza

Alla chiusura, le correzioni esplicite degli ID campione vengono salvate anche nel CSV grezzo archiviato. Tutti gli altri campi e record, inclusi i valori analitici originari, rimangono invariati. Modifiche/inserimenti manuali NTU, svuotamento, scelta duplicati, LOQ, esclusione e ordinamento si applicano solo al risultato elaborato. Non riscrivere il file sorgente a ogni modifica. Niente storico delle correzioni o colonne di tracciabilità delle modifiche. I temporanei tecnici necessari al recupero non sono un audit.

Il contratto con SPEC 01 deve vincolare ogni correzione al file e alla revisione consultata, e garantire che cambi solo il campo ID consentito. Il campo reale autorizzato è esclusivamente `Commento:` (posizione 23 nello schema osservato); `ID campione:`, `ID operatore:` e tutte le altre colonne restano invariati. Prima di attivare la persistenza verificare conservazione di quoting, BOM, codifica, separatore, terminatori e record non modificati; non sostituire arbitrariamente interi file dal browser. Riferimento isolato `raw-corrections.mjs`: confronto integrale dei byte consultati e correnti, identificazione file/record/Commento atteso, sostituzione dei soli intervalli lessicali di Commento, verifica di tutti i campi dopo parsing. Nessuna riserializzazione del CSV intero: in UTF-8 valido i byte esterni agli intervalli corretti restano identici. Nuovo commento con quoting CSV se necessario; mantenere le virgolette preesistenti. Rifiutare revisioni diverse, correzioni duplicate, record estranei, UTF-8 invalido. Il modulo è riferimento di collaudo, non un endpoint o un meccanismo di scrittura firmware. Ritorno senza archiviare/timeout non salva modifiche; avvisare in caso di modifiche non confermate e consentire di rientrare senza perdere i CSV grezzi. Le modifiche restano locali al browser fino alla chiusura; nessuna sincronizzazione tra PC.

## 5. Tabella web e interazione

Scheda Misurazioni, stile del mockup esistente, stato globale USB. Elenco file e accesso singolo/tutti, vista elaborata principale e grezzo separato. Conteggi essenziali di campioni, QC e misure grezze. Selettore operatore report, data, identificazione strumento. Tabella proposta:

| Inclusione | ID campione | Risultato (NTU) | Misure / note |
|---|---|---|---|
| sì | QC10 | 10.03 | 3, scelta manuale disponibile |
| sì | QC02 | 0.21 | 2, scelta manuale disponibile |
| sì | 126101 | <0.10 | |
| sì | 126102 | 1.42 | valore elevato |
| no | (vuoto) | 0.42 | ID assente |
| no | 126104 | (vuoto) | valore assente |

Valori illustrativi. Colonna risultati con testo selezionabile, controlli per scelta duplicati separati dalla copia; evidenziazioni visive accompagnate da note o simboli, non solo colore. Dettagli facoltativi per data/ora, valore grezzo, operatore originale e alternative. Evitare di appesantire la tabella.

Due ordinamenti, default configurabile e scelta immediata nella vista:
- Originale: posizione dei record nel file, gruppi nella posizione della prima occorrenza; anomalie nelle posizioni originali.
- ID crescente: campioni/QC validi in ordinamento naturale per ID (numerici 2 prima di 10), anomalie strutturali in fondo preservando il loro ordine relativo. Valori elevati o sotto LOQ rimangono tra i validi. Dopo correzione rientrano nella sequenza. Non modificare la sequenza del grezzo.

## 6. Copia nel gestionale

Requisito obbligatorio: comportamento essenziale da foglio Excel. Click cella; click+trascinamento; Shift+click per estendere intervallo; click intestazione per selezionare colonna; Ctrl+C copia l'intervallo; doppio click entra in modifica. Durante editing i normali comandi di testo restano disponibili. Non serve un componente spreadsheet completo. Implementare selezione rettangolare in tabella HTML leggera e verificare clipboard su browser aziendale, anche in relazione al secure context.

Copia manuale: rispettare esattamente celle, ordine e vuoti dell'intervallo, senza decorazioni, conteggi, unità o intestazioni automatiche. Una colonna = un valore per riga; più colonne = TSV. Ctrl+C deve funzionare anche su intervalli parziali contenenti QC o celle vuote. Nessuna inclusione/esclusione automatica dentro l'intervallo manuale.

Pulsante Copia risultati: tutti i risultati validi inclusi nel report, in ordine visualizzato; niente intestazione. Pulsante Copia tabella: ID e risultato delle stesse righe, TSV. Per escludere QC usare selezione manuale o inclusione report; non aggiungere flag QC dedicato senza necessità. Selezione per il report e selezione delle celle da copiare indipendenti. Esplicitare che le righe escluse non compaiono nella copia tramite pulsante; verificare l'allineamento nel gestionale. Non generare valori o righe mancanti.

## 7. Operatori e strumenti

Pannello admin comune: mappa sigla → nominativo. Operatore misura desunto esclusivamente da `ID operatore:` secondo §2.1 (`hachOperatorId`), associato al nominativo configurato e legato al record originale selezionato, anche in caso di cambio duplicato. Operatore report è quello indicato nell'intestazione del report, proposto automaticamente solo se univoco e riconosciuto, sempre modificabile, senza cambiare sigla originale. Se più operatori, sigla ignota o mancante, scelta esplicita dell'operatore report; con anagrafica vuota è possibile indicarlo manualmente. Nessun fallback su `ID campione:` o metadati. Solo tale operatore confluisce nel cumulativo; i campi originali rimangono nei grezzi. Nessun account individuale.

**Precisazione approvata il 16/12/2026 — presentazione del nominativo:** nei selettori, nelle tabelle e nei dettagli delle misure/duplicati, nei report/PDF, nella copia/esportazione elaborata e nei nuovi cumulativi mostrare o serializzare esclusivamente il nominativo configurato, senza prefisso o suffisso della sigla (esempio sintetico: `XX — A.Rossi` → `A.Rossi`; `A.Rossi (XX)` → `A.Rossi`). Conservare la sigla come chiave interna del mapping e nell'anagrafica amministrativa; il campo Hach originale `ID operatore:` nei grezzi resta intatto. Per sigla ignota o mancante segnalare l'assenza del nominativo e mantenere la scelta manuale già prevista, senza attribuzioni inventate. Nessuna riscrittura dei cumulativi storici. Il formato del nominativo è quello configurato nell'anagrafica; non imporre una capitalizzazione o abbreviazione universale. Verificare tutti i consumatori, non solo il selettore.

Ogni chiavetta ha configurazione autonoma: sede/laboratorio, nome strumento, marca/modello (es. Hach TL2310), identificativo/cespite, hostname. Sede e identificativo disponibili nel CSV e stampa, nome/modello nel web e stampa. Il percorso SMB è completo, indipendente, impostato da amministratore secondo la struttura aziendale; non derivarlo da sede o cespite. Niente aggregazione tra dongle. Identificativo univoco aziendale e hostname distinti; evitare destinazioni sovrapposte.

## 8. Cumulativo mensile

Dataset di sole righe finali confermate, stesso risultato e ordinamento del report. Anomalie non corrette e righe escluse non sono aggiunte. QC validi inclusi per default. Il file mensile si aggiorna per data di archiviazione, non data misura; nessuna riscrittura o suddivisione dei grezzi per mese di misura. La data effettiva della misura è conservata. Nessuna colonna di audit o origine modifica. I risultati manuali appartengono al dataset finale, non al grezzo NTU.

Schema v1, approvata la semplificazione a un solo operatore il 07/12/2026. File mensile `YYYY-MM.csv` nella struttura SPEC 01 (mantenere `Originali/` separata). Colonne nell'ordine esatto:

```csv
Data misura;Ora;ID campione;NTU;Operatore;Data report;Sede;Cespite
05/12/2026;08:31:00;QC_10;10.03;DN;07/12/2026;ABI;TURB-001
05/12/2026;08:36:00;000001;<0.10;DN;07/12/2026;ABI;TURB-001
```

Dati illustrativi. Operatore = valore indicato nell'intestazione del report, comune alle righe della stessa chiusura, non la sigla Hach della singola misura. Data report = data riportata nell'intestazione (non determina il mese di archiviazione). Sede e Cespite dalla configurazione del dispositivo. Identificativi stringa, zeri iniziali preservati. Data misura `DD/MM/YYYY`, Ora `HH:mm:ss`: riferimento al record originale selezionato, anche quando il risultato elaborato è corretto manualmente; non attribuire una nuova ora di misura. Se timestamp originale non interpretabile, entrambi i campi vuoti (scelta tecnica conservativa del serializzatore di collaudo, da confermare prima dell'integrazione reale). I dati originali restano consultabili nei grezzi.

UTF-8, separatore punto e virgola, decimale punto, CRLF, intestazione unica. Quoting CSV per separatore, virgolette e ritorni a capo, raddoppiare le virgolette interne. Niente BOM (scelta tecnica per semplificare l'accodamento; da verificare su Excel/gestionale aziendale). Nessuna colonna audit, unità separata o operatore misura. Nessun ricalcolo né riordino firmware. Il browser può preparare un CSV di una singola chiusura in isolamento; il vero accodamento recuperabile, selezione vuota esplicita, limiti payload e revisione input rimangono nel contratto firmware SPEC 01. Il file mensile non è ricostruibile dai grezzi e non va deduplicato tra chiusure distinte.

### 8.1 Consultazione e ricerca nell'Archivio

In consultazione, aprire sia i CSV originali sia il cumulativo elaborato direttamente nel browser, in sola lettura, oltre al download. Una sola anteprima per volta, richiudibile. I valori del cumulativo vanno mostrati come salvati (incluse stringhe LOQ e precisione storica), senza applicare le impostazioni analitiche attuali; per gli originali mostrare i record senza ricalcoli o trasformazioni. Nessun editing, rigenerazione o ristampa storica in questo intervento.

Ricerca per ID campione completo (proposta: confronto case-insensitive, spazi esterni ignorati, zeri iniziali preservati), limitabile a un mese di archiviazione locale oppure a tutti i mesi locali. Utilizzare esclusivamente i cumulativi elaborati; riportare tutte le occorrenze senza deduplicare, con data/ora misura, ID, valore salvato, operatore report (colonna Operatore) e mese di archiviazione, accesso al cumulativo di provenienza. Non inferire mese da data misura. Nessun database, indice persistente, ricerca SMB o ripristino automatico. Dichiarare che i mesi solo rete sono esclusi; nessun risultato non equivale ad assenza nei grezzi o sul server.

Produzione: leggere i CSV in modo sequenziale, un file alla volta, parser CSV nel browser, evitare caricamento contemporaneo di tutti i mesi; limitare buffer e paginare i risultati se necessario, mostrare errori e ricerca incompleta senza presentarla come esito esaustivo. La scansione e l'anteprima rispettano ownership, serializzazione I/O, timeout/annullamento e ritorno in acquisizione della SPEC 01. Non conservare copie operative dello storico nel browser dopo il ritorno. Il mockup lavora su dati sintetici già in memoria, non dimostra prestazioni o I/O reali. Collaudo indipendente: tab Archivio con selezione cartella Backup dal PC (struttura SPEC 01), apertura e download in sola lettura, filtro mese e ricerca esatta ID nei cumulativi v1. Lettura sequenziale di un file per volta, limite provvisorio 8 MiB/file, anteprima 100 righe per pagina, ricerca mostra fino a 500 occorrenze e conteggio totale; segnalare errori e annullamento. Nessun accesso al dongle/SMB, nessun indice o persistenza. Limiti da validare sul dispositivo; le prestazioni del browser PC non equivalgono a collaudo hardware.

## 9. Stampa/PDF

Layout approvato dall'utente il 07/12/2026 (nessun modello cartaceo preesistente). A4 verticale, margine sinistro 20 mm per perforazione/archiviazione in cartella, altri margini 10 mm. Il margine sinistro vale per tutta la pagina, senza simulare fori stampati.
- Header a tre blocchi: sinistra logo opzionale (PNG, JPEG, WebP, max 1 MB nella versione di collaudo; proporzioni conservate) con posizione configurabile: sopra nome laboratorio e sede in fascia dedicata alta 12 mm (default collaudo), oppure a fianco delle scritte in riquadro 14×14 mm come nel layout originale. Proporzioni conservate in entrambi i casi; nessuno spazio riservato se logo assente. Posizione configurabile nel pannello admin di produzione, temporanea nel collaudo; centro titolo fisso Torbidità; destra strumento e cespite. Riga successiva: data report e operatore report. Rifinitura dopo il primo PDF dell'utente: header con altezza minima 20 mm, titolo 19 pt, testi laterali 11/12 pt; separazione visiva dalla riga data/operatore (altezza minima 11 mm, testo 11 pt). Lasciare invariata la densità della tabella.
- Una sola tabella compatta N., ID campione, Torbidità (NTU); numeri progressivi, valori centrati, font indicativo 11 pt, altezza minima riga 6 mm. Righe valide incluse nell'ordine corrente, QC inclusi se selezionati. Nessun limite software a 30 risultati (volume tipico); paginazione automatica in caso di eccedenza, intestazione e colonne ripetute, progressivo continuo e numero pagina. Non troncare valori/ID.
- Riepilogo finale: campioni con risultato esclusi QC, conteggio QC inclusi, LOQ se attivo, firma opzionale. Riepilogo a 5 mm dalla tabella, firma a 10 mm dal riepilogo. Numero pagina e dicitura di collaudo (solo in collaudo) al piede di ciascun foglio, indipendentemente dal numero di righe; mantenere margini A4. Nessun controllo operativo, duplicati grezzi o righe escluse.
- Anteprima prima della stampa, window.print e CSS print; PDF mediante sistema operativo, nessun driver o PowerShell sul dongle. La versione di collaudo porta dicitura COLLAUDO; configurazioni temporanee, nessun salvataggio/archiviazione. Verificare effettivi margini, scala 100%, disabilitazione intestazioni/piedipagina del browser, leggibilità e stampa fisica sul browser aziendale. Il titolo è fisso Torbidità; nessuna opzione di disposizione a più colonne.

## 10. Configurazione e chiusura

Unico pannello admin SPEC 01: sigle/nominativi, QC10 ID/target/min/max, QC02 ID/min opzionale/max, LOQ abilitazione/soglia, decimali, soglia evidenziazione campioni abilitazione/valore, ordinamento iniziale, intestazione/logo/firma e identificazione sede/strumento (titolo stampa fisso Torbidità). Valori locali a ciascun dispositivo; configurazione persistente, non per browser. Validare numeri, intervalli e target; nessun default metrologico inventato. Nessuna configurazione di unità: NTU fissa.

Archivia e torna in acquisizione invia dataset elaborato confermato e correzioni ID; SPEC 01 verifica revisione e persiste atomicamente a livello logico con recupero, archivia tutti i grezzi (anche esclusi) e restituisce USB. Copia e stampa non archiviano. Se non ci sono risultati validi, è possibile chiusura con zero risultati esplicitamente confermata; non confondere assenza del payload con zero risultati. Se più file disponibili ma solo alcuni elaborati, rendere evidente che tutti i CSV saranno archiviati, chiedendo conferma per file non elaborati (protezione proposta contro omissioni). Ritorno semplice e automatico non archiviano.

## 11. Verifica e punti aperti

Test minimi: file singolo/multiplo, duplicati campioni e QC, parità target, limiti esatti, LOQ prima di rounding, virgola/punto solo secondo formato reale, BOM/CRLF, metadati, quoting, intestazione inattesa, tre colonne Unità (usare esclusivamente posizione 4), NTU accettata, unità diversa/assente anomala senza conversione, ID con zeri iniziali, record senza ID/valore, valori non validi, record non registrati, correzioni e riordinamento, merge duplicati dopo editing, NTU manuale o svuotato solo nell'elaborato, salvataggio ID nel solo campo autorizzato, grezzi e record esclusi preservati, stale input e reset durante chiusura, copia intervallo e celle vuote, più colonne, selezione indipendente, stampa multipagina, cumulativo/ordine, due strumenti con destinazioni distinte.

Prima integrazione reale: usare fixture sintetiche/anonimizzate che riproducono lo schema osservato; verificare ulteriori CSV, tipi log, errori e varianti formato; verificare il mapping operatore confermato (`ID operatore:`), con fixture di sigla nota, ignota e vuota, anagrafica vuota, operatori multipli e duplicati con sigle diverse, nessun fallback su `ID campione:`, scelta manuale e conservazione dei grezzi, PDF e schema cumulativo; definire comportamento QC/ID ripetuti su più giorni/file, valori effettivi delle soglie, integrazione schema v1, contratto correzioni puntuali, conferma politica timestamp non interpretabili e comportamento senza USB. Layout di stampa V8 approvato dall'utente dopo prova locale; resta da verificare trasferimento Ctrl+C nel gestionale e stampa fisica. Nessuna validazione hardware o software dichiarata in questa specifica.


## Revisione operativa 16/12/2026 — modello MO042CTV rev. 1 (approvata)

- PDF A4 conforme alla struttura del modello fornito: intestazione tabellare a tre celle, sinistra ente (default ARPA Veneto) e logo opzionale esclusivamente nella prima cella; centro titolo TORBIDITÀ NTU e riferimento (Rif. APAT CNR IRSA 5040 Man 29 2003); destra MO042CTV rev. 1, Data emissione: 30.09.2025, Entrata in vigore: 01.10.2025. Tutti i testi configurabili e persistenti, logo esistente conservato, eliminare selettore posizione. Valori documentali modificabili dall'admin; non confondere queste date con data analisi, report o archiviazione. Sotto: laboratorio, strumento, sede, cespite come nel modello; sede modificabile nella singola consultazione senza login, default dal dispositivo. Data report facoltativa nella stampa, data corrente iniziale e modificabile senza admin. Firma opzionale e nominativo operatore solo in fondo dopo ultima misura, soltanto sull'ultima pagina; intestazioni ripetute, numerazione pagine e nessun foglio firma separato quando c'è spazio. Conservare segnalazione collaudo finché non approvato l'uso operativo del modello.
- Colonne PDF DATA, N° LIMS, LETTURA NTU, NOTE. Data effettiva del record selezionato (non data di emissione); stessa data visibile in consultazione. Note libere per riga elaborate, non modifica del CSV grezzo. Campioni/QC come §3; scegliere un'altra candidata trascina insieme i metadati. Estendere Duplica per consentire scelta indipendente di altra candidata originale senza modificare il grezzo; eliminazione/copie conservano semantica approvata. Non aggiungere wizard obbligatorio; modifica intestazione operativa e anteprima direttamente da Misurazioni.
- Cumulativo: eliminare Sede, mantenere data/ora misura, ID, NTU, operatore report, data report e cespite. Decisione tecnica da validare: mantenere data report nel cumulativo anche se nascosta dal PDF; conservare NOTE nel nuovo cumulativo per non perdere informazioni operative; supportare lettura dei vecchi otto campi, nessuna riscrittura automatica o append con header incompatibile, definire esplicitamente transizione per mese già aperto e verificare recovery/SMB/receipt. Questi due dettagli non sono stati scelti esplicitamente dall'utente. Non modificare lo schema sul dispositivo finché il contratto di archivio non è implementato e testato end-to-end.
- Primo incremento: raggruppamenti e data in tabella; impaginazione, persistenza intestazione, note, copia con alternativa e cumulativo restano da realizzare. Nessuna autorizzazione flash per questo lavoro parziale.


### Chiusura revisione operativa 16/12/2026
La copia elaborata conserva le alternative valide disponibili nel gruppo al momento della duplicazione. La scelta di un'altra candidata cambia sorgente, valore e data/ora/operatore della copia senza modificare la riga di origine o il CSV grezzo; eventuale valore manuale della copia viene sostituito dalla nuova scelta. Note e ID della copia restano indipendenti. La conferma di chiusura confronta contenuto effettivo, metadati operativi, inclusioni, note e correzioni, non la sola identità dell'oggetto renderizzato; restano obbligatorie revisione attuale e verifica dei byte originali.
