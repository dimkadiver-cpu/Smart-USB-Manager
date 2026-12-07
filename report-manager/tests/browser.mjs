import {readFileSync,writeFileSync,mkdtempSync,rmSync} from "node:fs";
import {tmpdir} from "node:os";
import {join,resolve} from "node:path";
import {spawnSync} from "node:child_process";
import {HEADER} from "../src/tl2310.mjs";
const dir=mkdtempSync(join(tmpdir(),"report-browser-"));
try{
const page=join(dir,"test.html");
const built=spawnSync(process.execPath,["report-manager/collab/build.mjs",page],{stdio:"inherit"});
if(built.status!==0)throw Error("Build failed");
const field=s=>/[",\r\n]/.test(s)?'"'+s.replaceAll('"','""')+'"':s;
const row=(id,val,unit="NTU")=>{const r=Array(34).fill("");Object.assign(r,{0:"2026/01/01 08:00:00",1:"Reading Log",2:val,3:unit,22:id});return r;};
const csv=[["TL2310"],["Numero di serie","SYNTHETIC"],["Location:","TEST"],["Versione strumento:","TEST"],HEADER,row("QC_10","9.5"),row("QC_10","9.9"),row("001","0.05"),row("","0.4"),row("BAD","1","FNU")].map(r=>r.map(field).join(",")).join("\r\n")+"\r\n";
const test=async function(csv){
 const assert=(cond,msg)=>{if(!cond)throw Error(msg);};
 const done=document.createElement("pre");done.id="browser-test-result";document.body.append(done);
 try{
  $("#test-settings").click();
  await loadFiles([new File([csv],"synthetic.csv")]);
  assert(state.report.counts.raw===5,"raw count");assert(state.report.counts.anomalies===2,"anomalies");
  assert(state.report.rows[0].display==="9.90","QC selected");assert(state.report.rows[1].display==="<0.10","LOQ");
  assert($("#report-body").rows.length===4,"DOM row count");
  const pick=$("#report-body [data-pick]");assert(pick.options[0].textContent==="9.5 · 01/01/2026 08:00:00","compact candidate label");assert(pick.options[0].title==="synthetic.csv:6","source tooltip retained");assert(!pick.parentElement.textContent.includes("synthetic.csv"),"source hidden from visible duplicate selector");pick.selectedIndex=0;pick.dispatchEvent(new Event("change",{bubbles:true}));assert(state.report.rows[0].display==="9.50","manual duplicate");
  const include=$("#report-body [data-include]");include.click();assert(state.report.counts.included===1,"exclusion");
  selectColumn(1);assert(rangeText().includes("<0.10"),"copy range");
  const cell=$("#report-body [data-cell='2,0']");cell.dispatchEvent(new MouseEvent("dblclick",{bubbles:true}));const input=cell.querySelector("input");input.value="002";input.dispatchEvent(new KeyboardEvent("keydown",{key:"Enter",bubbles:true}));assert(state.report.rows.some(r=>r.id==="002"&&r.valid),"ID edit");
  $("#report-operator").value="TEST";$("#report-operator").dispatchEvent(new Event("input"));renderPrint();assert($("#print-area").textContent.includes("TEST"),"print operator");assert($("#print-area").textContent.includes("COLLAUDO"),"print label");
  $("#raw-files [data-raw]").click();assert($("#raw-preview").textContent.includes("Commento:"),"raw inspection");
  await loadFiles([new File(["bad"],"invalid.csv")]);assert(state.files.length===1&&$("#message").textContent.includes("rifiutata"),"atomic invalid import");
  await loadFiles([new File([csv],"a.csv"),new File([csv],"b.csv")]);assert($("#copy-table").disabled&&state.report.issues.length>0,"multi-file unresolved block");
  $("#clear").click();assert(!state.files.length&&!$("#raw-preview").textContent&&!$("#print-area").textContent,"clear");
  done.textContent="BROWSER_TEST_PASS";
 }catch(e){done.textContent="BROWSER_TEST_FAIL "+e.message;}
};
const html=readFileSync(page,"utf8").replace("</script>",()=>"\nawait ("+test.toString()+")("+JSON.stringify(csv)+");\n</script>");
writeFileSync(page,html);
const browser=process.env.BROWSER||"google-chrome";
const res=spawnSync(browser,["--headless","--no-sandbox","--disable-gpu","--disable-dev-shm-usage","--virtual-time-budget=10000","--dump-dom","file://"+page],{encoding:"utf8",timeout:45000,maxBuffer:4*1024*1024});
if(res.error||res.status!==0||!res.stdout.includes('<pre id="browser-test-result">BROWSER_TEST_PASS</pre>'))throw Error("Browser test failed: "+(res.stdout?.match(/<pre id="browser-test-result">[\s\S]*?<\/pre>/)?.[0]||res.error||res.stderr?.slice(-1500)));
console.log("PASS Chromium: import, rendered rows, QC, LOQ, duplicate selection, exclusion, range, edit, print content, raw, invalid import, scope block, clear");
}finally{rmSync(dir,{recursive:true,force:true});}
