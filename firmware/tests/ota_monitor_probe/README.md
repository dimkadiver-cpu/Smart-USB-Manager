# P0 OTA monitor transport probe — synthetic, separate ESP-IDF project

**Compile-only in CI. Never flash the configured/signed Smart USB Manager dongle, a device containing laboratory data, or any device connected to the TL2310.** This project has a different app/partition layout, uses a disposable WPA2 AP and contains no OTA, SD, USB MSC, SMB, credential migration or real administration implementation. It must not be signed or published as a Smart USB Manager release. Use only a separate expendable ESP32-S3/T-Dongle-S3 bench board if one is available and explicitly authorized.

Purpose: exercise the exact ESP-IDF async request/body lifecycle, single worker, controller mailbox with a correlated deadline, 500 ms HTTP tick and actual existing LCD renderer. `bytes_consumed` means synthetic input consumed/discarded, not flash written; synthetic pull generates no network request. No simulation of a cryptographic success. Test does not replace signed C3/TLS/real OTA tests.

Build only (ESP-IDF v5.5.4):
```sh
idf.py -C firmware/tests/ota_monitor_probe -B /tmp/ota-monitor-probe-build -D SDKCONFIG=/tmp/ota-monitor-probe-sdkconfig build
```
No output BIN is published by CI. The project's NVS initialization can write to NVS, hence the spare-board requirement even though Wi-Fi settings use RAM and the worker never writes flash.

If the separate prototype is physically available, its UART log displays the temporary AP password; connect PC to AP (192.168.4.1). On a PC with Python 3, run `python firmware/tests/ota_monitor_probe/check.py http://192.168.4.1`. Observe LCD showing TEST 0…100 concurrently. Record report output, board type, SDK version, minimum heap/largest block and stack high-water marks; check LCD visually for liveness/flicker. Verify partial-body disconnect, slow/stalled sender and repeated cycles without socket exhaustion. Do not send real firmware or real CSV. Probe only accepts disposable synthetic sector-aligned data, and status is explicitly synthetic.

Remaining P0 evidence: resource costs of real TLS and OtaStage flash/crypto are not measured by this probe; no C3 security or storage interlock verification. If no spare board is available, do not overwrite the current installed app just for this probe. Keep physical evidence open and use a later authorized signed PC_TEST_ONLY integration candidate with all real guards for physical validation.
