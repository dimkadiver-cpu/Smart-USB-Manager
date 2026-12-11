# Piano implementativo c3 — LAN locale e replica multi-sede

Data: 11/12/2026. Requisiti: [SPEC 04 v1.1](../specs/04-local-network-deployment.md), SPEC 01 v1.7 e SPEC 02 v0.5. SPEC 03 e piano C4/C5 restano riferimenti per layout/interlock/firma/rollback; le regole TLS/HMAC e auth incompatibili sono storiche per c3. Branch `feature/firmware-foundation`. Nessun merge, flash o nuovo gate fisico autorizzato da questo piano.

## C3.0 — Baseline e inventario
- [ ] Registrare HEAD, CI, configurazioni risolte legacy/c2 e test. Preservare Report Manager V9, stampa V8, mockup, layout OTA 16 MiB, secure_cfg riservata, main stack 12288 B.
- [ ] Inventariare tutte le route reali in main.cpp, field_api.inc, field_archive_api.inc, field_admin.inc, field_network.inc, field_settings.inc, field_device_settings.inc, field_smb.inc, secure_https_probe.inc e moduli UI; produrre tabella metodo/route/ruolo/interfaccia/CSRF/interlock. Distinguere field-test e produzione; nessun endpoint sconosciuto o legacy bypass nel c3. Conservare c2 e legacy.
- [ ] Ispezionare Kconfig.projbuild, sdkconfig.ota-integrated.defaults, CMakeLists, CI e tool verify_p5_candidate.py. Riutilizzare componenti esistenti, niente nuovo framework/database o duplicazione generalizzata.

## C3.1 — Profilo, factory setup e persistenza
- [ ] Aggiungere profilo c3 esplicito, con metadata contratto incompatibile c1/c2 e stesso layout A/B; no TLS/HMAC obbligatori, no auto-burn/erase NVS, no console USB JTAG operativa non dimostrata.
- [ ] Record NVS c3 versionati: identità/SSID per dispositivo, PSK casuale tramite RNG ESP-IDF, digest admin salato con KDF adeguata e parametri versionati, credenziali rete/SMB, configurazione attiva/candidata. Validare, commit/rilettura e gestione errori; distinguere factory non configurata da record corrotti. Niente segreti in log, status o export. Preservare record c2/secure_cfg e impostazioni non segrete compatibili; nessuna lettura automatica dei segreti c2. Test assenza, corruzione, reset interrotto, due dispositivi, rollback schema.
- [ ] Setup iniziale AP WPA2 su 192.168.4.1, SSID SmartUSB-XXXXXX, PSK casuale 12 caratteri non ambigui (60 bit), verifica collisioni locali, password temporaneamente su LCD, admin scelto dall'utente da 8 a 63 byte, da impostare solo via AP; niente password condivise o AP aperto. Verificare che setup non conceda accesso admin/USB prima delle condizioni previste.

## C3.2 — Policy HTTP operatore/admin
- [ ] Estrarre/riusare admin_session.hpp e field_admin_policy.hpp separando autorizzazione e trasporto. Classificare tutte le route come pubbliche minime/setup, operative, amministrative o vietate. Operatore senza login admin: consultazione, lettura, chiusura archivio e ritorno. Admin: impostazioni, segreti, manutenzione, OTA e release HOLD. Operazioni tecniche sperimentali non rese produttive. GET senza mutazioni.
- [ ] Controllo server di Host/Origin esatti, CSRF per mutazioni operative e admin, interfaccia/destinazione effettiva socket, sessioni admin scadenza/rate limit/revoca, nessun CORS permissivo. Segreti modificabili solo AP diretto e admin (eccetto primo setup protetto). Non confondere token operatore con autenticazione. Verificare casi IPv4/IPv4-mapped, indirizzi obsoleti, spoof header, richieste cross-origin/replay, route non registrate, due PC e concorrenza. Non introdurre whitelist IP fittizia: IT deve delimitare i client LAN ammessi.
- [ ] Mantenere coordinatore e guardie ownership/busy/error/revisione, recupero e idempotenza archive; nessun accesso FAT concorrente. Ripetere test di regressione 403 e risposta frontend.

## C3.3 — Rete, LCD e pulsante
- [ ] Riutilizzare network_policy.hpp e field_network.inc: DHCP, hostname unico configurabile, mDNS facoltativo, rifiuto overlap, trial 300 s con AP attivo. Conferma da STA reale con autorizzazione admin, commit verificato e risposta completata prima di disattivare AP. Timeout/power loss ripristinano ultima configurazione valida. Riconnessione con backoff senza bloccare acquisizione; recovery AP manuale anche senza STA.
- [ ] LCD otto stati approvati, IP reale e schermata setup leggibile; PSK solo in setup fisico, nessuna esposizione via API. Driver/display power e LED invariati dove possibile. Verificare AP on/off, perdita STA, ritorno, reboot, rete assente e risorse.
- [ ] Conflitto identificato: device_policy.hpp oggi 3–<10 s RETURN_WITHOUT_ARCHIVE, >=10 s SETUP. Prima di cambiare questa funzione fisica confermare mappa c3 proposta in SPEC 04 (<3 s wake, 3–<5 s no-op, >=5 s AP); ritorno senza archivio resta web. Nessuna pressione recovery può comportare ritorno USB, perdita di edit, erase o reboot. Conservare debounce, boot-held e serializzazione; test 2999/3000/4999/5000/10000 ms, I/O attivo e contesto obsoleto. Definire recupero password AP/admin dimenticata senza aprire AP o cancellare dati. Questi due dettagli non bloccano C3.0–C3.2.
- [ ] Verificare spegnimento AP dopo conferma; recupero non deve perdere unico accesso. Non interrompere USB per sola configurazione rete.

## C3.4 — UI e OTA integrato
- [ ] Riusare pannello Impostazioni e asset; flusso operatore senza login, admin esplicito; rimuovere pannello TLS solo c3, indicare IP/connessione, setup e guida bootstrap. Segreti write-only, niente valori in status. Mostrare errori senza success fittizio. Rigenerare preview con generatore ufficiale e test browser desktop/mobile, report V9 e PDF V8; test logout, CSRF, più PC, copia Ctrl+C in HTTP e fallback clipboard da validare.
- [ ] Conservare firma RSA-3072 ESP-IDF 5.5.4, stessa chiave rilascio fuori repo, verifica nativa, digest/metadata/contratto c3, streaming, lease, timeout, record NVS, slot inattivo, selezione/reboot espliciti, rollback. Sostituire requisito HTTPS con HTTP autorizzato, non rimuovere interlock. Bootstrap A in HOLD con conferma admin STA, niente auto-VALID; verifica slot e risorse. A/B e ritorno HOLD dopo rollback; release esplicito sicuro. Rifiutare c1/c2 e immagini isolate, chiave errata/manomissione, timeout, reset, USB_HOST, lavoro incompleto, SD/SMB busy. Configurazione preservata tra OTA e rollback.
- [ ] Test negativi di auth/OTA e integrazione con ownership; nessuna promessa di recupero senza USB.

## C3.5 — Gate software e preparazione flash
- [ ] CI legacy/c2/c3: native/UBSan, build ESP32-S3, libsmb2 pinned, report core/browser/PDF, firma/metadata/partizioni/manifest/hash, test immagine alterata e chiave diversa. Nessun BIN CI effimero come release. Documentare esito per commit.
- [ ] Preparare build locale firmata con chiave già esistente, pacchetto unico bootloader/tabella/app A/otadata e manifest SHA-256, verificare offset/dimensioni. Migrazione mirata c2→c3 via USB dopo backup e verifica autorizzata; preservare NVS, secure_cfg, KEY0 HMAC_UP già programmato, nessun erase-flash. Chip vergine stesso pacchetto senza secure_cfg individuale. Nessuna scrittura fisica fino ad accordo con operatore.

## C3.6 — Collaudo fisico (dopo gate software)
- [ ] PC e SD sacrificabile: avvio, AP/setup, LCD/LED/button, IP, trial/timeout e power cycle, recovery e autorizzazioni operative/admin. Verificare safe eject, ownership, CSV hash, archiviazione senza doppia aggiunta, ricerca, stampa/copia, ritorno USB. Non dedurre rilascio cache Hach dal PC.
- [ ] Bootstrap A, OTA B firmato manuale, conferma LAN, rollback senza conferma e reset/power loss controllati; configurazione preservata. Verificare heap, largest block, stack HWM, SMB con lettura di ritorno, errori e recupero. Nessun dato reale.
- [ ] Solo dopo gate PC, prova TL2310 indipendente con criteri SPEC 01: nessuna perdita/duplicazione/corruzione, rilascio host sicuro dimostrato, chiusura idempotente, backup verificato. Se handoff non dimostrato, non abilitare workaround.
- [ ] Seconda chiavetta con eFuse vergini, stesso BIN, password/setup indipendenti, sede/cespite/destinazione distinti, aggiornamento OTA senza perdita config. Verificare autorizzazione IT HTTP, rete segmentata, WPA2-PSK/DHCP/SMB per sede. Aggiornare handoff con evidenze reali, nessun merge/rilascio prima dei gate e approvazione.

## Ordine e stato
C3.0 → C3.1 → C3.2; C3.3 e C3.4 possono avanzare per incrementi testati dopo le rispettive dipendenze; C3.5 prima di C3.6. Ogni incremento con commit, test e CI verificabile. Nessuna modifica firmware in questo aggiornamento documentale. Gate fisici 1–3 PARTIAL, 4 BLOCKED, 5 NOT-RUN.
