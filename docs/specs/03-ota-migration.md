# SPEC 03 — OTA, migrazione flash e manutenzione C4/C5

Versione 0.1 — 2026-12-11. **Proposta tecnica da revisionare prima del codice.** Integra SPEC 01 v1.7 e piano v1.9; non modifica i criteri dei gate Hach. Baseline sorgente 4f2a466dd3dd09fdb34e810c04902da26083dd99. Firmware fisico presumibilmente 9067c21, non identificato mediante hash. Nessun test hardware nuovo.

## 1. Obiettivo e perimetro

Un solo flash USB di migrazione per C4 dispositivo/rete e C5, poi caricamento manuale di un BIN applicativo dal browser del PC autorizzato del laboratorio (anche attraverso il normale accesso remoto al PC). Nessun cloud, auto-update, nuovo account, agente PC, esposizione WAN, redesign o aggiornamento bootloader/partizioni via OTA. Non dichiarare manutenzione remota senza un percorso realmente raggiungibile e una condizione sicura per il riavvio. Non anticipare uso produttivo.

Il fix admin 403 (45af9b4) resta separabile; testare AP diretto, password errata, STA e IPv4-mapped IPv6 secondo il contratto PoC, prima di sostituirlo con autenticazione amministrativa protetta su LAN. Il fix non prova rilascio Hach. Non rimuovere le guardie del PoC.

## 2. Layout flash candidato (16 MiB)

Attuale configurazione repository: CONFIG_PARTITION_TABLE_SINGLE_APP_LARGE. Offset effettivi sul dispositivo e artefatti installati da leggere prima di qualsiasi flash. Proposta, intervalli con estremo finale escluso:

| Nome | Tipo/sottotipo | Inizio | Dimensione | Fine |
|---|---|---:|---:|---:|
| bootloader | non in CSV | 0x0000 | fino alla tabella | 0x8000 |
| tabella | non in CSV | 0x8000 | 0x1000 | 0x9000 |
| nvs | data/nvs | 0x9000 | 0x6000 | 0xF000 |
| phy_init | data/phy | 0xF000 | 0x1000 | 0x10000 |
| ota_0 | app/ota_0 | 0x10000 | 0x300000 | 0x310000 |
| ota_1 | app/ota_1 | 0x310000 | 0x300000 | 0x610000 |
| otadata | data/ota | 0x610000 | 0x2000 | 0x612000 |
| secure_cfg | data/nvs | 0x612000 | 0x10000 | 0x622000 |

Spazio non assegnato: 0x1000000 - 0x622000 = 0x9DE000 (10 346 496 byte). Slot app da 3 MiB ciascuno, allineati a 64 KiB; dati allineati a 4 KiB. secure_cfg è proposta motivata dalla separazione dei segreti dalla NVS storica in chiaro; non introdurre altre partizioni senza necessità. Il limite reale include padding e firma del BIN. Verificare tabella compilata, limite bootloader, dimensione e non sovrapposizione di tutti gli artefatti (anche configurazione SMB/HTTPS/LCD). Nessuna partizione factory aggiuntiva. Nessun filesystem flash o modifica SD.

## 3. Migrazione e recupero USB

- Inventario: commit, hash BIN, flasher_args, tabella reale letta, dimensione flash, stato eFuse in sola lettura, backup fabbrica e backup pre-migrazione della flash attuale con SHA-256; conservarli sul PC protetto, mai nel repository. Verificare accesso BOOT/COM e possibilità di ripristinare il candidato funzionante. Export non segreto configurazione.
- Lavorare su PC autorizzato, con microSD sacrificabile rimossa quando possibile e host rilasciato; non flashare dal TL2310. Fermarsi in caso di offset o stato security discordanti.
- Generare tabella custom e bootloader rollback; inizializzare esplicitamente solo otadata al valore previsto dal toolchain e programmare app firmata A nello slot ota_0, insieme a bootloader e tabella. Non inizializzare o sovrascrivere indiscriminatamente nvs/phy_init; inizializzazione della nuova secure_cfg solo dopo verifica che l'intervallo non contenga dati da conservare. Controllare manifest effettivo, non affidarsi a indirizzi hardcoded in istruzioni di flash. Nessun erase-flash globale e nessuna modifica eFuse automatica.
- Con otadata vuota e senza factory, ESP-IDF seleziona il primo slot OTA disponibile. Prima di consentire OTA attestare che A sia avviabile e accettabile come destinazione di rollback; verificare lo stato nativo effettivo, senza assumere che una app flashata via USB sia già marcata VALID.
- Leggere nuovamente tabella, verificare digest degli artefatti flashati quando supportato, boot, configurazione, rete, LCD/LED, MSC e recupero. Non equiparare il primo boot a collaudo rollback. Recupero fisico documentato: ripristinare backup pre-migrazione coerente (bootloader/tabella/app/config), soltanto se stato security lo permette. Non promettere ripristino di vecchie immagini incompatibili con eFuse eventualmente programmate.

## 4. Autenticazione, firme e trasporto

Un solo pannello admin esistente. Per OTA su STA usare HTTPS con certificato verificato dal PC (CA locale autorizzata o certificato di dispositivo esplicitamente fidato, SAN coerente con endpoint); mai disabilitare la verifica TLS. Login server-side, credenziale non hardcoded, sessione breve, cookie Secure/HttpOnly/SameSite, protezione CSRF e Origin, nessuna mutazione GET, no CORS permissivo, limitazione tentativi e timeout. HTTPS anche per provisioning di segreti. Niente certificati/chiavi private di dispositivo o password in Git, log, export o risposta API. Recupero AP protetto e fisico. Il vecchio X-Test-Admin non autorizza OTA su LAN.

Proposta per il collaudo reversibile: firma RSA-PSS ESP-IDF Secure Boot v2 verificata in OTA senza attivare hardware Secure Boot (CONFIG_SECURE_SIGNED_APPS_NO_SECURE_BOOT, opzioni effettive da verificare su 5.5.4). Il BIN A iniziale e tutti i successivi BIN firmati con la stessa chiave di rilascio custodita offline; CI usa chiavi temporanee solo per prove, non produce artefatti ritenuti fidati dal dispositivo operativo. Verifica nativa della firma e metadata immutabili contenuti nell'immagine: chip ESP32-S3, nome progetto, identificatore layout e versione contratto config; dimensione, versione/commit visualizzati, SHA-256 dell'immagine per audit, non come sostituto della firma. Rifiutare incompatibilità prima di selezionare il boot; nessuna chiave pubblica accettata dal client come trust anchor. La perdita/rotazione chiave richiede nuova procedura USB fidata; nessun anti-rollback eFuse, downgrade intenzionale solo verso versione firmata compatibile. Questo schema protegge l'aggiornamento remoto, non l'attaccante con accesso in scrittura alla flash; non chiamarlo Secure Boot hardware. Valutazione IT e threat model prima dell'uso produttivo.

## 5. NVS, rete e rollback compatibile

Mantenere NVS esistente per dati non segreti (fieldtest/report_v1 e impostazioni dispositivo); nuovi schema/versioni con valori default, niente migrazioni distruttive o auto-erase su NVS init failure. Una configurazione nuova deve poter essere ignorata/letta dal firmware A dopo rollback; migrazioni irreversibili vietate fino a una separata procedura autorizzata. Segreti (STA, AP/admin, chiave TLS e in futuro SMB) solo in secure_cfg protetta. Proposta HMAC NVS encryption ESP32-S3: usa una chiave eFuse HMAC_UP; non necessita della flash encryption globale, ma può programmare eFuse automaticamente se assente. **Nessuna inizializzazione HMAC o programmazione eFuse prima di verifica read-only, revisione procedura di provisioning/recupero e autorizzazione esplicita.** Non attivare cifratura della NVS storica in-place. Fino alla disponibilità di protezione reale, solo rete sintetica con credenziali temporanee in RAM, nessun segreto persistito in chiaro, nessuna OTA di laboratorio dichiarata pronta. Prove di persistenza con fixture fittizie separate non attestano sicurezza. Se non autorizzato HMAC, rivalutare separatamente il requisito; nessuna finta cifratura con chiave hardcoded.

STA: validazione e commit atomico di configurazione attiva; nuovo provisioning con AP protetto mantenuto, prova connessione e raggiungibilità dall'endpoint STA prima di disattivare AP; in caso di errore conservare la configurazione precedente. Boot con ultimo profilo valido, riconnessione con backoff limitato; stato/IP effettivi, non password. AP riattivabile fisicamente tramite setup >=10 s al rilascio, senza scritture SD o interruzione critica; mai AP aperto. Non modificare la rete nel corso di OTA o manutenzione esclusiva. Non disattivare AP se unico canale disponibile; verificare la raggiungibilità del PC remoto senza cambiare la sua rete.

## 6. Manutenzione esclusiva e sicurezza USB

Il coordinatore resta unica autorità, non un secondo sistema di ownership. Introdurre uno stato manutenzione ortogonale all'owner con token/generazione e un gate atomico condiviso da API, pulsante, timeout, backup e worker. Per ingresso: nessun I/O USB/FAT, lavoro persistente incompleto, download, backup, archiviazione o recovery; rilascio host dimostrato e nessuna nuova esposizione MSC. USB_HOST blocca OTA e riavvio: l'assenza di richieste recenti, la disconnessione logica, busy=false, un timer, un popup o un comando HTTP non provano flush. L'attuale handoff PC è solo test con espulsione sicura e verifica indipendente. Nessun nuovo percorso Hach autorizzato da questa SPEC.

Percorsi di collaudo: PC con safe eject e passaggio controllato in firmware, oppure manutenzione fisica dedicata senza MSC esposta (alimentazione indipendente, avvio senza host dati; implementazione di ingresso esplicito da definire e testare, senza interferire con BOOT). Un owner NONE dovuto a errore NON è una prova di sicurezza. Se il TL2310 non offre rilascio dimostrabile, la manutenzione mentre è collegato resta BLOCKED; occorre una procedura locale sicura di fine acquisizione e alimentazione per il collaudo remoto. Non garantire OTA unattended sul TL2310. Nessuna lettura FAT in USB_HOST/NONE.

Una volta acquisito il gate, chiudere handle, completare sync/unmount FAT ove montata, impedire acquisizione di nuovi lavori; verificare stato risultante. Su errore latch e niente reboot automatico. Il blocco permane durante upload, verifica, attesa riavvio e primo avvio di convalida. In annullamento/timeout prima della selezione slot, esp_ota_abort e rilascio controllato verso stato sicuro; mai re-esporre MSC implicitamente in caso incerto.

## 7. Contratto OTA e UI

Sezione Firmware nel pannello admin: versione/commit e layout, slot attivo e stato boot/rollback, disponibilità e ragione di blocco, scelta BIN, conferma esplicita, byte ricevuti/totale ed esito effettivo, riavvio separato. Nessuna grafica nuova fuori dal pannello. Contratto candidato: GET /api/admin/firmware (status senza segreti); POST /api/admin/firmware/upload (application/octet-stream, Content-Length obbligatorio e limitato allo slot, token manutenzione); POST /api/admin/firmware/reboot (conferma e token della immagine verificata); POST /api/admin/firmware/cancel. Tutti protetti, rifiuto 403/409/413/415 secondo causa, errore esplicito, non riutilizzare connessione con body non letto. Se upload e status non possono convivere con un handler sincrono, usare worker/task limitato o esporre solo avanzamento lato browser identificato come bytes inviati, non verificati. Non simulare progressi server.

Stati: IDLE → MAINTENANCE → RECEIVING → VERIFIED → REBOOT_REQUESTED → PENDING_VERIFY → VALID oppure ROLLED_BACK/ERROR. Nessuna selezione slot prima della conferma riavvio; staging verificato vale soltanto per token/boot corrente, dopo reset prima di commit si riparte dalla app attiva. Usare esp_ota_get_next_update_partition, esp_ota_begin/write/end, esp_ota_set_boot_partition solo dopo nuova verifica gate; streaming 4 KiB iniziali da misurare, niente SD/RAM immagine intera. Gestire timeout inattività e limite totale finito, client disconnect, dimensione falsa o troncata, scrittura fallita, firma errata, upload concorrente e reset in ogni transizione. Selezione boot dopo sincronizzazione, risposta HTTP e reboot controllato; perdita risposta non deve causare retry cieco. Stato reale rileggibile al ritorno.

## 8. Primo avvio, rollback e conferma

CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE attivo; una app aggiornata PENDING_VERIFY non deve esporre MSC o abilitare mutazioni su SD prima di validazione. Controlli deterministici: layout e identità, schema NVS leggibile e protezione disponibile nel profilo, inizializzazione coordinatore/rete/admin, memoria e stack sufficienti, avvio UI/HTTPS, raggiungibilità maintenance verificata dal PC autorizzato se l'update è remoto. SD assente, assenza SMB e indisponibilità Internet non implicano guasto. Per aggiornamento remoto su STA, richiedere riconnessione e conferma autenticata entro finestra finita (candidato 120 s, da testare); nessuna conferma basata su semplice boot o su un timer. Se fallisce, rollback nativo mediante esp_ota_mark_app_invalid_rollback_and_reboot; su successo esp_ota_mark_app_valid_cancel_rollback. Se non esiste slot precedente avviabile, segnalare e mantenere procedura USB, non promettere rollback. Testare watchdog/reset prima della conferma. Dopo VALID, ritorno in acquisizione solo tramite transizione sicura esplicita; stato manutenzione e sessioni non riutilizzabili. Test A→B→A firmati compatibili; test B guasta e ritorno automatico ad A.

## 9. C4 coordinato e 403

Usare SPEC 01 e mockup approvato: otto schermate LCD; GPIO38 active-low; LED colori e luminosità; pulsante breve/<3 s, 3–<10 s ritorno senza archiviare, >=10 s setup al rilascio con debounce; nessuna pressione può saltare gate o azionare reboot in scrittura. Persistenza non segreta, rotazione, branding e risparmio. Quattro ottimizzazioni subito: attenuazione LCD, luminosità LED, AP off dopo STA verificata, aggiornamento solo elementi LCD modificati. CPU dinamica esclusa ora (decisione handoff 11/12). Eventi UI e rete non devono concorrere direttamente su ownership: serializzazione e test. Nessun cambio layout stampa V8 o parser analitico.

## 10. Criteri di accettazione (tutti da eseguire)

| Prova | Evidenza minima |
|---|---|
| CI build | configurazioni base/estesa e OTA, test nativi/browser, tabella e manifest, firma buona/cattiva con chiavi di test, dimensione app/bootloader |
| 403 | AP IPv4 e mapped autorizzati; password errata, STA e richiesta senza header rifiutati nel PoC |
| Security | accesso HTTPS fidato, auth/CSRF/origin, firma sbagliata, app incompatibile, replay/token scaduto, assenza di segreti nei log/export |
| Migrazione | dump/layout reale, backup verificato, nessun erase globale, verifica A e recupero BOOT |
| Gate manutenzione | rifiuto USB_HOST anche busy=false, lavoro persistente, SD/SMB/download attivi, errore NONE e richieste concorrenti; flush/unmount dimostrati |
| OTA | A→B→A, upload interrotto/power loss prima della selezione, dopo selezione e prima della conferma; firma errata; fallimento self-test e rollback; slot e hash osservati |
| Config | NVS non segreta e secure_cfg protetta persistenti attraverso A/B/rollback; assenza di segreti in dump leggibile; perdita rete e recupero AP |
| C4 | otto stati in condizioni raggiungibili, pulsante/LED/display, consumi in condizioni confrontabili, heap/stack/DMA sotto carico con TLS e SMB |
| Regressioni | USB MSC, API, report V9/stampa V8, archiviazione e SMB isolati; hash CSV e dati sintetici invariati fuori dalle modifiche autorizzate |

Nessuna soglia arbitraria di RAM o risparmio dichiarata misurata: registrare baseline, minimo/blocco maggiore, stack, assenza OOM/watchdog, throughput e risorse; fissare margini prima del rilascio. Nessun gate fisico PASS da sola CI.

## 11. Decisioni e fonti

Proposte da revisionare: offset otadata e secure_cfg, HMAC con autorizzazione separata, firma nativa senza Secure Boot hardware per collaudo, HTTPS con trust esplicito, percorso manutenzione senza MSC esposta, conferma remota a 120 s. Restano bloccanti il rilascio host Hach, la protezione hardware dei segreti, l'effettivo layout installato e la disponibilità di alimentazione/accesso LAN autorizzati. Non bloccare sviluppo/test isolati C4/C5 in attesa di gate Hach, ma non programmare eFuse, flashare o rilasciare senza evidenze.

Riferimenti ESP-IDF (versione 5.5.4 o ramo 5.5 da verificare nel toolchain bloccato):
- https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/api-guides/partition-tables.html
- https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32s3/api-reference/system/ota.html
- https://docs.espressif.com/projects/esp-idf/en/release-v5.5/esp32s3/security/secure-boot-v2.html#signed-app-verification-without-hardware-secure-boot
- https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/api-reference/storage/nvs_encryption.html
