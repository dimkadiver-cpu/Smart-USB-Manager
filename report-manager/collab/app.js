// Standalone test adapter: no device transport or persistent storage.
const $=q=>document.querySelector(q);
const esc=v=>String(v??"").replace(/[&<>"']/g,c=>({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;","'":"&#39;"}[c]));
const reason={MISSING_ID:"ID assente",INVALID_RESULT:"Valore assente/non valido",INVALID_UNIT:"Unità non NTU",HACH_ERROR:"Errore Hach",TIMESTAMP_UNVERIFIED:"Data/ora non verificata",HIGH:"Valore elevato",QC_OUT_OF_RANGE:"QC fuori limite",BELOW_LOQ:"Sotto LOQ"};
const state={files:[],scope:"all",edits:new Map(),choices:{},excluded:new Set(),deleted:new Set(),copies:[],copySequence:0,notes:new Map(),range:null,report:null,drag:false,importing:false,epoch:0};
const form=$("#lab-settings");
// Only C3 uses confirmed device settings; standalone keeps the previous
// explicit session configuration contract.
let reportSettingsOverride=null;
let reportSettingsReadWarning="";
const printHeaderDefaults=Object.freeze({"header-org":"ARPA Veneto","header-title":"TORBIDITÀ NTU","header-method":"(Rif. APAT CNR IRSA 5040 Man 29 2003)","header-code":"MO042CTV rev. 1","header-issued":"Data emissione: 30.09.2025","header-effective":"Entrata in vigore: 01.10.2025"});
const printHeaderIds=Object.keys(printHeaderDefaults);
let printHeaderApplied=null;
const printHeaderValues=()=>Object.fromEntries(printHeaderIds.map(id=>[id,$("#"+id).value]));
function validatePrintHeader(values){
  if(!values||Object.keys(values).length!==printHeaderIds.length||!printHeaderIds.every(id=>typeof values[id]==="string"&&new TextEncoder().encode(values[id]).length<=160&&!/[\x00-\x1f\x7f]/.test(values[id])))throw Error("Intestazione non valida (max 160 byte per campo)");
  return values;
}
function analysisDate(timestamp){return timestamp?timestamp.date.split("-").reverse().join("/"):"";}
function sessionSite(){return $("#session-site").value.trim()||String(reportValue("print-site")).trim();}
function sessionSignature(){const v=$("#session-signature").value;return v===""?reportValue("print-signature"):v==="yes";}
let reportOperatorChoice=null,reportOperatorMapped=false;
const reportOperatorInput=$("#report-operator");
const reportOperatorSelect=document.createElement("select");
reportOperatorSelect.id="report-operator-select";
reportOperatorSelect.setAttribute("aria-label","Operatore report");
reportOperatorSelect.hidden=true;
reportOperatorInput.after(reportOperatorSelect);
const reportOperators=()=>reportSettingsOverride?.operators??[];
function validateReportOperators(value){
  if(!Array.isArray(value)||value.length>32)throw Error("Anagrafica operatori non valida (massimo 32)");
  const seen=new Set(),bytes=s=>new TextEncoder().encode(s).length;
  for(const entry of value){
    if(!entry||Object.keys(entry).length!==2||typeof entry.code!=="string"||typeof entry.name!=="string"||
       !entry.code||!entry.name||entry.code!==entry.code.trim()||entry.name!==entry.name.trim()||
       /[\x00-\x1f\x7f]/.test(entry.code+entry.name)||bytes(entry.code)>32||bytes(entry.name)>120||seen.has(entry.code))
      throw Error("Sigle univoche e nominativi obbligatori (32/120 byte UTF-8)");
    seen.add(entry.code);
  }
  return value;
}
function measurementOperator(source){
  const code=source.hachOperatorId.trim(),found=reportOperators().find(x=>x.code===code);
  return found?found.name:code?"Operatore non in anagrafica":reportOperators().length?"Operatore non indicato":"";
}
function suggestedReportOperator(rows,operators){
  const included=rows.filter(r=>r.included&&r.valid);
  const codes=new Set(included.map(r=>r.selected.source.hachOperatorId.trim()));
  const code=codes.size===1?[...codes][0]:"";
  return code&&operators.some(x=>x.code===code)?code:"";
}
function syncReportOperator(rows){
  const operators=reportOperators(),mapped=operators.length>0;
  if(!mapped){
    if(reportOperatorMapped)reportOperatorInput.value="";
    reportOperatorMapped=false;reportOperatorSelect.hidden=true;reportOperatorInput.hidden=false;
    reportOperatorInput.disabled=false;return;
  }
  if(!reportOperatorMapped)reportOperatorChoice=null;
  reportOperatorMapped=true;reportOperatorInput.hidden=true;reportOperatorInput.disabled=true;reportOperatorSelect.hidden=false;
  if(reportOperatorChoice!==null&&!operators.some(x=>x.code===reportOperatorChoice))reportOperatorChoice=null;
  const code=reportOperatorChoice??suggestedReportOperator(rows,operators);
  reportOperatorSelect.replaceChildren(new Option("Selezionare operatore",""),...operators.map(x=>new Option(x.name,x.code)));
  reportOperatorSelect.value=code;
  reportOperatorInput.value=operators.find(x=>x.code===code)?.name??"";
}
reportOperatorSelect.addEventListener("change",()=>{
  reportOperatorChoice=reportOperatorSelect.value||null;
  reportOperatorInput.value=reportOperators().find(x=>x.code===reportOperatorSelect.value)?.name??"";
  reportOperatorInput.dispatchEvent(new Event("input"));
});
function reportValue(id){
  if(reportSettingsOverride&&Object.hasOwn(reportSettingsOverride,id)&&id!=="report-order")return reportSettingsOverride[id];
  const el=$("#"+id);return el.type==="checkbox"?el.checked:el.value;
}
function settingsFromValues(v,allowMissing=false){
  const places=v("decimals");
  return {allowMissing,decimals:places===""?(allowMissing?null:NaN):Number(places),order:v("report-order"),qc10:{id:v("qc10"),target:v("target"),min:v("q10min"),max:v("q10max")},qc02:{id:v("qc02"),min:v("q02min")||null,max:v("q02max")},loq:{enabled:v("loq-on"),value:v("loq")},high:{enabled:v("high-on"),value:v("high")}};
}
function settings(){return settingsFromValues(reportValue,reportSettingsOverride!==null);}
const reportWarning=document.createElement("p");reportWarning.className="small muted";reportWarning.setAttribute("role","status");reportWarning.hidden=true;
$("#issues").after(reportWarning);
function message(text){$("#message").textContent=text;}
function clearSelections(){state.choices={};state.excluded.clear();state.range=null;}
function filesInScope(){return state.scope==="all"?state.files:state.files.filter(f=>f.fileKey===state.scope);}
function current(){
  const fs=filesInScope(),keys=new Set(fs.flatMap(f=>f.records.map(r=>r.key)));
  const copies=state.copies.filter(c=>keys.has(c.sourceKey));
  for(const c of copies)keys.add(c.key);
  const report=buildReport(fs,settings(),{edits:[...state.edits.values()].filter(e=>keys.has(e.recordKey)),choices:state.choices,excluded:[...state.excluded],copies,deleted:[...state.deleted].filter(k=>keys.has(k))});
  for(const row of report.rows)row.note=state.notes.get(row.selected.recordKey)||"";
  return report;
}
function render(){
  closeRowMenu();state.report=null;let error="";
  try{if(state.files.length)state.report=current();}catch(e){error=e.message;}
  const report=state.report,rows=report?.rows??[],valid=rows.filter(r=>r.valid),included=rows.filter(r=>r.included);
  syncReportOperator(rows);
  $("#counts").innerHTML=[["Campioni validi",report?.counts.samples??0],["Controlli QC",report?.counts.qc??0],["Anomalie da verificare",report?.counts.anomalies??0]].map(([label,n])=>'<div class="metric"><div><span>'+esc(label)+'</span><strong>'+n+'</strong></div></div>').join("");
  $("#file-summary").textContent=state.files.length+" CSV locali · "+(report?.counts.raw??0)+" record nell'elaborazione";
  $("#scope").innerHTML='<option value="all">Tutti i CSV</option>'+state.files.map(f=>'<option value="'+esc(f.fileKey)+'">'+esc(f.fileKey)+'</option>').join("");
  $("#scope").value=state.scope;
  const issues=report?.issues??[];
  $("#issues").textContent=error?("Configurazione/analisi: "+error):issues.length?"Output finale bloccato: "+issues.map(()=>"tipo log non verificato").join("; "):"";
  $("#issues").hidden=!error&&!issues.length;
  const warnings=[reportSettingsReadWarning,...(report?.warnings||[])].filter(Boolean);
  reportWarning.textContent=warnings.length?"Parametri analitici: "+warnings.join(" · "):"";
  reportWarning.hidden=!state.files.length||!warnings.length;
  let sampleNumber=0;
  $("#report-body").innerHTML=rows.map((r,i)=>{
    const c=r.selected, notes=[...c.reasons,...c.flags].map(x=>reason[x]||x);
    const measuredBy=measurementOperator(c.source);
    if(measuredBy)notes.push(measuredBy);
    if(r.copy)notes.push("Riga duplicata");else if(c.manualNtu)notes.push("NTU manuale");
    if(!r.copy&&state.edits.get(c.recordKey)?.id!==undefined)notes.push("ID modificato");
    const copyChoices=r.copy?.alternatives?.filter(x=>filesInScope().some(f=>f.records.some(rec=>rec.key===x.recordKey)))??[];
    const candidates=r.copy&&copyChoices.length>1?copyChoices:r.candidates;
    const selectedKey=r.copy&&copyChoices.length>1?r.copy.sourceKey:c.recordKey;
    const options=candidates.map(x=>{
      const ts=x.source.timestamp;
      const when=ts?ts.date.split("-").reverse().join("/")+" "+ts.time:"";
      const by=measurementOperator(x.source);
      const label=(x.resultText||"vuota")+(when?" · "+when:"")+(by?" · "+by:"")+(!x.valid?" · non valida":"");
      return '<option value="'+esc(x.recordKey)+'" title="'+esc(x.source.fileKey+":"+x.source.line)+'" '+(x.recordKey===selectedKey?"selected ":"")+(!x.valid?"disabled ":"")+'>'+esc(label)+'</option>';
    }).join("");
    return '<tr class="'+(!r.included?"excluded":"")+'"><td><input type="checkbox" aria-label="Includi '+esc(r.id||"record")+'" data-include="'+i+'" '+(r.included?"checked ":"")+(!r.valid?"disabled":"")+'></td><td class="sample-number">'+(r.kind==="sample"&&r.id?++sampleNumber:"")+'</td><td data-cell="'+i+',0" tabindex="0" class="'+(!r.id?"bad":"")+'">'+esc(r.id)+'</td><td data-cell="'+i+',1" tabindex="0" class="number '+(!r.valid?"bad":c.flags.some(f=>["HIGH","QC_OUT_OF_RANGE"].includes(f))?"high":"")+'">'+esc(r.display)+'</td><td class="analysis-date" title="'+esc(c.source.timestamp?.time??"Data/ora non verificata")+'">'+esc(c.source.timestamp?c.source.timestamp.date.split("-").reverse().join("/"):"—")+'</td><td>'+(candidates.length>1?'<div class="reading-choice"><span class="reading-count" title="Numero misure">'+candidates.length+'</span><select class="choice" data-pick="'+i+'" aria-label="Scegli misura '+esc(r.id)+'" title="'+esc(c.source.fileKey+":"+c.source.line)+'">'+options+'</select></div>':'<span class="small muted">1</span>')+'</td><td class="report-note" title="'+esc(notes.join(" · ")||(r.candidates.length>1?"":c.source.fileKey+":"+c.source.line))+'"><span class="small '+(!r.valid?"amber":c.flags.includes("QC_OUT_OF_RANGE")||c.flags.includes("HIGH")?"red":"muted")+'">'+esc(notes.join(" · ")||(r.candidates.length>1?"":c.source.fileKey+":"+c.source.line))+'</span></td><td class="report-note-entry"><input class="report-note-editor" data-report-note="'+i+'" maxlength="160" aria-label="Nota report '+esc(r.id)+'" value="'+esc(r.note)+'" placeholder="Nota…"></td><td class="row-actions"><button type="button" class="row-menu-trigger" data-row-menu="'+i+'" aria-label="Azioni per '+esc(r.id||"riga")+'" aria-haspopup="true" aria-expanded="false">⋮</button></td></tr>';
  }).join("");
  $("#include-all").checked=valid.length>0&&valid.length===included.length;
  $("#include-all").indeterminate=included.length>0&&included.length!==valid.length;
  $("#include-all").disabled=!valid.length;
  $("#included").textContent=included.length+" risultati inclusi";
  const blocked=!report||issues.length>0||!included.length;
  for(const id of ["copy-results","copy-table"])$("#"+id).disabled=blocked;
  $("#print-report").disabled=blocked||!$("#report-operator").value.trim();
  $("#raw-files").innerHTML=state.files.map((f,i)=>'<tr><td>'+esc(f.fileKey)+'</td><td>'+f.records.length+'</td><td><button class="btn quiet" data-raw="'+i+'">Apri grezzo</button></td></tr>').join("");
  paintRange();
}
function resetEdits(){state.edits.clear();state.deleted.clear();state.copies=[];state.copySequence=0;state.notes.clear();$("#session-site").value="";$("#session-signature").value="";$("#show-report-date").checked=false;$("#print-date").value=localReportDate();clearSelections();reportOperatorChoice=null;if(reportOperatorMapped)reportOperatorInput.value="";}
async function loadFiles(fileList){
  const token=++state.epoch;
  state.importing=true;
  const incoming=[];
  try{
    if(!fileList.length)return;
    const names=new Set();
    for(const f of fileList){
      if(names.has(f.name))throw Error("Nomi file duplicati: "+f.name);
      names.add(f.name);
      if(f.size>8*1024*1024)throw Error("File oltre 8 MiB: "+f.name);
      const text=new TextDecoder("utf-8",{fatal:true}).decode(await f.arrayBuffer());
      incoming.push(parseTl2310(text,f.name));
    }
    if(token!==state.epoch)return;
    state.files=incoming;state.scope="all";resetEdits();$("#raw-preview").replaceChildren();message("Importazione riuscita. File originali non modificati.", "success");
    render();
  }catch(e){if(token===state.epoch)message("Importazione rifiutata; dati precedenti conservati. "+e.message, "error");}
  finally{if(token===state.epoch)state.importing=false;}
}
$("#csv-input").addEventListener("change",e=>{const files=[...e.target.files];e.target.value="";void loadFiles(files);});
$("#clear").addEventListener("click",()=>{state.epoch++;state.importing=false;state.files=[];state.scope="all";resetEdits();$("#raw-preview").replaceChildren();$("#print-area").replaceChildren();$("#print-preview").hidden=true;$("#app").inert=false;message("Dati locali rimossi dalla pagina.", "info");render();});
$("#scope").addEventListener("change",e=>{state.scope=e.target.value;clearSelections();reportOperatorChoice=null;render();});
form.addEventListener("submit",e=>{e.preventDefault();if(reportSettingsOverride!==null)return;clearSelections();render();});
$("#report-order").addEventListener("change",()=>{state.range=null;render();});
$("#report-operator").addEventListener("input",()=>{$("#print-report").disabled=!state.report||!!state.report.issues.length||!state.report.rows.some(r=>r.included)||!$("#report-operator").value.trim();});
$("#test-settings").addEventListener("click",()=>{
  for(const [k,v] of Object.entries({qc10:"QC_10",qc02:"QC_02",target:"10",q10min:"9",q10max:"11",q02min:"",q02max:"0.20",loq:"0.10",decimals:"2",high:"2"}))$("#"+k).value=v;
  $("#loq-on").checked=true;$("#high-on").checked=true;if(reportSettingsOverride!==null){message("Valori DIMOSTRATIVI inseriti nella configurazione, da salvare solo per collaudo.", "warning");return;}clearSelections();message("Valori DIMOSTRATIVI applicati: non criteri di laboratorio approvati.", "warning");render();
});
$("#include-all").addEventListener("change",e=>{for(const r of state.report.rows.filter(r=>r.valid)){if(e.target.checked)state.excluded.delete(r.key);else state.excluded.add(r.key);}render();});
$("#report-body").addEventListener("change",e=>{
  const t=e.target,rows=state.report?.rows??[];
  if(t.matches("[data-report-note]")){const r=rows[Number(t.dataset.reportNote)];if(!r)return;state.notes.set(r.selected.recordKey,t.value.trim());r.note=t.value.trim();return;}
  if(t.matches("[data-include]")){const r=rows[Number(t.dataset.include)];if(t.checked)state.excluded.delete(r.key);else state.excluded.add(r.key);render();}
  if(t.matches("[data-pick]")){const r=rows[Number(t.dataset.pick)];if(!r)return;if(r.copy){const copy=state.copies.find(c=>c.key===r.copy.key),alternative=copy?.alternatives?.find(a=>a.recordKey===t.value&&a.valid);if(!alternative||!filesInScope().some(f=>f.records.some(rec=>rec.key===alternative.recordKey)))return;copy.sourceKey=alternative.recordKey;copy.ntu=alternative.resultText;}else state.choices[r.key]=t.value;state.range=null;render();}
});
let rowActionConfirm=async text=>window.confirm(text),rowMenuAnchor=null,rowMenuRow=null,rowMenuReport=null;
const rowMenu=document.createElement("div");rowMenu.id="measurement-row-menu";rowMenu.hidden=true;
rowMenu.setAttribute("role","group");rowMenu.setAttribute("aria-label","Azioni misurazione");
rowMenu.innerHTML='<button type="button" data-row-action="duplicate">Duplica</button><button type="button" data-row-action="delete" class="row-delete">Elimina</button>';
$("#app").append(rowMenu);
function closeRowMenu(restore=false){
  if(rowMenuAnchor){rowMenuAnchor.setAttribute("aria-expanded","false");if(restore&&rowMenuAnchor.isConnected)rowMenuAnchor.focus();}
  rowMenu.hidden=true;rowMenuAnchor=null;rowMenuRow=null;rowMenuReport=null;
}
$("#report-body").addEventListener("click",e=>{
  const anchor=e.target.closest("[data-row-menu]");if(!anchor)return;
  if(rowMenuAnchor===anchor){closeRowMenu(true);return;}
  closeRowMenu();const report=state.report,row=report?.rows[Number(anchor.dataset.rowMenu)];if(!row)return;
  rowMenuAnchor=anchor;rowMenuRow=row;rowMenuReport=report;anchor.setAttribute("aria-expanded","true");
  rowMenu.hidden=false;const rect=anchor.getBoundingClientRect(),width=rowMenu.offsetWidth,height=rowMenu.offsetHeight;
  rowMenu.style.left=Math.max(8,Math.min(innerWidth-width-8,rect.right-width))+"px";
  rowMenu.style.top=Math.max(8,rect.bottom+height+6<=innerHeight?rect.bottom+4:rect.top-height-4)+"px";
  rowMenu.querySelector("button").focus();
});
rowMenu.addEventListener("click",async e=>{
  const action=e.target.closest("[data-row-action]")?.dataset.rowAction;if(!action||!rowMenuRow)return;
  const row=rowMenuRow,report=rowMenuReport,epoch=state.epoch;closeRowMenu(true);
  if(action==="delete"){
    if(!await rowActionConfirm("Eliminare la riga "+(row.id||"senza ID")+" dal report? Il CSV originale non verrà cancellato."))return;
    if(epoch!==state.epoch||report!==state.report)return;
    for(const c of row.candidates)state.deleted.add(c.recordKey);
    delete state.choices[row.key];state.excluded.delete(row.key);
  }else if(action==="duplicate"){
    if(report!==state.report||epoch!==state.epoch)return;
    const key="copy:"+ ++state.copySequence;
    // Keep eligible measured alternatives for this independent report row. Changing
    // its source resets its value to that measurement and carries its actual timestamp.
    const alternatives=row.copy?.alternatives??row.candidates.filter(c=>c.valid).map(c=>({recordKey:c.recordKey,source:c.source,resultText:c.resultText,valid:true}));
    state.copies.push({key,sourceKey:row.copy?.sourceKey??row.selected.recordKey,id:row.id,ntu:row.selected.resultText,alternatives});if(row.note)state.notes.set(key,row.note);
  }else return;
  state.range=null;render();
  if(action==="duplicate"){
    const index=state.report?.rows.findIndex(r=>r.copy?.key==="copy:"+state.copySequence);
    if(index>=0)$("#report-body [data-cell='"+index+",0']")?.focus();
  }
});
document.addEventListener("pointerdown",e=>{if(!rowMenu.hidden&&!rowMenu.contains(e.target)&&!e.target.closest("[data-row-menu]"))closeRowMenu();});
document.addEventListener("keydown",e=>{if(e.key==="Escape"&&!rowMenu.hidden){e.preventDefault();closeRowMenu(true);}});
window.addEventListener("resize",()=>closeRowMenu());window.addEventListener("scroll",()=>closeRowMenu(),true);
$("#raw-files").addEventListener("click",e=>{
  const b=e.target.closest("[data-raw]");if(!b)return;
  const f=state.files[Number(b.dataset.raw)];
  $("#raw-preview").innerHTML='<p class="small muted">'+esc(f.fileKey)+' · '+esc(f.metadata.model)+'</p><div class="table-wrap"><table><thead><tr>'+f.header.map(h=>'<th>'+esc(h)+'</th>').join("")+'</tr></thead><tbody>'+f.records.map(r=>'<tr>'+r.fields.map(v=>'<td>'+esc(v)+'</td>').join("")+'</tr>').join("")+'</tbody></table></div>';
});
function paintRange(){
  document.querySelectorAll("[data-cell]").forEach(el=>{const [r,c]=el.dataset.cell.split(",").map(Number),x=state.range;el.classList.toggle("cell-selected",!!x&&r>=Math.min(x[0],x[2])&&r<=Math.max(x[0],x[2])&&c>=Math.min(x[1],x[3])&&c<=Math.max(x[1],x[3]));});
}
function rangeText(){
  const x=state.range;if(!x||!state.report)return "";
  const result=[];
  for(let i=Math.min(x[0],x[2]);i<=Math.max(x[0],x[2]);i++){
    const r=state.report.rows[i];if(!r)break;
    result.push([r.id,r.display].slice(Math.min(x[1],x[3]),Math.max(x[1],x[3])+1).map(v=>{if(/[\t\r\n]/.test(v))throw Error("Cella con caratteri di controllo TSV");return v;}).join("\t"));
  }return result.join("\r\n");
}
function selectColumn(c){const n=state.report?.rows.length??0;if(n){state.range=[0,c,n-1,c];paintRange();}}
$("#report-grid").addEventListener("pointerdown",e=>{
  if(e.target.closest("input,select,button"))return;const cell=e.target.closest("[data-cell]"),head=e.target.closest("[data-col]");
  if(head){selectColumn(Number(head.dataset.col));return;}
  if(!cell)return;const [r,c]=cell.dataset.cell.split(",").map(Number);
  state.range=e.shiftKey&&state.range?[state.range[0],state.range[1],r,c]:[r,c,r,c];state.drag=true;paintRange();
});
$("#report-grid").addEventListener("pointerover",e=>{const cell=e.target.closest("[data-cell]");if(state.drag&&state.range&&cell){const [r,c]=cell.dataset.cell.split(",").map(Number);state.range=[state.range[0],state.range[1],r,c];paintRange();}});
for(const event of ["pointerup","pointercancel"])document.addEventListener(event,()=>state.drag=false);
$("#report-grid").addEventListener("keydown",e=>{const h=e.target.closest("[data-col]");if(h&&["Enter"," "].includes(e.key)){e.preventDefault();selectColumn(Number(h.dataset.col));}});
$("#report-body").addEventListener("dblclick",e=>{
  const cell=e.target.closest("[data-cell]");if(!cell||cell.querySelector("input"))return;
  const [i,c]=cell.dataset.cell.split(",").map(Number),row=state.report.rows[i],selected=row.selected;
  if(c===1&&(selected.reasons.includes("INVALID_UNIT")||selected.reasons.includes("HACH_ERROR"))){message("Unità/errore strumentale non correggibile come NTU.", "warning");return;}
  const input=document.createElement("input");input.className="cell-editor";input.value=c===0?row.id:selected.resultText;input.setAttribute("aria-label",c===0?"Modifica ID":"Modifica valore");cell.replaceChildren(input);input.focus();input.select();
  let cancelled=false;
  input.addEventListener("keydown",ev=>{if(ev.key==="Escape"){cancelled=true;ev.stopPropagation();input.blur();}if(ev.key==="Enter"){ev.preventDefault();input.blur();}});
  input.addEventListener("blur",()=>{if(!cancelled){
    if(row.copy){const copy=state.copies.find(c=>c.key===row.copy.key);if(copy){if(c===0)copy.id=input.value.trim();else copy.ntu=input.value.trim();}state.range=null;render();return;}
    const ed={...(state.edits.get(selected.recordKey)||{recordKey:selected.recordKey})};
    if(c===0){ed.id=input.value.trim();if(ed.id!==row.id){clearSelections();message("ID modificato: scelte/inclusioni azzerate, verificare i gruppi.", "warning");}}
    else{ed.ntu=input.value.trim()||null;delete state.choices[row.key];}
    state.edits.set(selected.recordKey,ed);
  }state.range=null;render();},{once:true});
});
document.addEventListener("copy",e=>{
  if(!state.range||document.activeElement?.matches("input,textarea,select"))return;
  try{e.clipboardData.setData("text/plain",rangeText());e.preventDefault();message("Intervallo copiato.", "success");}catch(err){e.preventDefault();message(err.message, "error");}
});
async function copyText(value){
  try{if(navigator.clipboard&&window.isSecureContext)await navigator.clipboard.writeText(value);else{const t=document.createElement("textarea");t.value=value;t.style.position="fixed";t.style.opacity="0";document.body.append(t);t.select();const ok=document.execCommand("copy");t.remove();if(!ok)throw Error("Clipboard non disponibile");}message("Copiato negli appunti.", "success");}catch(e){message("Copia non disponibile: "+e.message, "error");}
}
for(const mode of ["results","table"])$("#copy-"+mode).addEventListener("click",()=>{try{void copyText(copyIncluded(state.report,mode));}catch(e){message(e.message, "error");}});
let printLogo="",printLogoEpoch=0,printLogoPending=false,printLogoAdapter=null;
function localReportDate(){
  const d=new Date();return [d.getFullYear(),String(d.getMonth()+1).padStart(2,"0"),String(d.getDate()).padStart(2,"0")].join("-");
}
$("#print-date").value=localReportDate();
$("#print-logo").addEventListener("change",async e=>{
  const file=e.target.files?.[0],token=++printLogoEpoch;
  e.target.value="";
  if(!file){printLogoPending=false;return;}
  if(printLogoAdapter?.active()){await printLogoAdapter.select(file);return;}
  if(!["image/png","image/jpeg","image/webp"].includes(file.type)||file.size>1000000){printLogoPending=false;message("Logo: PNG, JPEG o WebP fino a 1 MB.", "warning");return;}
  printLogoPending=true;
  try{
    const data=await new Promise((ok,fail)=>{const reader=new FileReader();reader.onload=()=>ok(reader.result);reader.onerror=fail;reader.readAsDataURL(file);});
    const image=new Image();image.src=data;await image.decode();
    if(token===printLogoEpoch){printLogo=data;$("#print-logo-status").textContent="Logo caricato";message("Logo pronto per la stampa.", "success");}
  }catch{if(token===printLogoEpoch)message("Logo non leggibile; logo precedente conservato.", "error");}
  finally{if(token===printLogoEpoch)printLogoPending=false;}
});
$("#remove-print-logo").addEventListener("click",()=>{if(printLogoAdapter?.active()){void printLogoAdapter.remove();return;}++printLogoEpoch;printLogoPending=false;printLogo="";$("#print-logo-status").textContent="Nessun logo";});
function closePrint(){
  $("#print-preview").hidden=true;$("#print-area").replaceChildren();$("#app").inert=false;
  $("#print-report").focus();
}
let printCollaudo=true; // Standalone browser test only; field bundle disables the print watermark.
function renderPrint(){
  const rows=finalRows(state.report).map(row=>({...row,note:state.notes.get(row.recordKey)||""})),operator=$("#report-operator").value.trim();
  if(!operator)throw Error("Specificare operatore report");
  if(!rows.length)throw Error("Nessun risultato incluso");
  if(printLogoPending)throw Error("Attendere il caricamento del logo");
  const val=id=>String(reportValue(id)).trim();
  const day=val("print-date");if(!/^\d{4}-\d{2}-\d{2}$/.test(day)||!$("#print-date").validity.valid)throw Error("Specificare data report");
  const applied=config(settings());
  const meta={company:val("print-company"),site:sessionSite(),instrument:val("print-instrument"),asset:val("print-asset"),date:$("#show-report-date").checked?day.split("-").reverse().join("/"):"",operator,signature:sessionSignature(),loq:applied.loq?formatReportNumber(applied.loq,applied.decimals):null};
  const h=validatePrintHeader(printHeaderApplied??printHeaderValues());
  if(!meta.company||!meta.instrument)throw Error("Specificare laboratorio e strumento");
  // Use only finalRows: exact displayed strings, chosen candidates, inclusion and order.
  const samples=rows.filter(r=>r.kind==="sample").length,qc=rows.length-samples;
  const area=$("#print-area"),preview=$("#print-preview");
  area.replaceChildren();preview.hidden=false;$("#app").inert=true;
  function page(){
    const firstPage=area.childElementCount===0;
    const sheet=document.createElement("section");sheet.className="print-page";
    sheet.innerHTML='<article class="print-content"><header class="print-header"><div class="print-lab">'+(printLogo?'<img class="print-logo" alt="Logo aziendale" src="'+esc(printLogo)+'">':"")+'<strong>'+esc(h["header-org"])+'</strong></div><div class="print-title-cell"><h1>'+esc(h["header-title"])+'</h1><div>'+esc(h["header-method"])+'</div></div><div class="print-doc"><strong>'+esc(h["header-code"])+'</strong><div>'+esc(h["header-issued"])+'</div><div>'+esc(h["header-effective"])+'</div></div></header>'+(firstPage||meta.date?'<div class="print-meta">'+(firstPage?'<div class="print-meta-group"><strong>'+esc(meta.company)+'</strong><div>'+esc(meta.site)+'</div></div><div class="print-meta-group" style="text-align:right"><strong>'+esc(meta.instrument)+'</strong>'+(meta.asset?'<div>Cespite: '+esc(meta.asset)+'</div>':"")+'</div>':"")+(meta.date?'<div class="print-meta-date">Data report: '+esc(meta.date)+'</div>':"")+'</div>':"")+'<table class="print-table"><colgroup><col style="width:20%"><col style="width:25%"><col style="width:20%"><col></colgroup><thead><tr><th>DATA</th><th>N° LIMS</th><th>LETTURA NTU</th><th>NOTE</th></tr></thead><tbody></tbody></table><footer class="print-footer"><div class="print-summary" hidden><span>Campioni: <strong>'+samples+'</strong> · QC: <strong>'+qc+'</strong></span>'+(meta.loq!==null?'<span>LOQ: '+esc(meta.loq)+' NTU</span>':"")+'</div><div class="print-signoff" hidden><strong>Operatore: '+esc(meta.operator)+'</strong>'+(meta.signature?'<div class="print-signature">Firma: <span></span></div>':"")+'</div><div class="print-bottom">'+(printCollaudo?'<span>COLLAUDO — non valido come report operativo</span>':"")+'<span class="print-number">Pagina 999 di 999</span></div></footer></article>';
    area.append(sheet);return sheet;
  }
  const maxHeight=274*96/25.4; // 277 mm printable height minus 3 mm layout tolerance.
  const showFinal=(p,show)=>{for(const el of p.querySelectorAll(".print-summary,.print-signoff"))el.hidden=!show;};
  const overflows=p=>p.querySelector(".print-content").getBoundingClientRect().height>maxHeight;
  let sheet=page(),body=sheet.querySelector("tbody");
  try{
    for(const [i,row] of rows.entries()){
      const tr=document.createElement("tr");tr.innerHTML="<td>"+esc(analysisDate(row.timestamp))+"</td><td>"+esc(row.id)+"</td><td>"+esc(row.ntu)+"</td><td>"+esc(row.note)+"</td>";
      // Reserve summary/signature space only when adding the actual last row.
      const final=i===rows.length-1;
      body.append(tr);showFinal(sheet,final);
      if(overflows(sheet)){
        tr.remove();showFinal(sheet,false);
        if(!body.rows.length)throw Error("Intestazione o misura troppo lunga per una pagina A4");
        sheet=page();body=sheet.querySelector("tbody");body.append(tr);showFinal(sheet,final);
        if(overflows(sheet))throw Error("Misura troppo lunga per una pagina A4");
      }
    }
    const pages=[...area.querySelectorAll(".print-page")];
    pages.forEach((p,i)=>{
      p.querySelector(".print-number").textContent="Pagina "+(i+1)+" di "+pages.length;
      if(i<pages.length-1){p.querySelector(".print-summary").remove();p.querySelector(".print-signoff")?.remove();}
      p.classList.add("is-paginated");
    });
    $("#print-preview-scroll").scrollTop=0;$("#close-print").focus();
  }catch(e){closePrint();throw e;}
}
$("#print-report").addEventListener("click",()=>{try{renderPrint();}catch(e){message(e.message, "error");}});
$("#close-print").addEventListener("click",closePrint);
$("#confirm-print").addEventListener("click",()=>window.print());
$("#print-preview").addEventListener("keydown",e=>{
  if(e.key==="Escape"){e.preventDefault();closePrint();}
  if(e.key==="Tab"){const buttons=[$("#close-print"),$("#confirm-print")];if(e.shiftKey&&document.activeElement===buttons[0]){e.preventDefault();buttons[1].focus();}else if(!e.shiftKey&&document.activeElement===buttons[1]){e.preventDefault();buttons[0].focus();}}
});
render();
