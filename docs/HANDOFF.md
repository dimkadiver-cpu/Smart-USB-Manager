# Handoff — Smart USB Manager

Aggiornato 2026-12-05. Progettazione funzionale consolidata su main tramite PR #1, merge commit `e2876ea377c3c2ff0d6f3f69194a4dd451ea9de5`. SPEC 01 v1.6, SPEC 02 v0.2, piano v1.5 e mockup sono la baseline. Al momento del merge il repository contiene soltanto documentazione e mockup: nessuna directory firmware/, build firmware o gate fisico completato. I documenti correnti prevalgono sulle decisioni storiche incompatibili.

## Documenti autorevoli

- [SPEC 01 v1.6 — Smart USB Manager](specs/01-smart-usb-manager.md)
- [Piano v1.5](plans/2026-12-02-smart-usb-manager-implementation.md)
- [Mockup HTML aggiornato](mockups/smart-usb-manager.html), stile approvato conservato: riferimento grafico, non simulazione da usare come logica di produzione.
- [SPEC 02 v0.2 — Report Manager](specs/02-report-manager.md): requisiti funzionali concordati, formato Hach e contratto da verificare su CSV reale.

## Visione confermata

Sostituire lo spostamento fisico della chiavetta con consultazione web. Hach TL2310, T-Dongle-S3 standard acquistato. Continue file: ogni misura aggiorna il CSV; riaccensione può creare nuovo CSV; eliminazione del corrente permette ricreazione, contenuto da verificare. ID campione usato come codice operatore, barcode nella nota. Le prove precedenti sono con una chiavetta normale, non con il dongle.

Flusso: misure → consultazione via IP/hostname → elaborazione/selezione nel browser → stampa/PDF/copia → comando unico Archivia e torna in acquisizione. Tutti i CSV grezzi conservati integralmente, salvo correzioni esplicite del solo ID campione salvate alla chiusura, anche controlli e misure escluse; cumulativo mensile contiene solo risultati selezionati ed elaborati, con formato indipendente dal CSV Hach. Il dongle gestisce file, non interpreta dati analitici. Una sessione è ciò che si trova in logger, niente entità software. Più CSV o misure accumulate non richiedono ricostruzione delle sessioni.

Stato operativo globale, tutti i PC sulla rete autorizzata vedono la stessa modalità; selezione locale; nessun lock browser o account individuale. Serializzare accessi SD e respingere comandi obsoleti/duplicati. Ritorno manuale o automatico configurabile senza archiviare. Impostazioni admin protette in un unico pannello; anagrafica sigle/operatori e report in SPEC 02, operatore report modificabile senza alterare operatore della misura. Stampa tramite browser/Windows, niente driver sul dongle.

Ogni dongle è autonomo; sede, nome, modello e cespite configurabili, hostname e percorso SMB completo indipendenti. Backup SMB autonomo mensile dal giorno configurato, copia originale + cumulativo, verifica e retry alla prossima occasione. Credenziali opzionali secondo server, conservate protette. Pulizia locale opzionale (default off) solo dopo copia completa verificata dei mesi conclusi. Nessun recupero automatico remoto o cancellazione remota.

## Vincoli e punti aperti

Esclusività FAT, persistenza cache host, handoff, ricreazione CSV e non modifica archivi esposti allo strumento da provare. Nessun formato automatico. Un solo piccolo lavoro recuperabile, payload elaborato e correzioni ID persistiti prima della chiusura; il cumulativo non è ricostruibile dai grezzi. Nessuna doppia aggiunta al retry. Gate hardware/SMB con evidenze reali, non dichiarare PASS da build.

Criterio mese confermato: data locale della chiusura accettata per tutti gli originali interi e il cumulativo, fissata prima delle modifiche e stabile nei retry. La data misura resta nel risultato ma non determina la cartella. Nessuna riapertura ordinaria dei mesi precedenti o suddivisione dei grezzi; bloccare eventuali conflitti anomali con archivi già rimossi. Ora non attendibile, formato CSV e contratto SPEC 02 da chiudere prima dell'uso. Stampante fisica e IT/SMB da verificare.

Stack candidato ESP-IDF/C++, TinyUSB/esp_tinyusb, microSD FAT32, NVS, HTTP/HTTPS, libsmb2, SNTP, display/LED. Scheda standard senza PSRAM secondo documentazione, verifica fisica e misure risorse. Un solo progetto; niente database, motore universale, sync engine o frontend pesante.

## Ripartenza con un nuovo agente — incarico immediato

**Obiettivo:** avviare esclusivamente la fase A PRE-HARDWARE del piano v1.5. Non riaprire la progettazione o riscrivere il mockup. La fase di implementazione produttiva non è ancora autorizzata dai risultati hardware.

1. Leggere integralmente le due specifiche e il piano, verificare lo stato di main e creare un branch di lavoro `feature/firmware-foundation` da main aggiornato. Lavorare per commit piccoli e verificabili; non effettuare merge su main senza richiesta esplicita.
2. A1: verificare documentazione ufficiale ESP-IDF, esp_tinyusb e LILYGO T-Dongle-S3 standard (non Plus). Fissare versioni compatibili, target esp32s3, dipendenze/lockfile e pinout candidato; creare un solo progetto `firmware/`. Eseguire build reale riproducibile, registrare versioni, log size, artefatti e hash; istruzioni flash/recupero Windows. Non presumere PSRAM né pin definitivi prima di verifica della revisione.
3. A2: PoC minimale USB MSC/microSD FAT32/Wi-Fi/web. Un coordinatore con ownership NONE/USB_HOST/FIRMWARE; nessun mount concorrente, auto-format disattivata, nessun accesso file quando USB_HOST. Pagina minimale e status, comandi espliciti di consultazione/ritorno, download semplice solo quando FIRMWARE. Handoff sperimentale, con esiti distinti da richieste accettate; non dichiarare l'handoff sicuro sul TL2310 prima delle prove fisiche. Diagnostica e test logici (conflitti, eventi tardivi, mount fallito, I/O attivo e ritorno). Fake solo nei test.
4. A3: preparare `hardware/gates.md` e istruzioni bring-up, checklist PC/TL2310, test sintetici recovery e, se possibile, build libsmb2 separata senza collegamento alla rete reale. Attività indipendenti non bloccanti; non anticipare SMB produttivo, parser analitico, UI completa, display completo, pulizia o persistenza admin estesa.
5. Consegna fase A: branch e commit, elenco modifiche, build e test effettivamente eseguiti con output riproducibile, artefatti e guida flash; documentare blocker e ogni gate come NOT-RUN/BLOCKED finché mancano evidenze. Se l'ambiente non consente build, non dichiarare PASS: fornire istruzioni precise e indicare il blocco.

**Confine di fase:** in attesa del T-Dongle-S3 non eseguire né simulare come superati i gate fisici. All'arrivo: gate 1 (scheda/SD/alimentazione), gate 2 (MSC/CSV, prima PC poi TL2310), gate 3 (handoff/cache/ricreazione, bloccante). Se non si dimostra esclusività e persistenza, fermare consultazione/chiusura produttive. Gate 4 SMB sulla rete autorizzata, anche in parallelo; C1–C4 e D solo secondo prerequisiti del piano; gate 5 prima del rilascio. Una build verde non dimostra integrità delle misure.

**Cose da non fare:** redesign, secondo progetto, database, nuove funzionalità non richieste, parser Hach nel firmware, riutilizzo dello stato demo come backend, credenziali reali o CSV riservati nel repo, formattazione/erase-flash automatici. Nessun cambio licenza o visibilità. Non chiedere di nuovo decisioni già nelle specifiche: segnalare solo ambiguità realmente bloccanti.

## Stato del mockup al passaggio

Riferimento HTML su main, ultima implementazione demo al commit `7c7707c95a75c5ef7ce1155e01b6fa63570a8c89`. L'anteprima è stata provata dall'utente sul tablet prima dell'ultimo aggiornamento delle impostazioni; accesso demo corretto tramite azioni JavaScript dirette. Ultimo aggiornamento: 30/30 controlli logici su configurazione con DOM simulato, inclusi salvataggio, validazione, display, soglia SD, protezione delle bozze e fallback storage. Non è un test end-to-end del browser o del dispositivo. Password `demo` esclusivamente per il mockup; nessuna credenziale reale. Persistenza browser best effort, non NVS. Non trasferire dati sintetici, timer simulati, backup simulato o login demo nella produzione. Riutilizzare grafica e logica browser pertinente soltanto dopo convalida su CSV reali e API effettive.

## Report Manager

Seguire SPEC 02: tabella editabile, QC10 più vicino al target, QC02 prima valida, duplicati selezionabili, soglie visive QC/valori elevati, LOQ, decimali, ordinamento originale o crescente con anomalie strutturali in coda, copia stile Excel e pulsanti, stampa/PDF, cumulativo. Valori NTU manuali solo nell'elaborato, correzioni ID anche nel grezzo; niente audit. Non inventare campioni assenti dal file. Mockup aggiornato secondo SPEC 02 senza redesign generale; verificare interazioni effettive nel browser prima della UI produttiva. Dati e backup sono simulati. Formato CSV reale, scope QC su più file/giorni, limiti numerici e prova gestionale ancora da chiudere.

Archivio: anteprima in sola lettura dei grezzi e cumulativi, ricerca ID nei cumulativi locali per mese o tutti i mesi; mantenere valori storici e tutte le occorrenze, non cercare sul server SMB. Nessun indice/database. Scansione sequenziale, annullabile e con limiti in produzione; mockup interattivo su dati sintetici aggiornato. Nessuna ristampa storica prevista.

Impostazioni mockup completate per la simulazione browser: bozza tra categorie, salvataggio unico, conferma scarto, persistenza locale best effort, import/export/reset non segreti, anteprima display/LED e soglia SD. Backup/rete e hardware restano simulati. Produzione: NVS protetta, credenziali e autenticazione reali, validazione atomica e collaudo.
