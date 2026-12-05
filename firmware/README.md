# Firmware foundation — PRE-HARDWARE (phase A)

**Only disposable test SD and isolated PC/AP. Not production firmware.**
No analytical parser, archiving, SMB network transfer, administrative panel, display, automatic return or mockup changes. One IDF project.

## Baseline and source review (2026-12-05)

- ESP-IDF **v5.5.4**, target esp32s3: [official guide](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/get-started/index.html).
- esp_tinyusb **2.4.0**: [registry](https://components.espressif.com/components/espressif/esp_tinyusb/versions/2.4.0/readme), [exact upstream commit](https://github.com/espressif/esp-usb/tree/7963dbeaddee8798cae953cbcd2f1dc48c7589bf/device/esp_tinyusb). Registry lists ESP-IDF >=5.0. Transitive TinyUSB candidate pinned **0.21.0~2** ([registry](https://components.espressif.com/components/espressif/tinyusb/versions/0.21.0~2/readme)). Compatibility was confirmed by the initial CI builds; the actual component-manager dependencies.lock is checked in. CI rebuilds with the lock, checks it remains unchanged and records the compiler/toolchain.
- [Official LILYGO standard board documentation](https://github.com/Xinyuan-LilyGO/T-Dongle-S3/blob/main/docs/en/t-dongle-s3/REAMDE.MD): nominal 16 MB quad SPI flash, 512 KB SRAM, no PSRAM. Candidate SDMMC CLK12/CMD16/D0 14/D1 17/D2 21/D3 18, APA102 DAT40/CLK39, BOOT0, QWIIC UART TX43/RX44, LCD ST7735 160x80. Confirm physical revision and electrical limits first. DIO flash configuration is a conservative candidate; LED and LCD not driven. No assumption about Hach port power.

## Why this handoff is experimental

The pinned tinyusb_msc_set_storage_mount_point implementation returns ESP_OK regardless of internal helper failure and can overwrite the logical mount point. Do not use it as a grant of FAT ownership. Disable automatic mount on USB events. Use one explicit lifecycle: after PC safe-eject acknowledgement, stop USB task/PHY, delete MSC storage (API rejects outstanding deferred writes), uninstall MSC, deinit SD host, then use a fresh ESP-IDF FAT mount with format disabled. Return closes all file handles, unmounts FAT, then reinitializes USB. Failures latch NONE/error; no automatic recovery or format. USB events only log, never grant ownership. A driver stop, zero pending device writes, or operator acknowledgement does not prove host cache persistence. The entire sequence, including driver-stop behavior, pending write races and re-enumeration, needs real PC validation before TL2310 experiments. Default build disables experimental handoff. No claim of safety for Hach. No access to existing production CSVs.

HTTP runs in one server task and SD I/O is serialized; commands are synchronous, so a response is the observed result, not a queued success. Status may wait behind a transfer or mount (known PoC limitation; no production timing guarantee). Download is a fixed test file /logger/POC.CSV, max 1 MiB, 4 KiB buffer, 15 s application check plus 5 s socket send timeout; no arbitrary paths, upload or mutation. Timeout is not a hard bound on hardware stalls. USB_HOST means stack installed and media made available, not that host has enumerated it. AP is test-only WPA2 with local disposable password, no production security claims. Disabled when password absent. The local password is in the test binary; do not commit sdkconfig, logs containing secrets or binaries configured with credentials. No automatic NVS erase.

## Build and tests on Windows

Install ESP-IDF v5.5.4 with the official Windows installer and use its ESP-IDF PowerShell/Command Prompt. Clone the existing branch (authenticate to private repo):

```powershell
git clone --branch feature/firmware-foundation https://github.com/dimkadiver-cpu/Smart-USB-Manager.git
cd Smart-USB-Manager\firmware
idf.py --version
idf.py set-target esp32s3
idf.py build
idf.py size
```

Record commit, IDF and compiler versions, log, generated dependencies.lock and SHA-256 for application BIN, bootloader, partition table, flasher_args.json and flash_args. CI publishes default and experimental variants without passwords; artifacts are not usable for web until a local test password is configured. A separate compile-only AP-enabled variant uses a public test value and checks that Wi-Fi, HTTP and FAT functions are linked; its binary is not published. For PC-only experimental test use idf.py menuconfig > Smart USB Manager - laboratory PoC: enable experimental handoff and choose a disposable 8–63 char AP password. Then idf.py build. Never use a real corporate credential. Save only non-secret evidence. Use same resolved lock for subsequent builds; verify CI and local lock before declaring reproducible.

Host native tests (Linux/WSL with g++ and Python 3.10+):
```bash
bash firmware/tests/run.sh
```

Optional separate libsmb2 compile, Linux/IDF shell with Git/network, from firmware:
```bash
bash tools/probe_smb.sh
```
This uses the same IDF project and upstream libsmb2 tag 6.2, commit d67e213a5c4e7e4969fd81f0b95e4ca5831fbba1; the compile-only adapter enumerates upstream ESP source files. No share connection, no integrated client, no product distribution. [Upstream COPYING](https://github.com/sahlberg/libsmb2/blob/d67e213a5c4e7e4969fd81f0b95e4ca5831fbba1/COPYING) separates LGPL-2.1-or-later library/include from BSD-2-Clause examples. Assess static-link redistribution/relinking obligations before release, do not change this repo's license. [ESP-IDF example](https://github.com/nopnop2002/esp-idf-smb-client) is precedent, not a build result.

## Flash and recover

See [hardware bring-up](../hardware/gates.md). Never erase-flash by default, do not flash before physical revision and backup of any irreplaceable data are checked. Test with disposable SD, separate from the laboratory. To enter ROM bootloader: hold BOOT while inserting into PC, release, locate COM port in Device Manager. From ESP-IDF shell: idf.py -p COMx flash (replace COMx with verified port). After flash disconnect/reconnect without holding BOOT. If USB MSC replaces USB Serial/JTAG, repeat BOOT procedure; do not assume COM port remains available. Diagnostics over UART0 TX43/RX44 with appropriate 3.3 V TTL and common GND, never 5 V or RS-232; alternatively HTTP /api/status if test AP enabled. Physical pins and procedure are pending gate 1.

## Evidence

Phase A software complete as of 2026-12-05. All jobs in [CI run 47544129199](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47544129199) passed, including unchanged lock, AP-enabled link check and artifact download/hash validation. Tested source `76d8cc53fdab687f6b3a29c72f49b29b0be1e70c`; subsequent handoff updates are documentation-only. Use [verified ZIP](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47544129199/artifacts/15943186883) before 2026-12-19, or regenerate with the pinned toolchain/lock. Its two published variants both have AP disabled; local AP-enabled PoC build is required for HTTP physical tests. Never use a production credential. Start with [handoff](../docs/HANDOFF.md) and gate 1 on PC when hardware arrives.

See [pre-hardware report](../docs/phase-a-pre-hardware.md). Build logs, sizes, hashes and artifact links are recorded there. Build success does not establish physical gates or production approval.
