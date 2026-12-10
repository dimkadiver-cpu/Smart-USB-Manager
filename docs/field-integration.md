# Integrazione di collaudo — primo incremento (10/12/2026)

Build candidate, non approvata per produzione. Mantiene il PoC e aggiunge /report, con CSS approvato e V9 esistente (nessuna riscrittura del motore/stampa). Il bundle gzip è generato da Python ESP-IDF, senza Node richiesto per compilare. Il selettore locale resta come fallback esplicito di collaudo.

- Diagnostica reale e collegamento al PoC; lettura logger/archivio via API esclusivamente in FIRMWARE. Conferma espulsione Windows e procedura PC-only rimangono obbligatorie. Non usare consultazione sul TL2310 prima di gate 3.
- Limiti sperimentali: 128 CSV per elenco, 1024 voci scandite, 1 MiB/file, 8 MiB complessivi import, nomi ASCII ammessi (errore esplicito per CSV non supportati), 5 s scansione / 15 s download, non hard timeout su blocchi SD. Revisione random per ownership, rifiuto token obsoleti; richieste di lettura con header esplicito, AP isolato non autenticazione produttiva.
- Cumulativo V9 esportabile sul PC, archivio in sola lettura (lazy per preview/ricerca/download); preparazione copie originali corrette sul PC tramite il modulo byte-preserving V9 (solo ID, nessuna NTU manuale nel grezzo). Nessuna scrittura SD, archiviazione automatica, SMB o modifica dei raw sul dispositivo.
- Configurazione report non segreta persistibile come bozza NVS con GET/POST dedicati, revisione contro sovrascrittura obsoleta, salvataggio esplicito, schema chiuso e validazione del core browser. Non è una configurazione admin produttiva: AP isolato, nessuna password, logo immagine/operatore/data temporanei, nessuna NVS cifrata attivata. UI V9 di collaudo non mockup produttivo completo; NVS admin protetta, display, chiusura recuperabile e SMB ancora da implementare. LED APA102 opzionale (default off) con stato rosso errore, verde USB, blu consultazione, ambra NONE/transizione, GPIO40/39 secondo [LILYGO standard](https://github.com/Xinyuan-LilyGO/T-Dongle-S3/blob/main/docs/en/t-dongle-s3/REAMDE.MD); verifica fisica e revisione richieste prima dell'attivazione. Nessuna approvazione gate implicita.
- Prima del flash verificare CI e build locale. Conservare firmware precedente funzionante; non includere password nel Git. Per il campo usare solo dati non produttivi e FAT32 sacrificabile, preferire PoC precedente per baseline se nuova build non validata.

## Test proposti
1. Build default e AP locale, test nativi e regressione V9.
2. Senza SD: /report visibile, status errore, letture negabili, import locale/analisi/stampa/cumulativo PC.
3. PC FAT32: file logger e Backup sintetici, safe eject, handoff PC, lista/lettura/hash, ricerca archivio; ritorno e richieste stale respinte.
4. Hach: prima acquisizione e confronto indipendente con chiavetta standard. Non tentare handoff senza prova rilascio host.

5. Bozza report: salva/carica senza SD, riavvio, verifica persistenza, rifiuto revisione obsoleta e nessun dato riservato. La regressione Chromium del bundle field con API simulate è aggiunta alla CI; non prova persistenza fisica.

6. Preparare copie originali di prova dopo correzione ID e NTU, scaricarle e confrontare con il CSV iniziale; solo campo Commento deve differire. Il cumulativo conserva la NTU manuale. Test LED opzionale dopo identificazione pin/revisione, senza SD prima, poi in USB e consultazione PC.
