# Integrazione test 10/12 — UI, LCD, rete

- La home è ora Report Manager integrato; /report alias e /diagnostics pagina PoC. Impostazioni report raggiungibili dalla navigazione; stato e comandi di consultazione/ritorno sulla pagina principale. Il pulsante di consultazione rimane esclusivamente PC dopo espulsione sicura. Nessun mockup demo con stati inventati.
- LCD ST7735 opzionale, default off; pin candidati CS4 MOSI3 CLK5 DC2 RST1 BL38, [riferimento scheda](https://github.com/esp-cpp/t-dongle-s3#t-dongle-s3-pin-configuration). Orientamento/offset/retroilluminazione non verificati fisicamente. Visualizza stato e IP, aggiornamento al boot e alle richieste HTTP. Non è il driver definitivo con luminosità/rotazione/pulsante.
- Configurazione STA WPA2 test con SSID/password/hostname via menuconfig locale; AP protetto rimane disponibile. DHCP, IP visibile. Non usare credenziali aziendali, non è ancora provisioning admin/HTTPS/NVS cifrata o supporto WPA enterprise. Nessuna connessione automatica a rete aziendale autorizzata.
- Nuova build e CI da verificare. Non sostituire PoC stabile se fallisce. Non dichiarare gate PASS.

## Provisioning di prova dal browser

Il pannello Impostazioni consente configurazione STA WPA2 e credenziali SMB temporanee in RAM senza ricompilare (serve build con SMB collegato). Richieste admin dal solo indirizzo AP locale e password AP di prova tramite header; scrittura bozza NVS e comandi di chiusura/SMB test protetti. Nessun segreto reale, nessuna persistenza delle credenziali, niente HTTPS o NVS cifrata: non è provisioning aziendale produttivo. Configurazione DHCP e status STA reali, AP resta attivo. Testare da due browser, da STA le operazioni admin devono essere respinte. Assenza rete non interrompe USB. Non attivare su rete aziendale prima di autorizzazione IT e sicurezza definitiva.
