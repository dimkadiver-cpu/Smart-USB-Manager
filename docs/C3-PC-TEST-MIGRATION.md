# C3 — preparazione del pacchetto unico di collaudo

**Non è una release produttiva.** Eseguire la preparazione offline; flash e prove solo dopo CI verde sul commit effettivo, su PC e SD FAT32 sacrificabile. Non utilizzare dati di laboratorio né immagini CI con chiave effimera.

## Build locale

Procedura automatizzata (dal terminale ESP-IDF 5.5.4, nella cartella firmware):

```powershell
python tools/build_c3_package.py --signing-key "<PEM privata RSA esistente>" --public-key "<PEM pubblica corrispondente>" --work-dir "<nuova cartella privata senza spazi, fuori repo>" --commit 97b45bf8cd0c3c8f55d96f847576af328a7dd7e5
```

Il tool usa un clone isolato, verifica chiavi e dipendenza libsmb2, compila il commit indicato, esegue il verificatore e salva il pacchetto in work-dir/package. Usare solo dopo CI verde del commit. Non genera chiavi né scrive sulla chiavetta; non pubblicare l'area di lavoro. Opzionale --libsmb2-source per un repository locale contenente il tag/commit previsto. I passaggi manuali seguenti rimangono riferimento.

Riutilizzare ESP-IDF 5.5.4 e la chiave RSA-3072 di progetto già custodita fuori Git, senza generarla nuovamente. Checkout pulito del branch feature/firmware-foundation. Copia privata di libsmb2 tag libsmb2-6.2, commit d67e213a5c4e7e4969fd81f0b95e4ca5831fbba1; applicare tools/libsmb2-probe.cmake come nella CI. Nessuna CA, TLS, secure_cfg individuale o password compilata.

Usare SDKCONFIG nuova e defaults nell'ordine:
1. sdkconfig.defaults
2. sdkconfig.ota-foundation.defaults
3. sdkconfig.ota-signed-probe.defaults
4. sdkconfig.ota-c3-foundation.defaults
5. sdkconfig.ota-c3-setup.defaults
6. sdkconfig.ota-c3-integrated.defaults
7. defaults locale privato con CONFIG_SECURE_BOOT_SIGNING_KEY alla chiave esistente.

PROJECT_VER=ota-l1-c3-<SHA breve 7–16 hex>, SMARTUSB_SMB_TEST=ON, EXTRA_COMPONENT_DIRS alla copia libsmb2, COMPONENTS=main;libsmb2. Replicare il job c3-integrated della CI, verificare lock e log. Non mettere chiave, sdkconfig, backup, credenziali o BIN locale in repository pubblico.

Dal terminale ESP-IDF, a build completata:

```powershell
python tools/verify_p5_candidate.py --profile c3 --build build-c3 --config sdkconfig.c3-local --public-key "<PEM pubblica esistente>" --package "<nuova cartella privata fuori repo>"
```

Il tool verifica flags, firma, metadata, geometria, simboli linkati, hash e genera solo i quattro BIN e manifest.json. Non effettua scritture sulla scheda. Usare lo stesso pacchetto su ogni unità standard 16 MiB. L'app BIN è il file OTA dopo bootstrap.

## Migrazione USB da c2 e installazione vergine

Prima di qualsiasi scrittura: verificare board/porta COM, chip, flash 16 MiB, backup integrale flash e backup SD separato con SHA-256; custodirli in volume privato. Sul dispositivo esistente KEY0 HMAC_UP è già protetto: non riprogrammarlo. Secure Boot/Flash Encryption hardware non abilitati. Non usare erase-flash.

| Area | Offset | Azione |
|---|---:|---|
| Bootloader | 0x0 | Pacchetto verificato |
| Tabella partizioni | 0x8000 | Pacchetto verificato |
| NVS legacy | 0x9000 | Conservare |
| PHY | 0xF000 | Conservare |
| App A | 0x10000 | BIN c3 firmato |
| App B | 0x310000 | Non scrivere |
| otadata | 0x610000 | Inizializzare esplicitamente con BIN erased verificato |
| secure_cfg | 0x612000 | Conservare |

Non copiare NVS o credenziali tra unità. Confrontare manifest con la geometria effettiva prima della scrittura. Questa è la sequenza proposta, non un'autorizzazione automatica al flash.

## Sessione di collaudo unica

- Boot HOLD, AP protetto e LCD; prima password admin, nuovo IP via DHCP, conferma STA entro 300 s, power cycle, recovery AP e accesso web.
- ESP-IDF 5.5.4, layout senza factory: il bootloader inizializza normalmente otadata di A come VALID prima di app_main (seq=1, seconda copia erased). C3 deve accettare questo layout iniziale senza richiedere otadata ancora erased. HOLD persistente e rilascio esplicito da STA admin solo per PC/SD di prova restano obbligatori. Se lo stato nativo è già VALID non eseguire un bootstrap fittizio; provare il vero rollback con successivo OTA B.
- Scrittura file sintetico, safe eject PC, consultazione, confronto SHA, Report Manager, copia/stampa/ritorno. Ripetere con più PC e richieste stale.
- Per il ciclo chiusura completo, creare sulla SD sacrificabile C3-PC-TEST.txt con contenuto esatto SMARTUSB-C3-PC-TEST seguito da LF, usare CSV sintetici compatibili TL2310 in logger. Consultare, selezionare righe, correggere Commento, archiviare e tornare in acquisizione; confrontare originali, cumulativo e hash. Conservare FieldTest/ENABLE-TEST.txt per prove isolate legacy.
- Configurare share SMB dedicata via AP admin, controllare copia manuale e verifica lettura sotto SmartUSB-C3-PC-Test. Abilitare backup mensile solo dopo verifica manuale; NTP fornito da DHCP (Europe/Rome, nessun fallback Internet), giorno configurabile 1–28, default 5. Provare mese chiuso, arretrati, clock assente e conflitto remoto. Nessuna cancellazione da backup.
- OTA B con stessa chiave, verifica hash/metadata, chiave errata/manomissione, timeout, rollback e persistenza delle impostazioni.
- Verificare guardia consultazione: reset durante FAT/archiviazione deve lasciare USB bloccata. Non cancellare la guardia per aggirare un lavoro incompleto. Dopo ispezione offline della SD sacrificabile, AP admin → Sistema e diagnostica → Recupera lavoro di prova e mantieni HOLD: ripete solo il lavoro READY già persistito e completa eventuale pulizia interrotta. Verificare hash e nessun doppio append; staging senza READY o conflitti restano bloccati. Rilascio STA separato.
- Misurare risorse, consumi, LCD e pulsante. Solo dopo gate PC, prova indipendente cache/riconnessione TL2310, nessun dato reale. Seconda unità vergine stesso pacchetto.

**Limiti:** ciclo chiusura e backup mensile implementati come candidati PC con marker, ancora da verificare fisicamente. Mese chiusura esplicito di prova; recupero guidato di lavori READY e pulizia dei temporanei PC implementati; staging non preparato e conflitti richiedono ispezione offline, prima consultazione qualificata PC richiede admin, successive operazioni ordinarie provabili senza password; ricevuta ultima copia SMB persistita, non storico completo. Nessuna prova TL2310, nessuna autorizzazione a release produttiva o merge.

## Prove aggiuntive per il candidato finale

- Primo accesso PC con admin e marker; verificare dopo consultazione che operator_pc_ready sia true. Uscire dall'admin e provare ritorno, nuova consultazione e chiusura operatore con token monouso. Reboot/cambio scheda richiedono nuova qualificazione. Non usare TL2310. Verificare che admin settings, OTA, recovery, SMB manuale e route FieldTest rifiutino richieste operatore.
- NTP locale fornito da DHCP: chiusura operatore rifiutata in assenza di ora valida; solo admin può impostare mese manuale per il collaudo. Controllare scadenza, cambio mese e retry. Dopo copia SMB confermata, controllare ricevuta ultima copia dopo riavvio e invalidazione a cambio destinazione; nessuna cancellazione in base alla ricevuta.
- Provare almeno 17 originali nel mese e più di 128 voci distribuite su diversi mesi. Consultazione per mese e backup mensile hanno limite 256 originali/mese, indice fino a 512 mesi, scan 1024 voci/5 s. Limiti per singola chiusura e file invariati. Misurare risorse su SD reale di prova.
