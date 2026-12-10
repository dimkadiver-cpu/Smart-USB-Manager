# Integrazione test 10/12 — UI, LCD, rete

- La home è ora Report Manager integrato; /report alias e /diagnostics pagina PoC. Impostazioni report raggiungibili dalla navigazione; stato e comandi di consultazione/ritorno sulla pagina principale. Il pulsante di consultazione rimane esclusivamente PC dopo espulsione sicura. Nessun mockup demo con stati inventati.
- LCD ST7735 opzionale, default off; pin candidati CS4 MOSI3 CLK5 DC2 RST1 BL38, [riferimento scheda](https://github.com/esp-cpp/t-dongle-s3#t-dongle-s3-pin-configuration). Orientamento/offset/retroilluminazione non verificati fisicamente. Visualizza stato e IP, aggiornamento al boot e alle richieste HTTP. Non è il driver definitivo con luminosità/rotazione/pulsante.
- Configurazione STA WPA2 test con SSID/password/hostname via menuconfig locale; AP protetto rimane disponibile. DHCP, IP visibile. Non usare credenziali aziendali, non è ancora provisioning admin/HTTPS/NVS cifrata o supporto WPA enterprise. Nessuna connessione automatica a rete aziendale autorizzata.
- Nuova build e CI da verificare. Non sostituire PoC stabile se fallisce. Non dichiarare gate PASS.
