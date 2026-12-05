# Phase A — pre-hardware evidence

Date: 2026-12-05. Base main efc0c28621a97066eb03a7086a0629c2b0926341. Branch feature/firmware-foundation. Phase A started; **exit criteria not met without real ESP-IDF build**. No merge, mockup/spec/plan changes or production features.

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

## Status

| Work | Status | Evidence / remaining |
|---|---|---|
| A1 source review, candidate pinout and single project | PARTIAL | See firmware README; versions pinned in manifest; build/lock missing locally |
| Native coordinator | PASS | 9 test groups, UBSan, compiler warnings as errors |
| A2 USB/SD/Wi-Fi/web PoC | PARTIAL | Candidate source written, target build and physical behavior not yet verified |
| Recovery acceptance examples | PASS (model only) | 5 unittest tests; no actual recovery engine |
| A3 SMB source/license review | PARTIAL | Upstream pinned candidate, separate compile command, no compile evidence locally |
| A3 hardware checklist/flash | PREPARED | hardware/gates.md; all physical gates pending |
| ESP-IDF target build, size, BIN, hashes, dependency lock | BLOCKED locally | idf.py absent; git ls-remote failed DNS (Could not resolve host: github.com). CI configured; only actual logs/artifacts can establish success |
| SMB compile | BLOCKED locally | Same toolchain/network limits; independent CI job |
| Hardware | BLOCKED / NOT-RUN | No board, no TL2310 or authorized SMB share in this environment |

Known limits: PoC uses full driver teardown/reinit rather than mount-point setter because pinned library does not propagate helper failure. Human safe-eject required; no host-cache proof. Handoff disabled by default; no real data. HTTP synchronous, fixed download fixture, local disposable AP credentials only. No fake production adapter. Firmware build may expose API/config errors; resolve from actual compiler output before flash. Dependency lock must come from real component resolution. No production authorization.

Next: inspect actual CI job results, resolve errors if any, commit generated lock, repeat build with lock and record size/hash/artefacts. Then physical gate 1, PC gate 2/3 first; do not advance production C1–D while gates block.
