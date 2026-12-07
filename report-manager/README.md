# Report Manager — isolated browser core

Independent of the device, phase D preparatory work authorized 2026-12-07. Not a second firmware or PC application. No DOM/mockup changes, network calls, archive writes, production API, dependencies or actual laboratory CSVs in this directory.

- `src/tl2310.mjs`: strict observed 34-field TL2310 Italian header, four metadata records, BOM/CRLF and quoted CSV support. Unknown headers/row widths fail explicitly; unknown log types remain visible separately and block final output pending semantics. Record keys identify file and 1-based data record index, physical source line also retained. File key must be unique within the import; not yet a production revision identifier.
- `src/report.mjs`: pure grouping, exact decimal QC distance/ties and thresholds before rounding, LOQ, display, anomalies, stable ordering, explicit edits and candidate choices, inclusion, final row selection and button-copy text. Original fields never mutated. ID correction intents identify only Commento: and carry expected old value; not an archive API or physical write.
- No defaults for metrological settings. Caller supplies explicit QC identifiers/target/min/max (QC02 min optional), decimals, order and enabled flags/thresholds. No units setting. Sample and QC IDs compared exactly after external whitespace trim; leading zeros preserved. File order lexical by unique file key (stable fallback), record order within file. These are isolated technical choices, not a finalized cross-day policy. Duplicate IDs across files or days (or unknown date in a duplicate group) produce an unresolved scope issue and block final output, even though provisional candidates can be inspected. Unknown log records also block final output. No automatic grouping of blank IDs.
- Unit must be exactly NTU in the result column; Hach error and wrong/absent unit cannot be cleared by local ID/NTU edits. Missing/invalid numeric result can be corrected explicitly. Numeric parser accepts plain signed decimal text, up to 30 digits; no exponent, comma decimal or non-finite coercion. Exact base-10 arithmetic and half-away-from-zero rounding, 0–10 decimals (technical limits subject to lab confirmation). No negative-value metrological rejection rule assumed. Invalid timestamp retained as raw source with warning, not fabricated.
- No operator inference: both original Hach fields exposed separately. Report operator entered explicitly; cumulative v1 uses only this report operator. finalRows is an intermediate dataset, consumed by cumulative.mjs. Manual NTU retains original source timestamp and a manual flag; no new measurement time invented.
- Edits use recordKey; choices/exclusion keyed by current group key; stale references fail rather than silently selecting another row. UI must reconcile group selection after edits. No implicit result/ID fabrication. No physical persistence/recovery code.

## Test

```sh
node report-manager/tests/run.mjs
```

Node 22 test runner needs no packages. The synthetic CSV generator in tests uses the observed schema and invented values/IDs, including a 31-record shape fixture. The original upload was inspected locally (no sensitive CSV committed). All 24 tests passed in JavaScript isolate before commit and again in [Node 22 CI run 47818568090](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47818568090), tested commit `b631640e20dd53403d3e9717e9449df142fa39a4`. No browser or actual hardware run. The modules are native ESM for later browser integration; no frontend framework or package install.

Example:
```js
import { parseTl2310 } from "./src/tl2310.mjs";
import { buildReport, finalRows, copyIncluded } from "./src/report.mjs";
const file = parseTl2310(csvText, "unique-source.csv");
const report = buildReport([file], labSettings, { edits: [], choices: {}, excluded: [] });
const rows = finalRows(report); // throws on unresolved import/scope issues
const tsv = copyIncluded(report, "table");
```

Remaining: confirm operator measure mapping, actual QC/LOQ/decimal settings and duplicate scope, unobserved log/error variants, finalized closure payload/revision and integration of cumulative v1. Connect approved UI only after appropriate tests/gates; no production C1–D or hardware claims. See SPEC 02 v0.5 and handoff.

## Browser collaudo (2026-12-07)

Generate the offline, self-contained HTML from the original mockup CSS and the same two production-candidate core modules:

```sh
node report-manager/collab/build.mjs
```

Open `report-manager/dist/report-manager.html` locally. No server, no runtime dependency, no network/USB/SMB, no simulated archive and no persistence. The original approved mockup is unchanged; the test adapter reuses its style and measurement table, not its simulated device state. Use the explicit test settings button for demonstration only, or enter approved lab parameters. The report operator is entered explicitly. File selection replaces the current dataset; duplicate filenames rejected; 8 MiB/file temporary browser-test limit; strict UTF-8. Editing ID resets group choices/inclusions when regrouping; editing a result recomputes selection. Unknown logs or cross-file/day duplicate scope block final copy/print. Printing is marked COLLAUDO. No cumulative export or raw archive writes. Browser CI uses headless Chrome with synthetic files; it tests DOM behavior, not physical clipboard or printer. Real uploaded CSV parsed locally using the byte-identical parser (Git blob d9ac6ccc94b3caf1a149ece9017ebbfa147ba280): 31 records, 31 NTU, 26 nonempty IDs, 23 distinct IDs, 31 valid timestamps, zero errors. No real file or identifying data committed. Full actual-file browser run still to be performed by user. CI builds a downloadable HTML artifact.

Verified CI: [run 47819681294](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47819681294), source 51c6130d7a250acd48da406aadc65e50b39b0189: 24/24 core tests and headless Chrome UI test PASS. [Offline HTML artifact](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47819681294/artifacts/16058018843) (ZIP, expires 2027-01-06; regenerate locally with the build command). The actual CSV parser run was local Node, not the full browser UI. Physical clipboard, PDF/print layout and actual laboratory settings still require user validation.

Duplicate selector: display original candidate value first, followed by measurement date/time when valid; invalid candidates retain a short warning and are disabled. File/line remain internal and available as tooltip, not visible in the duplicate cell. No grouping or selection policy changes.

## Print layout (approved 2026-12-07)
Local test adapter: expand Intestazione e stampa, set laboratory/site/instrument/asset, optional local PNG/JPEG/WebP logo (1 MB), report date (local PC date initially), optional signature. Operator remains the explicit report operator field. Stampa / PDF opens an A4 preview; print/save PDF from that preview. Use A4 portrait, 100% scaling, disable browser headers/footers. CSS page margins 20 mm left, 10 mm other sides. Three header blocks, single 11 pt table (6 mm minimum rows), measured pagination with 3 mm tolerance, continuous numbering, final totals/LOQ/signature and page number. Unusually long rows that cannot fit a page are rejected, not truncated. No fixed 30-row limit. Print values exclusively finalRows; no persistence. Test version marked COLLAUDO. Physical printer validation remains necessary.

CI [47842331382](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47842331382), commit sorgente 3b143269f27ae64852761d5cab0df2c78d9a1f7b: 24/24 core PASS, Chromium PASS, PDF A4 30 righe/1 pagina e 75 righe/3 pagine PASS (tutti gli ID una sola volta, numerazione pagine e header presenti, limite sinistro del testo 57.0 pt, circa 20.1 mm). [Artefatto HTML ZIP](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47842331382/artifacts/16070212183), SHA-256 e3240750a9cbd1503430696a597f7dcbab628569b9ede58699cc78dc737242a5, verificato anche dopo download; scadenza 06/01/2027. Verifiche fisiche stampa/foratura ancora aperte.

Print refinement after user PDF review: minimum header height 20 mm, central title 19 pt, side text 11/12 pt, distinct date/operator band min 11 mm with additional vertical padding. Table and page margins unchanged. 30-row and multipage regression tests retained.

Print footer refinement approved for implementation 2026-12-07: 5 mm gap between table and final summary, 5 mm before optional signature. Page number and test notice at the bottom of every A4 sheet, including short reports. The 274 mm content height is applied only after natural-height pagination, preserving the 3 mm safety tolerance. No changes to header, table, or core. Browser/PDF regression checks include footer position.

CI finale footer V5: [run 47857056207](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47857056207), commit e31bcc7a2f25a4d3d892db15f6ad36d923eb8a24; core 24/24, Chromium e PDF 30/75 righe PASS, posizione numero pagina verificata su ogni foglio. Stampa fisica da verificare. Nessuna integrazione hardware.

V6 print refinement: signature gap increased from 5 to 10 mm; all other layout dimensions unchanged. Logo input accepts PNG, JPEG (.jpg/.jpeg) and WebP up to 1,000,000 bytes, validates decoding, preserves aspect ratio, and allows removal. Invalid/corrupt/oversized files leave the previous logo intact. Browser tests exercise real local file input; PDF regression checks image embedding on each page. Local preview only, no logo persistence until firmware integration.

V7: logo on its own row above laboratory and site, using the full left header block (12 mm tall, contain and left-aligned). Wide synthetic 165×35 image fixture models the aspect ratio observed in the user PDF; no user logo committed. Signature and margins unchanged. The prior V6 browser test failed at temporary Chrome directory cleanup (ENOTEMPTY); cleanup now retries. Re-run actual upload, pagination and PDF image regression.

V8: print logo layout configurable under Intestazione e stampa → Posizione logo: above laboratory/site (default, 12 mm band) or next to text (original 14×14 mm square box). Both preserve proportions; change without uploading again. No reserved space without a logo. Local settings only until device integration. Added browser and PDF coverage for both layouts, including square/wide synthetic images.

V8 CI [47860133146](https://github.com/dimkadiver-cpu/Smart-USB-Manager/actions/runs/47860133146), sorgente 8b09928cd509913184f630f0630369358a8871f6: 24/24 core, Chromium upload PNG/JPEG/WebP e cambio disposizione, PDF A4 con entrambe le posizioni su 30 e 75 risultati: PASS. Verifiche fisiche e configurazione persistente sul dispositivo restano aperte.

## Cumulative v1 (isolated core)
User approved V8 print layout and single report operator on 2026-12-07. `src/cumulative.mjs` exports `CUMULATIVE_HEADER` and `serializeCumulative(report, {operator, reportDate, site, asset})`. reportDate ISO YYYY-MM-DD. Serializes finalRows in their existing order, exact displayed NTU strings, header once, CRLF, semicolon, UTF-8 without BOM. Original selected measurement date/time retained even for manual correction; invalid source timestamp becomes two blank fields (technical proposal pending real integration confirmation). Sede/Cespite may be empty in collaudo; operator and report date required. This is a closure CSV, not a filesystem append function or production archive command. An empty selection produces only the header; the firmware contract still requires explicit confirmation of zero results. No changes to V8 UI or firmware; future integration must use authoritative confirmed metadata and enforce revision/idempotence/limits. Preserve YYYY-MM.csv and Originali/ layout. No deduplication between closures.

## Raw ID correction reference (isolated)
`src/raw-corrections.mjs` accepts `{fileKey, originalBytes, currentBytes, corrections}` and returns new UTF-8 bytes without writing files. Corrections come from buildReport; exact input bytes checked, file/record/expected comment validated. Shared CSV tokenizer optionally exposes original field spans. Only the Commento field span changes, including necessary escaping; preexisting quotes retained, all other fields/bytes unchanged. No-op returns byte-identical content. This is a reference for future firmware closure, not the production browser uploading rewritten raw files. Firmware revision, atomic/recoverable publication, memory limits and hardware validation remain open.

## Archive read-only test adapter
Select the Backup folder itself in Archivio (Chromium directory picker); expected paths Backup/YYYY/MM/YYYY-MM.csv and Backup/YYYY/MM/Originali/*.csv. Only file handles retained, each file read on demand; no writes or network. Month filter, original/cumulative previews (100 rows/page), original byte downloads, exact case-insensitive ID search in cumulative v1 only. All occurrences counted, first 500 displayed, explicit partial errors/cancellation. 8 MiB per file provisional limit; no archive generation/append or device access. Historical strings are not rounded or reinterpreted. `archive.mjs` is transport-independent; production must validate resource limits, ownership and cancellation. The existing V8 measurement and print flow remains unchanged.
