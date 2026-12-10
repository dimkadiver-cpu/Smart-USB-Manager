# Collaudo concentrato — firmware integrato (10/12/2026)

Candidato, non rilascio operativo. Non confondere build/CI con compatibilità TL2310. Tutte le prove di scrittura avvengono con microSD FAT32 sacrificabile, PC e dati sintetici. Nessuna credenziale aziendale o SMB reale prima dell'autorizzazione IT e sicurezza definitiva.

## Preparazione Windows (ESP-IDF CMD 5.5.4)
Conservare il BIN e flash_args della PoC funzionante fuori dal repo, non pubblicare password/sdconfig. Controllare git status e aggiornare fast-forward. Il firmware originale rimane nel backup verificato. Non fare erase-flash.

La build estesa è già installata e avviata (vedere HANDOFF). Non ricompilare senza motivo. Per riprodurla, dopo CI verde e salvataggio della build funzionante:
```cmd
cd /d "%USERPROFILE%\Smart-USB-Manager\firmware"
git status --short
git pull --ff-only
git clone --depth 1 --branch libsmb2-6.2 https://github.com/sahlberg/libsmb2.git "%USERPROFILE%\libsmb2"
git -C "%USERPROFILE%\libsmb2" rev-parse HEAD
copy /Y tools\libsmb2-probe.cmake "%USERPROFILE%\libsmb2\CMakeLists.txt"
if not exist sdkconfig.local copy sdkconfig sdkconfig.local
idf.py -B build-field -D SDKCONFIG=sdkconfig.local -D SMARTUSB_SMB_TEST=ON -D EXTRA_COMPONENT_DIRS="%USERPROFILE%\libsmb2" menuconfig
```

Verificare commit libsmb2 = d67e213a5c4e7e4969fd81f0b95e4ca5831fbba1. Non riclonare/sovrascrivere sdkconfig.local se già presenti: ispezionare prima. Menu Smart USB Manager - laboratory PoC: AP password temporanea, handoff PC, archive test. LCD/LED solo se pinout/revisione confermati. Lasciare SSID/SMB credenziali vuoti: configurabili in RAM dalla pagina Impostazioni. Nessun segreto reale. Salvare e compilare:
```cmd
idf.py -B build-field -D SDKCONFIG=sdkconfig.local -D SMARTUSB_SMB_TEST=ON -D EXTRA_COMPONENT_DIRS="%USERPROFILE%\libsmb2" build
idf.py -B build-field -D SDKCONFIG=sdkconfig.local -D SMARTUSB_SMB_TEST=ON -D EXTRA_COMPONENT_DIRS="%USERPROFILE%\libsmb2" size
git diff -- dependencies.lock
```
Se il lock cambia, verificare dipendenze risolte rispetto alla baseline; l'aggiunta del componente opzionale può cambiare manifest_hash. Non committare automaticamente. Se build fallisce, conservare output, non flashare; la PoC funzionante è fallback. Registrare SHA-256 dei BIN locali. Flash solo su autorizzazione, BOOT/COM verificata, senza SD:
```cmd
idf.py -B build-field -D SDKCONFIG=sdkconfig.local -D SMARTUSB_SMB_TEST=ON -D EXTRA_COMPONENT_DIRS="%USERPROFILE%\libsmb2" -p COM3 flash
```

## Una sessione, raccolta evidenze

| Prova | Passo | Criterio di verifica |
|---|---|---|
| A | Senza SD, collegarsi a SmartUSB-PoC, aprire http://192.168.4.1/ | UI, API status, errore SD atteso, nessun reset |
| B | LCD/LED (solo opzione autorizzata) | IP/stato leggibile, colori coerenti, nessuna anomalia USB |
| C | Menu ingranaggio, rete WPA2 test e bozza report | DHCP e STA connessa reali; salva/carica bozza dopo riavvio; admin negato da STA |
| D | FAT32 dedicata, PC: creare logger/POC.CSV e Backup/sentinel.csv | Append, hash, espulsione, nuova enumerazione e integrità |
| E | PC espulso in sicurezza, AP diretta e password test nel pannello, Consulta misure | FIRMWARE solo dopo successo effettivo, CSV e hash uguali, nessun accesso in USB_HOST |
| F | Elaborazione report e archivio | QC, duplicati, ID/NTU, copia, stampa, cumulativo, copie corrette e ricerca; confronto con CSV sintetico |
| G | Ritorno in acquisizione da AP | USB disponibile, nuova scrittura e hash, richieste obsolete negate |
| H | Chiusura isolata | FieldTest/Backup contiene originali e cumulativo, FieldTest/logger vuoto, retry stesso job non duplica |
| I | SMB isolato | Connessione autorizzata, copia e verifica, seconda esecuzione non riscrive identici, conflitto si ferma, originali locali intatti |
| J | TL2310 | Dopo prerequisiti PC: solo acquisizione non produttiva, confronto record e hash; nessun handoff senza dimostrazione del rilascio host |

Per H, predisporre sulla SD da Windows FieldTest/ENABLE-TEST.txt con esattamente SMARTUSB-FIELD-TEST seguito da LF, senza BOM; FieldTest/logger con copie sintetiche. Importare gli stessi CSV da PC, senza correzioni, indicare mese test/operatore/data e codice lavoro. Il motore conserva work/<job> come evidenza: non è il formato archivio produttivo. Non collegare questa prova al logger reale. Per I usare share dedicata e account temporaneo limitato; solo SMB3 signing+cifratura. Se rete reale o share non autorizzate, segnare BLOCKED e non connettere.

Registrare per ogni prova commit, hash BIN, modello/revisione, SD, orario, stato JSON, osservazioni e PASS/FAIL/PARTIAL/BLOCKED. Un unico feedback complessivo. Stop su corruzione, perdita, reset, owner in errore o alimentazione anomala. Non dichiarare gate PASS da questa checklist se mancano i criteri completi in hardware/gates.md.
