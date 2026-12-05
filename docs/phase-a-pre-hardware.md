# Phase A — pre-hardware evidence

Date: 2026-12-05. Base main efc0c28621a97066eb03a7086a0629c2b0926341. Branch feature/firmware-foundation. **Phase A PRE-HARDWARE complete (software gate only).** Locked rebuild, AP-enabled link check and artifact download/hash validation passed in CI run 47544129199. Hardware gates remain NOT-RUN. No merge, mockup/spec/plan changes or production features.

## Executed locally (real native execution)

- GNU g++ Debian 14.2.0-19, 14.2.0. Command: g++ -std=c++17 -Wall -Wextra -Werror -pedantic -fsanitize=undefined -I. test_ownership.cpp -o test_ownership; ./test_ownership. Local source blob hashes match branch: ownership.hpp c84bbf7448f7803a06cf76980f82db66de476ded, test_ownership.cpp 2d00e10a5e70d92894bfee22ecddba0af02f62c8. Output:
```
PASS boot and acquisition deny FAT
PASS explicit host release required
PASS transition and conflict
PASS failed mount is sticky
PASS mismatched observation faults
PASS late and duplicate completions ignored
PASS serialized I/O and return
PASS failed return cannot revive USB
PASS unexpected fault blocks late events
```
- Python 3.13.5, python3 test_recovery_scenarios.py: 5 tests OK (case-insensitive collision, conflicting destination, missing vs explicit empty payload, fixed month, recovery oracles for five cut points). Blob 3a10c65c8a568de595f8dd683a3d5c49b5f731d4. These are synthetic acceptance examples, not tests of a real recovery implementation or FAT durability. No analytical schema or firmware archive feature was added.

## Initial CI evidence (2026-12-05)

- [Run 47537358469](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47537358469), source commit ce4424f89ffb1c032d561d6e9aeedbfe499f37e5: native-tests, esp32s3 (default and experimental), smb-compile-only all PASS.
- ESP-IDF v5.5.4, commit 735507283d5b2f9fb363a1901172dbd9e847945d; Xtensa GCC 14.2.0, toolchain esp-14.2.0_20260121; container digest sha256:b9f2d6ea1c19e0c9f7959bdb74a9e3c775642f9d0f3b841937c5fa3363db892b.
- Both original application BINs: 0x4e040 = 319552 bytes; image size 319433 bytes; app partition 0x177000 = 1536000 bytes, free 0x128fc0 = 1216448 bytes (79% per IDF). DIRAM static usage 62399/341760 bytes (18.26%); IRAM 16384/16384. These are linker/partition metrics, not runtime heap measurements. Both builds have blank AP password: Wi-Fi/HTTP may be optimized out at link time. A separate AP-enabled compile/link check was therefore required and subsequently passed (final CI below); it uses only a public throwaway test string and does not publish that binary.
- [Firmware artifact ZIP](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47537358469/artifacts/15940341249): 461670 bytes, SHA-256 5485486238e7b6975a02bd6940d54a7c4a45600b1a25b90c7cd638d6e97a0efa. [SMB log artifact ZIP](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47537358469/artifacts/15940206458): 15679 bytes, SHA-256 f6597dd9872227f37186beab707082f090fd655597bc4e580f01250454c26ce7. Retention 14 days. The digests are recorded from the Actions log and artifact metadata, not independently recomputed on the original ZIPs.
- libsmb2 static library SHA-256 df35e83c1ed28f46bbec44d6c782355c14c2d5681c8a504b192862d4703fc25c. Compile-only PASS; upstream warnings include unsigned comparison and implicit fallthrough. Not a linked/operational SMB client or security assessment.
- Actual generated dependencies.lock (1140 bytes) independently SHA-256 checked against the log: 0474fdbbc468e5f4af4ca4103f798df5ebe4a5ad8dee0affac0e64ac3a860e02. No invented hashes.
- Original file checksums from CI:

```text
1653617f6f4f0289a746b3c60fab0f5fafd195fb623cc6b127f56a251680832f  ./build-default/bootloader/bootloader.bin
0e11290e21347d14a39a6ad378895398511e37c73c6ab60492b861fc7a8d81c0  ./build-default/flash_args
651c5105600916b4d1bfd6f1c19617bc765f4b8e103c43a62088bef0b5b307f2  ./build-default/flasher_args.json
5295e8c42d6fb5f95e4e8a185932c6191d27cfc5078322475347e40e71af815a  ./build-default/partition_table/partition-table.bin
ac453a0223203939a8ad42d036b9e18b54f21df5038ee69163fced59f265808c  ./build-default/smart_usb_manager.bin
b10962528171d67a5640799b07a3bbf4ce40023f59bad571654c2e5a79596315  ./build-poc/bootloader/bootloader.bin
0e11290e21347d14a39a6ad378895398511e37c73c6ab60492b861fc7a8d81c0  ./build-poc/flash_args
651c5105600916b4d1bfd6f1c19617bc765f4b8e103c43a62088bef0b5b307f2  ./build-poc/flasher_args.json
5295e8c42d6fb5f95e4e8a185932c6191d27cfc5078322475347e40e71af815a  ./build-poc/partition_table/partition-table.bin
e2a8debbbcec85c7cb5eb04eb63195ae348d8db7d6ba3c4236b52b2c58940610  ./build-poc/smart_usb_manager.bin
3623567ce50a1d4cea139354bee9072175f079b64865ce27dbaa970e1dbd93b3  ./commit.txt
0474fdbbc468e5f4af4ca4103f798df5ebe4a5ad8dee0affac0e64ac3a860e02  ./dependencies.lock
6259cee7c496adebbd209060b09c76ccefdf6b2ccee0d46f959d135397951401  ./sdkconfig.ci-default
b9880f42807db251cb2c20e979b05475c00b82db85a1814de8bf76df3ae77513  ./sdkconfig.ci-poc
```

## Locked rebuild attempt (run 47542050802)

[CI run](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47542050802), commit 380d060c30fd60b08b1ecd95214dd20a59104cee: native tests PASS. Both embedded jobs failed with exit code 129 from the new git diff check: Git in the Docker build shell did not trust the mounted repository (checkout configured a temporary HOME). The ESP32-S3 job stopped before compiling; the SMB job compiled and generated liblibsmb2.a (SHA-256 72effb00ade575ccc8f2efb61628236a3384712b8b33bb731a0b9fe2fd8841f6), then failed the Git check. Its component manager also reported a manifest change with the extra component, resolving the same three versions. At that attempt there was no evidence that the primary locked build or AP-enabled variant passed; both subsequently passed in the final run.

Corrective action: explicitly trust only GITHUB_WORKSPACE in both container jobs, record the generated lock before checking changes, and compare the SMB probe's full resolved metadata except manifest_hash (the separate extra-component graph can change this hash). Restore the original lock after the probe and check the Git diff. The primary firmware still requires byte-for-byte unchanged lock. Independently recomputed the committed lock SHA-256 and Git blob hash locally: 0474fdbbc468e5f4af4ca4103f798df5ebe4a5ad8dee0affac0e64ac3a860e02 and 5133aff8ba79ed76da489b66ac2b35cb50dc7fd0 respectively (matches remote). No firmware source change. Corrected CI result subsequently passed (see final evidence below).

## Final locked CI evidence (run 47544129199)

[Successful run](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47544129199), tested source commit 76d8cc53fdab687f6b3a29c72f49b29b0be1e70c. All three jobs completed successfully. 9 native C++ test groups and 5 synthetic Python recovery tests passed. The primary lockfile stayed byte-for-byte unchanged; optional SMB probe resolved metadata matched the baseline (except manifest graph hash), then restored the baseline lock. All 14 listed file checksums passed before upload and after artifact download; uploaded and downloaded ZIP digest matched.

| Configuration | Application BIN (bytes) | App partition (bytes) | Static DIRAM (bytes) |
|---|---:|---:|---:|
| Default, AP disabled | 319552 | 1536000 | 62399 / 341760 |
| Experimental handoff, AP disabled | 319552 | 1536000 | 62399 / 341760 |
| AP-enabled compile/link check | 911152 | 1536000 | 116263 / 341760 |

AP-enabled image: 911029 bytes before BIN padding; 624848 bytes app partition free (40.68%); static DIRAM 34.02%; dedicated IRAM 16384/16384. Confirmed configuration CONFIG_SMART_USB_POC_HANDOFF=y and public compile-only AP string; linked symbols esp_wifi_start, httpd_start, esp_vfs_fat_sdmmc_mount all present. This third variant was not published as a binary. Build locally with a disposable password for physical HTTP testing. Runtime heap, stack, power, USB, SD/FAT and host behavior remain unmeasured.

- [Verified firmware ZIP](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47544129199/artifacts/15943186883), 479003 bytes, SHA-256 e18571e752a380497398eb284c774125d27dc922f0791d16da22264a8e7f926f (CI upload/download matched). Contains default and experimental blank-password BINs, flash parameters, lock, configs and logs; expires 2026-12-19, regenerate from pinned source and toolchain if needed.
- [SMB compile log ZIP](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47544129199/artifacts/15942308362), 15995 bytes, metadata SHA-256 6e333688ba0a0212e4e3e3577acb56cfb0cf35fa1057a739bad21bc840ed0062. Library archive SHA-256 7cd1876df98be075305fc09093219478abe17602c200ceca6889d87a7e09bc7a. Third-party warnings remain (unsigned comparison, implicit fallthrough); no SMB functionality or security approval.
- Reproducible dependency/toolchain baseline and successful rebuild, not a claim of bit-identical binaries across different commits or timestamps.
- Final checked file checksums:

```text
3e904a5a7f746a808f7ca8b3a2cce671ddfd7938955274487826a52f9685613a  ./build-default/bootloader/bootloader.bin
0e11290e21347d14a39a6ad378895398511e37c73c6ab60492b861fc7a8d81c0  ./build-default/flash_args
651c5105600916b4d1bfd6f1c19617bc765f4b8e103c43a62088bef0b5b307f2  ./build-default/flasher_args.json
5295e8c42d6fb5f95e4e8a185932c6191d27cfc5078322475347e40e71af815a  ./build-default/partition_table/partition-table.bin
5b72331cb60c76fd469eff63cb9dc4e074bb5d1d1060c57462f5b44b2ea27df8  ./build-default/smart_usb_manager.bin
673a1067cbe8103fb1efcbd0f821ba918e5c7817a36f94e96b7e3731dc96a91e  ./build-poc/bootloader/bootloader.bin
0e11290e21347d14a39a6ad378895398511e37c73c6ab60492b861fc7a8d81c0  ./build-poc/flash_args
651c5105600916b4d1bfd6f1c19617bc765f4b8e103c43a62088bef0b5b307f2  ./build-poc/flasher_args.json
5295e8c42d6fb5f95e4e8a185932c6191d27cfc5078322475347e40e71af815a  ./build-poc/partition_table/partition-table.bin
b69f476a4700982de6694219a090c2a1872d6c45906db3e3a8a4fc998220f247  ./build-poc/smart_usb_manager.bin
6f3a212de0b088fc0051fe396f89fc4a5584c5e7e3d17ed6d8cb75d0eb2400d1  ./commit.txt
0474fdbbc468e5f4af4ca4103f798df5ebe4a5ad8dee0affac0e64ac3a860e02  ./dependencies.lock
6259cee7c496adebbd209060b09c76ccefdf6b2ccee0d46f959d135397951401  ./sdkconfig.ci-default
b9880f42807db251cb2c20e979b05475c00b82db85a1814de8bf76df3ae77513  ./sdkconfig.ci-poc
```

## Status

| Work | Status | Evidence / remaining |
|---|---|---|
| A1 source review, candidate pinout and single project | PASS (build baseline) | Source review, locked versions, CI build; physical pin verification pending |
| Native coordinator | PASS | 9 test groups, UBSan, compiler warnings as errors |
| A2 USB/SD/Wi-Fi/web PoC | PASS (pre-hardware) | All three builds/link checks passed; physical behavior pending |
| Recovery acceptance examples | PASS (model only) | 5 unittest tests; no actual recovery engine |
| A3 SMB source/license review | PASS (compile only) | Pinned upstream library compiled in CI; license obligations before distribution |
| A3 hardware checklist/flash | PASS (documentation) | hardware/gates.md; all physical gates pending |
| ESP-IDF target build, size, BIN, hashes, dependency lock | PASS | Locked rebuild, size, hashes and downloaded artifact validated in CI; local toolchain unavailable |
| SMB compile | PASS (compile only) | Separate CI job; no real SMB connection |
| Hardware | BLOCKED / NOT-RUN | No board, no TL2310 or authorized SMB share in this environment |

Known limits: PoC uses full driver teardown/reinit rather than mount-point setter because pinned library does not propagate helper failure. Human safe-eject required; no host-cache proof. Handoff disabled by default; no real data. HTTP synchronous, fixed download fixture, local disposable AP credentials only. No fake production adapter. Full AP-enabled link check and locked rebuild passed. No production authorization.

Handoff: [current restart instructions](HANDOFF.md). Next: physical gate 1 (board revision, power and flash), PC gate 2/3 before TL2310 experiments, authorized SMB gate thereafter. Do not advance production C1–D while hardware gates block. See hardware/gates.md. No merge or production authorization.
