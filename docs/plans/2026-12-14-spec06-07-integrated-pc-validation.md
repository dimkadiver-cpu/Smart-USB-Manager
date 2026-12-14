# SPEC 06/07 — Collaudo integrato PC_TEST_ONLY (14/12/2026)

Candidato software A: `fb092eb9192fc183573a8d2a79ee9b37e7fe735f`. Branch feature/github-release-ota. Stato: preparazione collaudo; non autorizzato per TL2310 produttivo o release. Non usare dati reali. Riferimenti: [SPEC 07 piano](2026-12-14-spec07-storage-operator-recovery-implementation.md), [SPEC 06 piano](2026-12-14-spec06-ota-functional-trial-implementation.md), [migrazione PC](../C3-PC-TEST-MIGRATION.md).

## 1. Esito review compatibilità e percorso minimo

Sorgente release pubblicata `2cbc9798160bf0daab7b9fff06c2eaa71180b06e` (non prova versione fisicamente installata): c3_field_routes.inc:254,320,341 e main.cpp:116,123,142 scrivono record CID; field_archive.hpp:547–588 usa C3CLEAN1 senza nuova prova locale; ota_boot.cpp:126 cancella expected_v1 senza interpretare ota_trial_v1. Il candidato usa ricevute locali, recovery CID-indipendente e record trial. Il vecchio firmware non soddisfa il contratto target per rollback dopo scritture. Non aggiungerlo all'elenco compatibilità. L'asset release ha SHA-256 pubblicato 06f2b8d03b219d88de0a4576d65ee837c98317b0ed74149b967d2e645186c45b, 1511424 B; il tag non corrisponde al commit codice dichiarato in handoff. Non dedurre da questo quale binario sia installato.

A è già il codice target SPEC 06/07: non occorre sviluppare una seconda architettura ponte. Primo passaggio legacy→A su PC/scheda sacrificabile: rollback nativo durante PENDING_VERIFY; dopo VALID, prova ristretta in HOLD e accettazione eccezionale esplicita solo per rendere A baseline di collaudo. Nessuna promessa di ritorno al vecchio firmware dopo scritture. Per prova completa A→B, B deve includere esatto digest e lunghezza di A già firmato, tramite un commit dedicato di collaudo nel registro `c3_ota_trial_compat.hpp`. Solo PC_TEST_ONLY, non release; il test deve riferirsi alla coppia binaria reale e non a versioni nominali o chiavi CI. Non inserire un predecessore presunto e non modificare l'elenco via HTTP. B non è ancora costruibile come coppia attestata: manca il manifest verificato di A. Dopo i test, review esplicita per eventuale promozione della stessa coppia e delle stesse immagini; se un binario viene ricostruito, il digest cambia potenzialmente e la prova esatta va rivalutata. Nessun aggiornamento arbitrario della release esistente.

Riferimento SDK: [ESP-IDF v5.5.4 ESP32-S3 OTA](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/api-reference/system/ota.html): selezione NEW, primo boot PENDING_VERIFY, mark VALID, rollback nativo per mancata conferma; la selezione del precedente post-VALID è un nuovo boot con verifica tecnica. NVS/FAT/SMB non vengono ripristinati dal bootloader. La review sorgente non prova tempi o atomicità fisici.

## 2. Preparazione A

- Gate CI: verificare tutti i job firmware e browser del commit `fb092eb9192fc183573a8d2a79ee9b37e7fe735f`, non quelli del solo commit precedente. Se uno fallisce, stop e correggere prima di firmare.
- Acquisire `/api/status` e, da Impostazioni Firmware autenticato STA, `/api/admin/firmware` della chiavetta prima di qualunque modifica. Copiare indipendentemente tutti i CSV, archivio e SD di prova; hash prima; annotare stato e versione, slot, percorso e cronologia SMB. Usare SD FAT32 sacrificabile, marker PC già previsto e safe eject Windows; non usare il TL2310. Se lavoro pendente o stato ambiguo, non aggiornare.
- Da checkout locale aggiornato e terminale ESP-IDF 5.5.4, usare il tool già esistente (nessuna chiave nel repo, nessun invio delle chiavi):

```powershell
python firmware/tools/build_c3_package.py --commit fb092eb9192fc183573a8d2a79ee9b37e7fe735f --signing-key "<PEM_PRIVATA_ESISTENTE>" --public-key "<PEM_PUBBLICA_ESISTENTE>" --work-dir "<NUOVA_CARTELLA_PRIVATA_SENZA_SPAZI>"
```

  Sostituire i segnaposto localmente. Il tool verifica pacchetto, versione e dipendenze; per OTA usare solo il BIN applicativo indicato dal manifest, non bootloader, tabella o otadata iniziale. Conservare manifest.json e hash, condividere solo dati non segreti (versione, offset app, bytes, SHA-256). Il build con chiave reale non è stato eseguito dall'agente.

## 3. Primo collaudo A

| ID | Azione | Evidenza positiva richiesta |
|---|---|---|
| A1 | Aggiornamento manuale da firmware legacy in consultazione PC sicura | Immagine verificata, reboot esplicito, slot attivo cambiato; HOLD mantenuto |
| A2 | Nessun login durante primo boot; attendere esito locale e leggere da web | VALID tecnico, READY/HOLD, TRIAL_RESTRICTED, can_restore=false, can_begin=false, can_release=false; precedente e candidato esatti nel record |
| A3 | Riavviare dopo verifica tecnica, prima di accettare | Stessa coppia, prova ristretta persistente, nessuna nuova scrittura SD o nuovo OTA; niente countdown funzionale |
| A4 | Solo su PC sacrificabile: accettazione esplicita senza rollback, poi rilascio separato | ACCEPTED, USB solo dopo rilascio; nessuna modifica automatica del file originale |
| A5 | Consultazione/ritorno senza login, refresh in entrambi stati, due browser | Stato coerente, nessuna ripetizione POST; nessuna scrittura simultanea USB/FAT |
| A6 | Chiusura report, ripetizione controllata dello stesso job, nuova misura, SD FAT32 sostituita a freddo | Originali e cumulativo verificati, nessun doppio append; CID non necessario; contenuti esistenti preservati |
| A7 | Timer impostato a 5 min, attività significativa, perdita rete e ritorno | Rinnovo corretto, scadenza firmware senza archiviazione implicita, recupero bozza solo con sorgenti identiche |
| A8 | Boot offline, SD assente/nuova, guardia interrotta e conflitto dati | Ripresa solo da evidenza positiva; errori motivati, nessuna formattazione o rilascio cieco |
| A9 | SMB configurato di prova/offline; data e watermark | Nessun overwrite di destinazioni già pubblicate; acquisizione indipendente dall'assenza SMB |
| A10 | Acquisire manifest reale A e readback /api/admin/firmware | Versione e digest coerenti, pacchetto conservato, base per preparare B |

A4 rinuncia al rollback applicativo verso legacy, non è autorizzazione generale per dati reali. Se non si accetta questa limitazione, fermarsi in HOLD; non aggirare il gate.

## 4. Prova A/B successiva — da preparare dopo A10

B con medesimo protocollo di archiviazione/guardie e supporto trial/restore, registro predecessore esatto di A. Revisione commit e manifest prima del test. Nessun entry basato sul solo nome versione. Verificare anche sul ritorno che A interpreti RESTORE_REQUESTED, riconcili RESTORED prima di cancellare expected_v1 e non prometta compatibilità con il proprio predecessore legacy.

| ID | Azione | Evidenza positiva richiesta |
|---|---|---|
| B1 | A→B, convalida automatica e rilascio per prova | TRIAL, can_accept, blocco upload anche da richieste dirette; nessuna scadenza dopo 120 s e riavvio |
| B2 | Eseguire archiviazione su B e nuova misura, modifiche draft, backup di prova | Hash CSV, ricevute, NVS/guardia e watermark verificati; nessuna perdita/duplicazione |
| B3 | Safe eject/consultazione PC, ripristino esplicito B→A | HOLD prima di selezione, nuovo self-test A, RESTORED, slot/hash A; nessun ripristino distruttivo di NVS/SD |
| B4 | Su A consultare archivio scritto da B, nuova chiusura e confronto SMB | A gestisce stesso schema; nessuna duplicazione, nessun overwrite remoto |
| B5 | A→B di nuovo, prova, accettazione | ACCEPTED e solo allora nuova OTA ammessa; nuovo slot corretto |
| B6 | Iniezione guasto/reset prima/dopo PREPARED, expected_v1, selezione, VALID, ACK, restore e commit decisione | Risultato coerente con slot reali; automatico solo se prova positiva; HOLD altrimenti; nessun overwrite slot protetto |
| B7 | Interruzione elettrica durante archiviazione (PREPARING, READY, publish, DONE/receipt/cleanup) e nuova interruzione durante recovery | Confronto indipendente hash, nessuna perdita/duplicazione, niente rilascio se stato ambiguo |
| B8 | Verifica HTTPS GitHub su dispositivo (solo check diagnostico prima di qualunque download) | Causa esplicita da github_check; non bypassare TLS, nessuna release necessaria al collaudo manuale |

Per B6/B7 ripetizioni controllate su hardware e scheda sacrificabili, osservare serial log o instrumentazione di prova per individuare il cut; non dichiarare tutti i cut coperti da un singolo reset casuale. Raccolta minima: ID, versione e slot prima/dopo, stato web JSON, hash, durata, risultato PASS/FAIL/NOT-RUN e osservazione. Conservare i log fuori repo se contengono dati reali o credenziali.

## 5. Gate conclusivo

Tutti A/B fisici sono NOT-RUN. Prova su TL2310 e replica unità indipendente solo dopo approvazione dei risultati PC, verifiche cache/flush/rilascio/re-enumerazione, CSV reali, risorse e compatibilità A/B. Nessuna firma reale, installazione, release o merge effettuati dall'agente.


Aggiornamento dopo prova fisica A: sostituita la strategia di collaudo precedente. Vedi ultima sezione [HANDOFF](../HANDOFF.md) e commit 1571bd6/4aa7893/38f2795. B corregge limite geometria e permette TRIAL_PC_ONLY pre-accettazione sul predecessore esatto A; nessun rollback applicativo verso A, dato difetto SD grande. Prova bidirezionale successiva B→C→B solo dopo collaudo e manifest B. Verifica fisica e CI ultimo commit ancora aperte. Non formattare SD 123 GB.
