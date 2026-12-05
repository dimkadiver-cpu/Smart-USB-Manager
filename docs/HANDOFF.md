# Handoff — Smart USB Manager

Aggiornato 2026-12-04. La revisione operativa sostituisce le precedenti decisioni incompatibili della SPEC 01 v1.1 e del piano v1.0; i documenti storici restano in Git. Nessun firmware o gate fisico completato.

## Documenti autorevoli

- [SPEC 01 v1.5 — Smart USB Manager](specs/01-smart-usb-manager.md)
- [Piano v1.4](plans/2026-12-02-smart-usb-manager-implementation.md)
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

## Prossimo lavoro

Seguire il piano v1.4: preparare PoC minimale USB/SD/web e build riproducibile prima dell'arrivo; SMB compilabile separatamente se possibile. Poi gate 1–3 sul TL2310; gate 4 sulla rete autorizzata anche in parallelo; sviluppo incrementale per gate pertinenti; gate 5 e SPEC 02 prima del rilascio completo. Non anticipare UI completa, parser o cleanup prima delle prove pertinenti. Tenere documentazione gate con evidenze, commit e esiti separati. Non cambiare main, licenza o visibilità senza richiesta; nessun dato reale o segreto nel repo.

## Report Manager

Seguire SPEC 02: tabella editabile, QC10 più vicino al target, QC02 prima valida, duplicati selezionabili, soglie visive QC/valori elevati, LOQ, decimali, ordinamento originale o crescente con anomalie strutturali in coda, copia stile Excel e pulsanti, stampa/PDF, cumulativo. Valori NTU manuali solo nell'elaborato, correzioni ID anche nel grezzo; niente audit. Non inventare campioni assenti dal file. Mockup aggiornato secondo SPEC 02 senza redesign generale; verificare interazioni effettive nel browser prima della UI produttiva. Dati e backup sono simulati. Formato CSV reale, scope QC su più file/giorni, limiti numerici e prova gestionale ancora da chiudere.

Archivio: anteprima in sola lettura dei grezzi e cumulativi, ricerca ID nei cumulativi locali per mese o tutti i mesi; mantenere valori storici e tutte le occorrenze, non cercare sul server SMB. Nessun indice/database. Scansione sequenziale, annullabile e con limiti in produzione; mockup interattivo su dati sintetici aggiornato. Nessuna ristampa storica prevista.

Impostazioni mockup completate per la simulazione browser: bozza tra categorie, salvataggio unico, conferma scarto, persistenza locale best effort, import/export/reset non segreti, anteprima display/LED e soglia SD. Backup/rete e hardware restano simulati. Produzione: NVS protetta, credenziali e autenticazione reali, validazione atomica e collaudo.
