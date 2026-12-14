# C3.0 — Inventario route e dipendenze (11/12/2026)

Baseline documentale `1695f5d`; branch feature/firmware-foundation. Inventario da sorgente GitHub: main.cpp (route HTTP legacy), secure_https_probe.inc (route HTTPS), field_api.inc, field_admin.inc, field_settings.inc, field_device_settings.inc, field_archive_api.inc, field_smb.inc, probe_ota.inc, report-manager/field/device.js, secure_admin_page.hpp. Non è verifica runtime.

| Metodo e route (percorsi raggruppati) | Situazione attuale | Contratto c3 |
|---|---|---|
| GET /, /report, /admin.js | Pagine locali/asset | Locali; setup separato, nessun segreto |
| GET /api/status | Stato campo con guardia locale in c2 | Operatore configurato, status redatto |
| GET /api/field/list, /api/field/file | X-Field-Read, ownership, revisione file | Operatore, stesse guardie |
| GET /api/field/settings | In c2 admin | Operatore: solo parametri analitici necessari, mai segreti |
| POST /api/field/settings | Admin, header draft, revisione | Admin, CSRF, guardie esistenti |
| GET/POST /api/field/device-settings | Admin | Admin, CSRF per POST |
| GET /diagnostics | Admin in c2 | Admin; niente segreti |
| POST /api/consult, /api/return | Admin; solo handoff sperimentale PC, conferma esplicita | Conservare admin + eleggibilità test finché handoff produttivo non validato. Operatore solo dopo integrazione sicura |
| POST /api/field/archive-test, /api/field/smb-test | Admin e FieldTest, revisione e marker | Admin + eleggibilità test; non equivalgono a workflow produttivo |
| POST /api/field/smb-config-test | Credenziali RAM only, admin | Admin, AP diretto + eleggibilità test |
| GET /api/files/download | Fixture legacy POC.CSV | Non registrare in c3 |
| POST /api/field/network-test | Trial legacy RAM only | Non registrare in c3 |
| POST /api/admin/setup | Nuova route, non esistente | Factory non configurata, AP protetto e CSRF pre-login |
| POST /api/admin/login | c2 token 64 hex, digest e cookie Secure | Admin login configurato, stesso-origin e CSRF pre-login; KDF salata, rate limit, nuova sessione |
| GET /api/admin/status | Sessione admin | Admin |
| POST /api/admin/logout | Sessione + CSRF | Admin, revoca |
| POST /api/admin/network/trial, /api/admin/network/cancel | Admin HTTPS | Admin + AP diretto, CSRF; rollback interno autonomo |
| POST /api/admin/network/confirm | Admin, STA reale, matching trial | Admin + STA effettiva, CSRF e prova attiva |
| POST /api/admin/tls/stage, /api/admin/tls/confirm, /api/admin/tls/cancel | Solo c2 | Non registrare in c3 |
| GET /api/admin/firmware | Admin | Admin |
| POST /api/admin/firmware/{maintenance,upload,cancel,reboot,confirm,acknowledge,release} | STA admin, lease e interlock secondo azione | Conservare STA admin, CSRF, lease, HOLD e tutte le guardie |

Le future route produttive di chiusura/archiviazione/ritorno sono da implementare e classificare esplicitamente; non esiste ancora un endpoint di chiusura produttiva. Nessun accesso anonimo a mutazioni test. Il modello `firmware/main/c3_access_policy.hpp` non registra route e non modifica il firmware in esecuzione. Accesso sconosciuto o metodo diverso: DENY. Classificazione su path esatto, esclusa query, da verificare nell'adapter. Sessione operatore non identifica una persona. Facts affidabili devono essere prodotti dall'adapter, non dal client: verifica destinazione socket non prova da sola l'interfaccia d'ingresso, soprattutto su AP/STA; segmentazione IT indispensabile. Un token pre-login non deve conferire privilegi. CSRF non autentica la LAN. Tutti gli interlock restano indipendenti dalla policy.

## Dipendenze e blocchi di integrazione
- Kconfig: SMART_USB_OTA_INTEGRATED dipende oggi da SMART_USB_SIGNED_OTA_PROBE **e** SMART_USB_HTTPS_PROBE; quest'ultimo dipende dal secure store. Non basta cambiare porta/URL. Separare coordinatore OTA integrato e trasporto, mantenendo distinti i profili c2/c3.
- main.cpp: guardie compile-time di storage, HOLD, MSC, field_admin, server e boot; non attivare c3 con flag PoC HTTP legacy. CMake genera bundle web da sorgente e usa componenti HTTPS/NVS/efuse: per c3 distinguere dipendenza di build da requisito runtime.
- sdkconfig.ota-integrated.defaults: attiva TLS, HMAC probe, handoff PC, LCD, LED, pulsante e FieldTest; conservare stack 12288 e layout A/B. CI firma effimera, target ESP-IDF 5.5.4 fissato. Conservare c2.
- admin_session.hpp: riusabile come stato sessione, attualmente dipende dall'helper wipe_secret in secure_sta_record.hpp (non implica NVS HMAC). Cookie __Host- con Secure non funziona come tale su HTTP; definire nuovo cookie/sessione c3 senza dichiarare equivalenza TLS.
- network_policy.hpp oggi ripristina automaticamente AP quando STA assente. SPEC 04 richiede recovery manuale in funzionamento configurato; mantenere setup factory e trial distinti. Non disattivare AP prima di prova/persistenza.
- field_device_settings e field_settings: separare GET analitico da salvataggio admin; verificare schema e redazione prima di esposizione. device.js usa route test e TLS; adattare UI e test per c3 senza fallback legacy.
- Pulsante: mappa 3–<10 s ritorno senza archiviare; >=10 s setup. Conflitto recovery 5 s già registrato nella SPEC 04, nessuna modifica ora.
- Archiviazione e SMB: solo FieldTest; configurazione SMB oggi RAM-only. L'integrazione produttiva richiede contratto SPEC 01/02, non semplice rinomina endpoint.
- Baseline CI c2 storica 48850406991: 5/5 success secondo handoff. SHA locale candidato fisico da confermare dall'operatore; nessun accesso hardware in questa sessione.

## Aggiornamento SPEC 05 — recupero storage

`POST /api/admin/storage/recover-test`: admin locale, CSRF, esplicita ispezione offline. Su RELEASED+CONSULTING con identità PC durevole della stessa immagine e OTA READY, unico recupero e ritorno USB dopo verifica/unmount/CLEAN/CID. Su HOLD legacy resta vincolo AP e non rilascia HOLD. Nessun nuovo endpoint; OTA invariata. Lo status distingue `maintenance_hold` da `storage_recovery_required` e `storage_recovery_result`. Nessuna attivazione automatica su FAT non verificato.


### SPEC 07 — timeout candidato

- POST `/api/operator/activity`: operatore LAN, challenge monouso, revisione corrente, header `X-C3-Activity: operator`, nessun body; rate limit globale 10 s; non concede ownership.
- POST `/api/admin/storage/timeout`: admin, CSRF, JSON `{minutes: 0|5|10|15|30|60}`, NVS `c3_config/consult_timeout`, rilettura; default 15 min.
- GET `/api/status`: minuti, secondi residui, validità e stato timer; polling non rinnova. Ritorno tramite coordinatore esistente, mai archiviazione implicita.


SPEC 06 trial: POST `/api/admin/firmware/accept` e `/api/admin/firmware/restore` = ADMIN_STA_WRITE, sessione/CSRF e conferma esplicita, server capability e verifica slot/digest. Restore solo coppia compatibile attestata, HOLD quiescente e safe eject PC se necessario; intent durevole prima di selezione. Accept non rilascia HOLD né riavvia. Accettazione ponte senza rollback è eccezione esplicita, non prova funzionale completa. Durante staging entrambe le route restano DENY.
