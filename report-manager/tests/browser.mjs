import {readFileSync,writeFileSync,mkdtempSync,rmSync} from "node:fs";
import {tmpdir} from "node:os";
import {join,resolve} from "node:path";
import {spawnSync,spawn} from "node:child_process";
import {setTimeout as delay} from "node:timers/promises";
import {HEADER} from "../src/tl2310.mjs";
const dir=mkdtempSync(join(tmpdir(),"report-browser-"));
try{
const page=join(dir,"test.html");
const fieldMode=process.env.FIELD_TEST==="1";
const built=fieldMode?spawnSync("python3",["firmware/tools/build_field_report.py",page],{stdio:"inherit"}):spawnSync(process.execPath,["report-manager/collab/build.mjs",page],{stdio:"inherit"});
if(built.status!==0)throw Error("Build failed");
const field=s=>/[",\r\n]/.test(s)?'"'+s.replaceAll('"','""')+'"':s;
const row=(id,val,unit="NTU")=>{const r=Array(34).fill("");Object.assign(r,{0:"2026/01/01 08:00:00",1:"Reading Log",2:val,3:unit,22:id});return r;};
const csv=[["TL2310"],["Numero di serie","SYNTHETIC"],["Location:","TEST"],["Versione strumento:","TEST"],HEADER,row("QC_10","9.5"),row("QC_10","9.9"),row("001","0.05"),row("","0.4"),row("BAD","1","FNU")].map(r=>r.map(field).join(",")).join("\r\n")+"\r\n";
const test=async function(csv,fieldMode){
 const assert=(cond,msg)=>{if(!cond)throw Error(msg);};
 const done=document.createElement("pre");done.id="browser-test-result";document.body.append(done);
 const startupFetch=globalThis.fetch;
 async function until(fn){for(let i=0;i<200;i++){if(fn())return;await new Promise(r=>setTimeout(r,10));}throw Error("field action timeout: "+fn.toString()+" | "+(typeof field!=="undefined"?JSON.stringify({owner:field.owner,status:!!field.status,lastRefreshError:field.lastRefreshError,secureBusy,secureRefreshing,secureCsrf:!!secureCsrf,phase:secureFirmware?.phase,can_begin:secureFirmware?.can_begin,category:activeSettingsCategory}):"standalone"));}
 try{
  // The field bundle now correctly hides the entire workspace until a
  // confirmed consultation. Exercise the visible DOM with a read-only
  // fixture before the shared analytical/UI checks; do not bypass visibility.
  if(fieldMode){
    assert(localStorage.getItem("smartusb.consult.draft.v1")===null,"obsolete consultation draft purged on startup");
    assert(localStorage.getItem("smartusb.test.unrelated")==="keep","unrelated browser data preserved");
    localStorage.removeItem("smartusb.test.unrelated");
    assert(!document.querySelector("#local-draft-restore")&&!document.querySelector("#local-draft-export")&&!document.querySelector("#local-draft-discard"),"no consultation draft controls");
    globalThis.fetch=async (url,options={})=>{
      const json=v=>new Response(JSON.stringify(v),{headers:{"Content-Type":"application/json"}});
      if(url==="/api/status")return json({owner:"FIRMWARE",busy:false,error:false,heap_free:240000,experimental_handoff:true,ap_active:true});
      if(url==="/api/field/list?scope=logger"||url==="/api/field/list?scope=archive"){
        assert(new Headers(options.headers).get("X-Field-Read")==="yes","fixture read header");
        return json({revision:"startup-fixture",entries:[]});
      }
      throw Error("Unexpected startup fixture request "+url);
    };
    await fieldRefresh();
    await until(()=>!field.loading&&!$("#field-load").disabled&&field.revision==="startup-fixture");
    assert(!$("#measurements-view .field-workspace").hidden&&$("#field-gate").hidden,"initial consultation visible");
  }
  $("#test-settings").click();
  await loadFiles([new File([csv],"synthetic.csv")]);
  assert(state.report.counts.raw===5,"raw count");assert(state.report.counts.anomalies===2,"anomalies");
  assert(state.report.rows[0].display==="9.90","QC selected");assert(state.report.rows[1].display==="<0.10","LOQ");
  assert($("#report-body").rows.length===4,"DOM row count");
  let sampleNumber=0;for(const [i,row] of state.report.rows.entries()){
    const tr=$("#report-body").rows[i];assert(tr.cells.length===9,"separate N°, analysis date, readings, technical details, editable notes and row actions columns");
    const expected=row.kind==="sample"&&row.id?String(++sampleNumber):"";
    assert(tr.cells[1].textContent===expected,"sample-only numbering; QC and missing ID blank");
  }
  const rowHeights=[...$("#report-body").rows].map(tr=>tr.getBoundingClientRect().height);
  assert(Math.max(...rowHeights)-Math.min(...rowHeights)<=1,"uniform consultation row heights");
  const pick=$("#report-body [data-pick]");assert(pick.options[0].textContent==="9.5 · 01/01/2026 08:00:00","compact candidate label");assert(pick.options[0].title==="synthetic.csv:6","source tooltip retained");assert(!pick.parentElement.textContent.includes("synthetic.csv"),"source hidden from visible duplicate selector");pick.selectedIndex=0;pick.dispatchEvent(new Event("change",{bubbles:true}));assert(state.report.rows[0].display==="9.50","manual duplicate");
  const include=$("#report-body [data-include]");include.click();assert(state.report.counts.included===1,"exclusion");
  selectColumn(1);assert(rangeText().includes("<0.10"),"copy range");
  const cell=$("#report-body [data-cell='2,0']");cell.dispatchEvent(new MouseEvent("dblclick",{bubbles:true}));const input=cell.querySelector("input");assert(input.getClientRects().length>0&&document.activeElement===input,"ID editor is visible and focused");input.value="002";
  if(fieldMode){await fieldRefresh();assert(document.activeElement===input&&input.value==="002","status polling preserves active ID editor");}
  input.dispatchEvent(new KeyboardEvent("keydown",{key:"Enter",bubbles:true}));assert(state.report.rows.some(r=>r.id==="002"&&r.valid),"ID edit");
  const editedRow=state.report.rows.findIndex(r=>r.id==="002");
  $("#report-body [data-cell='"+editedRow+",0']").dispatchEvent(new MouseEvent("dblclick",{bubbles:true}));
  const cancelledEditor=$("#report-body .cell-editor");assert(document.activeElement===cancelledEditor,"escape editor focused");cancelledEditor.value="CANCELLED";
  cancelledEditor.dispatchEvent(new KeyboardEvent("keydown",{key:"Escape",bubbles:true}));
  assert(state.report.rows.some(r=>r.id==="002"&&r.valid)&&!state.report.rows.some(r=>r.id==="CANCELLED"),"Escape preserves committed ID");
  $("#report-operator").value="TEST";$("#report-operator").dispatchEvent(new Event("input"));renderPrint();assert($("#print-area").textContent.includes("TEST"),"print operator");assert($("#print-area").textContent.includes("COLLAUDO")===!fieldMode,"print label only in standalone test");assert(!$("#print-preview").hidden&&$("#app").inert,"preview opens");assert($("#print-area .print-header h1").textContent==="TORBIDITÀ NTU","header title");assert(JSON.stringify([...$("#print-area .print-table tbody").rows].map(tr=>[tr.cells[1].textContent,tr.cells[2].textContent]))===JSON.stringify(finalRows(state.report).map(row=>[row.id,row.ntu])),"print final rows only and exact values");assert([...$("#print-area .print-table tbody").rows].some(tr=>tr.cells[2].textContent==="<0.10"),"print LOQ exact");$("#close-print").click();assert($("#print-preview").hidden&&!$("#app").inert,"preview closes");
  const beforeActions=state.report.corrections.length,oldConfirm=rowActionConfirm;
  let rowIndex=state.report.rows.findIndex(r=>r.id==="001");
  $("#report-body [data-row-menu='"+rowIndex+"']").click();assert(!rowMenu.hidden,"row menu opens");
  $('[data-row-action="duplicate"]').click();
  rowIndex=state.report.rows.findIndex(r=>r.copy);assert(rowIndex>=0&&state.report.rows[rowIndex].id==="001","copy independent even with identical ID");
  $("#report-body [data-cell='"+rowIndex+",0']").dispatchEvent(new MouseEvent("dblclick",{bubbles:true}));
  const copiedEditor=$("#report-body .cell-editor");copiedEditor.value="COPY";copiedEditor.dispatchEvent(new KeyboardEvent("keydown",{key:"Enter",bubbles:true}));
  assert(state.report.rows.some(r=>r.copy&&r.id==="COPY")&&state.report.corrections.length===beforeActions,"copy ID does not alter original corrections");
  rowIndex=state.report.rows.findIndex(r=>r.id==="COPY");rowActionConfirm=async()=>false;
  $("#report-body [data-row-menu='"+rowIndex+"']").click();$('[data-row-action="delete"]').click();await Promise.resolve();
  assert(state.report.rows.some(r=>r.id==="COPY"),"cancel row deletion");
  rowActionConfirm=async()=>true;$("#report-body [data-row-menu='"+rowIndex+"']").click();$('[data-row-action="delete"]').click();
  await until(()=>!state.report.rows.some(r=>r.id==="COPY"));assert(!copyIncluded(state.report,"table").includes("COPY"),"deleted copy absent from export");
  rowIndex=state.report.rows.findIndex(r=>r.id==="001");
  $("#report-body [data-row-menu='"+rowIndex+"']").click();$('[data-row-action="delete"]').click();
  await until(()=>!state.report.rows.some(r=>r.id==="001"));assert(state.report.counts.raw===5&&state.report.corrections.length===beforeActions,"delete source row preserves raw counts and corrections");
  rowActionConfirm=oldConfirm;
  $("#raw-files [data-raw]").click();assert($("#raw-preview").textContent.includes("Commento:"),"raw inspection");
  await loadFiles([new File(["bad"],"invalid.csv")]);assert(state.files.length===1&&$("#message").textContent.includes("rifiutata"),"atomic invalid import");
  await loadFiles([new File([csv],"a.csv"),new File([csv],"b.csv")]);assert(!$("#copy-table").disabled&&state.report.issues.length===0,"multi-file duplicates are selectable");assert(state.report.rows.some(r=>r.candidates.length>1),"alternative measures retained");assert([...document.querySelectorAll("#report-body tr")].every((tr,i)=>tr.querySelector(".analysis-date").textContent===(state.report.rows[i].selected.source.timestamp?.date.split("-").reverse().join("/")??"—")),"selected analysis date visible");
  const multiSource=state.report.rows.find(r=>r.kind==="sample"&&r.valid&&r.candidates.filter(c=>c.valid).length>1);
  assert(multiSource,"cross-file sample candidates");
  let originalIndex=state.report.rows.indexOf(multiSource);$("#report-body [data-row-menu='"+originalIndex+"']").click();$('[data-row-action="duplicate"]').click();
  let copyIndex=state.report.rows.findIndex(r=>r.copy),copyRow=state.report.rows[copyIndex];
  const alternative=multiSource.candidates.find(c=>c.valid&&c.recordKey!==multiSource.selected.recordKey);
  const copySelect=$("#report-body [data-pick='"+copyIndex+"']");assert(copySelect&&copySelect.options.length>1,"copy can select measured alternatives");
  copySelect.value=alternative.recordKey;copySelect.dispatchEvent(new Event("change",{bubbles:true}));
  copyRow=state.report.rows.find(r=>r.copy);assert(copyRow.copy.sourceKey===alternative.recordKey&&copyRow.selected.source.fileKey===alternative.source.fileKey&&copyRow.selected.resultText===alternative.resultText,"copy carries alternative source and value");
  assert(state.report.rows.find(r=>r.key===multiSource.key).selected.recordKey===multiSource.selected.recordKey,"original choice unaffected by copy");
  const source=parseTl2310(csv,"print.csv");
  function many(n){return {...source,records:Array.from({length:n},(_,i)=>({...source.records[2],key:JSON.stringify(["print.csv",i+1]),fileKey:"print.csv",recordIndex:i+1,sampleId:"SYN"+String(i+1).padStart(4,"0"),commentRaw:"SYN"+String(i+1).padStart(4,"0")}))};}
  state.files=[many(30)];state.scope="all";resetEdits();render();
  $("#print-company").value="LAB TEST";$("#print-site").value="SEDE TEST";$("#print-asset").value="CESPITE TEST";$("#print-date").value="2026-12-07";$("#show-report-date").checked=true;
  // Exercise the real file input with valid and invalid images, not just a data URL assignment.
  const canvas=document.createElement("canvas");canvas.width=165;canvas.height=35;
  const ctx=canvas.getContext("2d");ctx.fillStyle="#2165a4";ctx.fillRect(0,0,165,35);ctx.fillStyle="#fff";ctx.fillRect(10,10,20,20);
  async function uploadLogo(file){
    const dt=new DataTransfer();dt.items.add(file);$("#print-logo").files=dt.files;
    $("#print-logo").dispatchEvent(new Event("change",{bubbles:true}));
    for(let i=0;printLogoPending&&i<200;i++)await new Promise(ok=>setTimeout(ok,20));
    assert(!printLogoPending,"logo upload finished");
  }
  for(const [type,ext] of [["image/png","png"],["image/jpeg","jpg"],["image/webp","webp"]]){
    const blob=await new Promise(ok=>canvas.toBlob(ok,type));
    assert(blob&&blob.type===type,"fixture "+type);
    await uploadLogo(new File([blob],"test."+ext,{type}));
    assert(printLogo.startsWith("data:"+type+";base64,")&&$("#print-logo-status").textContent==="Logo caricato","upload "+type);
    renderPrint();const logo=$(".print-logo");await logo.decode();
    assert(logo.naturalWidth===165&&logo.naturalHeight===35&&getComputedStyle(logo).objectFit==="contain","visible undistorted "+type);
    assert(logo.parentElement.classList.contains("print-lab"),"logo inside first header cell");
    assert(getComputedStyle(logo).objectPosition==="50% 50%","centered containment");
    assert(document.querySelectorAll(".print-page").length===1,"30 rows with logo on one page");
    $("#close-print").click();
  }
  canvas.width=80;canvas.height=80;ctx.fillStyle="#2165a4";ctx.fillRect(0,0,80,80);
  const square=await new Promise(ok=>canvas.toBlob(ok,"image/png"));await uploadLogo(new File([square],"square.png",{type:"image/png"}));
  renderPrint();const squareLogo=$(".print-logo");await squareLogo.decode();
  assert(squareLogo.naturalWidth===80&&squareLogo.naturalHeight===80&&squareLogo.parentElement.classList.contains("print-lab"),"square logo in first cell");$("#close-print").click();
  const lastLogo=printLogo;
  await uploadLogo(new File(["invalid"],"bad.png",{type:"image/png"}));
  assert(printLogo===lastLogo,"corrupt image rejected");
  await uploadLogo(new File(["<svg/>"],"bad.svg",{type:"image/svg+xml"}));
  assert(printLogo===lastLogo,"unsupported image rejected");
  await uploadLogo(new File([new Uint8Array(1000001)],"large.png",{type:"image/png"}));
  assert(printLogo===lastLogo,"oversized image rejected");
  $("#remove-print-logo").click();assert(!printLogo&&$("#print-logo-status").textContent==="Nessun logo","logo removed");
  renderPrint();assert(!$(".print-logo"),"removed logo absent");assert(document.querySelectorAll(".print-page").length===1,"30 rows one page");assert($("#print-area .print-table tbody").rows.length===30,"30 rows printed");assert($("#print-area").textContent.includes("07/12/2026"),"date formatted");assert($("#print-area").textContent.includes("CESPITE TEST"),"asset");assert($(".print-meta-group:first-child").textContent.includes("LAB TEST")&&$(".print-meta-group:first-child").textContent.includes("SEDE TEST")&&$(".print-meta-group:nth-child(2)").textContent.includes("CESPITE TEST"),"two metadata columns");
  const p=$(".print-page"),content=$(".print-content");assert(Math.abs(content.getBoundingClientRect().left-p.getBoundingClientRect().left-20*96/25.4)<1,"20mm preview margin");assert(p.querySelector(".print-header").getBoundingClientRect().height>=20*96/25.4-1,"spacious header");assert(p.querySelector(".print-meta").getBoundingClientRect().height>=11*96/25.4-1,"spacious date operator band");
  const mm=96/25.4, bounds=el=>el.getBoundingClientRect();
  assert(bounds(p.querySelector(".print-summary")).top-bounds(p.querySelector(".print-table")).bottom>=5*mm-1,"summary gap 5 mm");
  assert(bounds(p.querySelector(".print-signoff")).top-bounds(p.querySelector(".print-summary")).bottom>=10*mm-1,"signature gap 10 mm");
  assert(Math.abs(bounds(p).bottom-bounds(p.querySelector(".print-bottom")).bottom-13*mm)<2,"page number at foot of sheet");
  $("#close-print").click();state.files=[many(75)];resetEdits();render();$("#print-signature").checked=false;renderPrint();
  const ps=[...document.querySelectorAll(".print-page")];assert(ps.length>=2,"75 rows paginate");assert(ps[0].querySelectorAll(".print-meta-group").length===2&&ps.slice(1).every(p=>!p.querySelector(".print-meta")),"identification only on first page, no empty band");assert(getComputedStyle(ps[0].querySelector(".print-meta-group:nth-child(2)")).textAlign==="right","instrument and asset right aligned");assert(ps.every(p=>p.querySelector(".print-table thead")),"repeated table header");assert(ps.every(p=>parseFloat(getComputedStyle(p.querySelector(".print-table tbody tr:last-child td")).borderBottomWidth)>0),"closed table bottom");assert(ps.slice(0,-1).every(p=>bounds(p.querySelector(".print-bottom")).top-bounds(p.querySelector(".print-table")).bottom<12*mm),"intermediate page uses available space");assert(ps.every(p=>Math.abs(bounds(p).bottom-bounds(p.querySelector(".print-bottom")).bottom-13*mm)<2),"page number at foot of every sheet");assert(document.querySelectorAll(".print-table tbody tr").length===75,"all rows retained");assert(document.querySelectorAll(".print-summary").length===1,"summary only at end");assert(!$(".print-signature"),"optional signature");assert(document.querySelectorAll(".print-signoff").length===1&&ps.at(-1).querySelector(".print-signoff"),"operator only on last page");assert(!$("#print-area").textContent.includes("Data report:"),"optional report date hidden");assert(ps.at(-1).querySelector(".print-number").textContent==="Pagina "+ps.length+" di "+ps.length,"page numbering");$("#close-print").click();
  $("#clear").click();assert(!state.files.length&&!$("#raw-preview").textContent&&!$("#print-area").textContent,"clear");
  // Local directory fixture: File handles only, no real filesystem writes.
  const archiveCsv=CUMULATIVE_HEADER.join(";")+"\r\n31/12/2025;09:00:00;0001;<0.100;DN;01/01/2026;LAB;T\r\n31/12/2025;09:01:00;0001;0.1200;DN;01/01/2026;LAB;T\r\n";
  function archivedFile(name,path,content){const f=new File([content],name);Object.defineProperty(f,"webkitRelativePath",{value:path});return f;}
  $("#tab-archive").click();assert(!$("#archive-view").hidden&&$("#measurements-view").hidden,"archive tab");
  if(fieldMode)await until(()=>!field.loading&&!$("#field-archive").disabled&&field.archiveRevision==="startup-fixture");
  selectArchiveFiles([archivedFile("2026-01.csv","Backup/2026/01/2026-01.csv",archiveCsv),archivedFile("Report.csv","Backup/2026/01/Originali/Report.csv",csv)]);
  assert($("#archive-files").rows.length===2,"archive list");
  assert($("#archive-results-wrap").hidden&&$("#archive-match-nav").hidden,"no empty search header");
  $("#archive-id").value="0001";await runArchiveSearch();assert($("#archive-results").rows.length===2,"all historic matches");assert($("#archive-results").rows[0].cells[3].textContent==="<0.100","historic precision retained");
  const match=$("#archive-preview-body .archive-match");assert(match&&match.cells[1].textContent==="09:00:00"&&match.cells[4].textContent==="DN","direct highlighted preview with original time and operator");
  await openArchiveMatch(1);assert($("#archive-preview-body .archive-match").cells[1].textContent==="09:01:00","next occurrence highlighted");
  if(fieldMode){
    const year=$("#field-months details[data-year='2026']"),month=$("#field-months details[data-month='2026-01']");
    assert(year.open&&month.open,"archive tree expanded");
    assert(year.querySelector("summary").firstElementChild.className==="archive-folder"&&year.querySelector("summary small").textContent.includes("mesi"),"folder and right-aligned count structure");
    assert(month.querySelector(".archive-branch")&&month.querySelector(".archive-file-name"),"uniform branch and file markup");
    assert([...month.querySelectorAll(".archive-file-actions button")].every(b=>b.querySelector("svg")&&!b.textContent.trim()&&b.getAttribute("aria-label")),"icon-only actions with accessible names");
  }
  await openArchivePreview("Backup/2026/01/2026-01.csv");assert($("#archive-preview-body tbody").rows.length===2,"cumulative preview");
  await openArchivePreview("Backup/2026/01/Originali/Report.csv");assert($("#archive-preview-body tbody").rows.length===5,"raw preview");
  $("#archive-close").click();assert($("#archive-preview").hidden,"preview closed");
  if(fieldMode)assert(!$("#field-months .archive-selected"),"closed preview clears file highlight");
  $("#archive-clear").click();assert(!archiveState.entries.length&&!$("#archive-results").rows.length,"archive cleared");
  $("#tab-measurements").click();assert(!$("#measurements-view").hidden,"measurements restored");
  if(fieldMode){
    let remoteOwner="USB_HOST",settingsValue=null,settingsRev="none",remoteRev="a123",reads=0,remoteSecure=false,secureLogin=false,remoteC3=false,c3LoginObserved=false,c3Timeout=0;
    let headerValue=null,headerRev="none",headerWrites=0;
    let logoBlob=new Blob([],{type:"image/jpeg"}),logoRev="none",logoWrites=0,logoReject=false;
    let remoteQualified=false,remoteMarker=false,closeRequests=0,otaFixture=null,releaseClock=false,statusUnavailable=false;
    let ordinaryConsults=0,ordinaryReturns=0;
    let otaHandoffCalls=0,rejectOtaHandoff=false;
    let manualComplete=null,pullCount=0,monitorUnavailable=false;
    const versionA="ota-l1-c3-123456789abc",versionB="ota-l1-c3-fedcba987654",versionPull="ota-l1-c3-0123456789ab";
    function monitorState(phase,{source="MANUAL",id="0000000000000001",seq=3,active=false,written=8192,target=versionB,cancel=false,error="NONE"}={}){
      otaFixture.monitor={schema:1,op_id:id,seq,active,source,running_version:otaFixture.version,target_version:target,
        phase,bytes_written:written,bytes_total:written===null?null:8192,percent:written===null?null:Math.floor(100*written/8192),error,cancel_requested:cancel};
    }
    let ntpFixture={mode:"dhcp",server:"",state:"WAITING",now:""},ntpWrites=0,ntpSyncs=0;
    const otaCalls=[];
    let deviceRev="device-1",deviceValues={valid:true,lcd_pwm:true,auto_refresh:true,led_ready:true,lcd_ready:true,lcd_normal:100,lcd_dim:20,timeout_seconds:60,power_save:false,led_enabled:true,led_brightness:2,rotated:false};
    const archivePath="Backup/2026/01/2026-01.csv",loggerPath="logger/test.csv";
    const entries={logger:[{path:loggerPath,size:new TextEncoder().encode(csv).length}],archive:[{path:archivePath,size:new TextEncoder().encode(archiveCsv).length}]};
    const json=(v,headers={})=>new Response(JSON.stringify(v),{headers:{"Content-Type":"application/json",...headers}});
    const originalFetch=globalThis.fetch,originalTimeout=AbortSignal.timeout;
    let lastTimeout=0;
    AbortSignal.timeout=function(ms){lastTimeout=ms;return originalTimeout.call(AbortSignal,ms);};
    globalThis.fetch=async (url,options={})=>{
      const headers=new Headers(options.headers);
      if(url==="/api/status"&&statusUnavailable)return new Response("",{status:503});
      if(url==="/api/status")return json({owner:remoteOwner,busy:false,error:false,heap_free:240000,experimental_handoff:true,ap_active:true,secure_admin:remoteSecure,c3_http:remoteC3,maintenance_hold:remoteSecure&&remoteOwner==="NONE",revision:remoteRev,operator_pc_ready:remoteQualified,pc_workflow:remoteMarker&&remoteOwner==="FIRMWARE",pc_trial_only:false,clock_ready:false,backup_history_known:true,backup_through:"2026-11"});
      if(url==="/api/c3/challenge"){
        assert(remoteC3&&headers.get("X-C3-Request")==="yes","C3 challenge");
        return json({configured:true,challenge:"c".repeat(64),hostname:"smartusb-test"});
      }
      if(url==="/api/admin/login"){
        assert(options.method==="POST"&&options.body===(remoteC3?"test1234":"a".repeat(64)),"secure login payload");
        if(remoteC3){
          assert(headers.get("X-C3-Challenge")==="c".repeat(64),"C3 login challenge");
          c3Timeout=lastTimeout;c3LoginObserved=true;
          assert(secureLoginPending&&$("#secure-login-form button[type=submit]").disabled,"C3 pending UI");
          const before=field.refreshSeq;await fieldRefresh();
          assert(field.refreshSeq===before,"no polling during C3 login");
        }
        secureLogin=true;return json({csrf:"b".repeat(64)});
      }
      if(url==="/api/admin/status")return secureLogin?json({ota:true,sta_ip:"192.168.10.2",result:"LOADED",trial:false,ap_retained:true,via_sta:true}):new Response("",{status:403});
      if(url==="/api/admin/backup/settings")return secureLogin?json({enabled:true,day:7,valid:true}):new Response("",{status:403});
      if(url==="/api/admin/ntp/settings"){
        assert(remoteC3&&secureLogin,"NTP settings admin");
        if(options.method==="POST"){
          assert(headers.get("X-CSRF-Token")==="b".repeat(64),"NTP mutation CSRF");
          const data=JSON.parse(options.body);
          assert(data.mode==="manual"&&data.server==="pool.ntp.org","explicit NTP source");
          ntpWrites++;ntpFixture={...data,state:"WAITING",now:""};
        }
        return json(ntpFixture);
      }
      if(url==="/api/admin/ntp/sync"){
        assert(remoteC3&&secureLogin&&headers.get("X-CSRF-Token")==="b".repeat(64)&&!options.body,"NTP resync admin");
        ntpSyncs++;ntpFixture={...ntpFixture,state:"SYNCED",now:"2026-12-13 22:00:00"};
        return json(ntpFixture);
      }
      if(url==="/api/admin/firmware"){
        if(monitorUnavailable)return new Response("",{status:503});
        return secureLogin?json(otaFixture||{version:"ota-l1-c1-abcdef0",running:0,selected:0,state:"READY",phase:"HOLD",lease:false,can_begin:true,can_release:true}):new Response("",{status:403});
      }
      if(url.startsWith("/api/admin/firmware/")){
        assert(otaFixture&&secureLogin&&options.method==="POST"&&headers.get("X-CSRF-Token")==="b".repeat(64),"OTA admin request");
        const action=url.split("/").at(-1);otaCalls.push(action);
        if(action==="release-check"){
          assert(!otaFixture.lease&&otaFixture.state==="READY","check before maintenance");
          return releaseClock?json({version:"ota-l1-c3-0123456789ab",sha256:"c".repeat(64),bytes:8192,different:true}):new Response("TLS_CLOCK_REQUIRED",{status:409});
        }
        if(action==="release-download"){
          assert(otaFixture.can_upload&&headers.get("X-OTA-Token")==="e".repeat(64)&&!options.body,"device pull no browser BIN");
          assert(headers.get("X-OTA-Release-Version")==="ota-l1-c3-0123456789ab"&&headers.get("X-OTA-Release-SHA256")==="c".repeat(64)&&headers.get("X-OTA-Release-Bytes")==="8192","release manifest bound to confirmation");
          ++pullCount;
          Object.assign(otaFixture,{phase:"RECEIVING",can_upload:false,can_reboot:false,can_cancel:true,bytes:0,sha256:""});
          monitorState("TRANSFERRING",{source:"GITHUB",id:(pullCount+1).toString(16).padStart(16,"0"),active:true,written:4096,target:versionPull});
          return new Response(JSON.stringify({accepted:true,op_id:otaFixture.monitor.op_id}),{status:202});
        }
        if(action==="cancel"){
          assert(otaFixture.can_cancel&&headers.get("X-OTA-Token")==="e".repeat(64),"cancel verified download");
          if(otaFixture.monitor?.active){
            assert(headers.get("X-OTA-Operation")===otaFixture.monitor.op_id,"active cancellation is operation-bound");
            otaFixture.monitor={...otaFixture.monitor,cancel_requested:true,seq:otaFixture.monitor.seq+1};
            return new Response("Requested",{status:202});
          }
          Object.assign(otaFixture,{state:"READY",phase:"HOLD",lease:false,can_begin:true,can_release:true,can_upload:false,can_reboot:false,can_cancel:false});
          if(otaFixture.monitor)otaFixture.monitor={...otaFixture.monitor,phase:"CANCELED",active:false,error:"CANCELED",seq:otaFixture.monitor.seq+1};
          return new Response("Canceled");
        }
        if(action==="maintenance"){
          assert(otaFixture.can_begin,"OTA maintenance permission");
          if(otaFixture.offline_ota_entry)assert(!headers.has("X-OTA-PC-Ejected"),"offline OTA does not invent PC ejection");
          if(remoteQualified&&remoteOwner==="FIRMWARE"){assert(headers.get("X-OTA-PC-Ejected")==="yes","qualified PC maintenance requires release confirmation");remoteOwner="NONE";}
          Object.assign(otaFixture,{phase:"HOLD",offline_ota_entry:false,can_begin:false,can_release:false,lease:true,can_upload:true,can_cancel:true});
          return json({token:"e".repeat(64)});
        }
        if(action==="upload"){
          assert(otaFixture.can_upload&&headers.get("X-OTA-Token")==="e".repeat(64)&&options.body.size===8192,"OTA verified upload");
          Object.assign(otaFixture,{phase:"RECEIVING",can_upload:false,can_reboot:false,can_cancel:true,bytes:0,sha256:""});
          monitorState("TRANSFERRING",{active:true,written:4096,target:null});
          await new Promise(resolve=>{manualComplete=resolve;});
          Object.assign(otaFixture,{phase:"VERIFIED",can_upload:false,can_reboot:true,bytes:8192,sha256:"a".repeat(64)});
          monitorState("VERIFIED",{seq:5});
          return new Response("Staged",{status:202});
        }
        if(action==="reboot"){
          assert(otaFixture.can_reboot&&headers.get("X-OTA-Token")==="e".repeat(64)&&headers.get("X-OTA-Confirm")==="reboot","OTA explicit reboot");
          Object.assign(otaFixture,{version:versionB,running:1,selected:1,state:"PENDING_UPDATE",phase:"PENDING_VERIFY",lease:false,can_reboot:false,can_cancel:false,can_confirm:true,remaining_s:100});
          monitorState("PENDING_VERIFY",{source:"UNKNOWN",id:null,seq:0,written:null});
          secureLogin=false;return new Response("Reboot");
        }
        if(action==="confirm"){
          assert(otaFixture.can_confirm&&headers.get("X-OTA-Confirm")==="confirm","OTA reconnect confirmation");
          Object.assign(otaFixture,{state:"CONFIRMED",phase:"VALID",can_confirm:false,can_ack:true,remaining_s:0});
          monitorState("CONFIRMED",{source:"UNKNOWN",id:null,seq:0,written:null});
          return new Response("VALID");
        }
        if(action==="acknowledge"){
          if(headers.get("X-OTA-Confirm")==="reconcile-known-serial"){
            assert(otaFixture.can_reconcile_serial&&headers.get("X-OTA-Image-SHA256")===otaFixture.running_sha256&&!options.body,"serial recovery bound to previously verified identity");
            Object.assign(otaFixture,{trial_identity:"MATCH",trial_phase:"SERIAL_RECONCILED",can_reconcile_serial:false,can_begin:true,can_release:true});
            return new Response("Serial image reconciled; HOLD retained");
          }
          assert(otaFixture.can_ack&&headers.get("X-OTA-Confirm")==="ack","OTA confirmed reconciliation");
          Object.assign(otaFixture,{state:"READY",phase:"HOLD",can_ack:false,can_begin:true,can_release:true});
          return new Response("Reconciled");
        }
        if(action==="release"){
          assert(otaFixture.can_release&&headers.get("X-OTA-Confirm")==="release","explicit release only");
          return new Response("SD unavailable or work unresolved; HOLD retained",{status:409});
        }
        if(action==="accept"){
          assert(otaFixture.can_accept&&headers.get("X-OTA-Confirm")===(otaFixture.trial_compatible?"accept":"accept-no-rollback"),"explicit trial acceptance");
          Object.assign(otaFixture,{trial_phase:"ACCEPTED",trial_compatible:false,can_accept:false,can_restore:false,can_begin:true,can_release:true});
          return new Response("Accepted");
        }
        if(action==="restore"){
          assert(otaFixture.can_restore&&otaFixture.trial_compatible&&headers.get("X-OTA-Confirm")==="restore"&&headers.get("X-OTA-PC-Ejected")==="yes","explicit verified previous restore");
          Object.assign(otaFixture,{trial_phase:"RESTORE_REQUESTED",can_restore:false,can_accept:false,can_begin:false,can_release:false});
          secureLogin=false;return new Response("Restore selected");
        }
        throw Error("Unexpected OTA action "+action);
      }
      if(url==="/api/admin/logout"){assert(headers.get("X-CSRF-Token")==="b".repeat(64),"secure logout token");secureLogin=false;return json({});}
      if(url==="/api/operator/challenge"){
        assert(remoteQualified&&headers.get("X-C3-Request")==="yes","qualified operator challenge");
        return json({challenge:"d".repeat(64)});
      }
      if(url==="/api/operator/consult"){
        assert(remoteQualified&&remoteOwner==="USB_HOST"&&headers.get("X-C3-Operator")==="d".repeat(64)&&headers.get("X-Field-Revision")===remoteRev,"operator consult token and revision");
        if(headers.get("X-C3-Host-Ready")==="yes"){
          assert(!secureLogin&&!remoteMarker&&!headers.has("X-CSRF-Token")&&!headers.has("X-PoC-Host-Ejected"),"markerless ordinary consultation, no admin or fake PC eject");
          ordinaryConsults++;remoteOwner="FIRMWARE";remoteRev="a124";return new Response("FAT mounted");
        }
        assert(secureLogin&&headers.get("X-PoC-Host-Ejected")==="yes","OTA internal PC safe eject");
        otaHandoffCalls++;
        if(rejectOtaHandoff)return new Response("Release not verified",{status:409});
        remoteOwner="FIRMWARE";remoteRev="a124";
        Object.assign(otaFixture,{can_prepare:false,can_begin:true});
        return new Response("FAT mounted");
      }
      if(url==="/api/operator/return"){
        assert(remoteQualified&&remoteOwner==="FIRMWARE"&&!secureLogin&&!remoteMarker&&headers.get("X-C3-Operator")==="d".repeat(64)&&headers.get("X-Field-Revision")===remoteRev&&!headers.has("X-CSRF-Token"),"markerless return without admin");
        ordinaryReturns++;remoteOwner="USB_HOST";return new Response("MSC restored");
      }
      if(url==="/api/operator/close"){
        assert(remoteQualified&&!remoteMarker&&!secureLogin&&headers.get("X-C3-Operator")==="d".repeat(64)&&!headers.has("X-CSRF-Token"),"markerless operator closure without admin");
        assert(headers.get("X-Field-Revision")===remoteRev,"current closure revision");
        const body=JSON.parse(options.body);
        assert(body.month==="2026-12"&&body.closureDate==="2026-12-13"&&body.dateConfirmed===true&&body.sources[0].name==="test.csv","confirmed date and sources");
        assert(body.payload.startsWith(CUMULATIVE_HEADER_V2.join(";")+"\r\n")&&!body.payload.includes(";Sede;"),"new month cumulative without site");
        closeRequests++;
        if(closeRequests===1)return new Response("CLOSURE_DATE_REQUIRED_OR_CHANGED",{status:409});
        remoteOwner="USB_HOST";return new Response("ARCHIVE_DONE_USB_RESTORED");
      }
      assert(headers.get("X-Field-Read")==="yes","explicit read header");
      if(url==="/api/field/settings"){
        if(headers.get("X-Field-Header")==="yes"){if(options.method==="POST"){assert(remoteC3&&secureLogin&&headers.get("X-CSRF-Token")==="b".repeat(64)&&headers.get("X-Field-Write")==="report-header","admin-only header write");if(headers.get("X-Config-Revision")!==headerRev)return new Response("stale",{status:409});headerValue=JSON.parse(options.body);headerRev="8765abcd";headerWrites++;}return json(headerValue,{"X-Config-Revision":headerRev});}
        if(headers.get("X-Field-Logo")==="yes"){
          if(options.method==="POST"){
            assert(remoteC3&&secureLogin&&headers.get("X-CSRF-Token")==="b".repeat(64)&&headers.get("X-Field-Write")==="report-logo","admin-only logo write");
            if(headers.get("X-Config-Revision")!==logoRev)return new Response("stale",{status:409});
            if(logoReject)return new Response("capacity",{status:507});
            assert(options.body.size<=8192,"bounded JPEG");
            assert(headers.get("X-Field-Logo-Action")===(options.body.size?"save":"remove"),"explicit logo action");
            logoBlob=options.body;logoRev=logoBlob.size?"1234abcd":"none";logoWrites++;
          }else assert(!headers.has("X-CSRF-Token"),"operator logo read");
          return new Response(logoBlob,{headers:{"Content-Type":"image/jpeg","X-Config-Revision":logoRev}});
        }
        if(options.method==="POST"){
          assert(headers.get("X-Field-Write")==="report-draft","explicit draft save");assert(remoteC3?headers.get("X-CSRF-Token")==="b".repeat(64):headers.get("X-Test-Admin")==="test-password","admin header");
          if(headers.get("X-Config-Revision")!==settingsRev)return new Response("stale",{status:409});
          settingsValue=JSON.parse(options.body);settingsRev="saved";return json(settingsValue,{"X-Config-Revision":settingsRev});
        }
        return json(settingsValue,{"X-Config-Revision":settingsRev});
      }
      if(url==="/api/field/device-settings"){
        assert(headers.get("X-Test-Admin")==="test-password","device admin header");
        if(options.method==="POST"){
          assert(headers.get("X-Field-Write")==="device-settings","explicit device save");
          if(headers.get("X-Config-Revision")!==deviceRev)return new Response("stale",{status:409});
          deviceValues={...deviceValues,...JSON.parse(options.body)};deviceRev="device-saved";
        }
        return json({...deviceValues,revision:deviceRev});
      }
      if(remoteOwner!=="FIRMWARE")return new Response("ownership",{status:409});
      if(url==="/api/field/list?scope=archive-months")return json({revision:remoteRev,entries:["2026-01"]});
      if(url==="/api/field/list?scope=archive&month=2026-01")return json({revision:remoteRev,entries:entries.archive,cumulative_schema:"legacy"});
      if(url.startsWith("/api/field/list?scope="))return json({revision:remoteRev,entries:entries[url.split("=")[1]]});
      if(url.startsWith("/api/field/file?id=")){
        if(headers.get("X-Field-Revision")!==remoteRev)return new Response("stale",{status:409});
        reads++;
        const id=url.split("=")[1];
        return new Response(id===fieldHex(loggerPath)?csv:archiveCsv);
      }
      throw Error("Unexpected request "+url);
    };
    try{
      const answer=appConfirm("Test annullamento");
      assert(operationDialog.open&&document.activeElement===$("#field-operation-cancel"),"app modal and safe focus");
      $("#field-operation-cancel").click();assert(await answer===false&&!operationDialog.open,"cancel modal");
      const monthAnswer=appMonth("Test mese","2026-12");
      $("#field-operation-accept").click();assert(await monthAnswer==="2026-12","month modal");
      gear.click();assert(settingsDialog.open,"single settings dialog opens");
      const expectedCategories=["Rete e connessione","Strumento","Comportamento","Display e LED","Personalizzazione","Backup SMB","Report Manager","Sistema e diagnostica","Firmware"];
      assert(categoryButtons.map(b=>b.textContent).join("|")===expectedCategories.join("|"),"approved settings category order");
      assert(!networkNotice.hidden&&draftPanel.hidden&&networkPanel.hidden,"network production notice without test controls");
      categoryButtons[1].click();assert(!instrumentSettings.hidden&&!draftPanel.hidden&&instrumentSettings.contains($("#print-instrument")),"instrument and shared draft");
      categoryButtons[3].click();assert(!devicePanel.hidden&&draftPanel.hidden,"separate device save");
      const devControls=$("#device-form .lab-files"),devFields=$("#dev-fields");
      assert(devControls.getBoundingClientRect().top-devFields.getBoundingClientRect().bottom>=10,"display fields/action gap");
      assert($("#dev-fields").disabled&&$("#dev-store").disabled,"device controls require real revision");
      $("#field-admin-key").value="test-password";
      $("#dev-load").click();await until(()=>!deviceBusy);
      assert(!$("#dev-fields").disabled&&!$("#dev-store").disabled&&$("#dev-normal").value==="100","device config loaded");
      $("#dev-normal").value="65";$("#dev-rotation").value="180";$("#dev-save").checked=true;
      $("#dev-led").value="7";$("#dev-normal").dispatchEvent(new Event("input",{bubbles:true}));
      assert($("#dev-preview-level").textContent==="65%"&&$("#dev-lcd-preview").style.transform==="rotate(180deg)","preview follows draft");
      $("#dev-store").click();await until(()=>!deviceBusy);
      assert(deviceValues.lcd_normal===65&&deviceValues.rotated&&deviceValues.power_save&&deviceValues.led_brightness===7,"device save with existing API");
      deviceRev="external";$("#dev-store").click();await until(()=>!deviceBusy);
      assert($("#dev-fields").disabled&&$("#dev-store").disabled&&$("#dev-msg").textContent.includes("409"),"device stale revision fails closed");
      $("#dev-load").click();await until(()=>!deviceBusy);
      assert(!$("#dev-store").disabled&&$("#dev-normal").value==="65","device recovery reload");
      categoryButtons[4].click();assert(brandingSettings.contains($("#print-company"))&&brandingSettings.contains($("#print-logo"))&&!draftPanel.hidden,"branding preserves controls");
      categoryButtons[5].click();assert(!backupSettings.hidden&&technicalPanel.hidden&&systemTests.contains(smbPanel)&&draftPanel.hidden,"backup availability explicit");
      categoryButtons[6].click();assert(reportSettings.contains($("#qc10"))&&reportSettings.contains($("#print-signature"))&&!draftPanel.hidden,"report fields and shared draft");
      const saveRect=$("#draft-save").getBoundingClientRect(),draftRect=draftPanel.getBoundingClientRect();
      assert(draftRect.bottom-saveRect.bottom>=10&&saveRect.left-draftRect.left>=10,"report save padding");
      categoryButtons[7].click();assert(!technicalPanel.hidden&&!networkPanel.hidden&&systemTests.contains(archiveTestPanel)&&systemTests.contains(smbPanel)&&!systemTests.open&&draftPanel.hidden,"diagnostic tests grouped and closed");
      for(const id of draftIds)assert(document.querySelectorAll("#"+id).length===1,"unique settings control "+id);
      $("#field-settings-close").click();assert(!settingsDialog.open,"settings dialog closes");
      await fieldRefresh();assert($("#field-load").disabled,"USB owner denies read control");
      assert(!$("#field-gate").hidden&&$("#field-gate-title").textContent==="Acquisizione in corso","acquisition state card");
      assert($("#measurements-view .field-workspace").hidden,"results hidden during acquisition");
      remoteOwner="FIRMWARE";await fieldRefresh();await until(()=>!field.loading&&!$("#field-load").disabled);
      assert($("#field-gate").hidden&&!$("#measurements-view .field-workspace").hidden,"consultation workspace");
      assert(!$("#field-load").disabled,"consultation enables read");assert(state.files.length===1&&state.files[0].fileKey==="test.csv"&&state.report.counts.raw===5,"device CSV import");
      const record=state.files[0].records[2];
      const rowIndex=state.report.rows.findIndex(r=>r.selected.recordKey===record.key);
      assert(rowIndex>=0,"device record row");
      $("#report-body [data-cell='"+rowIndex+",0']").dispatchEvent(new MouseEvent("dblclick",{bubbles:true}));
      const deviceEditor=$("#report-body .cell-editor");assert(document.activeElement===deviceEditor,"device ID editor focused");
      deviceEditor.value="FIXED";deviceEditor.dispatchEvent(new KeyboardEvent("keydown",{key:"Enter",bubbles:true}));
      assert(state.edits.get(record.key)?.id==="FIXED"&&state.report.rows.some(r=>r.id==="FIXED"),"ID edit on automatic device import");
      const correctedIndex=state.report.rows.findIndex(r=>r.id==="FIXED");
      $("#report-body [data-cell='"+correctedIndex+",1']").dispatchEvent(new MouseEvent("dblclick",{bubbles:true}));
      const ntuEditor=$("#report-body .cell-editor");assert(document.activeElement===ntuEditor,"device NTU editor focused");
      ntuEditor.value="3.0";ntuEditor.dispatchEvent(new KeyboardEvent("keydown",{key:"Enter",bubbles:true}));
      assert(state.edits.get(record.key)?.ntu==="3.0","NTU edit on device import");
      const copies=await fieldPrepareOriginals();assert(copies.length===1&&copies[0].count===1,"all original copies prepared");
      const corrected=parseTl2310(new TextDecoder().decode(copies[0].bytes),"test.csv");assert(corrected.records[2].sampleId==="FIXED"&&corrected.records[2].resultRaw===record.resultRaw,"raw ID correction does not change NTU");
      resetEdits();render();
      const before=reads;$("#tab-archive").click();await until(()=>!field.loading&&!$("#field-archive").disabled);assert(reads===before&&archiveState.entries.length===1,"lazy archive listing");assert($("#field-months details.month-card")&&$("#field-months [data-archive-open]"),"grouped monthly archive");
      $("#archive-id").value="0001";await runArchiveSearch();assert($("#archive-results").rows.length===2&&reads===before+2,"lazy search plus direct preview read");
      remoteRev="changed";await openArchivePreview(archivePath);assert($("#archive-preview-meta").textContent.includes("409"),"stale revision shown");
      $("#tab-measurements").click();assert(!field.loading&&state.files[0].fileKey==="test.csv","tab switch does not reread measurements");$("#draft-load").click();await until(()=>operationDialog.open);$("#field-operation-accept").click();await until(()=>!operationDialog.open&&!draftBusy);assert(!$("#draft-save").disabled,"draft loaded");
      $("#test-settings").click();$("#print-company").value="TEST DEVICE";$("#field-admin-key").value="test-password";
      $("#draft-save").click();await until(()=>!draftBusy);assert(settingsValue?.["print-company"]==="TEST DEVICE","draft persisted through API");
      $("#print-company").value="CHANGED";$("#draft-load").click();await until(()=>operationDialog.open);$("#field-operation-accept").click();await until(()=>!operationDialog.open&&!draftBusy);assert($("#print-company").value==="TEST DEVICE","draft reload");
      settingsRev="other";$("#draft-save").click();await until(()=>!draftBusy);assert($("#draft-save").disabled&&$("#draft-status").textContent.includes("409"),"stale config rejected");
      remoteSecure=true;remoteOwner="NONE";await fieldRefresh();
      gear.click();assert(!secureAuthPanel.hidden&&keyLabel.hidden&&settingsDialog.querySelector(".settings-grid").hidden,"secure settings login gate");
      $("#secure-credential").value="a".repeat(64);
      $("#secure-login-form").dispatchEvent(new Event("submit",{bubbles:true,cancelable:true}));
      await until(()=>!secureBusy&&!secureRefreshing&&secureFirmware?.state==="READY");
      assert(!settingsDialog.querySelector(".settings-grid").hidden&&testAdminHeaders()["X-CSRF-Token"]==="b".repeat(64),"secure session integrated");
      assert($("#settings-session-footer").contains($("#secure-logout"))&&!$("#settings-session-footer").hidden,"session shown in footer");
      categoryButtons[firmwareCategory].click();
      assert(!firmwareSettings.hidden&&!secureFirmwarePanel.hidden&&systemOperations.contains($("#secure-ota-release"))&&!$("#secure-ota-release").disabled,"release moved to System; OTA controls remain in Firmware");
      assert(!$("#field-ota-monitor")&&otaMonitorPanel.parentElement===firmwareSettings,"no monitor in operator workspace");
      assert($("#field-gate-title").textContent==="Manutenzione firmware","maintenance operator state");
      $("#secure-logout").click();await until(()=>!secureBusy&&!secureRefreshing&&!secureCsrf);
      assert(settingsDialog.querySelector(".settings-grid").hidden&&!secureLogin,"secure logout closes admin controls");
      $("#field-settings-close").click();
      remoteC3=true;settingsValue=null;settingsRev="none";await fieldRefresh();
      assert(reportSettingsOverride!==null&&settings().decimals===null&&draftRevision==="none","C3 auto load without admin, absent settings");
      await loadFiles([new File([csv],"c3-no-settings.csv")]);
      assert(state.report&&state.report.counts.included>0&&!state.report.issues.length&&state.report.warnings.length,"C3 report works without analytical settings");
      gear.click();
      const cred=$("#secure-credential");
      assert(cred.minLength===8&&cred.maxLength===63&&!cred.hasAttribute("pattern"),"C3 native password validation");
      const loginRect=settingsDialog.getBoundingClientRect(),passRect=cred.getBoundingClientRect(),loginAction=$("#secure-login-form button").getBoundingClientRect();
      assert(loginRect.height<Math.min(400,innerHeight-20)&&loginRect.width<=381&&loginAction.top-passRect.bottom>=10,"compact login and input/action separation");
      cred.value="test1234";
      $("#secure-login-form").requestSubmit();
      await until(()=>c3LoginObserved&&!secureBusy&&!secureRefreshing&&secureFirmware?.state==="READY");
      assert(c3Timeout===60000&&!secureLoginPending&&!settingsDialog.querySelector(".settings-grid").hidden,"C3 extended login timeout and unlocked settings");
      assert(ntpStatus?.mode==="dhcp"&&$("#ntp-server").disabled,"DHCP default, no implicit external server");
      categoryButtons[4].click();await until(()=>!logoBusy&&logoRevision==="none"&&!headerBusy&&headerRevision==="none");$("#header-title").value="TITOLO TEST";assert(printHeaderApplied["header-title"]==="TORBIDITÀ NTU","unsaved header isolated");$("#device-header-save").click();await until(()=>!headerBusy&&headerWrites===1);assert(printHeaderApplied["header-title"]==="TITOLO TEST","header persisted");$("#header-title").value="NON SALVATO";await headerLoad();assert($("#header-title").value==="TITOLO TEST","header reloaded");
      const logoFile=await new Promise(ok=>canvas.toBlob(ok,"image/png"));
      await uploadLogo(new File([logoFile],"brand.png",{type:"image/png"}));
      assert(logoDraft&&logoDraft.blob.size<=8192&&!printLogo,"logo draft not yet applied");
      $("#device-logo-save").click();await until(()=>!logoBusy&&logoWrites===1);
      const confirmedLogo=printLogo;assert(confirmedLogo.startsWith("data:image/jpeg;base64,")&&logoRevision==="1234abcd","logo persisted and applied");
      printLogo="";await logoLoad();assert(printLogo===confirmedLogo,"logo automatically reloaded from device");
      const priorReportOperator=$("#report-operator").value;$("#report-operator").value="TEST";
      renderPrint();assert($(".print-logo").src===confirmedLogo,"persisted logo used in PDF preview");$("#close-print").click();$("#report-operator").value=priorReportOperator;
      ctx.fillStyle="#a04020";ctx.fillRect(0,0,canvas.width,canvas.height);
      const replacementLogo=await new Promise(ok=>canvas.toBlob(ok,"image/png"));
      await uploadLogo(new File([replacementLogo],"replacement.png",{type:"image/png"}));
      logoReject=true;$("#device-logo-save").click();await until(()=>!logoBusy&&logoRevision==="1234abcd");
      assert(printLogo===confirmedLogo&&logoWrites===1,"capacity failure preserves confirmed logo");logoReject=false;
      $("#remove-print-logo").click();await until(()=>operationDialog.open);$("#field-operation-accept").click();
      await until(()=>!logoBusy&&logoWrites===2);assert(!printLogo&&logoRevision==="none","permanent removal confirmed");
      await logoLoad();assert(!printLogo,"removal remains after reload");
      categoryButtons[5].click();
      const smbButton=$("#field-smb-form button"),smbFields=$("#field-smb-form .lab-fields");
      assert(smbButton.getBoundingClientRect().top-smbFields.getBoundingClientRect().bottom>=10,"SMB input/action gap");
      assert(backupSettings.contains($("#field-smb-form"))&&!c3BackupPanel.hidden&&c3BackupLoaded&&$("#c3-backup-day").value==="7","SMB destination and automatically loaded schedule in one category");
      statusUnavailable=true;await fieldRefresh();
      assert(c3Mode()&&!c3BackupPanel.hidden&&$("#secure-tls-controls").hidden&&$("#c3-backup-save").disabled,"C3 presentation survives failed status; mutations disabled");
      statusUnavailable=false;await fieldRefresh();await until(()=>!secureRefreshing);categoryButtons[0].click();
      const trialButton=$("#secure-trial").getBoundingClientRect(),hostRect=$("#secure-host").getBoundingClientRect();
      assert(trialButton.top-hostRect.bottom>=10,"network hostname/action gap");
      $("#ntp-mode").value="manual";$("#ntp-mode").dispatchEvent(new Event("change"));
      $("#ntp-server").value="pool.ntp.org";$("#ntp-server").dispatchEvent(new Event("input"));
      $("#ntp-save").click();await until(()=>!secureBusy&&!secureRefreshing&&ntpWrites===1);
      assert(ntpStatus.server==="pool.ntp.org"&&!$("#ntp-sync").disabled,"manual source persisted in UI");
      $("#ntp-sync").click();await until(()=>!secureBusy&&!secureRefreshing&&ntpSyncs===1);
      assert($("#ntp-status").textContent.includes("Sincronizzato"),"NTP sync status");
      categoryButtons[7].click();
      categoryButtons[6].click();
      assert($("#draft-load").hidden&&$("#lab-settings button[type=submit]").hidden,"C3 single save action");
      $("#report-operator-admin").open=true;$("#report-operator-add").click();let opRow=$("#report-operator-rows").lastElementChild;
      assert($("#report-operator-admin").tagName==="DETAILS"&&opRow.classList.contains("operator-admin-row")&&opRow.querySelector("button").classList.contains("operator-delete"),"collapsible operator settings with dedicated three-column row");
      opRow.querySelector("[data-code]").value="DN";opRow.querySelector("[data-name]").value="Operatore Uno";
      assert(!reportOperators().length,"unsaved operator draft isolated");
      $("#decimals").value="3";assert(settings().decimals===null,"unsaved decimals not applied");
      $("#qc10").value="QC_10";$("#target").value="10";$("#qc02").value="QC_02";$("#q02max").value="0.20";
      $("#draft-save").click();await until(()=>!draftBusy);
      assert(settingsValue.target==="10"&&state.report.rows.find(r=>r.id==="QC_10").selected.resultText==="9.9","saved target automatically selects nearest QC");
      assert(!reportWarning.textContent.includes("criteri parziali"),"optional QC bounds do not generate notices");
      await draftLoad(true);
      assert($("#target").value==="10"&&state.report.rows.find(r=>r.id==="QC_10").selected.resultText==="9.9","reload retains configured target and automatic choice");
      assert(settingsValue?.decimals==="3"&&settings().decimals===3,"C3 save applies confirmed values");
      assert(settingsValue.operators[0].code==="DN"&&reportOperators()[0].name==="Operatore Uno","C3 persistent operator map");
      const source={hachOperatorId:"DN",hachSampleId:"OTHER"};
      assert(measurementOperator(source)==="Operatore Uno","operator resolved from Hach operator field, name only");
      assert(measurementOperator({hachOperatorId:"OTHER"})==="Operatore non in anagrafica","unknown operator warning without alias");
      assert(measurementOperator({hachOperatorId:"",hachSampleId:"DN"})==="Operatore non indicato","sample ID never used as operator fallback");
      const picked=code=>({included:true,valid:true,selected:{source:{hachOperatorId:code}}});
      assert(suggestedReportOperator([picked("DN"),picked("DN")],reportOperators())==="DN","unambiguous report operator");
      syncReportOperator([picked("DN")]);assert(reportOperatorSelect.value==="DN"&&reportOperatorSelect.selectedOptions[0].text==="Operatore Uno"&&reportOperatorInput.value==="Operatore Uno","name-only label with internal code preserved");
      const savedOperators=reportSettingsOverride.operators;reportSettingsOverride.operators=[{code:"DN",name:"A. Rossi"},{code:"XX",name:"b.Verdi"}];
      syncReportOperator([picked("DN")]);assert(measurementOperator(source)==="A. Rossi"&&reportOperatorSelect.selectedOptions[0].text==="A. Rossi"&&reportOperatorInput.value==="A. Rossi","exact configured spacing");
      syncReportOperator([picked("XX")]);assert(reportOperatorInput.value==="b.Verdi"&&reportOperatorSelect.selectedOptions[0].text==="b.Verdi","exact configured capitalization");
      reportSettingsOverride.operators=savedOperators;syncReportOperator([picked("DN")]);
      assert(suggestedReportOperator([picked("DN"),picked("OTHER")],reportOperators())===""&&suggestedReportOperator([picked("DN"),picked("")],reportOperators())==="","ambiguous or missing report operator");
      let duplicateRejected=false;try{validateReportOperators([{code:"DN",name:"Uno"},{code:"DN",name:"Due"}]);}catch{duplicateRejected=true;}
      assert(duplicateRejected,"duplicate aliases rejected");
      $("#report-operator-rows").lastElementChild.querySelector("[data-name]").value="Unsaved";
      await draftLoad(true);assert($("#report-operator-rows").lastElementChild.querySelector("[data-name]").value==="Operatore Uno","saved map reload");
      // Restore empty operator configuration before older report/closure fixtures.
      $("#qc10").value="";$("#target").value="";$("#qc02").value="";$("#q02max").value="";
      $("#report-operator-rows").replaceChildren();$("#draft-save").click();await until(()=>!draftBusy);
      assert(!reportOperators().length&&!reportOperatorInput.hidden,"manual fallback when map empty");
      $("#decimals").value="1";assert(settings().decimals===3,"unsaved editing isolated");
      categoryButtons[firmwareCategory].click();
      const otaContent=settingsDialog.querySelector(".settings-form");
      const otaCard=secureFirmwarePanel.closest(".card");
      assert(!$("#secure-ota-release").disabled&&otaMonitorPanel.hidden,"C3 HOLD release available, idle monitor hidden");
      assert(otaCard.scrollHeight<=otaCard.clientHeight+1,"C3 technical card must not shrink and clip its controls");
      assert($("#secure-ota-ack").hidden&&$("#secure-ota-reboot").hidden,"C3 hides unavailable OTA actions");
      for(const id of ["secure-ota-hint"]){
        const el=$("#"+id);el.scrollIntoView({block:"center"});
        const r=el.getBoundingClientRect(),c=otaContent.getBoundingClientRect(),card=otaCard.getBoundingClientRect();
        assert(r.height>0&&r.top>=Math.max(c.top,card.top)-2&&r.bottom<=Math.min(c.bottom,card.bottom)+2,"C3 control reachable by scrolling: "+id);
      }
      categoryButtons[7].click();
      assert(firmwareSettings.hidden&&!technicalPanel.hidden&&advancedDiagnostics.contains($("#secure-ota-slots"))&&systemOperations.contains($("#secure-ota-release"))&&!advancedDiagnostics.open&&!systemTests.open,"grouped diagnostics and release; advanced groups closed");
      const rel=$("#secure-ota-release");rel.scrollIntoView({block:"center"});assert(rel.getBoundingClientRect().height>0,"release reachable in diagnostics");
      categoryButtons[firmwareCategory].click();
      // Serial rebind: unknown image cannot be authorized by browser-supplied SHA.
      otaFixture={version:versionA,running:0,selected:0,state:"READY",phase:"HOLD",lease:false,can_begin:false,can_release:false,trial_identity:"MISMATCH",trial_phase:"ACCEPTED",can_reconcile_serial:false,serial_reconcile_blocker:"SERIAL_IMAGE_NOT_PREVIOUSLY_VERIFIED",running_sha256:"d".repeat(64),running_bytes:8192};
      await secureAdminRefresh();
      assert(!serialRecoveryPanel.hidden&&advancedDiagnostics.contains(serialRecoveryPanel)&&$("#secure-ota-enter").hidden&&$("#secure-ota-release").hidden,"identity mismatch blocks ordinary OTA and release; recovery in diagnostics");
      assert($("#serial-recovery-run").disabled&&$("#serial-recovery-info").textContent.includes("non corrisponde")&&!$("#serial-recovery-hash"),"unknown serial image fails closed, no editable SHA");
      $("#serial-recovery-run").click();await until(()=>!secureBusy&&!secureRefreshing);
      assert(!otaCalls.length&&!operationDialog.open,"unknown serial image cannot mutate record");
      Object.assign(otaFixture,{can_reconcile_serial:true,serial_reconcile_blocker:"NONE"});
      await secureAdminRefresh();await until(()=>!secureRefreshing&&secureFirmware?.can_reconcile_serial);
      $("#serial-recovery-run").click();await until(()=>operationDialog.open);$("#field-operation-accept").click();
      await until(()=>!secureBusy&&!secureRefreshing&&secureFirmware?.trial_identity==="MATCH");
      assert(serialRecoveryPanel.hidden&&otaCalls.join(",")==="acknowledge"&&field.owner==="NONE","reconciled identity, no automatic acquisition");
      categoryButtons[7].click();$("#secure-ota-release").click();await until(()=>operationDialog.open);$("#field-operation-accept").click();
      await until(()=>!secureBusy&&!secureRefreshing&&$("#secure-admin-msg").textContent.includes("SD unavailable"));
      assert($("#secure-admin-msg").textContent.includes("409")&&field.owner==="NONE","release failure shows backend cause; no automatic recovery");
      categoryButtons[firmwareCategory].click();otaCalls.length=0;
      // Qualified PC preparation is distinct from staging and does not read CSV.
      remoteOwner="USB_HOST";remoteQualified=false;
      otaFixture={version:versionA,running:0,selected:0,state:"READY",phase:"IDLE",lease:false,can_begin:false,can_prepare:false,can_release:false};
      await fieldRefresh();await until(()=>!secureRefreshing);await secureAdminRefresh();
      assert(!firmwareFilePick.disabled&&!$("#secure-ota-file").closest("label").hidden&&$("#secure-ota-enter").disabled,"unqualified host can choose BIN but cannot start");
      remoteQualified=true;otaFixture.can_prepare=true;
      await fieldRefresh();await until(()=>!secureRefreshing);await secureAdminRefresh();
      assert(!firmwareFilePick.disabled&&!$("#secure-ota-file").closest("label").hidden&&!secureFirmware.can_begin,"early BIN selection distinct from staging");
      const prepFile=new DataTransfer();prepFile.items.add(new File([new Uint8Array(8192)],"candidate.bin",{type:"application/octet-stream"}));
      $("#secure-ota-file").files=prepFile.files;$("#secure-ota-file").dispatchEvent(new Event("change"));
      $("#secure-ota-enter").click();await until(()=>operationDialog.open);$("#field-operation-cancel").click();
      await until(()=>!secureBusy&&!secureRefreshing);
      assert(otaHandoffCalls===0&&otaCalls.length===0&&remoteOwner==="USB_HOST","cancel does not suspend acquisition");
      rejectOtaHandoff=true;
      $("#secure-ota-enter").click();await until(()=>operationDialog.open);$("#field-operation-accept").click();
      await until(()=>!secureBusy&&!secureRefreshing);
      assert(otaHandoffCalls===1&&otaCalls.length===0&&remoteOwner==="USB_HOST"&&!field.commanding,"failed handoff blocks maintenance and upload");
      rejectOtaHandoff=false;
      const readsBeforePrepare=reads;
      await withOtaPreparation(async()=>{
        assert(secureFirmware.can_begin&&remoteOwner==="FIRMWARE"&&field.commanding,"confirmed internal handoff permits maintenance only after reread");
      });
      assert(reads===readsBeforePrepare&&!field.commanding,"internal OTA preparation does not read CSV");
      remoteQualified=false;remoteOwner="NONE";await fieldRefresh();await until(()=>!secureRefreshing);
      // Guided update: controller owns install and reboot; browser observes.
      // Exercise exceptional manual controls separately in diagnostics.
      otaFixture={version:versionA,running:0,selected:0,state:"READY",phase:"IDLE",lease:false,can_begin:true,can_release:false,offline_ota_entry:true};
      await secureAdminRefresh();await until(()=>!secureRefreshing&&secureFirmware?.offline_ota_entry===true);
      assert(secureFirmware.offline_ota_entry&&!$("#secure-ota-file").closest("label").hidden,"offline storage failure permits manual BIN selection");
      // A verified update with no usable SD must not be presented as a
      // firmware failure or offer an unauthorized acquisition release.
      Object.assign(otaFixture,{phase:"HOLD",offline_ota_entry:false,trial_phase:"ACCEPTED",technical_check:"WAITING_STORAGE",can_release:false});
      await secureAdminRefresh();await until(()=>!secureRefreshing&&secureFirmware?.technical_check==="WAITING_STORAGE");
      assert($("#firmware-last-state").textContent.includes("memoria in attesa")&&
        $("#secure-ota-hint").textContent.includes("dispositivo spento")&&$("#secure-ota-release").disabled,
        "accepted firmware without SD keeps storage disabled and explains wait");
      const beforeOfflineRecovery=field.status;
      field.status={...field.status,consultation_interrupted:true,maintenance_hold:true,storage_recovery_required:true};
      secureRender();
      assert(!c3RecoveryPanel.hidden&&$("#c3-recover-test").textContent==="Recupera memoria e verifica acquisizione"&&
        $("#secure-ota-hint").textContent.includes("Lavori di archiviazione")&&$("#secure-ota-release").disabled,
        "offline work after verified OTA preserves HOLD and offers separate storage recovery");
      field.status=beforeOfflineRecovery;
      Object.assign(otaFixture,{phase:"IDLE",offline_ota_entry:true,trial_phase:"LEGACY",technical_check:"NOT_REQUIRED"});
      await secureAdminRefresh();await until(()=>!secureRefreshing&&secureFirmware?.offline_ota_entry===true);
      const dt=new DataTransfer();dt.items.add(new File([new Uint8Array(8192)],"candidate.bin",{type:"application/octet-stream"}));
      $("#secure-ota-file").files=dt.files;$("#secure-ota-file").dispatchEvent(new Event("change"));
      $("#secure-ota-enter").click();await until(()=>operationDialog.open);$("#field-operation-accept").click();
      await until(()=>manualComplete!==null&&!otaMonitorFetching);
      await otaMonitorPoll(true);
      assert(secureBusy&&otaMonitorLast?.phase==="TRANSFERRING"&&$("#ota-monitor-percent").textContent==="50%"&&!$("#secure-ota-cancel").disabled,"manual progress observable while upload response pending");
      assert($("#secure-ota-reboot").disabled&&otaCalls.join(",")==="maintenance,upload","transfer does not authorize reboot");
      monitorUnavailable=true;await otaMonitorPoll(true);
      assert(otaMonitorStale&&$("#secure-ota-cancel").disabled&&$("#ota-monitor-connection").textContent.includes("non attuale"),"unreachable monitor disables actions");
      monitorUnavailable=false;await otaMonitorPoll(true);
      assert(!otaMonitorStale&&!$("#secure-ota-cancel").disabled,"fresh read restores only permitted action");
      const savedCsrf=secureCsrf,savedLease=secureOtaToken;
      secureCsrf="";secureOtaToken="";secureUiSync(false);await otaMonitorPoll(true);
      assert(!otaMonitorPanel.hidden&&otaMonitorPanel.parentElement===firmwareSettings&&secureFirmwarePanel.hidden&&$("#secure-ota-cancel").disabled&&categoryButtons[7].disabled,"same-cookie refreshed tab is read-only in firmware category without command tokens");
      secureCsrf=savedCsrf;secureOtaToken=savedLease;secureUiSync(false);
      $("#field-settings-close").click();openOtaMonitor(false);
      assert(otaCalls.join(",")==="maintenance,upload","reopen never starts another operation");
      monitorState("VERIFYING",{seq:4,active:true,written:8192,target:null});
      await until(()=>!otaMonitorFetching);await otaMonitorPoll(true);
      assert($("#ota-monitor-percent").textContent==="100%"&&$("#ota-monitor-phase").textContent.includes("Verifica")&&$("#secure-ota-reboot").disabled,"100 percent still verifying");
      manualComplete();
      await until(()=>!secureBusy&&!secureRefreshing&&secureFirmware?.can_reboot);
      assert(otaCalls.join(",")==="maintenance,upload"&&$("#secure-ota-upload").hidden&&advancedDiagnostics.contains($("#secure-ota-reboot")),"browser does not select or reboot; exceptional action in diagnostics");
      $("#secure-ota-reboot").click();await until(()=>operationDialog.open);$("#field-operation-accept").click();
      await until(()=>!secureBusy&&!secureRefreshing&&!secureCsrf);
      cred.value="test1234";$("#secure-login-form").requestSubmit();
      await until(()=>!secureBusy&&!secureRefreshing&&secureFirmware?.can_confirm);
      assert(otaMonitorLast?.op_id===null&&otaMonitorLast.bytes_written===null&&$("#ota-monitor-progress").hidden,"post reboot progress unknown, confirmation separate");
      $("#secure-ota-confirm").click();await until(()=>operationDialog.open);$("#field-operation-accept").click();
      await until(()=>!secureBusy&&!secureRefreshing&&secureFirmware?.can_release);
      assert(otaCalls.join(",")==="maintenance,upload,reboot,confirm,acknowledge","guided OTA never releases USB automatically");
      assert(releaseOtaPanel.querySelector("h3").textContent==="Aggiornamento online","visible OTA release label");
      // GitHub pull: no local file required; unavailable clock does not enter HOLD.
      otaCalls.length=0;
      $("#release-ota-check").click();await until(()=>!secureBusy&&!secureRefreshing&&$("#release-ota-info").textContent.includes("NTP"));
      assert(otaCalls.join(",")==="release-check"&&$("#release-ota-download").hidden&&otaFixture.can_release,"clock failure does not start maintenance");
      releaseClock=true;
      $("#release-ota-check").click();await until(()=>!secureBusy&&!secureRefreshing&&releaseOta?.different);
      assert(!$("#release-ota-download").hidden&&!$("#release-ota-download").disabled,"download available after explicit check");
      $("#release-ota-download").click();await until(()=>operationDialog.open);$("#field-operation-accept").click();
      await until(()=>!secureBusy&&!secureRefreshing&&otaMonitorLast?.active);
      assert(!secureFirmware.can_reboot&&$("#ota-monitor-source").textContent.includes("GitHub")&&$("#ota-monitor-percent").textContent==="50%","202 pull admission is not success");
      const pullId=otaFixture.monitor.op_id;
      monitorState("VERIFYING",{source:"GITHUB",id:pullId,seq:4,active:true,target:versionPull});
      await until(()=>!otaMonitorFetching);await otaMonitorPoll(true);
      assert($("#ota-monitor-percent").textContent==="100%"&&$("#secure-ota-reboot").disabled,"pull verification distinct from bytes");
      Object.assign(otaFixture,{phase:"VERIFIED",can_reboot:true,bytes:8192,sha256:"c".repeat(64)});
      monitorState("VERIFIED",{source:"GITHUB",id:pullId,seq:5,target:versionPull});
      await otaMonitorPoll(true);await until(()=>secureFirmware?.can_reboot);
      assert(otaCalls.join(",")==="release-check,release-check,maintenance,release-download","pull stages only, no implicit boot or USB");
      $("#secure-ota-cancel").click();await until(()=>!secureBusy&&!secureRefreshing&&secureFirmware?.can_release);
      assert(otaCalls.at(-1)==="cancel","download cancellation retains HOLD");
      // A second pull tests the active cancel request, distinct from completion.
      $("#release-ota-download").click();await until(()=>operationDialog.open);$("#field-operation-accept").click();
      await until(()=>!secureBusy&&!secureRefreshing&&otaMonitorLast?.active);
      $("#secure-ota-cancel").click();
      await until(()=>!otaCancelPending&&otaFixture.monitor.cancel_requested&&!otaMonitorFetching);
      await otaMonitorPoll(true);
      assert(otaMonitorLast.active&&otaMonitorLast.cancel_requested&&$("#secure-ota-reboot").disabled,"cancel accepted, still not terminal");
      Object.assign(otaFixture,{state:"READY",phase:"HOLD",lease:false,can_begin:true,can_release:true,can_upload:false,can_reboot:false,can_cancel:false});
      otaFixture.monitor={...otaFixture.monitor,active:false,phase:"CANCELED",error:"CANCELED",seq:otaFixture.monitor.seq+1};
      await otaMonitorPoll(true);await until(()=>secureFirmware?.can_release);
      assert(otaMonitorLast.phase==="CANCELED"&&!secureOtaToken,"terminal cancel observed from device, lease cleared");
      // Technical VALID is distinct from acceptance, and the server alone
      // grants trial writes, restore or staging.
      Object.assign(otaFixture,{trial_phase:"TRIAL_RESTRICTED",trial_compatible:false,can_accept:true,can_restore:false,can_begin:false,can_release:false,trial_previous_slot:0,trial_previous_bytes:8192,trial_previous_sha256:"d".repeat(64),trial_candidate_bytes:8192,trial_candidate_sha256:"a".repeat(64)});
      await secureAdminRefresh();await until(()=>!secureRefreshing&&secureFirmware?.trial_phase==="TRIAL_RESTRICTED");
      assert(!firmwareTrial.hidden&&advancedDiagnostics.contains(firmwareTrial)&&!$("#secure-ota-accept").hidden&&$("#secure-ota-accept").textContent.includes("senza rollback")&&$("#secure-ota-restore").hidden&&$("#secure-ota-release").hidden&&$("#secure-ota-enter").hidden,"restricted trial cannot silently release or stage");
      assert($("#secure-ota-digest").textContent.includes("precedente A")&&$("#secure-ota-digest").textContent.includes("d".repeat(64))&&$("#secure-ota-digest").textContent.includes("a".repeat(64)),"trial reports exact stored pair without treating it as compatibility proof");
      Object.assign(otaFixture,{trial_phase:"TRIAL_PC_ONLY",trial_compatible:false,can_accept:true,can_restore:false,can_begin:false,can_release:true});
      await secureAdminRefresh();await until(()=>!secureRefreshing&&secureFirmware?.trial_phase==="TRIAL_PC_ONLY");
      assert(!$("#secure-ota-release").hidden&&!$("#secure-ota-release").disabled&&!$("#secure-ota-accept").hidden&&$("#secure-ota-restore").hidden&&$("#secure-ota-enter").hidden,"PC-only trial exposes release before accept, not rollback or staging");
      Object.assign(otaFixture,{trial_phase:"TRIAL",trial_compatible:true,can_accept:true,can_restore:false,can_begin:false,can_release:true});
      await secureAdminRefresh();await until(()=>!secureRefreshing&&secureFirmware?.trial_phase==="TRIAL");
      assert(!$("#secure-ota-accept").disabled&&$("#secure-ota-restore").disabled&&!$("#secure-ota-restore").hidden&&$("#secure-ota-enter").hidden,"compatible trial blocks new OTA and uses server restore guard");
      $("#secure-ota-accept").click();await until(()=>operationDialog.open);$("#field-operation-accept").click();
      await until(()=>!secureBusy&&!secureRefreshing&&secureFirmware?.trial_phase==="ACCEPTED");
      assert(otaCalls.at(-1)==="accept"&&$("#secure-ota-accept").hidden&&$("#secure-ota-restore").hidden,"accept is explicit and terminal");
      Object.assign(otaFixture,{trial_phase:"TRIAL",trial_compatible:true,can_accept:true,can_restore:true,can_begin:false,can_release:false});
      await secureAdminRefresh();await until(()=>!secureRefreshing&&secureFirmware?.can_restore);
      $("#secure-ota-restore").click();await until(()=>operationDialog.open);$("#field-operation-accept").click();
      await until(()=>!secureBusy&&!secureRefreshing&&!secureCsrf);
      assert(otaCalls.at(-1)==="restore","restore action selects only verified server target");
      $("#field-settings-close").click();
      otaFixture=null;
      // New blank FAT32 card: marker absent, no admin session, normal consult
      // and return. Empty logger/archives are normal, not a failure.
      const savedLogger=entries.logger;entries.logger=[];
      remoteQualified=true;remoteMarker=false;remoteOwner="USB_HOST";await fieldRefresh();
      await fieldCommand("/api/consult",{"X-C3-Host-Ready":"yes"});
      await until(()=>field.owner==="FIRMWARE"&&!field.loading&&field.revision===remoteRev);
      assert(ordinaryConsults===1&&!field.status.pc_workflow&&state.files.length===0&&closeTest.disabled,"blank card: consultation allowed, no spurious close");
      await fieldCommand("/api/return",{"X-PoC-Command":"return"});await until(()=>field.owner==="USB_HOST");
      assert(ordinaryReturns===1,"empty card returns to acquisition without login");
      entries.logger=savedLogger;
      // First real CSV: ordinary operator, no NTP, no admin, no marker.
      await fieldCommand("/api/consult",{"X-C3-Host-Ready":"yes"});
      await until(()=>field.owner==="FIRMWARE");
      assert(ordinaryConsults===2&&!field.status.pc_workflow,"markerless first acquisition can be consulted");
      // One date/closure confirmation; explicit pre-admission rejection allows re-entry.
      await until(()=>!field.loading&&!closeTest.disabled&&field.revision===remoteRev);
      // The previous test removed the map; the real UI intentionally requires
      // manual operator entry instead of retaining a removed operator's name.
      $("#report-operator").value="TEST";$("#report-operator").dispatchEvent(new Event("input"));
      for(let attempt=0;attempt<2;attempt++){
        closeTest.click();await until(()=>operationDialog.open);
        assert($("#field-operation-month").type==="date","manual date input without admin");
        $("#field-operation-month").value="2026-12-13";
        if(attempt===0){const before=closeReportSnapshot();render();assert(closeReportSnapshot()===before,"equivalent rerender preserves confirmation snapshot");}
        $("#field-operation-accept").click();
        await until(()=>closeRequests===attempt+1&&!field.commanding&&closePending===null);
        if(attempt===0)await until(()=>!closeTest.disabled);
      }
      await until(()=>field.owner==="USB_HOST");
      assert(localStorage.getItem("smartusb.consult.draft.v1")===null,"consultation and closure do not recreate local draft");
      remoteQualified=false;remoteC3=false;remoteSecure=false;remoteOwner="USB_HOST";await fieldRefresh();
      if(!fieldNotices.hidden)fieldBell.click();
      for(const key of [...fieldToastActive.keys()])dismissFieldToast(key);
      fieldToast("Notifica test lettura","notification-test","info");
      assert(fieldNoticeUnread>0,"unread notification badge");
      const noticeLength=fieldToastHistory.length;fieldToast("Notifica test lettura","notification-test");
      assert(fieldToastHistory.length===noticeLength,"duplicate notification suppressed");
      fieldBell.click();assert(fieldNoticeUnread===0&&!fieldBell.querySelector(".notification-count")&&fieldToastHistory.length===noticeLength,"opening marks read and retains history");
      fieldNotices.querySelector("[data-notice-clear]").click();assert(fieldToastHistory.length===0,"clear recent history");
      fieldNotices.querySelector("[data-notice-close]").click();
      for(const key of [...fieldToastActive.keys()])dismissFieldToast(key);
      for(let i=0;i<5;i++)fieldToast("Notifica "+i,"test-"+i,"success");
      assert(fieldToastActive.size===3&&fieldToastHistory.length===5,"max three toasts, retain history");
      assert(fieldToastDurations.success===3000&&fieldToastDurations.info===4000&&fieldToastDurations.warning===6000&&fieldToastDurations.error===10000&&fieldToastDurations.progress===0,"approved toast timings");
      fieldToast("In corso","operation-test","progress");fieldToast("Errore operazione","operation-test","error");
      assert(fieldToastActive.get("operation-test")?.kind==="error"&&fieldToastActive.size<=3,"progress replaced by explicit error");
      fieldOutcome("CLOSURE_OUTCOME_UNCERTAIN",false,"Archiviazione");
      assert(fieldToastHistory[0].kind==="error"&&fieldToastHistory[0].detail==="CLOSURE_OUTCOME_UNCERTAIN"&&!fieldToastHistory[0].text.includes("CLOSURE_OUTCOME_UNCERTAIN"),"localized outcome retains technical detail separately");
      for(let i=0;i<12;i++)fieldToast("Notifica di verifica dello scorrimento "+i+" · "+ "Dettaglio dimostrativo. ".repeat(8),"scroll-test-"+i,"info");
      for(const key of [...fieldToastActive.keys()])dismissFieldToast(key);
      const savedStatus=field.status,savedOwner=field.owner;
      field.owner="FIRMWARE";field.status={...savedStatus,operator_pc_ready:true,consult_timeout_minutes:15,consult_remaining_seconds:832,consult_timer_result:"ACTIVE"};fieldSyncView(false);
      assert(!consultTimer.hidden&&$("#consult-warning-text").textContent==="13:52","header timer uses server seconds");
      field.status.consult_remaining_seconds=45;fieldSyncView(false);assert(consultTimer.classList.contains("warning"),"last minute warning");
      field.status.consult_timer_result="WORK_BLOCKED";fieldSyncView(false);assert(consultTimer.classList.contains("blocked"),"blocked timer visible");
      field.status.consult_timeout_minutes=0;fieldSyncView(false);assert(consultTimer.hidden,"disabled timer hidden");
      field.owner=savedOwner;field.status=savedStatus;fieldSyncView(false);
      assert(!settingsDialog.querySelector(".settings-grid").hidden,"restore legacy fixture for responsive checks");
    }finally{globalThis.fetch=originalFetch;AbortSignal.timeout=originalTimeout;}
  }
  done.textContent="BROWSER_TEST_PASS";
 }catch(e){done.textContent="BROWSER_TEST_FAIL "+e.message;}
 finally{globalThis.fetch=startupFetch;}
};
const html=readFileSync(page,"utf8").replace("</script>",()=>"\nawait ("+test.toString()+")("+JSON.stringify(csv)+","+JSON.stringify(fieldMode)+");\n</script>").replace('<script type="module">',()=>'<script>'+ (fieldMode?'localStorage.setItem("smartusb.consult.draft.v1","obsolete fixture");localStorage.setItem("smartusb.test.unrelated","keep");':'') +'window.addEventListener("error",e=>{if(!document.querySelector("#browser-test-result"))window.__browserStartupError=e.message||"module startup error";});</script><script type="module">');
writeFileSync(page,html);
const browser=process.env.BROWSER||"google-chrome";
// Real-time CDP polling: virtual-time dump-dom can finish before FileReader/image
// decoding and canvas callbacks have completed.
const profile=join(dir,"chrome-profile");
const chrome=spawn(browser,["--headless","--no-sandbox","--disable-gpu","--disable-dev-shm-usage","--remote-debugging-port=0","--user-data-dir="+profile,"file://"+page],{stdio:"ignore",detached:process.platform!=="win32"});
let ws;
try{
  const until=Date.now()+30000;
  async function poll(fn){
    while(Date.now()<until){try{const result=await fn();if(result)return result;}catch{}await delay(100);}
    throw Error("Browser test timed out");
  }
  const port=await poll(()=>readFileSync(join(profile,"DevToolsActivePort"),"utf8").split("\n")[0]);
  const target=await poll(async()=>{const targets=await (await fetch("http://127.0.0.1:"+port+"/json/list")).json();return targets.find(t=>t.type==="page"&&t.url.startsWith("file:"));});
  ws=new WebSocket(target.webSocketDebuggerUrl);
  await new Promise((ok,fail)=>{ws.addEventListener("open",ok,{once:true});ws.addEventListener("error",fail,{once:true});});
  let id=0;
  async function cdp(method,params){
    const seq=++id;
    return new Promise((ok,fail)=>{
      const timer=setTimeout(()=>{ws.removeEventListener("message",listener);fail(Error("CDP response timeout"));},3000);
      function listener(event){
        const m=JSON.parse(event.data);if(m.id!==seq)return;
        clearTimeout(timer);ws.removeEventListener("message",listener);
        if(m.error||m.result?.exceptionDetails)fail(Error(JSON.stringify(m)));else ok(m.result);
      }
      ws.addEventListener("message",listener);ws.send(JSON.stringify({id:seq,method,params}));
    });
  }
  const evaluate=async expression=>(await cdp("Runtime.evaluate",{expression,returnByValue:true})).result.value;
  const status=await poll(()=>evaluate('document.querySelector("#browser-test-result")?.textContent || (window.__browserStartupError ? "BROWSER_TEST_FAIL startup: "+window.__browserStartupError : "")'));
  if(status!=="BROWSER_TEST_PASS")throw Error("Browser test failed: "+status);
  if(fieldMode){
    const inspect=()=>{
      const dialog=document.querySelector("#field-settings-dialog");
      document.querySelector('[aria-label="Impostazioni"]').click();
      const bounds=dialog.getBoundingClientRect();
      if(!dialog.open||bounds.left< -1||bounds.right>innerWidth+1||bounds.top< -1||bounds.bottom>innerHeight+1)throw Error("Settings dialog outside viewport");
      const nav=dialog.querySelector(".settings-nav"),content=dialog.querySelector(".settings-form");
      const buttons=[...nav.querySelectorAll("button")];
      if(buttons.length!==9)throw Error("Settings navigation incomplete");
      for(const button of buttons){
        button.click();
        if(button.getAttribute("aria-current")!=="true"||content.clientWidth<=0||content.clientHeight<=0)throw Error("Unavailable settings category: "+button.textContent);
        const currentBounds=dialog.getBoundingClientRect();
        if(Math.abs(currentBounds.width-bounds.width)>1||Math.abs(currentBounds.height-bounds.height)>1)throw Error("Settings modal changes size across tabs");
        if(currentBounds.left< -1||currentBounds.right>innerWidth+1||currentBounds.top< -1||currentBounds.bottom>innerHeight+1)throw Error("Settings category outside viewport: "+button.textContent);
        const shown=[...content.children].filter(n=>!n.hidden);
        if(!shown.length||shown.some(n=>n.getBoundingClientRect().right>currentBounds.right+1))throw Error("Settings panel exceeds dialog: "+button.textContent);
        for(const node of shown){
          if(node.matches(".card")&&node.scrollHeight>node.clientHeight+1)throw Error("Settings card clipped: "+button.textContent);
        }
      }
      document.querySelector("#field-settings-close").click();
      const bell=document.querySelector('[aria-label="Notifiche"]'),notices=document.querySelector("#field-notices");
      if(notices.hidden)bell.click();
      const nb=notices.getBoundingClientRect(),scroll=notices.querySelector(".notice-scroll");
      const viewport={width:document.documentElement.clientWidth,height:document.documentElement.clientHeight};
      const expectedWidth=Math.min(420,viewport.width-24),expectedHeight=Math.min(480,viewport.height-82);
      const head=notices.querySelector(".card-head"),headTop=head.getBoundingClientRect().top;
      const geometry={viewport,innerWidth,innerHeight,bounds:nb.toJSON(),expectedWidth,expectedHeight,overflowY:getComputedStyle(scroll).overflowY,scrollHeight:scroll.scrollHeight,clientHeight:scroll.clientHeight};
      if(notices.hidden||nb.left< -1||nb.right>viewport.width+1||nb.top< -1||nb.bottom>viewport.height+1||Math.abs(nb.width-expectedWidth)>1||Math.abs(nb.height-expectedHeight)>1||getComputedStyle(scroll).overflowY!=="auto")throw Error("Notifications geometry: "+JSON.stringify(geometry));
      if(scroll.scrollHeight<=scroll.clientHeight)throw Error("Notifications overflow fixture did not overflow: "+JSON.stringify(geometry));
      scroll.scrollTop=scroll.scrollHeight;
      if(scroll.scrollTop<=0||Math.abs(head.getBoundingClientRect().top-headTop)>1)throw Error("Notifications scrolling must leave header fixed: "+JSON.stringify(geometry));
      scroll.scrollTop=0;
      if(notices.querySelector(".recent svg"))throw Error("Repeated notification icon");
      notices.querySelector("[data-notice-close]").click();
      return true;
    };
    for(const [width,height] of [[1280,800],[1024,600],[844,390],[390,844],[360,640]]){
      await cdp("Emulation.setDeviceMetricsOverride",{width,height,deviceScaleFactor:1,mobile:false});
      const inspected=await cdp("Runtime.evaluate",{expression:"new Promise(resolve=>requestAnimationFrame(()=>requestAnimationFrame(()=>resolve(("+inspect.toString()+")()))))",awaitPromise:true,returnByValue:true});
      if(!inspected.result.value)throw Error("Settings/notifications responsive test failed");
    }
    await cdp("Emulation.clearDeviceMetricsOverride",{});
    console.log("PASS Chromium settings and notifications responsive bounds, fixed header, scrolling and category navigation: desktop, small desktop, landscape, mobile");
  }
}finally{
  ws?.close();
  function signal(sig){try{if(process.platform==="win32")chrome.kill(sig);else if(chrome.pid)process.kill(-chrome.pid,sig);}catch(e){if(e.code!=="ESRCH")throw e;}}
  signal("SIGTERM");
  if(chrome.exitCode===null&&chrome.signalCode===null)await new Promise(ok=>{chrome.once("exit",ok);setTimeout(ok,2000).unref();});
  signal("SIGKILL");await delay(400);
}
console.log("PASS Chromium: import, rendered rows, QC, LOQ, duplicate selection, exclusion, range, edit, print content, PNG/JPEG/WebP upload and rejection, raw, invalid import, multi-file selection, clear");
}finally{for(let attempt=0;;attempt++){try{rmSync(dir,{recursive:true,force:true,maxRetries:3,retryDelay:100});break;}catch(e){if(attempt>=5||!["ENOTEMPTY","EBUSY","EPERM"].includes(e.code))throw e;await delay(400);}}}
