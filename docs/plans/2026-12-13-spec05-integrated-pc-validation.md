# SPEC 05 — Collaudo integrato PC, poi gate Hach
13/12/2026 — branch `feature/firmware-foundation`. Candidato di collaudo, NON rilascio produttivo.

## Prima di installare (una sola build)
- Confermare CI firmware completa e Report Manager del commit effettivo, nessun job rosso o in attesa. Il test host FAT32 non dimostra l'integrità della SD reale.
- Verificare che Fix10b sia riconciliato: acquisizione USB, busy=false, error=false, nessun lavoro pendente. Se necessario, tornare in acquisizione senza archiviare; espellere da Windows in sicurezza. Usare solo SD sacrificabile FAT32 con marker C3-PC-TEST e copia dei dati fuori dalla SD. Non utilizzare il TL2310 in questa fase.
- Recuperare il branch con git pull --ff-only e registrare SHA completo. Generare un unico pacchetto con ESP-IDF 5.5.4, script firmware/tools/build_c3_package.py, chiavi PEM già esistenti fuori dal repo, nuova directory privata senza spazi. Non creare chiavi, non condividere segreti o usare artefatti firmati con fixture CI. Verificare manifest e hash, purpose PC_TEST_ONLY, firma e slot attivo/selezionato. Nessun erase/NVS/otadata/eFuse.
- Per aggiornamento preferire percorso OTA firmato se già disponibile e stato sicuro. Se si usa procedura seriale già concordata per app A, soltanto dopo conferma slot A e offset del manifest. Non usare un comando flash con uno slot diverso o stato ambiguo. Rileggere versione effettiva dopo boot.
- Se SMB mai configurato, storico vuoto automatico. Se configurato in passato, riconciliare il mese massimo di tutte le destinazioni, anche pubblicazioni parziali, prima di nuove chiusure. Non abbassare il limite. Un OTA con SMB preconfigurato richiede verifica storia perché vecchi BIN possono non registrare tentativi.

## Una sessione PC: sequenza di verifiche
| Passo | Azione | Evidenza minima |
|---|---|---|
| 1 | Primo avvio, autorizzare la SD con admin e safe eject Windows; tornare in acquisizione | owner USB_HOST, operator_pc_ready=true; stessa versione/slot manifest |
| 2 | Riaccendere 5 volte, anche con rete indisponibile; aprire da secondo browser | USB visibile a Windows senza login; LCD acquisizione con rete OFF se assente |
| 3 | Copiare fixture CSV e lock estraneo, acquisire elenco/hash prima; consultare senza admin, correggere ID e selezione; chiudere con data manuale senza NTP | Una conferma, ARCHIVE_DONE_USB_RESTORED, last_close_phase USB_RESTORED, file corretti/attesi, lock invariato, logger senza CSV pubblicati, archivio mese scelto, niente duplicati |
| 4 | Consultare archivio, tornare senza archiviare | nessuna modifica hash CSV; owner USB_HOST |
| 5 | Su SD di prova, interrompere alimentazione in consultazione senza lavoro; reinserire identica SD | se FAT32 audit positivo: AUTO_RECOVERED_USB_RESTORED; altrimenti blocco motivato, nessuna scrittura forzata; salvare fat_audit_ms/reads e risorse |
| 6 | Provare interruzioni su fixture con READY/DONE/cleanup, ripristino e verifica byte; testare SD diversa e FAT non supportato/ambiguo | unico append, originali integri, niente USB concorrente; casi non verificabili bloccati. Gli stop host non equivalgono a questo test reale |
| 7 | Backup SMB manuale di prova, poi schedulato con NTP locale; tentare mese già pubblicato e ritornare senza archiviare | copia verificata, limite monotono, BACKUP_MONTH_CONFLICT, CSV sorgenti conservati; senza NTP solo scheduler sospeso |
| 8 | OTA A→B→A, mancata conferma e interruzione solo su PC/SD di prova con pacchetti verificati | firma, lease, HOLD, rollback nativi; impostazioni preservate, nessun rilascio automatico OTA; riesame storia SMB quando richiesto |
| 9 | Seconda unità vergine, stesso pacchetto firmato e configurazione autonoma | credenziali proprie, nessun clone NVS/segreti, rete DHCP, reboot e OTA verificati |

Non forzare power cut durante un lavoro se non è disponibile una copia indipendente delle fixture. Se non è possibile raggiungere una fase in modo riproducibile, registrare il caso come non eseguito; non dedurre PASS. Per i cut point più brevi può servire una build strumentata di test (non distribuibile). Il normale firmware non espone endpoint per interrompere scritture.

### Raccogliere evidenze (PowerShell)
- Stato (usare IP corrente LCD): `curl.exe --noproxy "*" http://IP-MOSTRATO/api/status`. Copiare JSON prima/dopo ogni gruppo e versione/slot da Impostazioni → Sistema e diagnostica. Non condividere cookie/token/password.
- Hash file su SD quando Windows ne è proprietario o su lettore offline, senza FAT montata dal firmware: `Get-ChildItem -LiteralPath 'X:\\' -File -Recurse -Force | Get-FileHash -Algorithm SHA256`. Sostituire X: con unità verificata, salvare output fuori dalla SD. Per originali con correzioni ID confrontare con fixture corretta attesa, non pretendere hash identico all'originale non corretto. Verificare cumulativo riga per riga e assenza di duplicati. Non usare chkdsk /f, formattazione o riparazioni automatiche su dati di prova prima della raccolta evidenza.
- Un mount FAT riuscito non prova consistenza. Audit automatico candidato è limitato a FAT32 512 B, due mirror, flags puliti, MBR singola partizione/superfloppy, ASCII/LFN, massimo 1.048.576 cluster e 2.048 nomi. Legge metadata e verifica catene/allocazione; non autentica tutto il contenuto dei file. Se restituisce UNSUPPORTED/INCONSISTENT/IO_OR_TIMEOUT/RESOURCE_LIMIT, mantenere blocco, ispezionare offline e usare percorso guidato solo se integrità positiva. Nessun retry cieco.
- Per misurare risorse annotare heap libero, stack HWM, reset reason, latenza e numero di letture audit. Nessun worker aggiuntivo finché la misura non lo giustifica.

## Gate Hach separato (non autorizzato dal presente candidato)
La prova PC non dimostra lo svuotamento cache TL2310. Prima di abilitare il profilo specifico, stabilire e verificare la procedura di fine scritture/detach con evidenza reale. Poi, soltanto con approvazione, eseguire il piano SPEC 01 con almeno 20 cicli proposti, misure indipendentemente registrate e confrontate, nessuna perdita/duplicazione/corruzione. Non usare marker PC sullo strumento. Finché il gate è aperto, nessuna promozione main/produzione.