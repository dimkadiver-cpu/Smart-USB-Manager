# P5 — preparazione locale e collaudo USB

**PC-test candidate, non rilascio operativo.** Branch feature/firmware-foundation.
Non eseguire il flash sul torbidimetro, non usare dati reali o immagini CI firmate
con chiavi effimere. Gate fisici 1–3 PARTIAL, 4 BLOCKED, 5 NOT-RUN.
Nessuna programmazione eFuse è autorizzata da questo documento.
Il vecchio BIN locale c1 non è il nuovo candidato: ricompilare c2.
L’OTA integrata c2 rifiuta immagini c1, comprese quelle del profilo isolato.

## 1. Prima di collegare la scheda

- CI completa verde sullo SHA effettivo, inclusa build signed integrated con libsmb2,
  regressioni native, Chromium e PDF. In caso contrario STOP.
- Identificare T-Dongle-S3 standard, flash 16 MiB, microSD sacrificabile.
  Conservare il BIN attualmente funzionante, versione, SHA e istruzioni di ripristino.
- Con la scheda scollegata dal TL2310, su PC locale, acquisire in sola lettura
  identificazione chip, dimensione flash, stato sicurezza/eFuse e backup integrale
  flash, oltre a backup separato della microSD. Proteggere i backup: possono
  contenere credenziali. Verificare dimensione e SHA-256 prima di ogni scrittura.
- Verificare il blocco HMAC_UP. Il firmware accetta solo un blocco già programmato
  e protetto in lettura/scrittura/scopo. La scelta del blocco e la sua eventuale
  programmazione irreversibile sono una decisione separata sul dispositivo reale.
  Non usare automaticamente il blocco 0, non abilitare Secure Boot hardware,
  Flash Encryption o anti-rollback eFuse. Se manca autorizzazione, STOP.

## 2. Materiale locale

Usare ESP-IDF v5.5.4, checkout pulito e directory privata **fuori da Git**,
con ACL limitate (anche su Windows). Nessun segreto o BIN personalizzato in chat,
Actions, Git o file condivisi. Creare e custodire localmente una chiave firma
RSA-3072 dedicata; esportare la chiave pubblica. La chiave privata servirà anche
per le future OTA: perderla impedisce gli aggiornamenti firmati con quella chiave.
Non confonderla con chiave TLS o HMAC eFuse.

Predisporre certificato HTTPS trusted con SAN IPv4 192.168.4.1 e DNS turb-01.local.
Nessun IP STA riservato richiesto; DHCP. Usare CA locale custodita sul PC
(o CA aziendale autorizzata), installare solo la CA pubblica nei PC client.
Il nome stabile è risolto via mDNS sulla STA, oppure mapping DNS/hosts
aggiornato all'IP visibile sul display. Non ignorare errori TLS.
L'accesso numerico STA richiede un SAN IP specifico; è facoltativo.
Certificato leaf, chiave TLS PEM corrispondente e CA pubblica PEM singola, ciascuno <4096 byte.
`prepare_secure_cfg.py` richiede `--ca-cert`; la chiave privata CA non entra
mai nel dispositivo. Il certificato deve essere firmato dalla CA autorizzata e
valido sul PC al momento della preparazione.

Rinnovo senza firmware: da Rete e connessione caricare il leaf pubblico PEM
firmato dalla stessa CA con la stessa chiave TLS e SAN obbligatori AP e DNS.
Un IP STA aggiuntivo è facoltativo. Il firmware verifica firma, SPKI e SAN;
non ha un orologio fidato, quindi verifica temporale sul PC/browser. Il leaf
viene preparato nella NVS cifrata, attivato in prova al prossimo riavvio
ordinario sicuro, confermato via HTTPS. Senza conferma, il successivo riavvio
ripristina il certificato precedente; nessun riavvio automatico. Cambio CA
o chiave TLS non supportato da questo rinnovo. Un certificato numerico
valido oggi non garantisce validità se il DHCP assegna un IP differente.
Se mDNS è bloccato, il display fornisce l’IP per aggiornare DNS/hosts;
il browser usa comunque il nome certificato. Installare la CA solo secondo
le policy IT; non disabilitare la verifica TLS.

Il tool offline `firmware/tools/prepare_secure_cfg.py` usa il generatore NVS
ufficiale ESP-IDF con HMAC e una chiave da 32 byte fornita dall'operatore.
Crea un'immagine encrypted secure_cfg da 64 KiB e le credenziali AP/admin
in directory privata. Non programma eFuse e non contatta il dispositivo.
Non utilizzare un HMAC inventato se sul dispositivo è già presente una chiave
diversa o non recuperabile: l'immagine sarebbe illeggibile. Nessuna credenziale
STA precompilata: viene salvata solo dopo prova e conferma autenticata via STA.
Il workspace temporaneo contiene CSV e chiavi XTS sensibili; usare volume locale
protetto. La cancellazione dei file temporanei non garantisce cancellazione fisica.

Riferimento verificato: [ESP-IDF 5.5.4 NVS partition generator](https://github.com/espressif/esp-idf/blob/v5.5.4/components/nvs_flash/nvs_partition_generator/README.rst)
e [derivazione HMAC](https://github.com/espressif/esp-idf/blob/v5.5.4/components/nvs_sec_provider/nvs_sec_provider.c).

## 3. Build locale, senza flash

Usare una build nuova e una SDKCONFIG nuova, non riutilizzare i profili legacy.
Replicare la matrice signed integrated di
`.github/workflows/firmware-foundation.yml`, con:

- defaults nell'ordine: sdkconfig.defaults, sdkconfig.ota-foundation.defaults,
  sdkconfig.ota-signed-probe.defaults, sdkconfig.ota-integrated.defaults,
  defaults privato locale (chiave firma assoluta e ID HMAC autorizzato).
- PROJECT_VER=ota-l1-c2-<7–16 caratteri esadecimali dello SHA>.
- libsmb2 tag libsmb2-6.2 commit d67e213a5c4e7e4969fd81f0b95e4ca5831fbba1,
  CMakeLists da tools/libsmb2-probe.cmake; SMARTUSB_SMB_TEST=ON,
  mDNS tag mdns-v1.8.2 commit e9d7350219dfb5e39eb56e5ef60c094190888c55
  SMARTUSB_MDNS_TEST=ON, EXTRA_COMPONENT_DIRS alle due copie locali,
  COMPONENTS=main;libsmb2;mdns.
- nessuna password, SSID o account SMB in SDKCONFIG.
- verificare firma con la chiave pubblica locale, dimensione <= 3 MiB,
  tabella partizioni e indirizzi effettivi. Usare
  `python firmware/tools/verify_p5_candidate.py --build <directory> --config <sdkconfig> --public-key <PEM>`.
  Non risolvere eventuali discrepanze cambiando gli indirizzi a mano.
  Controllare anche simboli SMB/HTTPS/OTA/MSC e dipendenze lock come in CI.

## 4. Piano della migrazione, da verificare insieme

| Area | Offset | Azione prevista |
|---|---:|---|
| Bootloader | 0x0 | BIN firmato/configurato della build (bootloader non protetto hardware) |
| Partition table | 0x8000 | Tabella OTA |
| NVS non segreta | 0x9000 | Conservare, niente erase indiscriminato |
| PHY init | 0xF000 | Conservare |
| App A | 0x10000 | App firmata con chiave locale |
| App B | 0x310000 | Nessuna selezione o scrittura automatica |
| OTA data | 0x610000 | Inizializzazione esplicita, immagine verificata erased |
| Secure cfg | 0x612000 | Immagine encrypted, chiave corrispondente al blocco autorizzato |

Non lanciare idf.py flash/erase-flash o comandi di burn da questo documento.
Prima del flash effettivo confrontare manifest e backup, verificare gli offset
con flasher_args.json e la geometria compilata. Secure cfg separato, non
sovrascrivere una partizione già provisionata senza piano di recupero.
Una sola sessione USB di migrazione è l'obiettivo, non una garanzia: guasto
di bootstrap, credenziali o rollback può richiedere recupero fisico.

## 5. Sequenza prove dopo il caricamento (solo PC, SD sacrificabile)

1. Boot HOLD: nessun MSC/FAT esposto; stato UART e display, rete AP protetta,
   certificato valido e login HTTPS. Rifiuto login/CSRF/origine non valida.
2. Trial STA in rete separata, nuovo IP, login via STA, conferma e persistenza
   dopo reset; perdita Wi-Fi/ritorno AP. AP resta attivo, niente spegnimento
   automatico finché recovery non è dimostrato.
3. Bootstrap A: manutenzione, selezione A, riavvio esplicito, conferma via STA
   entro 120 s, acknowledge. Validare A prima di tentare B; se non c'è fallback
   valido un errore al primo bootstrap resta HOLD e richiede recupero USB.
4. Rilascio esplicito, MSC su PC, scrittura file sintetico, espulsione sicura
   Windows, consultazione, confronto SHA e NTU, report, stampa, ritorno USB.
5. Con USB_HOST attivo verificare rifiuto manutenzione/OTA. Solo dopo
   espulsione e consultazione PC: HOLD persistente, unmount e owner NONE.
6. OTA B con stessa chiave: upload interrotto, hash/firma/metadata errati,
   upload valido, nessuna selezione prima del comando separato di riavvio.
   Verificare avvio B, stato PENDING, conferma e acknowledge, rilascio esplicito.
7. OTA di prova successiva senza conferma: rollback, stato e riconciliazione,
   mantenimento HOLD. Verificare anche reboot/power loss in fasi controllate.
8. LCD/LED/consumi/heap e stack HTTPS+SMB, pulsante e recovery; archiviazione
   FieldTest e SMB di prova su share dedicata; nessun dato Hach reale.

Non usare la prova PC come evidenza di rilascio cache del TL2310. Chiusura e
backup produttivi, integrità CSV con host Hach, conformità visiva completa,
spegnimento AP automatico e tutte le prove fisiche rimangono da validare.
