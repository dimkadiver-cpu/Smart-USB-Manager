# SPEC 05 — Semplificazione operativa e recupero autonomo c3

Versione 0.1 — revisione architetturale, 13/12/2026. Baseline codice `a3c5acbc8776e77c651438e57b1886b1a063c580` (Fix10b). Direzione approvata dall'utente; dettagli qui proposti da revisionare prima di implementare. Nessuna autorizzazione al rilascio TL2310. Questa revisione, una volta approvata, prevale sui soli contratti operativi incompatibili di SPEC 01 §§3–5, SPEC 03 §§6–8 e SPEC 04; SPEC 02 analitica e schema cumulativo invariati. SPEC e piani precedenti rimangono riferimenti storici per il collaudo.

## 1. Problema e cause osservate

- Il flusso ordinario previsto in SPEC 01 era acquisizione automatica, consultazione locale senza account, chiusura unica. SPEC 04 separa operatore e amministratore; il candidato PC attuale introduce qualificazione RAM per CID e marker con primo login a ogni reboot/cambio SD, espulsione PC, ora NTP per chiusura e recupero admin AP con successivo rilascio STA.
- `main.cpp`: avvio RELEASED+CLEAN può già esporre MSC senza login. Invece CONSULTING al reboot fa entrare in HOLD OTA anche senza update; `c3_storage_recover_test` richiede ispezione offline, AP admin, guardia e HOLD; `probe_ota_release` richiede poi STA admin. Stato di consultazione, disponibilità rete e manutenzione OTA sono stati accoppiati oltre il necessario.
- `c3_backup_policy.hpp`: senza mese NTP valido, soltanto admin di test può chiudere con mese manuale. Questa dipendenza non è necessaria alla conservazione dei CSV.
- Collaudo: lettura, elaborazione, salvataggio e ritorno manuale funzionano. Chiusura 409 INVALID_REQUEST con lock LibreOffice estraneo in logger; rimosso, secondo tentativo Failed to fetch, nessun Backup o lavoro temporaneo rilevato dopo ritorno manuale. Fix10b introduce filtro coerente, checkpoint e modali; CI 49141362411 e 49141362464 verdi, ma i JSON successivi non contengono i nuovi campi: non confermato il BIN in esecuzione. Rimozione/reinserimento in consultazione ha prodotto consultation_interrupted=true, HOLD, owner NONE. Operatore riferisce perdita accesso STA e nuovo reinserimento dopo recupero. Non attribuire la seconda anomalia a crash, NTP o memoria senza evidenza.
- Le protezioni introdotte per il collaudo PC non sono tutte requisiti di UX produttiva. Non aggirare i gate Hach per eliminare i dialoghi.

## 2. Contratto operatore

Accensione ordinaria → acquisizione; apertura pagina non cambia proprietà; Consulta misure → consultazione; elaborazione → Archivia e torna in acquisizione → acquisizione. Ritorno senza archiviare conserva tutti i CSV. Nessuna password admin per il flusso, nessun account/lease personale, nessun accesso AP obbligatorio per chiusura o normale ripristino. Conferme integrate già introdotte Fix10b, mantenere una conferma significativa per il passaggio host e per l'archiviazione (mostrare numero CSV, risultati, correzioni, destinazione). Nessun dialogo duplicato o messaggio di successo non verificato.

Impostazioni persistenti, credenziali, rete, configurazione backup, diagnostica sensibile, aggiornamento firmato e reset admin restano protetti. Controlli server same-origin/local LAN, token monouso, revisione, owner, busy e verifica sorgenti invariati. Nessun accesso WAN. LAN autorizzata non equivale ad autenticazione individuale; rischio accesso condiviso accettato secondo SPEC 04. Non indebolire limiti di richiesta o validazione input.

## 3. Separare i tre domini

| Dominio | Stati concettuali | Regola |
|---|---|---|
| Memoria | STARTUP, ACQUISITION, CONSULTATION, ARCHIVING, RECOVERING, BLOCKED | Owner NONE/USB_HOST/FIRMWARE unico e indipendente da rete |
| Rete | SETUP, CONNECTING, ONLINE, OFFLINE, AP recovery | Nessun reset di USB o archivio per perdita rete |
| Manutenzione | IDLE, HOLD_OTA, VERIFYING, ROLLBACK/ERROR | Solo manutenzione vera o incertezza OTA blocca rilascio indipendentemente da SD |

Riusare il coordinatore e i record NVS versionati; non creare tre servizi o un database. Distinguere la motivazione durevole di HOLD (bootstrap/OTA/guardia storage/ignota) in modo non ambiguo. Se la vecchia combinazione HOLD+CONSULTING non consente di provare l'origine, trattarla come ambigua, recupero guidato una tantum; mai trasformare ogni HOLD in RELEASED. Aggiornamento record atomico per quanto consentito da NVS, verifica readback, rollback legacy fail-closed. Definire matrice di transizioni e cut point prima del codice. Nessun reset NVS, modifica eFuse o formattazione.

### Avvio e ripristino

- Avvio normale, unità già inizializzata, immagine READY, nessuna manutenzione, guardia CLEAN: avvio USB indipendentemente da STA/NTP/SMB/admin.
- Prima installazione/provisioning: mantenere bootstrap e autorizzazione PC una tantum; dopo i gate di produzione definire commissioning che autorizza l'unità specifica. Non confondere prima installazione con reboot.
- CONSULTING dopo perdita alimentazione: MSC resta disattivata; montare FAT soltanto con host escluso, verificare identità SD prevista e marker di collaudo, struttura e stato lavoro. Nessun lavoro e filesystem coerente verificabile: chiudere/unmount, guardia CLEAN verificata, riprendere acquisizione se non c'è HOLD OTA. Nessuna cancellazione dei CSV.
- Lavoro READY: ripetere esclusivamente payload, mese, manifest e sorgenti persistiti; verificare copie e cumulativo, no doppio append; cleanup e rilascio solo dopo esito durevole. Lavoro DONE/cleanup interrotto: riconciliare e verificare esito.
- Staging non READY: per ora mantenere BLOCKED salvo prova positiva che nessuna pubblicazione/rimozione è avvenuta e che tutti gli originali restano integri; eventuale rollback automatico deve essere progettato e provato separatamente. Marker malformato, SD diversa, filesystem incoerente, collisione, errore I/O, guardia/OTA ambigua: non esporre USB, conservare dati, indicare motivo e singolo percorso guidato. Nessuna promessa di recupero universale.
- Diagnostica operativa leggibile in pagina/LCD: versione effettiva, motivazione blocco, fase/esito recovery, azione successiva. Niente segreti. Non richiedere cambio AP→STA per un recupero automatico riuscito.

### Qualificazione PC vs uso strumento

C3-PC-TEST e FieldTest restano esclusivamente prove sacrificabili. Proposta PC: prima autorizzazione admin della scheda di prova persistita e vincolata al CID e al profilo, non alla sessione browser; verifica marker quando FAT è legittimamente disponibile. Cambio SD revoca autorizzazione; mismatch al mount blocca la chiusura, niente lettura FAT con host proprietario. Ogni consultazione PC richiede conferma espulsione sicura Windows. Nessun token o flag client autorizza un host produttivo. Profilo Hach e sua procedura specifica di fine scritture, detach e ripresa richiedono gate fisico separato; non dedurre svuotamento cache da inattività o precedenti test di sola scrittura. Non autorizzare il TL2310 con marker PC.

## 4. Data di chiusura e backup

- Con NTP locale attendibile usare data locale Europe/Rome di accettazione chiusura (mese originario SPEC 01). Data report e data misura restano campi distinti.
- Senza NTP: proporre data odierna del browser, esplicitamente marcata non verificata dal dispositivo, editabile e confermata dall'operatore nel riepilogo di chiusura; può proporre la data del report come default quando coerente, non derivare implicitamente il mese dalle misure o da un report retrodatato. Validare data calendario, mese e conferma server. Nessun admin aggiuntivo; destinazione fissata nel lavoro persistente e immutabile in retry/recupero. Data non confermata o incoerente → conservare dati, consentire ritorno senza archiviare. Non impostare l'orologio globale con data browser.
- Se mese dichiarato è già trasferito/pulito o confligge con ricevute note, bloccare mutazione silenziosa e indicare conflitto. Non aggiungere ricalcoli o dividere CSV per giorno. La gestione di una chiusura manuale retrodatata in archivio già copiato richiede verifica esplicita, non sovrascrittura SMB.
- NTP continua a governare eleggibilità automatica dei mesi chiusi e pianificazione SMB: senza tempo attendibile, sospendere solo automatismo, non acquisizione/archiviazione. Copia manuale verificata di mese esplicito da admin come da SPEC 04; niente cancellazione da backup prima del gate dedicato. Rete/SMB indipendenti dalla chiusura locale.

## 5. Rete, manutenzione, semplicità UI

Conservare DHCP, profilo STA persistente, riconnessione automatica con backoff e AP WPA2 per primo setup o recupero fisico. Un IP corrente mostrato sul LCD, due se AP+STA; credenziali AP sul LCD secondo SPEC 04. Non spegnere AP prima della conferma STA e persistenza verificate. Perdita STA non riscrive credenziali o interrompe acquisizione; AP disponibile su richiesta fisica, non richiedere più accessi solo per normale archiviazione. Password admin/cambio/reset fisico invariati. Nessuna dipendenza cloud o mDNS obbligatoria.

OTA: una procedura guidata admin con selezione BIN, conferma manutenzione e riavvio, verifica immagine firmata nello slot inattivo, riconnessione e conferma del boot; automatizzare passi tecnici ripetibili solo con precondizioni provate. Conservare firma, verifica metadata, interlock persistente durante update e rollback, token, scadenze, attestazione post-boot, conferma admin del rilascio OTA dove richiesta. Non rendere unattended l'OTA né forzare USB host attivo. Un normale recupero storage non è un OTA. Visualizzare solo azione applicabile e motivazione blocchi, dettagli tecnici in diagnostica; nessuna percentuale inventata. Nessuna nuova dipendenza esterna, nessuna riscrittura del Report Manager.

## 6. Chiusura: stabilità prima della UX

Mantenere Fix10b e test reali del payload/lock; dati estranei in logger ignorati e mai rimossi, CSV con nomi non validi segnalati. Originali completi e corretti solo nel campo ID autorizzato; NTU manuali e selezione soltanto nel cumulativo. Verifica prima di cancellare sorgenti. Nessuna duplicazione su retry, stale o due browser.

Verificare il BIN installato, commit, slot attivo e selezionato, hash artefatto e offset manifest; non supporre che write_flash abbia aggiornato la app in esecuzione. Verificare chiusura Fix10b su PC; se ancora fallisce, distinguere fase client, handler raggiunto, fase transazionale, esito e owner. Conservare motivo reset, min heap, stack e latenza. Se HTTP sincrono blocca status o scade in fase lunga, introdurre worker limitato e status interrogabile solo se misure lo giustificano. Nessun polling aggressivo; nessun retry cieco dopo perdita risposta. Lavoro già accettato deve poter concludere indipendentemente da browser e Wi-Fi; se non accettato, lasciare dati intatti. Non alterare idempotenza per comodità UI.

## 7. Sequenza di lavoro e gate

P0 — Stabilizzazione: accertare firmware reale e recuperare dispositivo senza forzare guardia; CI verde del commit, esaminare chiusura con fixture reale compatibile, errori diagnostici, test archiviazione e ritorno. Bloccare nuovi flash sperimentali finché stato non riconciliato. Nessun dato produttivo.

P1 — Stato/recupero: matrice pura boot storage/OTA e migrazione conservativa, fault injection per ogni commit/ready/publish/remove/cleanup; controllo CID e guardia, recupero automatico solo dimostrabile, PC gate esplicito. Test assenza rete, NTP e browser; test rollback precedente e HOLD OTA.

P2 — Operatore/data/UI: qualificazione PC persistente e revoca; token/route inventario aggiornato; mese con conferma senza admin in assenza NTP; schema data/mese e retry; modali e motivo blocco, una sola procedura di recupero guidata per eccezioni. Test browser desktop/mobile, secondo PC, doppio clic e revisione scaduta. Non aggiungere account.

P3 — OTA/rete: ricondurre manutenzione a procedura guidata preservando i gate, rete e storage indipendenti, test credenziali e configurazione preservate, A→B→A, rollback non confermato, update interrotto. Nessuna modifica layout/chiavi/eFuse. Backup SMB e scheduling testati separatamente.

P4 — Collaudo: PC con SD di prova (compresi cicli accensione, interruzione consultazione e archiviazione, file estranei, correzioni, cumulativo, verifiche hash, USB ripristinata, SMB e ritorno automatico); poi gate reale TL2310 con procedura di fine scritture verificata, integrità/reinserimento, misure nuove e protezione degli archivi. Seconda unità vergine stesso pacchetto e configurazione autonoma. Nessun merge/rilascio produttivo prima di gate e approvazione.

### Criteri di accettazione operativi

| Scenario | Atteso |
|---|---|
| 5 riaccensioni ordinarie dopo commissioning, rete assente inclusa | USB disponibile senza password e senza AP obbligatorio |
| PC qualificato, reboot e secondo browser | consultazione con safe eject e conferma, senza login; cambio SD richiede nuova autorizzazione |
| NTP assente | chiusura con data confermata e ritorno USB senza admin, niente automazione SMB basata su ora non attendibile |
| Interruzione senza lavoro o con READY/DONE integro | riconciliazione autonoma, nessuna perdita/duplicazione, USB solo dopo unmount e guardia verificati |
| Staging ambiguo, SD diversa, OTA HOLD o errore I/O | blocco motivato, niente USB concorrente, niente cancellazione forzata |
| Risposta HTTP persa o due browser | stato/esito rileggibili; un solo lavoro, nessun doppio append |
| Credenziali/OTA | operatore non può modificare configurazioni o avviare manutenzione; firma e rollback restano efficaci |

Numero 5 per smoke test è scelta proposta, non garanzia statistica. Restano aperti: comportamento FAT dopo power loss reale, identità SD durevole e migrazione rollback, data manuale retrodatata su mese già copiato, gate Hach e secondo errore di chiusura. Non dichiarare questi problemi risolti sulla base dei test host.
