// Field-test transport: existing V9 browser core, no SD writes.
const field = {revision:null,archiveRevision:null,archiveRequest:0,loading:false,owner:null,originals:new Map(),status:null,refreshSeq:0,commanding:false,lastOwner:null,auto:{logger:false,archive:false}};
// One app-styled, keyboard-accessible confirmation/month dialog. No native JS prompts.
const operationDialog=document.createElement("dialog");
operationDialog.id="field-operation-dialog";operationDialog.className="dialog";
operationDialog.setAttribute("aria-labelledby","field-operation-title");
operationDialog.setAttribute("aria-describedby","field-operation-text");
operationDialog.innerHTML='<form id="field-operation-form"><div class="dialog-head"><h2 id="field-operation-title">Conferma operazione</h2></div><div style="padding:18px;display:grid;gap:12px"><p id="field-operation-text"></p><label id="field-operation-month-label" hidden>Mese <input id="field-operation-month" type="month"></label></div><div class="dialog-foot"><button type="button" class="btn secondary" id="field-operation-cancel">Annulla</button><button type="submit" class="btn primary" id="field-operation-accept">Conferma</button></div></form>';
document.body.append(operationDialog);
const operationStyle=document.createElement("style");
operationStyle.textContent="#field-operation-dialog:not([open]),#field-operation-dialog [hidden]{display:none!important}#field-operation-dialog{margin:auto;padding:0;width:min(460px,calc(100vw - 24px));max-height:calc(100dvh - 24px);overflow:auto;color:var(--text);background:var(--panel,#fff);border:1px solid var(--line);border-radius:16px}#field-operation-dialog::backdrop{background:#192c40aa}#field-operation-dialog .dialog-foot{display:flex;justify-content:flex-end;gap:8px;flex-wrap:wrap}#field-operation-text{overflow-wrap:anywhere;white-space:pre-line}";
document.head.append(operationStyle);
let operationResolve=null,operationFocus=null;
function finishOperation(value){
  if(!operationResolve)return;
  const resolve=operationResolve,focus=operationFocus;
  operationResolve=null;operationFocus=null;operationDialog.close();focus?.focus();resolve(value);
}
$("#field-operation-cancel").addEventListener("click",()=>finishOperation(null));
operationDialog.addEventListener("cancel",e=>{e.preventDefault();finishOperation(null);});
$("#field-operation-form").addEventListener("submit",e=>{
  e.preventDefault();
  const input=$("#field-operation-month"),month=!$("#field-operation-month-label").hidden;
  if(month&&!(input.type==="date"?/^\d{4}-(0[1-9]|1[0-2])-([0-2]\d|3[01])$/:/^\d{4}-(0[1-9]|1[0-2])$/).test(input.value)){input.setCustomValidity("Selezionare una data valida");input.reportValidity();return;}
  finishOperation(month?input.value:true);
});
$("#field-operation-month").addEventListener("input",e=>e.target.setCustomValidity(""));
function operationAsk(message,{title="Conferma operazione",month=null,date=null,accept="Conferma",notice=false}={}){
  if(operationResolve)return Promise.resolve(null);
  $("#field-operation-title").textContent=title;$("#field-operation-text").textContent=message;
  const input=$("#field-operation-month");input.setCustomValidity("");input.type=date!==null?"date":"month";input.value=date??month??"";input.required=date!==null||month!==null;
  $("#field-operation-month-label").firstChild.textContent=date!==null?"Data di chiusura ":"Mese ";
  $("#field-operation-month-label").hidden=date===null&&month===null;
  $("#field-operation-accept").textContent=accept;$("#field-operation-cancel").hidden=notice;
  operationFocus=document.activeElement;
  return new Promise(resolve=>{operationResolve=resolve;operationDialog.showModal();(date!==null||month!==null?input:notice?$("#field-operation-accept"):$("#field-operation-cancel")).focus();});
}
async function appConfirm(message){return (await operationAsk(message))===true;}
rowActionConfirm=appConfirm;
function appMonth(message,value){return operationAsk(message,{title:"Mese di archiviazione",month:value,accept:"Continua"});}

const fieldIcons={
    usb:'<path d="M12 22V4m-3 3 3-3 3 3M12 16l-6-4V9m6 11 6-4v-3"/><circle cx="6" cy="7" r="2"/><rect x="16" y="9" width="4" height="4" rx=".5"/>',
    wifi:'<path d="M2 8.5a16 16 0 0 1 20 0M5 12a11 11 0 0 1 14 0m-11 3.5a6 6 0 0 1 8 0"/><circle cx="12" cy="19" r="1"/>',
    sd:'<path d="M7 3h7l5 5v13H5V5zM9 3v6m4-6v6m4-4v4"/><path d="M9 17h6"/>',
    cloud:'<path d="M7 18a5 5 0 1 1 0-10 6 6 0 0 1 11 2 4 4 0 0 1 0 8"/><path d="m9 15 3 3 5-6"/>',
    bell:'<path d="M18 8a6 6 0 0 0-12 0c0 7-3 7-3 9h18c0-2-3-2-3-9m-8 12a2 2 0 0 0 4 0"/>',
    settings:'<circle cx="12" cy="12" r="3"/><path d="M19.4 15a1.7 1.7 0 0 0 .3 1.9l.1.1-2.8 2.8-.1-.1a1.7 1.7 0 0 0-1.9-.3 1.7 1.7 0 0 0-1 1.5v.1h-4v-.1a1.7 1.7 0 0 0-1-1.5 1.7 1.7 0 0 0-1.9.3l-.1.1-2.8-2.8.1-.1A1.7 1.7 0 0 0 4.6 15a1.7 1.7 0 0 0-1.5-1H3v-4h.1a1.7 1.7 0 0 0 1.5-1 1.7 1.7 0 0 0-.3-1.9l-.1-.1L7 4.2l.1.1A1.7 1.7 0 0 0 9 4.6a1.7 1.7 0 0 0 1-1.5V3h4v.1a1.7 1.7 0 0 0 1 1.5 1.7 1.7 0 0 0 1.9-.3l.1-.1L19.8 7l-.1.1A1.7 1.7 0 0 0 19.4 9a1.7 1.7 0 0 0 1.5 1h.1v4h-.1a1.7 1.7 0 0 0-1.5 1Z"/>',
    list:'<path d="M8 6h13M8 12h13M8 18h13M3 6h.01M3 12h.01M3 18h.01"/>',
    archive:'<rect x="3" y="3" width="18" height="5" rx="1"/><path d="M5 8v13h14V8m-10 4h6"/>',
    folder:'<path d="M3 5h7l2 2h9v12H3z"/>',
    file:'<path d="M5 3h9l5 5v13H5zM14 3v6h5M8 12h8m-8 4h8"/>',
    table:'<rect x="3" y="4" width="18" height="16" rx="2"/><path d="M3 9h18M3 15h18M10 9v11"/>',
    monitor:'<rect x="3" y="3" width="18" height="14" rx="2"/><path d="M12 17v4m-5 0h10"/>',
    arrow:'<path d="M5 12h14m-6-6 6 6-6 6"/>',
    back:'<path d="M19 12H5m6-6-6 6 6 6"/>',
    down:'<path d="m6 9 6 6 6-6"/>',
    right:'<path d="m9 6 6 6-6 6"/>',
    download:'<path d="M12 3v12m-5-5 5 5 5-5M4 16v5h16v-5"/>',
    refresh:'<path d="M20 11a8 8 0 0 0-14-5L3 9m0-5v5h5m-4 4a8 8 0 0 0 14 5l3-3m0 5v-5h-5"/>',
    check:'<path d="m5 12 4 4L19 6"/>',
    alert:'<path d="M12 3 2 21h20L12 3zM12 9v5m0 3h.01"/>',
    info:'<circle cx="12" cy="12" r="9"/><path d="M12 11v5m0-8h.01"/>',
    lock:'<rect x="5" y="10" width="14" height="11" rx="2"/><path d="M8 10V7a4 4 0 0 1 8 0v3m-4 4v3"/>',
    close:'<path d="m6 6 12 12M18 6 6 18"/>',
    building:'<rect x="4" y="3" width="16" height="18" rx="2"/><path d="M9 21v-4h6v4M8 7h2m4 0h2M8 11h2m4 0h2"/>',
    flask:'<path d="M9 3h6m-5 0v7l-6 9a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2l-6-9V3M7 16h10"/>',
    clock:'<circle cx="12" cy="12" r="9"/><path d="M12 6v6l4 2"/>',
    server:'<rect x="3" y="3" width="18" height="7" rx="2"/><rect x="3" y="14" width="18" height="7" rx="2"/><path d="M7 6.5h.01M7 17.5h.01m4-11h6m-6 11h6"/>',
    cpu:'<rect x="6" y="6" width="12" height="12" rx="2"/><path d="M9 1v5m6-5v5M9 18v5m6-5v5M1 9h5m-5 6h5m12-6h5m-5 6h5"/><rect x="9" y="9" width="6" height="6" rx="1"/>',
    eye:'<path d="M2 12s4-7 10-7 10 7 10 7-4 7-10 7S2 12 2 12Z"/><circle cx="12" cy="12" r="3"/>',
    sun:'<circle cx="12" cy="12" r="4"/><path d="M12 2v2m0 16v2M2 12h2m16 0h2M5 5l1 1m12 12 1 1M5 19l1-1M18 6l1-1"/>',
    moon:'<path d="M20 15a8.5 8.5 0 0 1-11-11 9 9 0 1 0 11 11Z"/>',
    power:'<path d="M12 2v10m-5-7a8.5 8.5 0 1 0 10 0"/>',
    sliders:'<path d="M5 3v18m7-18v18m7-18v18M2 8h6m1 8h6m1-10h6"/>',
    activity:'<path d="M2 12h5l3-8 4 16 3-8h5"/>',
    image:'<rect x="3" y="3" width="18" height="18" rx="2"/><circle cx="8" cy="8" r="2"/><path d="m3 17 6-6 4 4 3-3 5 5"/>',
    play:'<path d="m7 4 13 8-13 8z"/>'
  };
  const fieldIcon=(name,size=18)=>'<svg aria-hidden="true" width="'+size+'" height="'+size+'" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7" stroke-linecap="round" stroke-linejoin="round">'+(fieldIcons[name]||fieldIcons.info)+'</svg>';
const fieldPanel=document.createElement("section");
fieldPanel.className="card lab-card";
fieldPanel.innerHTML='<div class="card-head"><div><h3>Misurazioni dal dispositivo</h3><p class="small muted">Leggi i CSV disponibili durante la consultazione.</p></div></div><p id="field-status" role="status">Connessione…</p><div class="lab-files"><button id="field-load" class="btn primary" disabled>Leggi CSV dal dongle</button><button id="field-export" class="btn secondary">Scarica cumulativo sul PC</button><button id="field-originals" class="btn secondary">Prepara originali corretti</button></div><div id="field-raw-exports" class="lab-files"></div><p id="field-message" class="small muted" role="status"></p>';
document.querySelector("#measurements-view").prepend(fieldPanel);
const fieldArchive=document.createElement("div");
fieldArchive.className="lab-files";
fieldArchive.innerHTML='<button id="field-archive" class="btn primary" disabled>Leggi archivio dal dongle</button>';
$("#archive-view").prepend(fieldArchive);
document.title="Smart USB Manager — Torbidità";
printCollaudo=false;
document.querySelector(".mode small").textContent="MODALITÀ DI LAVORO";
document.querySelector(".mode strong").textContent="Connessione…";
const group=document.querySelector(".status-group");
group.replaceChildren();
for(const [id,label] of [["usb","USB"],["wifi","Rete"],["sd","microSD"],["backup","SMB"]]){
  const el=document.createElement("span");el.className="status neutral";el.id="field-pill-"+id;
  el.innerHTML=fieldIcon(id==="backup"?"cloud":id,17)+'<span><small>'+label+'</small><strong>—</strong></span>';
  group.append(el);
}
function fieldPill(id,value,color){
  const el=$("#field-pill-"+id);el.className="status "+color;el.querySelector("strong").textContent=value;
}
document.querySelector(".nav-caption").textContent="";
document.querySelector(".lab-notice strong").textContent="Versione pre-rilascio — operazioni limitate";
document.querySelector(".lab-notice p").textContent="Consultazione e archiviazione locale. Prima di sospendere l’acquisizione, completare il salvataggio delle misure. Il backup di collaudo è separato.";
// Transient feedback and recent history are independent of device state.
const fieldToastHistory=[],fieldToastActive=new Map(),fieldToastLatest=new Map();
let fieldNoticeUnread=0,fieldActiveNotices=[],fieldActiveKeys=new Set(),fieldActiveUnread=new Set();
let fieldNoticeReady=false,quietReportFeedback=false,automaticFieldRead=false;
const fieldToastRoot=document.createElement("div");fieldToastRoot.id="field-toasts";
fieldToastRoot.setAttribute("aria-label","Notifiche recenti");
document.body.append(fieldToastRoot);
const fieldToastDurations={success:3000,info:4000,warning:6000,error:10000,progress:0};
function dismissFieldToast(channel){
  const entry=fieldToastActive.get(channel);
  if(!entry)return;
  clearTimeout(entry.timer);entry.node.remove();fieldToastActive.delete(channel);
}
function fieldToast(t,channel="field",kind="info",detail=""){
  t=String(t||"").trim();
  if(!t){dismissFieldToast(channel);fieldToastLatest.delete(channel);return;}
  if(!Object.hasOwn(fieldToastDurations,kind))kind="info";
  const key=kind+"|"+t+"|"+detail;
  const now=Date.now(),latest=fieldToastLatest.get(channel);
  if(fieldToastActive.get(channel)?.key===key||(latest?.key===key&&now-latest.at<3000))return;
  dismissFieldToast(channel);
  fieldToastLatest.set(channel,{key,at:now});
  if(kind!=="progress"){
    fieldToastHistory.unshift({text:t,kind,detail,unread:!fieldNoticeReady||fieldNotices.hidden,time:new Date().toLocaleTimeString("it-IT",{hour:"2-digit",minute:"2-digit"})});
    if(fieldToastHistory.length>12)fieldToastHistory.pop();
    if(fieldNoticeReady)renderFieldNotices();
  }
  // Prefer important or ongoing feedback to an older routine result.
  if(fieldToastActive.size>=3){
    const replaceable=[...fieldToastActive].find(([,v])=>v.kind!=="error"&&v.kind!=="progress");
    if(replaceable)dismissFieldToast(replaceable[0]);
    else if(kind==="error"){const victim=[...fieldToastActive].find(([,v])=>v.kind!=="error");dismissFieldToast(victim?.[0]??fieldToastActive.keys().next().value);}
    else return;
  }
  const node=document.createElement("div");node.className="field-toast "+kind;
  node.setAttribute("role",kind==="error"?"alert":"status");
  const content=document.createElement("span");content.textContent=t;
  const close=document.createElement("button");close.type="button";close.className="icon-btn neutral-btn";close.setAttribute("aria-label","Chiudi notifica");close.textContent="×";
  node.append(content,close);
  (document.querySelector("#field-settings-dialog[open]")||document.body).append(fieldToastRoot);
  fieldToastRoot.append(node);
  const dismiss=()=>{if(fieldToastActive.get(channel)?.node===node)dismissFieldToast(channel);};
  close.onclick=dismiss;
  const duration=fieldToastDurations[kind];
  fieldToastActive.set(channel,{key,kind,node,timer:duration?setTimeout(dismiss,duration):null});
}
function fieldFriendlyOutcome(raw,ok,action="Operazione"){
  const known={
    ARCHIVE_DONE_USB_RESTORED:["Archivio verificato. Acquisizione ripristinata.","success"],
    ARCHIVE_DONE_USB_NOT_RESTORED:["Archivio verificato. Ritorno in acquisizione da verificare.","warning"],
    ARCHIVE_DONE_CLEANUP_PENDING:["Archivio verificato. Completamento della chiusura da verificare.","warning"],
    CLOSURE_OUTCOME_UNCERTAIN:["Esito della chiusura incerto. Verificare stato e archivio prima di ripetere.","error"],
    BACKUP_HISTORY_REQUIRED:["Verificare lo storico del backup SMB nelle impostazioni.","warning"],
    BACKUP_MONTH_CONFLICT:["Il mese risulta già interessato dal backup SMB. CSV conservati.","warning"],
    CLOSURE_DATE_REQUIRED_OR_CHANGED:["Data di chiusura da confermare nuovamente.","warning"],
    VERIFIED_TEST_COPY:["Copia SMB di prova verificata.","success"]
  };
  if(Object.hasOwn(known,raw))return known[raw];
  return [ok?action+": risposta ricevuta. Verificare lo stato.":action+" non confermata. Verificare stato e dettaglio tecnico.",ok?"info":"error"];
}
const fieldMsg=(t,kind="info",quiet=false)=>{ $("#field-message").textContent=t;const gate=$("#field-gate-message");if(gate)gate.textContent=t;if(!quiet)fieldToast(t,"field",kind); };
message=function(t,kind="info"){$("#message").textContent=t;if(!quietReportFeedback)fieldToast(t,"report",kind);};
function fieldOutcome(raw,ok,action,channel="field"){
  const [label,kind]=fieldFriendlyOutcome(raw,ok,action);
  // Keep the exact response in diagnostic text and recent history, not in the transient toast.
  const diagnostic=label+(raw?" · "+raw:"");
  if(channel==="admin")$("#secure-admin-msg").textContent=diagnostic;
  else if(channel==="field"){$("#field-message").textContent=diagnostic;$("#field-gate-message").textContent=diagnostic;}
  fieldToast(label,channel,kind,raw);
}
let secureCsrf="",secureOtaToken="",secureStatus=null,secureFirmware=null,secureBusy=false,secureRefreshing=false,secureLoginPending=false;
const secureMode=()=>field.secureMode===true;
// Capability identity is independent of transient status/read failures.
let c3Profile=false;
const c3Mode=()=>c3Profile;
const statusFresh=()=>field.status!==null;
function testAdminHeaders(){
  if(secureMode()){
    if(!secureCsrf)throw Error("Accedere alle Impostazioni con la credenziale amministrativa");
    return {"X-CSRF-Token":secureCsrf};
  }
  const password=$("#field-admin-key").value;
  if(password.length<8||password.length>63)throw Error("Inserire la password AP di prova in Impostazioni");
  return {"X-Test-Admin":password};
}
const networkPanel=document.createElement("details");networkPanel.className="card lab-config";
networkPanel.innerHTML='<summary><strong>Rete e backup — configurazione temporanea di prova</strong></summary><div style="padding:14px;display:grid;gap:12px"><p class="small muted">Collegarsi direttamente a SmartUSB-PoC. Solo rete di prova autorizzata, non credenziali aziendali. Password non salvate su flash; occorre riconfigurare dopo riavvio.</p><label>Password amministrazione test (password AP) <input id="field-admin-key" type="password" autocomplete="off"></label><form id="field-network-form"><div class="lab-fields"><label>SSID di prova<input id="field-network-ssid" maxlength="32" required></label><label>Password Wi-Fi<input id="field-network-pass" type="password" autocomplete="off" minlength="8" maxlength="63" required></label><label>Hostname DHCP<input id="field-network-host" value="smartusb-poc" maxlength="31" required></label></div><button class="btn primary" type="submit">Connetti rete di prova</button></form><form id="field-smb-form"><div class="lab-fields"><label>Server SMB<input id="field-smb-server" maxlength="15" required></label><label>Share dedicata<input id="field-smb-share" maxlength="64" required></label><label id="field-smb-path-label" hidden>Percorso relativo alla share<input id="field-smb-path" maxlength="255"></label><label>Utente test<input id="field-smb-user" maxlength="64" required></label><label>Password SMB<input id="field-smb-pass" type="password" autocomplete="off" maxlength="127"></label><label>Dominio (opz.)<input id="field-smb-domain" maxlength="64"></label></div><button class="btn secondary" type="submit"><span id="field-smb-save-text">Configura share in RAM</span></button></form><p id="field-setup-msg" class="small muted" role="status"></p></div>';
fieldPanel.after(networkPanel);
async function testSetup(path,body,clear){
  const msg=$("#field-setup-msg");
  try{
    if(!await appConfirm("Confermi che si tratta soltanto di credenziali e rete di prova autorizzate?"))return;
    const r=await fetch(path,{method:"POST",headers:{"X-Field-Read":"yes",...testAdminHeaders(),"Content-Type":"application/json"},body:JSON.stringify(body)});
    const raw=await r.text();msg.textContent=r.status+" "+raw;fieldOutcome(raw,r.ok,"Configurazione","settings");
  }catch(e){msg.textContent="Esito non confermato: "+e.message;fieldToast(msg.textContent,"settings","error");}
  finally{$("#"+clear).value="";void fieldRefresh();}
}
$("#field-network-form").addEventListener("submit",e=>{e.preventDefault();void testSetup("/api/field/network-test",{ssid:$("#field-network-ssid").value,password:$("#field-network-pass").value,hostname:$("#field-network-host").value},"field-network-pass");});
$("#field-smb-form").addEventListener("submit",e=>{e.preventDefault();void testSetup("/api/field/smb-config-test",{server:$("#field-smb-server").value,share:$("#field-smb-share").value,user:$("#field-smb-user").value,password:$("#field-smb-pass").value,domain:$("#field-smb-domain").value,...(c3Mode()?{path:$("#field-smb-path").value}:{})},"field-smb-pass");});
const archiveTestPanel=document.createElement("details");archiveTestPanel.className="card lab-config";
archiveTestPanel.innerHTML='<summary><strong>Chiusura persistente — test isolato</strong></summary><div style="padding:14px;display:grid;gap:8px"><p class="small muted">Solo PC, FAT32 sacrificabile, firmware test abilitato. Preparare FieldTest/ENABLE-TEST.txt con SMARTUSB-FIELD-TEST e LF, FieldTest/logger con copie sintetiche. Non tocca logger Hach. Non applica correzioni ID ai file SD.</p><div class="lab-fields"><label>Mese test<input id="archive-test-month" type="month"></label><label>Codice lavoro (8 hex)<input id="archive-test-job" maxlength="8"></label></div><button id="archive-test-run" class="btn secondary">Archivia copie sintetiche</button><p id="archive-test-message" role="status"></p></div>';
fieldPanel.after(archiveTestPanel);
const smbPanel=document.createElement("details");smbPanel.className="card lab-config";
smbPanel.innerHTML='<summary><strong>Backup SMB — test isolato</strong></summary><div style="padding:14px;display:grid;gap:8px"><p class="small muted">Solo share dedicata autorizzata, build SMB test e rete STA di prova. Copia FieldTest/Backup nel percorso remoto SmartUSB-FieldTest; verifica in lettura. Non cancella dati.</p><label>Mese test <input id="smb-test-month" type="month"></label><button id="smb-test-run" class="btn secondary">Copia e verifica mese test</button><p id="smb-test-message" role="status"></p></div>';
archiveTestPanel.after(smbPanel);
$("#smb-test-run").addEventListener("click",async()=>{
    if(!await appConfirm("Confermi rete e share di prova autorizzate? Nessun dato produttivo."))return;
    const btn=$("#smb-test-run"),msg=$("#smb-test-message");btn.disabled=true;
    try{
      const data=await fieldList("logger"),month=$("#smb-test-month").value;
      if(!/^\d{4}-\d{2}$/.test(month))throw Error("Mese richiesto");
      const r=await fetch("/api/field/smb-test?month="+month,{method:"POST",headers:{"X-Field-Read":"yes",...testAdminHeaders(),"X-Field-Write":"smb-test","X-Field-Revision":data.revision},cache:"no-store"});
      msg.textContent=r.status+" "+await r.text();
    }catch(e){msg.textContent="Esito non confermato: "+e.message;}
    finally{btn.disabled=false;void fieldRefresh();}
});
$("#archive-test-job").value=Array.from(crypto.getRandomValues(new Uint8Array(4)),x=>x.toString(16).padStart(2,"0")).join("");
$("#archive-test-run").addEventListener("click",async()=>{
    const msg=$("#archive-test-message"),btn=$("#archive-test-run");
    if(!await appConfirm("Confermi esclusivamente copie sintetiche in FieldTest/logger, con SD sacrificabile?"))return;
    btn.disabled=true;
    try{
      if(!state.report||state.edits.size)throw Error("Report richiesto; correzioni non ammesse in questa prova persistente");
      const data=await fieldList("logger");
      const payload=serializeCumulative(state.report,{operator:$("#report-operator").value,reportDate:$("#print-date").value,site:reportValue("print-site"),asset:reportValue("print-asset")});
      const r=await fetch("/api/field/archive-test",{method:"POST",headers:{"X-Field-Read":"yes",...testAdminHeaders(),"X-Field-Write":"archive-test","X-Field-Revision":data.revision,"Content-Type":"application/json"},body:JSON.stringify({job:$("#archive-test-job").value,month:$("#archive-test-month").value,payload})});
      msg.textContent=r.status+" "+await r.text()+" · Conservare stesso codice, mese e payload per retry.";
    }catch(e){msg.textContent="Esito non confermato: "+e.message;}
    finally{btn.disabled=false;void fieldRefresh();}
});
const gear=document.createElement("button");gear.type="button";gear.className="icon-btn";gear.title="Impostazioni";gear.innerHTML=fieldIcon("settings",23);gear.setAttribute("aria-label","Impostazioni");
const actions=document.createElement("div");actions.className="header-actions";actions.append(gear);
const commands=document.createElement("div");commands.className="lab-files";
commands.innerHTML='<button id="field-consult" class="btn primary" disabled>Consulta misure</button><button id="field-return" class="btn secondary" disabled>Torna in acquisizione</button>';
const modeAction=document.createElement("div");modeAction.className="mode-action";modeAction.hidden=true;modeAction.append(commands.querySelector("#field-return"));
const header=document.querySelector(".topbar"),nav=document.querySelector(".navwrap");
const compactTop=document.createElement("div");compactTop.className="compact-top";
header.before(compactTop);compactTop.append(header,nav);
const compactHeader=header.querySelector(".statusline");compactHeader.className="compact-header";
const compactDevice=document.createElement("div");compactDevice.className="compact-device";
compactDevice.append(header.querySelector(".device-name"),actions);
compactHeader.append(modeAction,compactDevice);
header.querySelector(".brandline").remove();
fieldPanel.append(commands);
async function c3OperatorHeaders(){
  const r=await fetch("/api/operator/challenge",{headers:{"X-C3-Request":"yes"},cache:"no-store"});
  if(!r.ok)throw Error("Contesto operatore non disponibile: "+r.status);
  const data=await r.json();
  if(!/^[0-9a-f]{64}$/.test(data.challenge))throw Error("Contesto operatore non valido");
  return {"X-C3-Operator":data.challenge};
}
async function fieldCommand(url,headers){
  if(field.commanding||field.loading)return;
  if(c3Mode()){
    if(!field.status?.revision){fieldMsg("Rileggere lo stato del dispositivo.", "warning");return;}
    if(!field.status.operator_pc_ready){fieldMsg("Operazione non disponibile: flusso operatore non abilitato nello stato corrente.", "warning");return;}
    headers={...headers,"X-Field-Revision":field.status.revision};
  }
  const returning=url==="/api/return";let sent=false;
  field.commanding=true;
  $("#field-consult").disabled=true;$("#field-return").disabled=true;
  $("#field-load").disabled=true;$("#field-archive").disabled=true;
  fieldSyncView(false);
  try{
    if(c3Mode()){
      url=returning?"/api/operator/return":"/api/operator/consult";
      headers={...headers,...await c3OperatorHeaders()};
    }else headers={...headers,...testAdminHeaders()};
    sent=true;
    const r=await fetch(url,{method:"POST",headers,cache:"no-store"});fieldOutcome(await r.text(),r.ok,returning?"Ritorno in acquisizione":"Consultazione");}
  catch(e){fieldMsg((sent?"Esito non confermato: ":"Comando non inviato: ")+e.message, "error");}
  finally{field.commanding=false;void fieldRefresh();}
}
$("#field-consult").addEventListener("click",async()=>{
  try{
    const pcTest=!c3Mode()||field.status?.pc_trial_only===true;
    const prompt=pcTest?"Solo PC e SD di prova: espulsione sicura Windows già completata? Non usare sul TL2310.":"Verificare che lo strumento sia fermo e abbia terminato il salvataggio. Se collegato a Windows, eseguire prima l’espulsione sicura. Non avviare altre misure fino al ritorno in acquisizione. Confermi?";
    if(await appConfirm(prompt))void fieldCommand("/api/consult",pcTest?{"X-PoC-Host-Ejected":"yes"}:{"X-C3-Host-Ready":"yes"});
  }catch(e){fieldMsg(e.message, "error");}
});
$("#field-return").addEventListener("click",async()=>{try{if(await appConfirm("Tornare in acquisizione senza archiviare?"))void fieldCommand("/api/return",{"X-PoC-Command":"return"});}catch(e){fieldMsg(e.message, "error");}});
// Preserve original File handles only after a successful import. No file writes.
const localLoadFiles=loadFiles;
loadFiles=async function(fileList){
  const previous=state.files,expected=state.epoch+1;
  await localLoadFiles(fileList);
  if(state.epoch===expected&&state.files!==previous){
    field.revision=null;
    field.originals=new Map(fileList.map(f=>[f.name,f]));
    $("#field-raw-exports").replaceChildren();
  }
};
$("#clear").addEventListener("click",()=>{field.originals.clear();$("#field-raw-exports").replaceChildren();});
async function fieldPrepareOriginals(){
  if(!state.files.length||state.importing)throw Error("Importare prima i CSV");
  const source=state.files,epoch=state.epoch;
  // All originals, including excluded measurements; only ID corrections are applied.
  const snapshot=JSON.stringify([...state.edits.values()]);
  const report=buildReport(source,settings(),{edits:JSON.parse(snapshot)});
  const prepared=[];
  for(const file of source){
    const original=field.originals.get(file.fileKey);
    if(!original)throw Error("Originale non disponibile: "+file.fileKey);
    const bytes=new Uint8Array(await original.arrayBuffer());
    const corrections=report.corrections.filter(c=>c.fileKey===file.fileKey);
    prepared.push({name:file.fileKey,count:corrections.length,
      bytes:correctRawIds({fileKey:file.fileKey,originalBytes:bytes,currentBytes:bytes,corrections})});
  }
  if(epoch!==state.epoch||source!==state.files||snapshot!==JSON.stringify([...state.edits.values()]))throw Error("Dati modificati: ripetere la preparazione");
  return prepared;
}
$("#field-originals").addEventListener("click",async()=>{
  const area=$("#field-raw-exports");area.replaceChildren();$("#field-originals").disabled=true;
  try{
    const prepared=await fieldPrepareOriginals();
    for(const entry of prepared){
      const b=document.createElement("button");b.className="btn quiet";b.textContent=entry.name+" · "+entry.count+" ID corretti";
      b.addEventListener("click",()=>{
        const url=URL.createObjectURL(new Blob([entry.bytes],{type:"text/csv"}));
        const a=document.createElement("a");a.href=url;a.download="COLLAUDO-"+entry.name;a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);
      });area.append(b);
    }
    fieldMsg("Copie di prova preparate per il PC (istantanea: rigenerare dopo ogni modifica). Solo Commento/ID modificato; nessun originale SD sovrascritto.", "success");
  }catch(e){fieldMsg("Preparazione non riuscita: "+e.message, "error");}
  finally{$("#field-originals").disabled=false;}
});
const draftIds=["qc10","target","q10min","q10max","qc02","q02min","q02max","decimals","loq","high",
  "report-order","print-company","print-site","print-instrument","print-asset","print-logo-layout","loq-on","high-on","print-signature"];
const draftPanel=document.createElement("section");draftPanel.className="card lab-card";
draftPanel.innerHTML='<div class="card-head"><div><h3>Configurazione report</h3><p class="small muted" id="draft-help">Configurazione condivisa tra Strumento, Personalizzazione e Report Manager. Logo immagine, operatore e data report restano temporanei.</p></div></div><div class="lab-files"><button id="draft-load" class="btn secondary" type="button">Carica configurazione</button><button id="draft-save" class="btn primary" type="button" disabled>Salva configurazione</button></div><p id="draft-status" class="small muted" role="status">Caricamento configurazione…</p>';
fieldPanel.after(draftPanel);
let draftRevision=null,draftBusy=false,draftReadPromise=null,c3DraftAttempted=false;
const draftStatus=(t,kind="info",quiet=false)=>{$("#draft-status").textContent=t;if(settingsDialog.open&&!quiet)fieldToast(t,"settings",kind);};
const draftValues=()=>{
  const values=Object.fromEntries(draftIds.map(id=>{const el=$("#"+id);return [id,el.type==="checkbox"?el.checked:el.value];}));
  const rows=$("#report-operator-rows");
  if(rows&&!$("#report-operator-admin").hidden)values.operators=[...rows.children].map(row=>({code:row.querySelector("[data-code]").value.trim(),name:row.querySelector("[data-name]").value.trim()}));
  return values;
};
function operatorDraftRow(entry={code:"",name:""}){
  const row=document.createElement("div");row.className="operator-admin-row";
  row.innerHTML='<label>Sigla<input data-code maxlength="32"></label><label>Nominativo<input data-name maxlength="120"></label><button type="button" class="btn operator-delete">Elimina</button>';
  row.querySelector("[data-code]").value=entry.code;
  row.querySelector("[data-name]").value=entry.name;
  row.querySelector("button").onclick=()=>row.remove();
  $("#report-operator-rows").append(row);
}
const emptyC3Draft={...draftValues(),qc10:"",qc02:"",target:"",q10min:"",q10max:"",q02min:"",q02max:"",decimals:"",loq:"",high:"","loq-on":false,"high-on":false,"report-order":"original"};
function draftValidate(values){
  if(!values||Object.keys(values).some(id=>!draftIds.includes(id)&&!(c3Mode()&&id==="operators"))||!draftIds.every(id=>Object.hasOwn(values,id)&&typeof values[id]===($("#"+id).type==="checkbox"?"boolean":"string")))throw Error("Configurazione non compatibile");
  if(c3Mode()){validateReportOperators(values.operators??[]);config(settingsFromValues(id=>values[id],true));}
}
function draftApply(values){
  draftValidate(values);
  for(const id of draftIds){const el=$("#"+id);if(el.type==="checkbox")el.checked=values[id];else el.value=values[id];}
  if(c3Mode()){
    const operators=validateReportOperators(values.operators??[]);
    $("#report-operator-rows").replaceChildren();operators.forEach(operatorDraftRow);
    reportSettingsOverride={...values,operators};
  }else clearSelections();
  render();
}
function draftControls(){
  $("#draft-load").hidden=c3Mode();$("#draft-load").disabled=draftBusy;
  $("#draft-save").disabled=draftBusy||draftRevision===null||(c3Mode()&&(!secureCsrf||!statusFresh()));
  if(c3Mode())for(const id of draftIds)if(id!=="report-order")$("#"+id).disabled=draftBusy;
  $("#report-operator-admin").hidden=!c3Mode();
  for(const el of $("#report-operator-admin").querySelectorAll("input,button"))el.disabled=draftBusy||!secureCsrf||!statusFresh();
}
async function draftLoad(automatic=false){
  if(draftReadPromise)return draftReadPromise;
  if(draftBusy)return false;
  draftBusy=true;draftControls();
  if(!automatic&&!await appConfirm("Caricare la configurazione salvata? Le modifiche locali saranno sostituite.")){
    draftBusy=false;draftControls();return false;
  }
  const work=async()=>{
    try{
      const res=await fieldFetch("/api/field/settings");
      const values=await res.json(),rev=res.headers.get("X-Config-Revision");
      if(!rev)throw Error("Revisione assente");
      if(c3Mode()){
        const next=values===null?emptyC3Draft:values;
        draftValidate(next);reportSettingsReadWarning="";
        // Preserve the operator's current sort unless a different saved revision is loaded.
        const order=$("#report-order").value;
        const sameRevision=draftRevision===rev&&reportSettingsOverride!==null;
        draftApply(next);
        if(sameRevision){$("#report-order").value=order;render();}
      }else if(values!==null)draftApply(values);
      draftRevision=rev;draftStatus(values===null?"Nessuna configurazione salvata. Parametri facoltativi.":"Configurazione caricata dal dispositivo.", "info",automatic);
      if(c3Mode()){await logoLoad();await headerLoad();}
      return true;
    }catch(e){
      draftRevision=null;draftStatus("Caricamento non riuscito: "+e.message, "error");
      if(c3Mode()){reportSettingsReadWarning="Configurazione persistente non verificata; utilizzata l'ultima configurazione disponibile, senza inventare criteri.";render();await logoLoad();await headerLoad();}
      return false;
    }
  };
  draftReadPromise=work().finally(()=>{draftBusy=false;draftReadPromise=null;draftControls();});
  return draftReadPromise;
}
$("#draft-load").addEventListener("click",()=>void draftLoad());
$("#draft-save").addEventListener("click",async()=>{
  if(draftBusy||draftRevision===null||(c3Mode()&&(!secureCsrf||!statusFresh())))return;
  const values=draftValues();
  try{
    if(c3Mode()){
      values.operators=validateReportOperators(values.operators??[]);
      if(new TextEncoder().encode(JSON.stringify(values)).length>3072)throw Error("Configurazione oltre il limite di 3072 byte");
    }
    config(c3Mode()?settingsFromValues(id=>values[id],true):settings());
  }
  catch(e){draftStatus("Configurazione non valida: "+e.message, "warning");return;}
  draftBusy=true;draftControls();
  try{
    const res=await fetch("/api/field/settings",{method:"POST",cache:"no-store",headers:{"X-Field-Read":"yes",...testAdminHeaders(),"X-Field-Write":"report-draft","X-Config-Revision":draftRevision,"Content-Type":"application/json"},body:JSON.stringify(values)});
    if(!res.ok)throw Error(res.status+" "+await res.text());
    const rev=res.headers.get("X-Config-Revision"),saved=await res.json();
    if(!rev)throw Error("Conferma di revisione assente");
    if(c3Mode()){
      draftValidate(saved);
      if(draftIds.some(id=>saved[id]!==values[id])||JSON.stringify(saved.operators)!==JSON.stringify(values.operators))throw Error("Rilettura differente dalla configurazione inviata");
      reportSettingsReadWarning="";draftApply(saved);
    }
    draftRevision=rev;draftStatus("Configurazione salvata sul dispositivo"+(c3Mode()?" e risultati aggiornati.":". Verificare dopo riavvio."), "success");
  }catch(e){draftRevision=null;draftStatus("Salvataggio non confermato: "+e.message+(c3Mode()?" · Chiudere e riaprire Impostazioni per ricaricare.":" · Ricaricare prima di riprovare."), "error");}
  finally{draftBusy=false;draftControls();}
});
async function fieldFetch(url,headers={}){
  const res=await fetch(url,{headers:{"X-Field-Read":"yes",...headers},cache:"no-store"});
  if(!res.ok)throw Error(res.status+" "+await res.text());
  return res;
}
function fieldHex(path){return [...new TextEncoder().encode(path)].map(v=>v.toString(16).padStart(2,"0")).join("");}
async function fieldList(scope){
  const read=async q=>{
    const data=await (await fieldFetch("/api/field/list?scope="+q)).json();
    if(!Array.isArray(data.entries)||typeof data.revision!=="string")throw Error("Elenco non valido");
    return data;
  };
  if(scope!=="archive"||!c3Mode())return read(scope);
  const index=await read("archive-months");
  if(index.entries.length>512||new Set(index.entries).size!==index.entries.length||
     index.entries.some(m=>typeof m!=="string"||!/^\d{4}-(0[1-9]|1[0-2])$/.test(m)))throw Error("Indice archivio non valido");
  const entries=[];
  for(const month of [...index.entries].sort().reverse()){
    const data=await read("archive&month="+month);
    if(data.revision!==index.revision||data.entries.length>257)throw Error("Archivio modificato durante la lettura");
    entries.push(...data.entries);
  }
  return {revision:index.revision,entries};
}
async function fieldBytes(entry,revision){
  if(!revision||entry.size>1024*1024)throw Error("File oltre limite PoC 1 MiB o revisione assente");
  const res=await fieldFetch("/api/field/file?id="+fieldHex(entry.path),{"X-Field-Revision":revision});
  const data=new Uint8Array(await res.arrayBuffer());
  if(data.length!==entry.size)throw Error("Dimensione file differente dall'elenco");
  return data;
}
async function fieldRefresh(){
  // C3 password verification runs synchronously on the ESP HTTP task.
  // Avoid queuing routine status requests behind an outstanding login.
  if(secureLoginPending||field.commanding)return;
  const seq=++field.refreshSeq;
  try{
    const response=await fetch("/api/status",{cache:"no-store"});
    if(!response.ok)throw Error("Stato non disponibile");
    const status=await response.json();
    if(seq!==field.refreshSeq)return;
    const owner=status.error?"ERROR":status.owner;
    if(!["USB_HOST","FIRMWARE","NONE","ERROR"].includes(owner))throw Error("Stato non valido");
    if(owner!==field.lastOwner){
      if(field.lastOwner==="FIRMWARE"||owner==="FIRMWARE"){
        quietReportFeedback=true;try{$("#clear").click();$("#archive-clear").click();}finally{quietReportFeedback=false;}
        field.revision=null;field.archiveRevision=null;
      }
      field.auto={logger:false,archive:false};field.lastOwner=owner;
    }
    field.owner=owner;field.status=status;field.secureMode=status.secure_admin===true;c3Profile=status.c3_http===true;
    if(c3Mode()&&!c3DraftAttempted&&!status.ota_active){
      c3DraftAttempted=true;draftRevision=null;reportSettingsOverride={...emptyC3Draft};
      reportSettingsReadWarning="Caricamento configurazione persistente…";
      await draftLoad(true);if(seq!==field.refreshSeq)return;
    }else if(!c3Mode()&&c3DraftAttempted){
      c3DraftAttempted=false;reportSettingsOverride=null;printHeaderApplied=null;headerRevision=null;reportSettingsReadWarning="";draftRevision=null;draftControls();
    }
    const mode=status.storage_recovery_required?"Ripristino memoria":status.maintenance_hold&&owner==="NONE"?"Manutenzione":{USB_HOST:"Acquisizione",FIRMWARE:"Consultazione",NONE:"Memoria non disponibile",ERROR:"Errore memoria"}[field.owner]||"Stato sconosciuto";
    document.querySelector(".mode strong").textContent=mode;
    document.querySelector(".mode").className="mode "+({USB_HOST:"green",FIRMWARE:"blue",ERROR:"red",NONE:"amber"}[field.owner]||"neutral");
    fieldPill("usb",field.owner==="USB_HOST"?"Pronta":field.owner==="FIRMWARE"?"In pausa":"Non disponibile",field.owner==="USB_HOST"?"green":field.owner==="ERROR"?"red":"amber");
    fieldPill("wifi",status.sta_connected?"STA connessa":status.ap_active?"Access point":"Assente",status.sta_connected||status.ap_active?"green":"amber");
    fieldPill("sd",status.error?"Errore":field.owner==="FIRMWARE"?"Montata":field.owner==="USB_HOST"?"Host USB":"Non assegnata",status.error?"red":field.owner==="FIRMWARE"?"green":"neutral");
    if(status.c3_http){
      const backup=status.backup_result||"DISABLED";
      fieldPill("backup",backup==="VERIFIED_TEST_COPY"?"Verificato (test)":backup==="DISABLED"?"Disabilitato":backup==="CLOCK_REQUIRED"?"Ora non sincronizzata":backup,backup==="VERIFIED_TEST_COPY"?"green":"neutral");
    }else fieldPill("backup","Non operativo","neutral");
    $("#field-status").textContent=mode+" · IP "+(status.ip||"—")+(status.busy?" · Operazione in corso":"");
    if(status.last_close_matches_card&&status.last_close_job){
      const description={PREPARING:"accettazione non confermata",READY:"lavoro preparato, esito da verificare",ARCHIVED:"archivio verificato, ritorno USB da verificare",USB_RESTORED:"archivio verificato e USB ripristinata"}[status.last_close_phase]||"esito da verificare";
      $("#field-status").textContent+=" · Ultima chiusura "+status.last_close_month+": "+description;
    }
    if(status.last_close_uncertain)$("#field-status").textContent+=" · Persistenza esito da verificare";
    $("#field-technical-status").textContent=(status.heap_free===undefined?"Rete: ":"Heap libero "+status.heap_free+" B · Rete: ")+(status.network_result||"—")+(status.button_ready?" · Pulsante: "+(status.button_result||"—"):"");
    $("#field-archive-unavailable").hidden=false;
    const ready=field.owner==="FIRMWARE"&&!status.busy&&!field.commanding;
    $("#archive-test-run").disabled=!ready||!status.archive_test;
    $("#smb-test-run").disabled=!ready||!status.smb_test||!status.sta_connected;
    $("#field-consult").disabled=field.owner!=="USB_HOST"||status.busy||!status.experimental_handoff||field.loading||field.commanding;
    modeAction.hidden=field.owner!=="FIRMWARE";
    $("#field-return").textContent=status.busy?"Attendere":"Torna in acquisizione";
    $("#field-return").disabled=!ready||field.loading||!status.experimental_handoff;
    $("#field-load").disabled=!ready||field.loading;$("#field-archive").disabled=!ready||field.loading;
    fieldSyncView(true);secureUiSync();
  }catch(e){if(seq!==field.refreshSeq)return;console.warn("Device status refresh",e);field.lastRefreshError=String(e?.stack||e);field.owner=null;field.status=null;modeAction.hidden=true;$("#field-technical-status").textContent="Dispositivo non raggiungibile";$("#field-status").textContent="Dispositivo non raggiungibile";document.querySelector(".mode strong").textContent="Offline";$("#field-load").disabled=true;$("#field-archive").disabled=true;$("#field-consult").disabled=true;$("#field-return").disabled=true;$("#archive-test-run").disabled=true;$("#smb-test-run").disabled=true;for(const k of ["usb","wifi","sd","backup"])fieldPill(k,"—","neutral");fieldSyncView(false);secureUiSync();}
}
$("#field-load").addEventListener("click",async()=>{
  const automatic=automaticFieldRead;
  if(field.loading||field.commanding||field.owner!=="FIRMWARE"||field.status?.busy)return;
  if(state.files.length&&!await appConfirm("Rileggere i CSV? Le modifiche locali e le selezioni saranno sostituite soltanto se la lettura riesce."))return;
  if(field.loading||field.commanding||field.owner!=="FIRMWARE"||field.status?.busy)return;
  field.auto.logger=true;field.loading=true;$("#field-load").disabled=true;$("#field-archive").disabled=true;$("#field-return").disabled=true;
  fieldMsg("Lettura CSV…", "progress",automatic);
  const epoch=state.epoch;
  try{
    if(c3Mode()&&!settingsDialog.open)await draftLoad(true);
    const data=await fieldList("logger");
    if(data.entries.reduce((n,e)=>n+e.size,0)>8*1024*1024)throw Error("Totale CSV oltre limite del dispositivo (8 MiB)");
    const incoming=[];
    for(const entry of data.entries){
      const bytes=await fieldBytes(entry,data.revision);
      incoming.push(new File([bytes],entry.path.split("/").pop(),{type:"text/csv"}));
    }
    if(epoch!==state.epoch)throw Error("Importazione annullata: dati modificati nel frattempo");
    if(field.owner!=="FIRMWARE")throw Error("Consultazione terminata");
    if(!incoming.length){quietReportFeedback=true;try{$("#clear").click();}finally{quietReportFeedback=false;}field.revision=data.revision;fieldMsg("Nessun CSV disponibile.", "info",automatic);return;}
    const previous=state.files;
    quietReportFeedback=true;try{await loadFiles(incoming);}finally{quietReportFeedback=false;}
    if(state.files===previous||field.owner!=="FIRMWARE")throw Error($("#message").textContent||"Importazione non confermata");
    field.revision=data.revision;
    fieldMsg("CSV caricati.", "success",automatic);
  }catch(e){fieldMsg("Lettura interrotta: "+e.message, "error");}
  finally{field.loading=false;void fieldRefresh();}
});
$("#field-archive").addEventListener("click",async()=>{
  if(field.loading||field.commanding||field.owner!=="FIRMWARE"||field.status?.busy)return;
  field.auto.archive=true;field.loading=true;$("#field-load").disabled=true;$("#field-archive").disabled=true;$("#field-return").disabled=true;
  archiveStatus("Lettura archivio…");
  const epoch=archiveState.epoch;
  try{
    const data=await fieldList("archive");
    const entries=data.entries.map(entry=>({...archiveEntry(entry.path),size:entry.size}));
    if(epoch!==archiveState.epoch||field.owner!=="FIRMWARE")throw Error("Archivio cambiato nel frattempo");
    // Lazy adapters: existing V9 preview and search read only requested bytes.
    const adapters=entries.map(entry=>({
      name:entry.name,webkitRelativePath:entry.path,size:entry.size,
      async arrayBuffer(){return (await fieldBytes(entry,data.revision)).buffer;}
    }));
    selectArchiveFiles(adapters);field.archiveRevision=data.revision;
    archiveStatus(entries.length+" CSV sul dongle · lettura su richiesta");
  }catch(e){archiveStatus("Lettura interrotta: "+e.message);}
  finally{field.loading=false;void fieldRefresh();}
});
// The V9 local download function expects a File. Handle lazy remote entries separately.
const localArchiveDownload=downloadArchive;
downloadArchive=function(path){
  const f=archiveState.files.get(path);
  if(!f||f instanceof Blob)return localArchiveDownload(path);
  void (async()=>{try{
    const data=await f.arrayBuffer(),url=URL.createObjectURL(new Blob([data],{type:"text/csv"}));
    const a=document.createElement("a");a.href=url;a.download=f.name;a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);
  }catch(e){archiveStatus("Download non riuscito: "+e.message);}})();
};
$("#field-export").addEventListener("click",()=>{
  try{
    if(!state.report)throw Error("Nessun report elaborato");
    const data=serializeCumulative(state.report,{operator:$("#report-operator").value,reportDate:$("#print-date").value,site:"",asset:reportValue("print-asset")},{schema:"v2"});
    const url=URL.createObjectURL(new Blob([data],{type:"text/csv;charset=utf-8"}));
    const a=document.createElement("a");a.href=url;a.download="cumulativo-COLLAUDO.csv";a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);
    fieldMsg("Cumulativo di prova scaricato sul PC. Nessuna scrittura SD.", "success");
  }catch(e){fieldMsg("Esportazione non riuscita: "+e.message, "error");}
});
// One settings panel based on approved mockup CSS; keep existing V9 controls and listeners.
const settingsDialog=document.createElement("dialog");settingsDialog.id="field-settings-dialog";
settingsDialog.className="dialog settings-dialog";
settingsDialog.setAttribute("aria-label","Impostazioni Smart USB Manager");
settingsDialog.style.cssText="margin:auto;color:var(--text);padding:0;max-width:calc(100vw - 24px)";
settingsDialog.innerHTML='<div class="dialog-head"><div><div class="eyebrow">AMMINISTRAZIONE</div><h2>Impostazioni</h2></div><button class="icon-btn neutral-btn" id="field-settings-close" type="button" aria-label="Chiudi">'+fieldIcon("close",23)+'</button></div><div class="settings-grid"><nav class="settings-nav" aria-label="Categorie"></nav><div class="settings-form" id="field-settings-content"></div></div><div class="dialog-foot" id="settings-session-footer" hidden></div>';
document.body.append(settingsDialog);
const style=document.createElement("style");
style.textContent=`
#field-settings-dialog:not([open]){display:none!important}
#field-settings-dialog::backdrop{background:#192c40aa}
#field-settings-dialog [hidden]{display:none!important}
#field-settings-dialog[open]{display:flex;flex-direction:column;width:min(980px,calc(100vw - 24px));height:min(740px,calc(100dvh - 24px));max-height:calc(100dvh - 24px);overflow:hidden}
#field-settings-dialog[open][data-locked="true"]{width:min(380px,calc(100vw - 24px));height:fit-content!important;min-height:0!important;max-height:calc(100dvh - 24px);overflow:auto;align-self:center;inset:0;margin:auto!important}
#field-settings-dialog[data-locked="true"]>.lab-fields{display:block;padding:18px 20px 20px!important;border-bottom:0!important}
#field-settings-dialog[data-locked="true"] .dialog-head{padding:16px 20px}
#field-settings-dialog[data-locked="true"] .dialog-head .eyebrow{display:none}
#field-settings-dialog[data-locked="true"] #secure-login-form .lab-fields{gap:16px}
#field-settings-dialog[data-locked="true"] #secure-login-form label{display:grid;gap:8px}
#field-settings-dialog[data-locked="true"] #secure-admin-msg:not(:empty){display:block!important;margin:10px 0 0}
#field-settings-dialog .settings-form :is(form,fieldset,details,section)>.lab-files{gap:12px;row-gap:12px}
#field-settings-dialog .settings-form form>fieldset+ .lab-files{margin-top:0}
#field-settings-dialog .settings-form .lab-fields{row-gap:14px;column-gap:12px}
#field-settings-dialog .settings-form :is(label,.lab-fields)+:is(button,.lab-files){margin-top:4px}
#field-settings-dialog .settings-form .settings-block>.lab-files{margin:0}
#field-settings-dialog .settings-form .settings-block{padding:16px;gap:14px}
#field-settings-dialog .settings-form .diagnostic-group{display:grid;gap:14px}
#field-settings-dialog .settings-form details.diagnostic-group{display:block;padding:14px;border:1px solid var(--line);border-radius:10px}
#field-settings-dialog .settings-form details.diagnostic-group[open]>summary{margin-bottom:14px}
#field-settings-dialog .settings-form details.diagnostic-group>div{display:grid;gap:14px;min-width:0}
#field-settings-dialog .settings-form #system-status-grid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:10px 14px}
#field-settings-dialog #system-status-grid strong{display:block;overflow-wrap:anywhere}
@media(max-width:480px){#field-settings-dialog .settings-form #system-status-grid{grid-template-columns:1fr}}
#field-settings-dialog .dialog-foot{display:flex;align-items:center;justify-content:space-between;gap:12px;padding:12px 20px}
#field-settings-dialog .dialog-foot .lab-files{display:flex;align-items:center;justify-content:space-between;width:100%;margin:0;padding:0}
#field-settings-dialog .settings-form{padding:18px 20px;gap:12px}
#field-settings-dialog .field-settings-section>h3,#field-settings-dialog .field-settings-section>p{margin:0}
#field-settings-dialog .field-settings-section .lab-fields{gap:12px;align-items:end}
#field-settings-dialog #secure-login-form .lab-fields{display:grid;grid-template-columns:minmax(0,1fr);gap:14px}
#field-settings-dialog #secure-login-form button{width:100%}
#field-settings-dialog #secure-login-form input{width:100%;box-sizing:border-box}
#field-settings-dialog .field-settings-section .lab-files{gap:10px;align-items:center}
#field-settings-dialog .settings-form form{display:grid;gap:14px;min-width:0}
#field-settings-dialog .settings-form form>button{justify-self:start}
#field-settings-dialog #secure-login-form button{justify-self:stretch}
#field-settings-dialog .settings-form .lab-card>.lab-files{padding:0 16px 16px;margin:0}
#field-settings-dialog #draft-status,#field-settings-dialog #field-setup-msg{display:none!important}
#field-settings-dialog .settings-block{display:grid;gap:12px;padding:16px;border:1px solid var(--line);border-radius:12px;min-width:0}
#field-settings-dialog .settings-block h3,#field-settings-dialog .settings-block p{margin:0}
#field-settings-dialog .firmware-summary{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:16px;background:#f6f8fb}
#field-settings-dialog .firmware-summary strong{display:block;overflow-wrap:anywhere}
#field-settings-dialog .firmware-card-head{display:flex;justify-content:space-between;align-items:center;gap:14px;flex-wrap:wrap}
#field-settings-dialog .file-choice{display:flex;align-items:center;gap:10px;flex-wrap:wrap}
#field-settings-dialog .file-choice .file-name{flex:1;min-width:100px;border:1px solid var(--line);border-radius:8px;padding:9px 12px;overflow-wrap:anywhere}
#field-settings-dialog .file-choice input{position:absolute;width:1px;height:1px;opacity:0;pointer-events:none}
#field-settings-dialog #firmware-technical{padding:14px}
@media(max-width:600px){#field-settings-dialog .firmware-summary{grid-template-columns:1fr}}
#field-toasts{position:fixed;z-index:10000;right:16px;top:16px;width:min(360px,calc(100vw - 32px));display:grid;gap:8px;pointer-events:none}
.field-toast{pointer-events:auto;background:var(--surface,#fff);color:var(--text,#20334a);border:1px solid var(--line,#d6dee6);border-left:4px solid #2866b5;border-radius:10px;padding:12px;box-shadow:0 6px 20px #192c4029;display:flex;align-items:center;justify-content:space-between;gap:10px;overflow-wrap:anywhere}
.field-toast.success{border-left-color:#238447}.field-toast.warning{border-left-color:#b17b10}.field-toast.error{border-left-color:#b73333}
.field-toast .icon-btn{flex:0 0 auto;font-size:20px;min-width:28px;min-height:28px}
#field-message,#message,#field-gate-message,#secure-admin-msg{display:none!important}
#field-settings-dialog>.dialog-head,#field-settings-dialog>.dialog-foot,#field-settings-dialog>.lab-fields{flex:0 0 auto;min-width:0}
#field-settings-dialog .settings-grid{flex:1 1 auto;min-height:0;min-width:0;overflow:hidden;grid-template-rows:minmax(0,1fr)}
#field-settings-dialog .settings-nav{min-height:0;min-width:0;overflow:auto}
#field-settings-dialog .settings-form{min-width:0;min-height:0;overflow:auto;overscroll-behavior:contain}
#field-settings-dialog .settings-form>*{flex:0 0 auto;min-width:0;max-width:100%}
#field-settings-dialog .field-settings-section{display:grid;gap:12px;min-width:0}
#field-settings-dialog .lab-fields{grid-template-columns:repeat(2,minmax(0,1fr))}
#field-settings-dialog .lab-fields>*{min-width:0}
#field-settings-dialog .lab-fields input,#field-settings-dialog .lab-fields select{min-width:0;max-width:100%}
#field-settings-dialog .lab-files{flex-wrap:wrap}
#field-settings-dialog .lab-files>.btn{max-width:100%;min-width:0;white-space:normal;overflow-wrap:anywhere}
#field-settings-dialog #secure-ota-version{display:block;overflow-wrap:anywhere}
#field-settings-dialog #secure-ota-slots,#field-settings-dialog #secure-ota-state,#field-settings-dialog #secure-ota-remaining{display:block}
#field-settings-dialog .field-ota-panel{padding:14px;min-width:0}#field-settings-dialog .field-ota-panel [hidden]{display:none!important}
#field-settings-dialog .field-ota-release-row{padding:12px 0;border-bottom:1px solid var(--line);margin-bottom:4px}
#ota-monitor-panel{border:1px solid var(--line);border-radius:12px;padding:16px;display:grid;gap:12px;background:var(--surface,#fff);min-width:0;flex:0 0 auto}
#ota-monitor-panel h3,#ota-monitor-panel p{margin:0}
#ota-monitor-panel .ota-monitor-versions{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:10px}
#ota-monitor-panel .ota-monitor-versions strong{display:block;overflow-wrap:anywhere;font-size:13px}
#ota-monitor-phase{font-size:clamp(17px,3vw,23px);font-weight:750}
#ota-monitor-progress{display:grid;gap:7px}
#ota-monitor-progress progress{width:100%;height:13px;accent-color:#2866b5}
#ota-monitor-percent{font-weight:750;font-size:24px}
#ota-monitor-warning{border:1px solid #e8c77d;border-radius:8px;padding:10px;color:#785200;background:#fff8e6;font-weight:600}
#ota-monitor-panel[data-stale="true"] progress{opacity:.55}
@media(max-width:480px){#ota-monitor-panel .ota-monitor-versions{grid-template-columns:minmax(0,1fr)}}
#field-settings-dialog .display-preview{max-width:100%;overflow:hidden}
#field-settings-dialog .dongle{max-width:100%}
#field-settings-dialog .lcd{width:min(208px,48vw)}
#field-settings-dialog .device-shell{min-width:0}
@media(max-width:700px){
 #field-settings-dialog .settings-grid{display:flex;flex-direction:column}
 #field-settings-dialog .settings-nav{flex:0 0 auto;flex-direction:row;flex-wrap:nowrap;overflow-x:auto;border-right:0;border-bottom:1px solid var(--line)}
 #field-settings-dialog .settings-nav button{flex:0 0 auto;white-space:nowrap}
 #field-settings-dialog .settings-form{flex:1 1 auto}
}
@media(max-width:480px){#field-settings-dialog .lab-fields{grid-template-columns:minmax(0,1fr)}}
@media(max-height:460px){
 #field-settings-dialog .settings-form{padding:10px 12px}
 #field-settings-dialog .dialog-head,#field-settings-dialog .dialog-foot{padding:8px 12px}
}
`;
document.head.append(style);
const analytic=$("#lab-settings").closest("details"),print=$("#print-company").closest("details");
const devicePanel=document.createElement("section");devicePanel.className="field-settings-section";
devicePanel.innerHTML='<h3>Display e LED</h3><p class="small muted">Con il risparmio attivo, display e LED si riattivano al pulsante, al cambio di stato o alla scrittura USB. Il LED si spegne dopo il timeout; impostare luminosità a riposo 0% per spegnere la retroilluminazione.</p><div class="display-preview"><div class="dongle"><div class="metal"></div><div class="device-shell"><div id="dev-lcd-preview" class="lcd" style="--lcd-accent:var(--lcd-neutral);--lcd-brightness:1"><div class="lcd-head"><span>ANTEPRIMA</span><span>LCD</span></div><div class="lcd-title">160 × 80</div><div class="lcd-address" id="dev-preview-level">Caricare</div><div class="lcd-foot">Configurazione</div></div><span id="dev-led-preview" class="device-led neutral" style="opacity:0"></span></div></div><small id="dev-preview-note">Caricare la configurazione dal dispositivo.</small></div><form id="device-form"><fieldset id="dev-fields" disabled style="border:0;margin:0;padding:0;min-width:0"><div class="lab-fields"><label><span><input id="dev-save" type="checkbox"> Risparmio energetico display e LED</span></label><label>Timeout display e LED (s)<input id="dev-timeout" type="number" min="1" max="3600" required></label><label>Luminosità LCD (%)<input id="dev-normal" type="number" min="1" max="100" required></label><label>Luminosità a riposo (0% = spento)<input id="dev-dim" type="number" min="0" max="100" required></label><label>Rotazione LCD<select id="dev-rotation"><option value="0">0°</option><option value="180">180°</option></select></label><label>Luminosità LED (0–31)<input id="dev-led" type="number" min="0" max="31" required></label><label><span><input id="dev-led-on" type="checkbox"> LED di stato attivo</span></label></div></fieldset><div class="lab-files"><button type="button" class="btn secondary" id="dev-load">Carica configurazione</button><button type="submit" class="btn primary" id="dev-store" disabled>Salva configurazione display</button></div></form><p id="dev-msg" role="status">Caricare prima la configurazione corrente.</p>';
let deviceRevision=null,deviceBusy=false,deviceCapabilities=null;
function devicePreview(){
  const lcd=$("#dev-lcd-preview"),led=$("#dev-led-preview");
  if(!deviceRevision||!deviceCapabilities){
    lcd.style.setProperty("--lcd-brightness","1");lcd.style.transform="";led.style.opacity="0";
    $("#dev-preview-level").textContent="Caricare";
    $("#dev-preview-note").textContent="Configurazione non confermata.";
    return;
  }
  const cap=deviceCapabilities;
  const validNumber=(id)=>$("#"+id).value!==""&&$("#"+id).validity.valid;
  const level=cap.lcd&&validNumber("dev-normal")?Number($("#dev-normal").value):null;
  lcd.style.setProperty("--lcd-brightness",String(level===null?1:level/100));
  lcd.style.transform=cap.rotation&&$("#dev-rotation").value==="180"?"rotate(180deg)":"";
  const ledLevel=cap.led&&$("#dev-led-on").checked&&validNumber("dev-led")?Number($("#dev-led").value)/31:0;
  led.style.opacity=String(ledLevel);
  $("#dev-preview-level").textContent=level===null?"LCD non disp.":level+"%";
  $("#dev-preview-note").textContent="Luminosità normale e rotazione indicative; LED neutro. Il risparmio energetico non è simulato.";
}
devicePanel.querySelector("#device-form").addEventListener("input",devicePreview);
function deviceApply(s){
  if(typeof s.revision!=="string"||!s.valid)throw Error("Configurazione non valida");
  const lcd=Boolean(s.lcd_pwm&&s.auto_refresh),led=Boolean(s.led_ready);
  for(const [id,key] of [["dev-normal","lcd_normal"],["dev-dim","lcd_dim"],["dev-timeout","timeout_seconds"],["dev-led","led_brightness"]])$("#"+id).value=s[key];
  $("#dev-save").checked=s.power_save;$("#dev-led-on").checked=s.led_enabled;$("#dev-rotation").value=s.rotated?"180":"0";$("#dev-rotation").disabled=!s.lcd_ready;
  for(const id of ["dev-normal","dev-dim","dev-timeout","dev-save"])$("#"+id).disabled=!lcd;
  for(const id of ["dev-led","dev-led-on"])$("#"+id).disabled=!led;
  deviceCapabilities={lcd,led,rotation:Boolean(s.lcd_ready)};
  deviceRevision=s.revision;
  devicePreview();
  $("#dev-msg").textContent="LCD PWM: "+(lcd?"disponibile":"non disponibile")+" · LED: "+(led?"disponibile":"non disponibile")+" · verifica fisica necessaria";
}
async function deviceRequest(save){
  if(deviceBusy||save&&!deviceRevision)return;
  if(save&&!$("#device-form").reportValidity())return;
  deviceBusy=true;$("#dev-store").disabled=true;$("#dev-load").disabled=true;
  $("#dev-fields").disabled=true;
  try{
    const headers={"X-Field-Read":"yes",...testAdminHeaders()};
    const options={cache:"no-store",headers};
    if(save){options.method="POST";Object.assign(headers,{"X-Field-Write":"device-settings","X-Config-Revision":deviceRevision,"Content-Type":"application/json"});
      options.body=JSON.stringify({lcd_normal:Number($("#dev-normal").value),lcd_dim:Number($("#dev-dim").value),timeout_seconds:Number($("#dev-timeout").value),power_save:$("#dev-save").checked,led_enabled:$("#dev-led-on").checked,led_brightness:Number($("#dev-led").value),rotated:$("#dev-rotation").value==="180"});}
    const res=await fetch("/api/field/device-settings",options);
    if(!res.ok)throw Error(res.status+" "+await res.text());
    deviceApply(await res.json());
    if(save)$("#dev-msg").textContent="Salvataggio confermato dal dispositivo. Verificare display e riavvio.";
  }catch(e){deviceRevision=null;deviceCapabilities=null;devicePreview();$("#dev-msg").textContent="Esito non confermato: "+e.message;}
  finally{deviceBusy=false;$("#dev-load").disabled=false;$("#dev-store").disabled=!deviceRevision;$("#dev-fields").disabled=!deviceRevision;devicePreview();}
}
devicePanel.querySelector("#dev-load").addEventListener("click",()=>void deviceRequest(false));
devicePanel.querySelector("#device-form").addEventListener("submit",e=>{e.preventDefault();void deviceRequest(true);});
// Preserve existing listeners and backend guards; move engineering controls
// out of operator pages. This is presentation separation, not authorization.
const technicalPanel=document.createElement("section");technicalPanel.className="card lab-config";
technicalPanel.innerHTML='<div style="padding:14px"><h3>Diagnostica e collaudo</h3><p class="small muted">Backup di collaudo e strumenti diagnostici isolati. Le prove sperimentali sono riservate a PC e dati sintetici.</p><p id="field-technical-status" role="status">Connessione…</p><div class="lab-files"><a class="btn secondary" href="/diagnostics">Diagnostica firmware</a></div></div>';
const technicalOriginal=technicalPanel.firstElementChild;
const advancedDiagnostics=document.createElement("details");advancedDiagnostics.className="diagnostic-group";
advancedDiagnostics.innerHTML='<summary>Diagnostica avanzata</summary><div></div>';
const diagnosticsBody=advancedDiagnostics.querySelector("div");diagnosticsBody.append(technicalOriginal);
technicalOriginal.querySelector(".lab-files").append($("#test-settings"));
const systemOverview=document.createElement("section");systemOverview.className="settings-block";
systemOverview.innerHTML='<h3>Stato del dispositivo</h3><div id="system-status-grid"><div><span class="small muted">Stato operativo</span><strong id="system-mode">—</strong></div><div><span class="small muted">Memoria</span><strong id="system-storage">—</strong></div><div><span class="small muted">Rete</span><strong id="system-network">—</strong></div><div><span class="small muted">Ora</span><strong id="system-clock">—</strong></div><div><span class="small muted">RAM disponibile</span><strong id="system-heap">—</strong></div></div>';
const systemOperations=document.createElement("section");systemOperations.className="settings-block";
systemOperations.innerHTML='<h3>Gestione operativa</h3><p class="small muted" id="system-operation-hint"></p>';
const systemAdmin=document.createElement("details");systemAdmin.className="diagnostic-group";
systemAdmin.innerHTML='<summary>Amministrazione · Cambia password</summary><div></div>';
const systemTests=document.createElement("details");systemTests.className="diagnostic-group";
systemTests.innerHTML='<summary>Strumenti di collaudo</summary><div></div>';
technicalPanel.style.cssText="display:grid;gap:14px;padding:14px";
technicalPanel.append(systemOverview,systemOperations,systemAdmin,advancedDiagnostics,systemTests);
const keyLabel=$("#field-admin-key").closest("label");
const authBar=document.createElement("div");authBar.className="lab-fields";
authBar.style.cssText="padding:10px 14px;border-bottom:1px solid var(--line)";
authBar.append(keyLabel);settingsDialog.querySelector(".dialog-head").after(authBar);
const secureAuthPanel=document.createElement("section");secureAuthPanel.className="field-settings-section";secureAuthPanel.hidden=true;secureAuthPanel.style.gridColumn="1/-1";
secureAuthPanel.innerHTML='<form id="secure-login-form" autocomplete="off"><div class="lab-fields"><label>Credenziale amministrativa<input id="secure-credential" type="password" minlength="64" maxlength="64" pattern="[0-9a-f]{64}" required autocomplete="off"></label><button class="btn primary" type="submit">Accedi</button></div></form><div class="lab-files"><span id="secure-auth-state" class="small muted">Accesso richiesto</span><button id="secure-logout" class="btn secondary" type="button" hidden>Esci</button></div><p id="secure-admin-msg" role="status" class="small muted"></p>';
authBar.append(secureAuthPanel);
settingsDialog.querySelector("#settings-session-footer").append(secureAuthPanel.querySelector(".lab-files"));
// Product categories match the approved mockup; do not expose simulated fields.
function settingsSection(title,description){
  const node=document.createElement("section");node.className="field-settings-section";
  const heading=document.createElement("h3");heading.textContent=title;
  const note=document.createElement("p");note.className="muted small";note.textContent=description;
  node.append(heading,note);return node;
}
function settingsFields(section,ids){
  const grid=document.createElement("div");grid.className="lab-fields";
  for(const id of ids)grid.append($("#"+id).closest("label"));
  section.append(grid);return grid;
}
const networkNotice=settingsSection("Rete e connessione","Configurazione permanente protetta, IP statico, DNS, fuso orario e NTP non disponibili in questa build. Le prove STA temporanee sono in Sistema e diagnostica. Non utilizzare credenziali aziendali.");
const secureNetworkPanel=document.createElement("section");secureNetworkPanel.className="field-settings-section";secureNetworkPanel.hidden=true;
secureNetworkPanel.innerHTML='<p id="secure-network-status" class="small muted">Stato non verificato</p><form id="secure-network-form" autocomplete="off"><div class="lab-fields"><label>SSID Wi-Fi<input id="secure-ssid" maxlength="32" required></label><label>Password Wi-Fi<input id="secure-wifi-pass" type="password" minlength="8" maxlength="63" required autocomplete="off"></label><label>Hostname DHCP<input id="secure-host" maxlength="31" value="turb-01" readonly required></label></div><button id="secure-trial" class="btn primary" type="submit" disabled>Prova connessione</button></form><p id="secure-network-help" class="small muted">Dopo il collegamento alla rete di prova aprire https://turb-01.local, autenticarsi e confermare dalla STA entro il tempo indicato. Se mDNS non funziona, associare il nome all’IP mostrato sul display via DNS o file hosts. L’AP resta attivo a https://192.168.4.1.</p><div class="lab-files"><button id="secure-network-confirm" class="btn primary" type="button" disabled>Conferma e salva</button><button id="secure-network-cancel" class="btn secondary" type="button" disabled>Annulla prova</button><button id="c3-ap-off" class="btn secondary" type="button" hidden disabled>Disattiva Access Point</button></div>';
secureNetworkPanel.insertAdjacentHTML("beforeend",'<div id="secure-tls-controls"><hr><h3>Certificato HTTPS</h3><p id="secure-tls-state" class="small muted" role="status">Stato non verificato</p><p class="small muted">Rinnovare con la stessa CA autorizzata e la stessa chiave TLS. Il certificato deve coprire turb-01.local e 192.168.4.1. Un SAN IP STA è facoltativo. Il nuovo certificato entra in prova al prossimo riavvio sicuro; se non confermato, al riavvio successivo viene ripristinato il precedente. Nessun riavvio automatico.</p><label>Certificato pubblico PEM<input id="secure-tls-file" type="file" accept=".pem,.crt,.cer"></label><div class="lab-files"><button id="secure-tls-stage" class="btn secondary" type="button" disabled>Prepara certificato</button><button id="secure-tls-confirm" class="btn primary" type="button" disabled>Conferma certificato</button><button id="secure-tls-cancel" class="btn secondary" type="button" disabled>Annulla preparazione</button></div></div>');
const ntpPanel=document.createElement("section");ntpPanel.hidden=true;
ntpPanel.innerHTML='<hr><h3>Data e ora · NTP</h3><div class="lab-fields"><label>Modalità<select id="ntp-mode"><option value="dhcp">Automatico (DHCP)</option><option value="manual">Server manuale</option></select></label><label>Server NTP<input id="ntp-server" maxlength="253" placeholder="es. pool.ntp.org" disabled></label></div><div class="lab-files"><button id="ntp-save" type="button" class="btn primary" disabled>Salva configurazione NTP</button><button id="ntp-sync" type="button" class="btn secondary" disabled>Sincronizza ora</button></div><p id="ntp-status" class="small muted" role="status">Stato non verificato</p><p class="small muted">Usare soltanto server autorizzati. Tornando a DHCP può servire un nuovo lease di rete; nessun riavvio automatico.</p>';
secureNetworkPanel.append(ntpPanel);
let ntpStatus=null,ntpEditing=false;
function ntpAccept(value,force=false){
  if(!value||!["dhcp","manual"].includes(value.mode)||typeof value.server!=="string")throw Error("NTP state");
  ntpStatus=value;
  if(force||!ntpEditing){$("#ntp-mode").value=value.mode;$("#ntp-server").value=value.server;ntpEditing=false;}
}
networkNotice.append(secureNetworkPanel);
const secureFirmwarePanel=document.createElement("section");secureFirmwarePanel.className="field-settings-section field-ota-panel";secureFirmwarePanel.hidden=true;
secureFirmwarePanel.innerHTML='<h3>Firmware — aggiornamento OTA</h3><p class="small muted">Solo firmware firmato compatibile. USB non disponibile durante HOLD. Le prove con il TL2310 non autorizzano la commutazione.</p><div class="lab-fields"><div><span class="muted small">Versione</span><strong id="secure-ota-version">—</strong></div><div><span class="muted small">Slot attivo / selezionato</span><strong id="secure-ota-slots">—</strong></div><div><span class="muted small">Stato</span><strong id="secure-ota-state">—</strong></div><div><span class="muted small">Conferma residua</span><strong id="secure-ota-remaining">—</strong></div></div><p id="secure-ota-digest" class="small muted" style="overflow-wrap:anywhere"></p><div class="lab-files field-ota-release-row"><button id="secure-ota-release" class="btn primary" type="button" disabled>Avvia acquisizione</button></div><label>Firmware firmato (.bin)<input id="secure-ota-file" type="file" accept=".bin,application/octet-stream"></label><div class="lab-files"><button id="secure-ota-enter" class="btn secondary" type="button" disabled>Attiva manutenzione</button><button id="secure-ota-upload" class="btn primary" type="button" disabled>Carica e verifica BIN</button><button id="secure-ota-reboot" class="btn secondary" type="button" disabled>Seleziona e riavvia</button><button id="secure-ota-confirm" class="btn primary" type="button" disabled>Conferma firmware</button><button id="secure-ota-cancel" class="btn secondary" type="button" disabled>Annulla</button><button id="secure-ota-ack" class="btn secondary" type="button" disabled>Riconcilia esito</button></div><p id="secure-ota-trial" class="small muted" hidden></p><div class="lab-files"><button id="secure-ota-accept" class="btn primary" type="button" hidden disabled>Accetta firmware</button><button id="secure-ota-restore" class="btn secondary" type="button" hidden disabled>Ripristina firmware precedente</button></div><p id="secure-ota-hint" class="small muted" role="status"></p>';
const releaseOtaPanel=document.createElement("section");releaseOtaPanel.hidden=true;
releaseOtaPanel.className="settings-block";
releaseOtaPanel.innerHTML='<h3>Aggiornamento online</h3><p class="small muted">Scarica la versione firmata pubblicata. Richiede Internet e ora NTP valida.</p><div class="lab-files"><button id="release-ota-check" type="button" class="btn secondary">Verifica aggiornamenti</button><button id="release-ota-download" type="button" class="btn primary" hidden>Aggiorna firmware</button></div><p id="release-ota-info" class="small muted" role="status">Nessun controllo eseguito.</p>';
secureFirmwarePanel.append(releaseOtaPanel);
// Reuse the actual controls and their existing permission checks.
const firmwareSummary=document.createElement("section");firmwareSummary.className="settings-block firmware-summary";
firmwareSummary.innerHTML='<div><span class="small muted">Versione installata</span></div><div><span class="small muted">Aggiornamento</span><strong id="firmware-update-state">Da verificare</strong></div><div><span class="small muted">Stato dispositivo</span><strong id="firmware-device-state">Non verificato</strong></div>';
const versionCell=secureFirmwarePanel.querySelector("#secure-ota-version").parentElement;
const technicalFacts=versionCell.parentElement;
firmwareSummary.firstElementChild.append(versionCell.querySelector("strong"));versionCell.remove();
const firmwareHeading=secureFirmwarePanel.querySelector("h3");firmwareHeading.textContent="Firmware";
firmwareHeading.nextElementSibling.textContent="Gestione dell’aggiornamento del dispositivo.";
firmwareHeading.nextElementSibling.after(firmwareSummary,releaseOtaPanel);
const firmwareManual=document.createElement("section");firmwareManual.className="settings-block";
firmwareManual.innerHTML='<h3>Aggiornamento manuale</h3><p class="small muted">Installa un file firmware firmato (.bin).</p>';
const firmwareInput=secureFirmwarePanel.querySelector("#secure-ota-file");
const firmwareFileLabel=firmwareInput.closest("label");firmwareFileLabel.className="file-choice";
firmwareFileLabel.replaceChildren(firmwareInput);
const firmwareFileName=document.createElement("span");firmwareFileName.className="file-name";firmwareFileName.textContent="Nessun file selezionato";
const firmwareFilePick=document.createElement("button");firmwareFilePick.type="button";firmwareFilePick.className="btn secondary";firmwareFilePick.textContent="Seleziona file BIN";firmwareFilePick.onclick=e=>{e.preventDefault();firmwareInput.click();};
firmwareFileLabel.append(firmwareFileName,firmwareFilePick);
const firmwareManualActions=document.createElement("div");firmwareManualActions.className="lab-files";
firmwareManualActions.append(secureFirmwarePanel.querySelector("#secure-ota-enter"),secureFirmwarePanel.querySelector("#secure-ota-upload"));
firmwareManual.append(firmwareFileLabel,firmwareManualActions);releaseOtaPanel.after(firmwareManual);
const firmwareTrial=document.createElement("section");firmwareTrial.className="settings-block";firmwareTrial.hidden=true;
firmwareTrial.innerHTML='<h3>Prova del nuovo firmware</h3><p class="small muted" id="firmware-rollback-state"></p>';
const trialTextNode=secureFirmwarePanel.querySelector("#secure-ota-trial");
firmwareTrial.append(trialTextNode,secureFirmwarePanel.querySelector("#secure-ota-accept").parentElement);firmwareManual.after(firmwareTrial);
const firmwareLast=document.createElement("section");firmwareLast.className="settings-block";
firmwareLast.innerHTML='<h3>Ultimo aggiornamento</h3><p id="firmware-last-state" class="small muted">Nessun esito verificabile.</p>';
firmwareTrial.after(firmwareLast);
const firmwareTechnical=document.createElement("section");firmwareTechnical.className="settings-block";firmwareTechnical.id="firmware-technical";
firmwareTechnical.innerHTML='<h3>Diagnostica aggiornamento</h3>';
firmwareTechnical.append(technicalFacts,secureFirmwarePanel.querySelector("#secure-ota-digest"));
diagnosticsBody.append(firmwareTechnical);
const serialRecoveryPanel=document.createElement("section");serialRecoveryPanel.className="settings-block";serialRecoveryPanel.hidden=true;
serialRecoveryPanel.innerHTML='<h3>Registro OTA non coerente</h3><p id="serial-recovery-info" class="small muted"></p><form id="serial-recovery-form"><button id="serial-recovery-run" class="btn primary" type="submit" disabled>Riconcilia immagine già verificata</button></form><p class="small muted">Solo dopo flash seriale autorizzato. Il dispositivo richiede un’identità già registrata da OTA firmato. Nessuna nuova fiducia basata sul solo SHA-256; il rollback non viene riabilitato.</p>';
diagnosticsBody.append(serialRecoveryPanel,firmwareTrial);
const otaMonitorPanel=document.createElement("section");otaMonitorPanel.id="ota-monitor-panel";otaMonitorPanel.hidden=true;
otaMonitorPanel.innerHTML='<div class="eyebrow">MONITOR OTA</div><h3>Aggiornamento firmware</h3><div class="ota-monitor-versions"><div><span class="small muted">In esecuzione</span><strong id="ota-monitor-running">—</strong></div><div><span class="small muted">Versione target</span><strong id="ota-monitor-target">—</strong></div></div><p class="small muted" id="ota-monitor-source">Sorgente: —</p><p id="ota-monitor-phase" role="status" aria-live="polite">Stato non verificato</p><div id="ota-monitor-progress" hidden><div class="lab-files"><strong id="ota-monitor-percent">—</strong><span class="small muted" id="ota-monitor-bytes"></span></div><progress id="ota-monitor-bar" max="100" aria-label="Byte firmware accettati"></progress></div><p id="ota-monitor-detail" class="small muted"></p><p id="ota-monitor-warning">Non scollegare la chiavetta.</p><p id="ota-monitor-connection" class="small muted"></p><div id="ota-monitor-actions" class="lab-files" hidden></div>';
secureFirmwarePanel.prepend(otaMonitorPanel);
const otaMonitorActionIds=["secure-ota-cancel","secure-ota-reboot","secure-ota-confirm","secure-ota-ack"];
const recoveryActions=document.createElement("section");recoveryActions.className="settings-block";
recoveryActions.innerHTML='<h3>Operazioni straordinarie firmware</h3><div class="lab-files"></div>';
diagnosticsBody.append(recoveryActions);
const otaMonitorActionHomes=new Map(otaMonitorActionIds.map(id=>[id,id==="secure-ota-cancel"?secureFirmwarePanel.querySelector("#"+id).parentElement:recoveryActions.querySelector("div")]));
for(const id of ["secure-ota-reboot","secure-ota-confirm","secure-ota-ack"])otaMonitorActionHomes.get(id).append($("#"+id));
const otaMonitorReleaseHome=secureFirmwarePanel.querySelector("#secure-ota-release").parentElement;
systemOperations.append(otaMonitorReleaseHome);
const otaMonitorButton=document.createElement("button");otaMonitorButton.id="ota-monitor-open";otaMonitorButton.type="button";otaMonitorButton.className="btn secondary";otaMonitorButton.textContent="Apri monitor aggiornamento";firmwareLast.append(otaMonitorButton);otaMonitorButton.textContent="Dettagli aggiornamento";
let otaWatch=false,otaMonitorReadAllowed=false,otaMonitorLast=null,otaMonitorStale=false,otaMonitorSupported=null;
let otaMonitorFetching=false,otaMonitorNext=0,otaReadEpoch=0,otaTransferInFlight=false,otaCancelPending=false;
let releaseOta=null;
const firmwareSettings=document.createElement("section");firmwareSettings.className="card lab-config";
firmwareSettings.append(otaMonitorPanel,secureFirmwarePanel);
const firmwareUnavailable=document.createElement("p");firmwareUnavailable.className="small muted";firmwareUnavailable.textContent="Aggiornamento firmware non disponibile in questa modalità.";
firmwareSettings.append(firmwareUnavailable);
const c3PasswordPanel=document.createElement("section");c3PasswordPanel.className="field-settings-section";
c3PasswordPanel.innerHTML='<h3>Password amministratore</h3><p class="small muted">Cambio password solo da AP protetto. Se dimenticata, tenere premuto il pulsante fisico per almeno 15 s, rilasciare e aprire 192.168.4.1 dall’AP.</p><form id="c3-password-form" autocomplete="off"><div class="lab-fields"><label>Password attuale<input id="c3-current-pw" type="password" minlength="8" maxlength="63" required></label><label>Nuova password<input id="c3-new-pw" type="password" minlength="8" maxlength="63" required></label><label>Conferma nuova password<input id="c3-again-pw" type="password" minlength="8" maxlength="63" required></label></div><button id="c3-password-save" class="btn primary" type="submit" disabled>Cambia password</button></form>';
c3PasswordPanel.hidden=true;systemAdmin.querySelector("div").append(c3PasswordPanel);
const c3RecoveryPanel=document.createElement("section");c3RecoveryPanel.className="field-settings-section";c3RecoveryPanel.hidden=true;
c3RecoveryPanel.innerHTML='<h3>Consultazione interrotta — solo SD di prova</h3><p class="small muted">USB resta bloccata. Ispezionare la SD di prova fuori dal dongle, quindi reinserirla. Il recupero ripete soltanto il lavoro già preparato e verificabile, senza aggiungere nuovi risultati. Se i dati sono ambigui si ferma. Richiede ispezione offline e amministratore. Il recupero della memoria è indipendente da OTA. Dopo un aggiornamento verificato il dispositivo ricontrolla automaticamente la memoria; un HOLD precedente richiede ancora AP e rilascio esplicito.</p><button id="c3-recover-test" class="btn secondary" type="button" disabled>Recupera lavoro di prova e mantieni HOLD</button>';
systemOperations.append(c3RecoveryPanel);
const instrumentSettings=settingsSection("Configurazione strumento","Identità usata nell’intestazione del report. Cartella di acquisizione ed estensioni non configurabili in questa build.");
settingsFields(instrumentSettings,["print-site","print-instrument","print-asset"]);
const behaviorSettings=settingsSection("Comportamento operativo","L’apertura dell’interfaccia non sospende l’acquisizione. Ritorno automatico configurabile per inattività, senza archiviazione implicita. La consultazione richiede la conferma di fine scritture; nessuna qualificazione della microSD.");
const buttonNote=document.createElement("p");buttonNote.className="small muted";buttonNote.textContent="Pulsante fisico, se disponibile: pressione breve per risveglio LCD, da 3 a meno di 10 s per ritorno senza archiviare, da 10 s per setup AP. Collaudo fisico ancora necessario.";behaviorSettings.append(buttonNote);
const consultTimerPanel=document.createElement("div");consultTimerPanel.hidden=true;
consultTimerPanel.innerHTML='<div class="lab-fields"><label>Ritorno in acquisizione dopo<select id="consult-timeout"><option value="0">Disattivato</option><option value="5">5 min</option><option value="10">10 min</option><option value="15">15 min</option><option value="30">30 min</option><option value="60">60 min</option></select></label><button id="consult-timeout-load" type="button" class="btn quiet">Carica valore corrente</button><button id="consult-timeout-save" type="button" class="btn primary" disabled>Salva timeout</button></div><p class="small muted" id="consult-timeout-msg">Caricare il valore corrente. Il timeout non archivia le misure.</p>';
behaviorSettings.append(consultTimerPanel);
consultTimerPanel.querySelector("#consult-timeout-load").onclick=()=>{const v=field.status?.consult_timeout_minutes;if([0,5,10,15,30,60].includes(v)){$("#consult-timeout").value=String(v);$("#consult-timeout-msg").textContent="Valore corrente: "+v+" min.";}};
consultTimerPanel.querySelector("#consult-timeout-save").onclick=async()=>{
  if(!secureCsrf)return;
  try{
    const r=await fetch("/api/admin/storage/timeout",{method:"POST",headers:{...testAdminHeaders(),"Content-Type":"application/json"},body:JSON.stringify({minutes:Number($("#consult-timeout").value)}),cache:"no-store"});
    $("#consult-timeout-msg").textContent=r.ok?"Timeout salvato.":r.status+" "+await r.text();void fieldRefresh();
  }catch(e){$("#consult-timeout-msg").textContent="Salvataggio non confermato: "+e.message;}
};

const brandingSettings=settingsSection("Personalizzazione aziendale","Nome laboratorio, modello documentale e logo aziendale. Il logo compare solo nella prima cella.");
settingsFields(brandingSettings,["print-company"]);
brandingSettings.append($("#print-logo").closest(".lab-files"));
const headerPanel=document.createElement("section");headerPanel.className="field-settings-section";headerPanel.innerHTML='<h3>Intestazione del modello</h3><div id="header-actions"><button class="btn primary" type="button" id="device-header-save" disabled>Salva intestazione</button><p class="small muted" id="device-header-status">Valori del modello</p></div>';
headerPanel.insertBefore($("#print-header-fields"),headerPanel.querySelector("#header-actions"));brandingSettings.append(headerPanel);
let headerRevision=null,headerBusy=false;
function headerControls(){const c3=c3Mode(),allowed=c3&&!!secureCsrf&&statusFresh()&&!headerBusy&&headerRevision!==null;headerPanel.querySelector("#header-actions").hidden=!c3;for(const id of printHeaderIds)$("#"+id).disabled=c3&&!allowed;$("#device-header-save").disabled=!allowed;}
function headerApply(values){printHeaderApplied={...validatePrintHeader(values??printHeaderDefaults)};for(const id of printHeaderIds)$("#"+id).value=printHeaderApplied[id];}
async function headerLoad(){if(!c3Mode()||headerBusy)return;headerBusy=true;headerControls();try{const res=await fieldFetch("/api/field/settings",{"X-Field-Header":"yes"}),rev=res.headers.get("X-Config-Revision"),values=await res.json();if(!rev||!(/^(none|[0-9a-f]{8})$/.test(rev)))throw Error("Revisione non valida");headerApply(values);headerRevision=rev;$("#device-header-status").textContent=values?"Intestazione caricata":"Intestazione predefinita";}catch(e){headerRevision=null;if(!printHeaderApplied)printHeaderApplied={...printHeaderDefaults};$("#device-header-status").textContent="Intestazione non verificata: "+e.message;}finally{headerBusy=false;headerControls();}}
headerPanel.querySelector("#device-header-save").onclick=async()=>{if(headerBusy||!c3Mode()||!secureCsrf||!statusFresh()||headerRevision===null)return;let values;try{values=validatePrintHeader(printHeaderValues());}catch(e){$("#device-header-status").textContent=e.message;return;}headerBusy=true;headerControls();try{const res=await fetch("/api/field/settings",{method:"POST",cache:"no-store",headers:{"X-Field-Read":"yes",...testAdminHeaders(),"X-Field-Header":"yes","X-Field-Write":"report-header","X-Config-Revision":headerRevision,"Content-Type":"application/json"},body:JSON.stringify(values)});if(!res.ok)throw Error(res.status+" "+await res.text());const rev=res.headers.get("X-Config-Revision"),saved=validatePrintHeader(await res.json());if(!rev||printHeaderIds.some(id=>values[id]!==saved[id]))throw Error("Rilettura differente");headerApply(saved);headerRevision=rev;$("#device-header-status").textContent="Intestazione salvata";}catch(e){headerRevision=null;$("#device-header-status").textContent="Salvataggio non confermato: "+e.message;}finally{headerBusy=false;headerControls();}};
const logoPanel=document.createElement("div");logoPanel.className="lab-fields";logoPanel.hidden=true;
logoPanel.innerHTML='<img id="device-logo-preview" alt="Anteprima logo" hidden style="max-width:180px;max-height:90px;object-fit:contain;justify-self:start;background:white"><button id="device-logo-save" class="btn primary" type="button" disabled>Salva logo</button><small class="muted">Immagine JPEG ottimizzata automaticamente (max 256 px e 8 KiB), salvata nella flash del dispositivo.</small>';
brandingSettings.append(logoPanel);
let logoRevision=null,logoDraft=null,logoDraftRevision=null,logoBusy=false,logoDraftEpoch=0;
const logoStatus=(text,kind="info",quiet=false)=>{$("#print-logo-status").textContent=text;if(!quiet&&settingsDialog.open)fieldToast(text,"settings",kind);};
function logoControls(){
  const c3=c3Mode(),allowed=c3&&!!secureCsrf&&statusFresh()&&!logoBusy&&logoRevision!==null;
  logoPanel.hidden=!c3;
  if(c3){$("#print-logo").disabled=!allowed;$("#remove-print-logo").disabled=!allowed||!printLogo;$("#device-logo-save").disabled=!allowed||!logoDraft;}
  else{$("#print-logo").disabled=false;$("#remove-print-logo").disabled=false;}
  const preview=$("#device-logo-preview"),src=logoDraft?.url||printLogo;preview.hidden=!src;
  if(src)preview.src=src;else preview.removeAttribute("src");
}
function logoDataUrl(blob){
  return new Promise((ok,fail)=>{const reader=new FileReader();reader.onload=()=>ok(reader.result);reader.onerror=fail;reader.readAsDataURL(blob);});
}
async function logoResponse(res){
  if(!res.ok)throw Error(res.status+" "+await res.text());
  const rev=res.headers.get("X-Config-Revision");
  if(!rev||!(/^(none|[0-9a-f]{8})$/.test(rev)))throw Error("Revisione logo assente o non valida");
  const blob=await res.blob();
  if(blob.size>8192||((rev==="none")!==(blob.size===0))||(blob.size&&blob.type!=="image/jpeg"))throw Error("Logo ricevuto non valido");
  let url="";
  if(blob.size){url=await logoDataUrl(blob);const image=new Image();image.src=url;await image.decode();if(image.naturalWidth>256||image.naturalHeight>256)throw Error("Dimensione logo non valida");}
  return {rev,blob,url};
}
async function logoLoad(){
  if(!c3Mode()||logoBusy||logoDraft)return;
  logoBusy=true;printLogoPending=true;logoControls();
  try{
    const received=await logoResponse(await fieldFetch("/api/field/settings",{"X-Field-Logo":"yes"}));
    logoRevision=received.rev;printLogo=received.url;logoStatus(printLogo?"Logo salvato sul dispositivo":"Nessun logo","info",true);
  }catch(e){logoRevision=null;logoStatus("Logo non verificato: "+e.message,"error",!settingsDialog.open);}
  finally{logoBusy=false;printLogoPending=false;logoControls();}
}
async function logoSelect(file){
  if(logoBusy||!secureCsrf||!statusFresh()||logoRevision===null)return;
  if(!["image/png","image/jpeg","image/webp"].includes(file.type)||file.size>1000000){logoStatus("Logo: PNG, JPEG o WebP fino a 1 MB.","warning");return;}
  const epoch=++logoDraftEpoch;
  logoBusy=true;printLogoPending=true;logoControls();
  try{
    const image=new Image(),url=await logoDataUrl(file);image.src=url;await image.decode();
    if(!image.naturalWidth||!image.naturalHeight)throw Error("Immagine non valida");
    const canvas=document.createElement("canvas");let encoded=null;
    for(const max of [256,192,144,96]){
      const scale=Math.min(1,max/Math.max(image.naturalWidth,image.naturalHeight));
      canvas.width=Math.max(1,Math.round(image.naturalWidth*scale));canvas.height=Math.max(1,Math.round(image.naturalHeight*scale));
      const ctx=canvas.getContext("2d");ctx.fillStyle="#fff";ctx.fillRect(0,0,canvas.width,canvas.height);ctx.drawImage(image,0,0,canvas.width,canvas.height);
      for(const q of [.92,.8,.65,.5]){
        const b=await new Promise(ok=>canvas.toBlob(ok,"image/jpeg",q));
        if(b?.type==="image/jpeg"&&b.size<=8192){encoded=b;break;}
      }
      if(encoded)break;
    }
    if(!encoded)throw Error("Impossibile comprimere il logo entro 8 KiB");
    const preview=await logoDataUrl(encoded);
    if(epoch!==logoDraftEpoch||!secureCsrf||!settingsDialog.open)return;
    logoDraft={blob:encoded,url:preview};logoDraftRevision=logoRevision;
    logoStatus("Anteprima pronta · premere Salva logo");
  }catch(e){logoStatus("Logo non leggibile: "+e.message,"error");}
  finally{logoBusy=false;printLogoPending=false;logoControls();}
}
async function logoWrite(remove=false){
  if(logoBusy||!secureCsrf||!statusFresh()||logoRevision===null||(!remove&&!logoDraft))return;
  const draft=logoDraft,expected=remove?logoRevision:logoDraftRevision;
  if(remove&&!await appConfirm("Rimuovere definitivamente il logo aziendale dal dispositivo?"))return;
  if(logoBusy||!secureCsrf||!statusFresh()||expected!==logoRevision)return;
  let failure="";logoBusy=true;printLogoPending=true;logoControls();
  try{
    const blob=remove?new Blob([],{type:"image/jpeg"}):draft.blob;
    const res=await fetch("/api/field/settings",{method:"POST",cache:"no-store",headers:{"X-Field-Read":"yes",...testAdminHeaders(),"X-Field-Logo":"yes","X-Field-Write":"report-logo","X-Field-Logo-Action":remove?"remove":"save","X-Config-Revision":expected,"Content-Type":"image/jpeg"},body:blob});
    const received=await logoResponse(res);
    const sent=new Uint8Array(await blob.arrayBuffer()),saved=new Uint8Array(await received.blob.arrayBuffer());
    if(sent.length!==saved.length||!sent.every((v,i)=>v===saved[i]))throw Error("Rilettura logo differente");
    logoRevision=received.rev;printLogo=received.url;logoDraft=null;logoDraftRevision=null;
    logoStatus(remove?"Logo rimosso dal dispositivo":"Logo salvato sul dispositivo","success");
  }catch(e){
    // No implicit retry of a write whose result is uncertain. Re-read the
    // authoritative blob; selecting again is required before replacement.
    logoDraft=null;logoDraftRevision=null;logoRevision=null;
    failure=e.message;logoStatus("Salvataggio logo non confermato: "+failure,"error");
  }finally{logoBusy=false;printLogoPending=false;logoControls();}
  if(logoRevision===null){
    await logoLoad();
    logoStatus("Salvataggio logo non confermato: "+failure+(logoRevision===null?" · Rilettura non riuscita":" · Logo attuale riletto"),"error",true);
  }
}
printLogoAdapter={active:c3Mode,select:logoSelect,remove:()=>logoWrite(true)};
logoPanel.querySelector("#device-logo-save").onclick=()=>void logoWrite();
settingsDialog.addEventListener("close",()=>{++logoDraftEpoch;logoDraft=null;logoDraftRevision=null;logoControls();});
const backupSettings=settingsSection("Backup SMB mensile","Copia dei mesi archiviati nella destinazione SMB. Nessuna cancellazione automatica.");
const smbDestination=document.createElement("section");smbDestination.className="settings-block";smbDestination.innerHTML='<h3>Destinazione</h3><p class="small muted" id="smb-destination-hint"></p>';
smbDestination.append($("#field-smb-form"));backupSettings.append(smbDestination);
smbDestination.querySelector("#field-smb-share").closest("label").firstChild.textContent="Share condivisa";smbDestination.querySelector("#field-smb-user").closest("label").firstChild.textContent="Utente SMB";
const c3BackupPanel=document.createElement("div");c3BackupPanel.hidden=true;c3BackupPanel.className="settings-block";
c3BackupPanel.innerHTML='<h3>Pianificazione</h3><div class="lab-fields"><label class="check"><input id="c3-backup-enabled" type="checkbox"> Backup mensile automatico</label><label>Giorno del mese<input id="c3-backup-day" type="number" min="1" max="28" value="5"></label><button id="c3-backup-load" type="button" class="btn quiet">Carica configurazione</button><button id="c3-backup-save" type="button" class="btn primary" disabled>Salva pianificazione</button></div><h3>Stato e verifica</h3><div class="lab-fields"><label>Mese da verificare<input id="c3-backup-test-month" type="month"></label><button id="c3-backup-now" type="button" class="btn secondary" disabled>Verifica copia SMB</button></div><p id="c3-backup-status" role="status" class="small muted"></p>';
backupSettings.append(c3BackupPanel);let c3BackupLoaded=false,c3BackupAttempted=false;
const historyPanel=document.createElement("div");historyPanel.className="lab-fields";historyPanel.hidden=true;
historyPanel.innerHTML='<p class="small">Solo migrazione: verificare tutte le destinazioni SMB precedenti, anche copie parziali. Indicare il mese massimo interessato, oppure lasciare vuoto se nessuna pubblicazione è mai iniziata.</p><label>Ultimo mese interessato<input id="c3-history-through" type="month"></label><button id="c3-history-save" type="button" class="btn secondary">Conferma storico SMB</button>';
c3BackupPanel.append(historyPanel);
const reportSettings=settingsSection("Report Manager","Configurare operatori, soglie e valori approvati dal laboratorio. NTU fissa. Operatore report e ordinamento corrente restano nella schermata Misurazioni.");
const reportOperatorAdmin=document.createElement("details");reportOperatorAdmin.className="card lab-config operator-admin";reportOperatorAdmin.id="report-operator-admin";reportOperatorAdmin.hidden=true;
reportOperatorAdmin.innerHTML='<summary>Anagrafica operatori</summary><div class="operator-admin-body"><p class="small muted">Associazioni sigla → nominativo. La sigla viene letta da ID operatore del CSV Hach. Salvare con la configurazione report.</p><div id="report-operator-rows"></div><button id="report-operator-add" class="btn secondary" type="button">Aggiungi operatore</button></div>';
reportOperatorAdmin.querySelector("button").onclick=()=>{if($("#report-operator-rows").children.length<32)operatorDraftRow();else draftStatus("Massimo 32 operatori.", "warning");};
reportSettings.append(reportOperatorAdmin);
settingsFields(reportSettings,["print-signature"]);
reportSettings.append(analytic);
print.remove();
const archiveNotice=document.createElement("p");archiveNotice.id="field-archive-unavailable";archiveNotice.className="small muted";
archiveNotice.textContent="Lettura e archiviazione locale disponibili in consultazione; backup di collaudo separato.";
fieldArchive.after(archiveNotice);
const localHeading=$("#csv-input").closest("section").querySelector("h3");localHeading.textContent="Importazione CSV da PC";
analytic.querySelector("summary").textContent="Parametri analitici e QC — configurare i valori approvati";
analytic.open=true;
const categoryNodes=[
  ["Rete e connessione","wifi",[networkNotice]],
  ["Strumento","flask",[instrumentSettings]],
  ["Comportamento","sliders",[behaviorSettings]],
  ["Display e LED","monitor",[devicePanel]],
  ["Personalizzazione","building",[brandingSettings]],
  ["Backup SMB","cloud",[backupSettings]],
  ["Report Manager","table",[reportSettings]],
  ["Sistema e diagnostica","cpu",[technicalPanel]],
  ["Firmware","cpu",[firmwareSettings]],
];
systemTests.querySelector("div").append(networkPanel,archiveTestPanel,smbPanel);
const firmwareCategory=categoryNodes.length-1;
let activeSettingsCategory=0;
const categoryButtons=[];
function category(index){
  if(secureMode()&&!secureCsrf&&otaMonitorReadAllowed&&otaMonitorNeeded()&&index!==firmwareCategory)return;
  activeSettingsCategory=index;
  categoryNodes.forEach(([, ,nodes],i)=>{for(const n of nodes)n.hidden=i!==index;categoryButtons[i].classList.toggle("active",i===index);categoryButtons[i].setAttribute("aria-current",i===index?"true":"false");});
  // One real report record spans these three categories; never imply an atomic save of unrelated APIs.
  draftPanel.hidden=![1,4,6].includes(index);
  settingsAccessSync();
  networkPanel.hidden=secureMode()||index!==7;
  settingsDialog.querySelector(".settings-form").scrollTop=0;
}
for(const [index,[label,icon,nodes]] of categoryNodes.entries()){
  const b=document.createElement("button");b.type="button";b.innerHTML=fieldIcon(icon);
  const caption=document.createElement("span");caption.textContent=label;b.append(caption);
  b.addEventListener("click",()=>category(index));settingsDialog.querySelector(".settings-nav").append(b);categoryButtons.push(b);
  for(const n of nodes){settingsDialog.querySelector(".settings-form").append(n);if(n.tagName==="DETAILS")n.open=true;}
}
settingsDialog.querySelector(".settings-form").append(draftPanel);
category(0);
// Shared secure administration, only when the device advertises the integrated
// HTTPS profile. Session/maintenance tokens live in memory, never in storage.
const networkNoticeLegacy=networkNotice.querySelector("p").textContent;
const networkTestIntro=networkPanel.querySelector("p"),networkTestTitle=networkPanel.querySelector("summary");
const secureMessage=(t,kind="info")=>{$("#secure-admin-msg").textContent=t;fieldToast(t,"admin",kind);};
const otaPhaseLabels={IDLE:"Nessun aggiornamento in corso",HOLD_UNKNOWN:"Manutenzione firmware",PREPARING:"Preparazione",FETCH_MANIFEST:"Verifica manifest",CONNECTING:"Connessione HTTPS",TRANSFERRING:"Trasferimento firmware",VERIFYING:"Verifica del firmware",VERIFIED:"Firmware verificato",REBOOT_SELECTED:"Riavvio dispositivo",PENDING_VERIFY:"Verifica nuovo firmware",CONFIRMED:"Firmware confermato",ROLLED_BACK:"Rollback rilevato",INTERRUPTED:"Aggiornamento interrotto",FAILED:"Aggiornamento non riuscito",CANCELED:"Aggiornamento annullato",CLEANUP_REQUIRED:"Ripristino tecnico richiesto",RELEASED:"Acquisizione ripristinata",BOOTSTRAP_REQUIRED:"Convalida iniziale richiesta",ERROR:"Errore OTA"};
const otaErrors={RESOURCE:"Risorse non disponibili",TRANSPORT:"Trasferimento o connessione interrotti",CLOCK:"Ora NTP non confermata",GUARD:"Autorizzazione, rete o scadenza non confermate",TIMEOUT:"Tempo massimo raggiunto",MANIFEST:"Manifest non valido o release modificata",WRITE:"Scrittura nello slot non confermata",VERIFY:"Integrità, firma o versione non confermate",CLEANUP:"Chiusura della sessione non confermata",CANCELED:"Annullamento confermato"};
function otaMonitorAccept(o){
  const m=o?.monitor;
  if(!m){
    // Older firmware: retain its original flow, but never invent progress.
    otaMonitorSupported=false;otaMonitorStale=false;otaMonitorLast=null;return true;
  }
  otaMonitorSupported=true;
  const version=v=>typeof v==="string"&&/^ota-l1-c3-[0-9a-f]{7,16}$/.test(v);
  const known=Number.isInteger(m.bytes_written)&&Number.isInteger(m.bytes_total)&&m.bytes_total>=8192&&m.bytes_total<=3145728&&m.bytes_total%4096===0&&m.bytes_written>=0&&m.bytes_written<=m.bytes_total;
  const unknown=m.bytes_written===null&&m.bytes_total===null&&m.percent===null;
  if(m.schema!==1||!Object.hasOwn(otaPhaseLabels,m.phase)||typeof m.active!=="boolean"||
     typeof m.cancel_requested!=="boolean"||!["MANUAL","GITHUB","UNKNOWN"].includes(m.source)||
     !(m.op_id===null||typeof m.op_id==="string"&&/^[0-9a-f]{16}$/.test(m.op_id))||
     !Number.isSafeInteger(m.seq)||m.seq<0||!(version(m.running_version)||m.running_version==="unknown")||
     !(m.target_version===null||version(m.target_version))||
     !(unknown||known&&m.percent===Math.floor(100*m.bytes_written/m.bytes_total))||
     (m.active&&(!m.op_id||!known))){
    otaMonitorStale=true;return false;
  }
  if(m.op_id&&otaMonitorLast?.op_id===m.op_id&&
     (m.seq<otaMonitorLast.seq||(known&&Number.isInteger(otaMonitorLast.bytes_written)&&m.bytes_written<otaMonitorLast.bytes_written))){
    otaMonitorStale=true;return false;
  }
  otaMonitorLast={...m,remaining_s:o.remaining_s||0};otaMonitorStale=false;
  const important=m.active||["VERIFIED","REBOOT_SELECTED","PENDING_VERIFY","CONFIRMED","ROLLED_BACK","INTERRUPTED","FAILED","CANCELED","CLEANUP_REQUIRED"].includes(m.phase);
  if(important)otaWatch=true; // Polling never opens or changes the settings category.
  return true;
}
function otaMonitorNeeded(){
  const m=otaMonitorLast,o=secureFirmware;
  return !!(otaTransferInFlight||m?.active||o?.can_reboot||o?.can_confirm||o?.can_ack||["PREPARING","FETCH_MANIFEST","CONNECTING","TRANSFERRING","VERIFYING","VERIFIED","REBOOT_SELECTED","PENDING_VERIFY","CLEANUP_REQUIRED"].includes(m?.phase));
}
function settingsAccessSync(){
  const secure=secureMode();
  const readOnly=secure&&!secureCsrf&&otaMonitorReadAllowed&&otaMonitorNeeded()&&activeSettingsCategory===firmwareCategory;
  const locked=secure&&!secureCsrf&&!readOnly;
  settingsDialog.querySelector(".settings-grid").hidden=locked;
  settingsDialog.dataset.locked=String(locked);
  settingsDialog.querySelector(".dialog-head h2").textContent=locked?"Accesso amministrativo":"Impostazioni";
  authBar.hidden=secure&&!!secureCsrf;
  settingsDialog.querySelector("#settings-session-footer").hidden=!secure||!secureCsrf;
  for(const [i,button] of categoryButtons.entries())button.disabled=readOnly&&i!==firmwareCategory;
  secureFirmwarePanel.hidden=!secure||!secureCsrf;
  firmwareUnavailable.hidden=secure;
}
function otaMonitorRender(){
  const m=otaMonitorLast,stale=otaMonitorStale;
  settingsAccessSync();
  otaMonitorButton.hidden=!c3Mode()||!otaMonitorNeeded();
  otaMonitorPanel.hidden=!otaMonitorNeeded()||(!c3Mode()&&!m)||(!secureCsrf&&!otaMonitorReadAllowed);
  const move=!!m&&!otaMonitorPanel.hidden&&!!secureCsrf&&secureMode();
  for(const id of otaMonitorActionIds){
    const button=$("#"+id),home=move&&(!c3Mode()||id==="secure-ota-cancel")?$("#ota-monitor-actions"):otaMonitorActionHomes.get(id);
    if(button.parentElement!==home)home.append(button);
  }
  otaMonitorReleaseHome.hidden=secureMode()&&(!secureCsrf||!secureFirmware?.can_release);
  $("#ota-monitor-actions").hidden=!move||!otaMonitorActionIds.some(id=>$("#"+id).parentElement===$("#ota-monitor-actions")&&!$("#"+id).hidden);
  if(otaMonitorPanel.hidden)return;
  otaMonitorPanel.dataset.stale=String(stale);
  $("#ota-monitor-running").textContent=m?.running_version||"—";
  $("#ota-monitor-target").textContent=m?.target_version||"Non ancora verificata";
  $("#ota-monitor-source").textContent="Sorgente: "+({MANUAL:"File BIN manuale",GITHUB:"GitHub Releases",UNKNOWN:"Non attestata"}[m?.source]||"—");
  $("#ota-monitor-phase").textContent=m?(m.cancel_requested&&m.active?"Annullamento richiesto":otaPhaseLabels[m.phase]):otaMonitorSupported===false?"Monitor non disponibile in questa versione":"In attesa dello stato del dispositivo";
  const progress=!!m&&Number.isInteger(m.percent)&&["TRANSFERRING","VERIFYING"].includes(m.phase);
  $("#ota-monitor-progress").hidden=!progress;
  $("#ota-monitor-percent").textContent=progress?m.percent+"%":"";
  $("#ota-monitor-bytes").textContent=progress?m.bytes_written.toLocaleString("it-IT")+" / "+m.bytes_total.toLocaleString("it-IT")+" B accettati":"";
  if(progress)$("#ota-monitor-bar").value=m.percent;else $("#ota-monitor-bar").removeAttribute("value");
  const detail=m?.phase==="VERIFYING"?"Trasferimento completato. Il 100% non equivale a firma valida o firmware confermato.":m?.phase==="VERIFIED"?"Immagine verificata. Il dispositivo procede al riavvio; se rimane bloccato, consultare Sistema e diagnostica.":m?.phase==="PENDING_VERIFY"?"Nuovo firmware non ancora VALID. Tempo residuo: "+m.remaining_s+" s.":m?.phase==="CONFIRMED"?"Firmware verificato. Il dispositivo controlla la memoria prima di riprendere l’acquisizione.":m?.phase==="RELEASED"?"USB assegnata all’host, verificata dal dispositivo.":m?.phase==="HOLD_UNKNOWN"?"Trasferimento precedente non attestato; controllare le azioni autorizzate.":otaErrors[m?.error]||"";
  $("#ota-monitor-detail").textContent=detail;
  $("#ota-monitor-warning").textContent=m?.phase==="RELEASED"&&!stale?"Acquisizione attiva":m?.phase==="IDLE"&&!stale?"Nessun aggiornamento in corso":"Non scollegare la chiavetta · USB in pausa durante HOLD";
  $("#ota-monitor-connection").textContent=stale?"Ultima lettura non attuale. Riconnettersi e autenticarsi se richiesto; non ripetere comandi.":m?(!secureCsrf?"Lettura autenticata senza chiave di comando. Per un nuovo accesso attendere il termine del trasferimento.":"Stato letto dal dispositivo. Riavvio e controlli locali non richiedono il browser."):"Nessuna percentuale stimata dal browser.";
}
function openOtaMonitor(poll=true){
  otaWatch=true;
  if(!settingsDialog.open&&!operationDialog.open)settingsDialog.showModal();
  category(firmwareCategory);secureUiSync(false);otaMonitorRender();
  if(settingsDialog.open&&secureCsrf)requestAnimationFrame(()=>otaMonitorPanel.scrollIntoView({block:"start"}));
  if(poll)void otaMonitorPoll(true);
}
async function otaMonitorPoll(force=false){
  if(otaMonitorFetching||secureRefreshing||secureLoginPending||
     (secureBusy&&!otaTransferInFlight)||(!force&&Date.now()<otaMonitorNext)||
     (!c3Mode()&&!(otaWatch&&otaMonitorLast))||
     (!force&&!field.status?.ota_active&&!field.status?.maintenance_hold&&
       !(otaWatch&&(settingsDialog.open||otaMonitorLast?.active||otaTransferInFlight))))return;
  otaMonitorFetching=true;const epoch=otaReadEpoch;let retry=1000;
  try{
    // GET is read-only and uses the existing cookie; a refreshed tab does not
    // login or recreate a lease merely to observe a running operation.
    const r=await fetch("/api/admin/firmware",{credentials:"same-origin",cache:"no-store",redirect:"error",mode:"same-origin",signal:AbortSignal.timeout(4000)});
    if(epoch!==otaReadEpoch||secureRefreshing)return;
    if(!r.ok){retry=5000;if(r.status===403)otaMonitorReadAllowed=false;if(otaWatch){otaMonitorStale=true;secureRender();}return;}
    const o=await r.json();
    if(epoch!==otaReadEpoch||secureRefreshing)return;
    if(!otaMonitorAccept(o)){retry=5000;secureRender();return;}
    otaMonitorReadAllowed=!!o.monitor;
    secureFirmware=o;if(!o.lease)secureOtaToken="";
    secureRender();
  }catch(e){if(epoch===otaReadEpoch&&otaWatch){otaMonitorStale=true;secureRender();}retry=5000;}
  finally{otaMonitorFetching=false;otaMonitorNext=Date.now()+retry;}
}
function otaBeginTransfer(){
  ++otaReadEpoch;otaTransferInFlight=true;otaMonitorLast=null;otaMonitorStale=false;otaMonitorSupported=null;
  openOtaMonitor(false);otaMonitorNext=0;void otaMonitorPoll(true);
}
function otaEndTransfer(){++otaReadEpoch;otaTransferInFlight=false;otaMonitorNext=0;}
otaMonitorButton.addEventListener("click",()=>openOtaMonitor());
function secureRender(){
  const o=secureFirmware,n=secureStatus;
  const logged=!!secureCsrf;
  $("#secure-login-form").hidden=logged;$("#secure-logout").hidden=!logged;
  const loginButton=$("#secure-login-form button[type=submit]");
  loginButton.disabled=secureBusy||secureRefreshing;
  loginButton.textContent=secureLoginPending?"Accesso in corso…":"Accedi";
  $("#secure-auth-state").textContent=logged?"Sessione amministrativa attiva":"Accesso amministrativo richiesto";
  $("#secure-network-status").textContent=n?("STA: "+(n.sta_ip||"—")+(n.https_name?" · https://"+n.https_name:"")+" · "+n.result+(n.trial?" · "+n.remaining_s+" s":"")+" · AP "+(n.ap_retained?"attivo":"non attivo")):"Stato non verificato";
  c3RecoveryPanel.hidden=!c3Mode()||field.status?.consultation_interrupted!==true;
  const storageRecovery=field.status?.storage_recovery_required===true;
  const otaRecovery=storageRecovery&&field.status?.maintenance_hold===true;
  const splitRecovery=storageRecovery&&!otaRecovery;
  $("#c3-recover-test").textContent=otaRecovery?"Recupera memoria e verifica acquisizione":splitRecovery?"Recupera memoria e torna in acquisizione":"Recupera lavoro di prova e mantieni HOLD";
  $("#c3-recover-test").disabled=!logged||!n||(!storageRecovery&&n.via_sta!==false)||secureBusy||o?.lease===true||o?.monitor?.active===true;
  c3BackupPanel.hidden=!c3Mode();
  historyPanel.hidden=field.status?.backup_history_known!==false;
  $("#c3-history-save").disabled=!statusFresh()||!logged||secureBusy;
  $("#c3-backup-load").disabled=!statusFresh()||!logged||secureBusy;
  $("#smb-destination-hint").textContent=c3Mode()?"Configurare da Access Point protetto. La password non viene riletta dal dispositivo. Destinazione dedicata autorizzata.":"Configurazione temporanea di prova.";
  $("#c3-backup-status").setAttribute("aria-live","polite");
  $("#c3-backup-save").disabled=!statusFresh()||!logged||secureBusy||!c3BackupLoaded;
  $("#c3-backup-now").disabled=!logged||secureBusy||!field.status?.pc_workflow||field.owner!=="FIRMWARE";
  const receipt=field.status?.backup_last_verified;
  const receiptText=field.status?.backup_receipt_invalid?" · Storico NVS non leggibile":receipt?" · Ultima copia verificata (storico dispositivo): "+receipt+(field.status.backup_last_epoch?" · "+new Date(field.status.backup_last_epoch*1000).toLocaleString("it-IT"):""):"";
  $("#c3-backup-status").textContent=(field.status?.clock_ready?"Ora NTP disponibile":"Ora NTP non confermata")+" · "+(field.status?.backup_result||"—")+" "+(field.status?.backup_month||"")+receiptText;
  const configAllowed=statusFresh()&&logged&&n&&!o?.lease&&!o?.monitor?.active&&(!o||["READY","BOOTSTRAP_REQUIRED"].includes(o.state));
  ntpPanel.hidden=!c3Mode();
  const ntpAllowed=configAllowed&&!secureBusy&&!n?.trial;
  $("#ntp-mode").disabled=!ntpAllowed||!ntpStatus;
  $("#ntp-server").disabled=!ntpAllowed||!ntpStatus||$("#ntp-mode").value!=="manual";
  $("#ntp-save").disabled=!ntpAllowed||!ntpStatus||!ntpEditing;
  $("#ntp-sync").disabled=!ntpAllowed||!ntpStatus||ntpEditing||!n?.sta_ip||["WAIT_DHCP_LEASE","CONFIG_INVALID","INIT_FAILED","OFFLINE"].includes(ntpStatus.state);
  $("#ntp-status").textContent=ntpStatus?(({SYNCED:"Sincronizzato",WAITING:"In attesa di sincronizzazione",WAIT_DHCP_LEASE:"In attesa di un nuovo lease DHCP: riconnettere la rete o riavviare in sicurezza",OFFLINE:"Rete non connessa",CONFIG_INVALID:"Configurazione non valida: salvare nuovamente",INIT_FAILED:"Avvio NTP fallito: salvare nuovamente"})[ntpStatus.state]||"Stato non verificato")+(ntpStatus.now?" · "+ntpStatus.now:""):"Stato non verificato";
  $("#secure-trial").disabled=!configAllowed||n.trial||secureBusy||(c3Mode()&&n.via_sta);
  $("#secure-network-cancel").hidden=c3Mode()&&n?.via_sta===true;
  $("#field-smb-form").querySelector("button").disabled=c3Mode()&&(!configAllowed||n?.via_sta!==false||n?.trial===true);
  $("#secure-tls-controls").hidden=c3Mode();
  const confirmable=n&&(c3Mode()?(n.via_sta&&((n.trial&&n.result==="AWAITING_STA_CONFIRM"))):(n.trial&&n.result==="AWAITING_STA_CONFIRM"&&(n.via_sta===true||(n.via_sta===undefined&&n.sta_ip===location.hostname))));
  $("#secure-network-confirm").disabled=!configAllowed||!confirmable||secureBusy;
  $("#c3-ap-off").hidden=!c3Mode()||!n?.via_sta||!n?.ap_active||!!n?.trial;
  $("#c3-ap-off").disabled=!configAllowed||secureBusy||!n?.sta_ip||!n?.ap_active||!!n?.trial;
  c3PasswordPanel.hidden=!c3Mode();systemAdmin.hidden=!c3Mode();
  const d=field.status;
  $("#system-mode").textContent=!d?"Non verificato":d.error?"Errore":d.maintenance_hold?"Manutenzione":d.owner==="USB_HOST"?"Acquisizione":d.owner==="FIRMWARE"?"Consultazione":"Memoria non assegnata";
  $("#system-storage").textContent=!d?"Non verificata":d.storage_recovery_required?"Ripristino richiesto":d.owner==="USB_HOST"?"Assegnata allo strumento":d.owner==="FIRMWARE"?"In consultazione":"Non assegnata";
  $("#system-network").textContent=d?.sta_connected?"Connessa · "+d.ip:d?.ap_active?"Access Point · "+d.ip:"Non verificata";
  $("#system-clock").textContent=d?.clock_ready?"Sincronizzata":"Non confermata";
  $("#system-heap").textContent=Number.isFinite(d?.heap_free)?Math.round(d.heap_free/1024)+" KiB":"—";
  $("#system-operation-hint").textContent=o?.trial_identity==="MISMATCH"?"Registro OTA non coerente. Aprire Firmware per riconciliare.":d?.maintenance_hold?"Acquisizione sospesa. Il rilascio richiede le verifiche del dispositivo.":d?.owner==="USB_HOST"?"Acquisizione attiva.":"Verificare lo stato operativo.";
  $("#c3-password-save").disabled=!configAllowed||secureBusy||n?.via_sta!==false||!!n?.trial;
  $("#secure-network-cancel").disabled=!configAllowed||!n.trial||secureBusy||(c3Mode()&&n.via_sta);
  const enable=(id,condition)=>{$("#"+id).disabled=!logged||!condition||secureBusy;};
  $("#secure-tls-state").textContent=({ACTIVE:"Certificato confermato",STAGED:"Preparato · riavviare solo quando è sicuro",TRIAL:"Certificato in prova · autenticarsi e confermare",FALLBACK:"Certificato precedente ripristinato",FALLBACK_UNCERTAIN:"Ripristino da verificare",SAVE_UNCERTAIN:"Salvataggio da verificare"})[n?.tls_state]||"Stato non verificato";
  enable("secure-tls-stage",!c3Mode()&&configAllowed&&!n.trial&&["ACTIVE","FALLBACK"].includes(n.tls_state)&&$("#secure-tls-file").files?.[0]);
  enable("secure-tls-confirm",!c3Mode()&&configAllowed&&!n.trial&&n.tls_state==="TRIAL");
  enable("secure-tls-cancel",!c3Mode()&&configAllowed&&!n.trial&&n.tls_state==="STAGED");
  const fresh=statusFresh()&&!otaMonitorStale,active=o?.monitor?.active===true;
  const canPrepare=c3Mode()&&o?.can_prepare===true;
  const canSelectEarly=c3Mode()&&o?.state==="READY"&&o.phase==="IDLE"&&field.owner==="USB_HOST";
  enable("secure-ota-enter",fresh&&!active&&(o?.can_begin||canPrepare)&&!secureOtaToken);
  enable("secure-ota-upload",fresh&&!active&&o?.can_upload&&secureOtaToken&&$("#secure-ota-file").files?.[0]);
  enable("secure-ota-reboot",fresh&&!active&&o?.can_reboot&&secureOtaToken);
  enable("secure-ota-confirm",fresh&&!active&&o?.can_confirm);
  enable("secure-ota-cancel",fresh&&o?.can_cancel&&secureOtaToken);
  if(active)$("#secure-ota-cancel").disabled=!logged||otaMonitorStale||!o.can_cancel||!secureOtaToken||otaCancelPending;
  enable("secure-ota-ack",fresh&&!active&&o?.can_ack);
  enable("secure-ota-release",fresh&&!active&&o?.can_release);
  const trialPhase=o?.trial_phase;
  const trialText=$("#secure-ota-trial"),trialAccept=$("#secure-ota-accept"),trialRestore=$("#secure-ota-restore");
  trialText.hidden=!trialPhase||["LEGACY","ACCEPTED","ABORTED","RESTORED","SERIAL_RECONCILED"].includes(trialPhase);
  trialText.textContent=trialPhase==="TRIAL_PC_ONLY"?"Prova operativa su PC e SD di prova prima dell’accettazione. Nessuna garanzia di rollback: il firmware precedente non gestisce la scheda grande.":trialPhase==="TRIAL"?"Prova funzionale senza scadenza. Lo slot precedente è protetto. Per il ripristino, passare prima alla consultazione sicura su PC di prova.":trialPhase==="TRIAL_RESTRICTED"?"Verifica tecnica conclusa. Compatibilità non attestata: nessuna prova con scritture e nessun ripristino promesso.":trialPhase==="RESTORE_FAILED"?"Ripristino non confermato. HOLD mantenuto; verificare il firmware effettivo.":trialPhase==="PREPARED"||trialPhase==="RESTORE_REQUESTED"?"Transizione da riconciliare. Slot precedente protetto.":"Record prova non verificabile: HOLD mantenuto.";
  trialAccept.hidden=!o?.can_accept;
  trialAccept.textContent=o?.trial_compatible?"Accetta firmware":trialPhase==="TRIAL_PC_ONLY"?"Accetta firmware (senza rollback)":"Accetta senza rollback (solo ponte di prova)";
  trialRestore.hidden=trialPhase!=="TRIAL";
  enable("secure-ota-accept",fresh&&!active&&o?.can_accept);
  enable("secure-ota-restore",fresh&&!active&&o?.can_restore);
  $("#secure-ota-version").textContent=o?.version||"—";
  const slot=i=>i===0?"A":i===1?"B":"—";
  $("#secure-ota-slots").textContent=o?slot(o.running)+" / "+slot(o.selected):"—";
  $("#secure-ota-state").textContent=o?o.state+" · "+o.phase:"—";
  $("#secure-ota-remaining").textContent=o?.timed_out?"Scaduta":o?.remaining_s?o.remaining_s+" s":"—";
  const trialPair=o?.trial_previous_sha256&&o?.trial_candidate_sha256&&!["LEGACY","ACCEPTED","ABORTED","RESTORED","SERIAL_RECONCILED"].includes(trialPhase);
  $("#secure-ota-digest").textContent=o?.trial_identity==="MISMATCH"?"Registro non coerente · SHA-256 attuale "+(o.running_sha256||"—")+" · SHA-256 registrato "+(o.trial_candidate_sha256||"—"):trialPhase==="SERIAL_RECONCILED"?"Immagine seriale riconciliata: "+(o.running_bytes||"—")+" byte · SHA-256 "+(o.running_sha256||"—")+" · Nessuna compatibilità rollback attestata":trialPair?
    "Record prova: precedente "+slot(o.trial_previous_slot)+" · "+o.trial_previous_bytes+" byte · SHA-256 "+o.trial_previous_sha256+" | candidato "+o.trial_candidate_bytes+" byte · SHA-256 "+o.trial_candidate_sha256:
    o?.sha256?o.bytes+" byte · SHA-256 "+o.sha256:"Nessuna immagine verificata";
  // Guided C3 controls: the backend's can_* flags remain the only authority.
  // Legacy profiles retain all their original diagnostic controls.
  const guided=c3Mode();
  releaseOtaPanel.hidden=!guided;
  $("#release-ota-check").disabled=!logged||secureBusy||!fresh||active||!n?.via_sta||o?.state!=="READY"||!!o?.lease;
  $("#release-ota-download").hidden=!releaseOta?.different;
  $("#release-ota-download").disabled=!logged||secureBusy||!fresh||active||!n?.via_sta||(!o?.can_begin&&!canPrepare)||!!secureOtaToken;
  if(releaseOta&&o?.version===releaseOta.version)$("#release-ota-download").hidden=true;
  for(const [id,show] of [
    ["secure-ota-enter",(o?.can_begin||canPrepare)&&!secureOtaToken],
    ["secure-ota-upload",o?.can_upload&&secureOtaToken],
    ["secure-ota-reboot",o?.can_reboot&&secureOtaToken],
    ["secure-ota-confirm",o?.can_confirm],
    ["secure-ota-cancel",o?.can_cancel&&secureOtaToken],
    ["secure-ota-ack",o?.can_ack],
    ["secure-ota-release",o?.can_release]
  ])$("#"+id).hidden=guided&&!show;
  $("#secure-ota-file").closest("label").hidden=guided&&!(o?.state==="READY"&&(o?.can_begin||o?.can_upload||canSelectEarly||canPrepare));
  $("#secure-ota-enter").textContent=guided&&o?.state==="READY"?"Aggiorna firmware":"Attiva manutenzione";
  $("#secure-ota-upload").textContent="Aggiorna firmware";
  firmwareFileName.textContent=firmwareInput.files?.[0]?.name||"Nessun file selezionato";
  firmwareFilePick.disabled=!fresh||secureBusy||!logged||(!o?.can_begin&&!o?.can_upload&&!canSelectEarly&&!canPrepare);
  $("#firmware-update-state").textContent=releaseOta?releaseOta.different&&releaseOta.version!==o?.version?"Disponibile":"Aggiornato":"Da verificare";
  $("#firmware-device-state").textContent=!fresh||!o?"Non verificato":active?"Aggiornamento in corso":o.state==="READY"?(o.phase==="HOLD"?"Manutenzione":(o.can_begin||canPrepare)?"Pronto":"Non disponibile"):o.state==="PENDING_UPDATE"?"Verifica tecnica":o.state==="ERROR"?"Errore":"Operazione da completare";
  firmwareTrial.hidden=!trialPhase||["LEGACY","ACCEPTED","ABORTED","RESTORED","SERIAL_RECONCILED"].includes(trialPhase);
  $("#firmware-rollback-state").textContent=o?.trial_compatible?"Ripristino consentito soltanto quando il dispositivo lo autorizza.":"Ripristino non disponibile per questa prova.";
  const serialMismatch=o?.trial_identity==="MISMATCH";
  serialRecoveryPanel.hidden=!serialMismatch&&o?.trial_identity!=="UNVERIFIED";
  const serialBlocker=o?.serial_reconcile_blocker||"UNKNOWN";
  const serialReason=({
    SERIAL_TRUST_ANCHOR_ABSENT:"Nessuna identità OTA precedente disponibile.",
    SERIAL_TRUST_RECORD_INVALID:"Registro dell’identità OTA precedente non leggibile.",
    SERIAL_IMAGE_NOT_PREVIOUSLY_VERIFIED:"L’immagine non corrisponde a quella già verificata tramite OTA.",
    LEGACY_RECORD_UNRESOLVED:"Transizione precedente non riconciliata.",
    TRIAL_RECORD_INVALID:"Registro OTA non valido.",
    HANDBACK_PENDING:"Rilascio precedente ancora pendente.",
    STA_REQUIRED:"Accedere dalla rete STA.",
    STORAGE_GUARD_INVALID:"Registro memoria non valido.",
    STORAGE_CONTROLLER_UNCERTAIN:"Rilascio del controller memoria non confermato."
  })[serialBlocker]||("Blocco: "+serialBlocker);
  $("#serial-recovery-info").textContent=o?.can_reconcile_serial?
    "Immagine già registrata da OTA firmato. Dopo verifica su PC autorizzato, confermare la riconciliazione.":
    serialReason+" Non cancellare i registri: utilizzare il recupero su PC autorizzato con un BIN già noto e verificato; se non disponibile, richiedere assistenza.";
  $("#serial-recovery-run").disabled=!fresh||!logged||secureBusy||!o?.can_reconcile_serial||!/^[a-f0-9]{64}$/.test(o?.running_sha256||"");
  $("#firmware-last-state").textContent=serialMismatch?"Registro precedente non corrispondente al firmware installato":trialPhase==="SERIAL_RECONCILED"?"Firmware seriale riconciliato · "+(o?.version||""):["ACCEPTED","ABORTED"].includes(trialPhase)&&o?.technical_check==="WAITING_STORAGE"?(trialPhase==="ABORTED"?"Firmware precedente ripristinato · memoria in attesa di verifica":"Firmware accettato · memoria in attesa di verifica"):trialPhase==="ABORTED"?"Aggiornamento interrotto o rollback · firmware precedente":trialPhase==="ACCEPTED"?"Firmware accettato · "+(o?.version||""):otaMonitorLast?otaPhaseLabels[otaMonitorLast.phase]+(otaMonitorLast.target_version?" · "+otaMonitorLast.target_version:""):"Nessun esito verificabile.";
  firmwareTechnical.hidden=!logged;
  firmwareManual.hidden=guided&&active;
  releaseOtaPanel.hidden=!guided||active;
  $("#secure-ota-reboot").textContent="Riavvia dispositivo";
  if(guided&&o?.state==="READY"&&!$("#secure-ota-file").files?.[0])$("#secure-ota-enter").disabled=true;
  $("#secure-ota-hint").textContent=serialMismatch?"Riconciliare il firmware installato prima di aggiornare o avviare l’acquisizione.":!o||!fresh?"Stato OTA non verificabile.":active?"Aggiornamento in corso. Seguire il monitor; nessun altro comando autorizzato salvo annullamento.":o.lease&&!secureOtaToken?"Sessione già attiva. Uscire e autenticarsi nuovamente per annullare una sessione non più accessibile.":
    o.state==="BOOTSTRAP_REQUIRED"?"Prima convalidare A: manutenzione, riavvio, autenticazione STA e conferma.":
    o.state==="REBOOT_SELECTED"?"Slot già selezionato. Verificare lo stato prima di riavviare; non ripetere l'upload.":
    o.phase==="IDLE"&&field.owner==="USB_HOST"?(canPrepare?"Espellere in sicurezza la memoria da Windows, quindi avviare l’aggiornamento. Il passaggio in manutenzione è interno.":"Selezione BIN possibile; avvio non autorizzato. Usare un PC con espulsione sicura della memoria. Non forzare il rilascio del TL2310."):
    guided&&o.state==="PENDING_UPDATE"?"Verifica tecnica automatica del dispositivo. Non scollegare la chiavetta.":
    guided&&o.can_confirm?"Convalida iniziale straordinaria: aprire Sistema e diagnostica.":
    guided&&o.can_ack?"Riconciliazione in corso o richiesta: consultare Sistema e diagnostica se il blocco persiste.":
    guided&&o.can_reboot&&secureOtaToken?"Immagine verificata; se il riavvio non avviene, aprire Sistema e diagnostica.":
    guided&&o.technical_check==="WAITING_STORAGE"?(field.status?.consultation_interrupted?"Firmware verificato. Lavori di archiviazione da recuperare in Sistema e diagnostica; acquisizione sospesa fino ai controlli.":"Firmware verificato. La memoria non è ancora autorizzata: verificare la microSD; se assente, inserirla a dispositivo spento. Nessuna esposizione USB prima dei controlli."):
    guided&&o.offline_ota_entry===true?"Memoria non disponibile. È possibile aggiornare il firmware senza SD; l’acquisizione resta sospesa. Selezionare il BIN firmato.":
    guided&&o.can_begin&&o.state==="READY"?"Selezionare il BIN firmato per preparare l'aggiornamento; l'acquisizione si avvia solo con il pulsante dedicato.":
    guided&&o.can_release?"Per avviare l’acquisizione: Sistema e diagnostica.":
    "Il dispositivo verifica firmware e memoria; per eventuali blocchi aprire Sistema e diagnostica.";
  otaMonitorRender();
}
function secureUiSync(refresh=true){
  const secure=secureMode();
  keyLabel.hidden=secure;secureAuthPanel.hidden=!secure;
  settingsAccessSync();
  secureNetworkPanel.hidden=!secure;
  const c3=c3Mode(),credential=$("#secure-credential"),host=$("#secure-host");
  $("#lab-settings button[type=submit]").hidden=c3;
  $("#lab-settings > p.small").textContent=c3?"Parametri facoltativi. Salvare la configurazione per applicarli; senza criteri si mantiene il valore numerico originale.":"I parametri sono temporanei. NTU fissa. Applicare i valori di laboratorio prima di valutare i risultati.";
  $("#draft-help").textContent=c3?"Parametri facoltativi condivisi tra Strumento, Personalizzazione e Report Manager. Salvataggio persistente e applicazione automatica.":"Configurazione condivisa tra Strumento, Personalizzazione e Report Manager. Logo immagine, operatore e data report restano temporanei.";
  draftControls();logoControls();headerControls();
  // Adjust bounds in a valid order in both directions (DOM setters throw
  // if minLength exceeds the current maxLength).
  if(c3){credential.minLength=8;credential.maxLength=63;credential.removeAttribute("pattern");}
  else{credential.maxLength=64;credential.minLength=64;credential.pattern="[0-9a-f]{64}";}
  host.readOnly=!c3;
  if(c3&&host.value==="turb-01")host.value="";
  if(!c3&&!host.value)host.value="turb-01";
  $("#secure-network-help").textContent=c3?"Configurare le credenziali solo dall’AP protetto. Aprire dal PC l’indirizzo IP STA mostrato sul display, accedere e confermare entro 300 s. HTTP locale non cifra il traffico.":"Dopo il collegamento alla rete di prova aprire https://turb-01.local, autenticarsi e confermare dalla STA entro il tempo indicato. L’AP resta attivo a https://192.168.4.1.";
  consultTimerPanel.hidden=!c3||field.status?.consult_timeout_minutes===undefined;
  $("#consult-timeout-save").disabled=!secureCsrf||field.status?.consult_timer_valid!==true;
  buttonNote.textContent=c3?"Pulsante: pressione breve per risveglio LCD, da 3 a meno di 5 s nessuna azione, da 5 a meno di 15 s recupero AP, da 15 s recupero admin per 5 minuti al rilascio. Nessuna commutazione USB dal pulsante. Collaudo fisico necessario.":"Pulsante fisico, se disponibile: pressione breve per risveglio LCD, da 3 a meno di 10 s per ritorno senza archiviare, da 10 s per setup AP. Collaudo fisico ancora necessario.";
  networkNotice.querySelector("p").textContent=c3?"Rete locale autorizzata, DHCP e indirizzo IP sul display. Credenziali Wi-Fi configurabili solo da AP protetto. HTTP non cifrato.":secure?"STA persistente protetta su rete autorizzata. DHCP e identità HTTPS stabile; AP di recupero mantenuto. DNS aziendale da configurare esternamente. IP statico, NTP e spegnimento AP automatico non disponibili.":networkNoticeLegacy;
  $("#field-network-form").hidden=secure;networkTestIntro.hidden=secure;
  $("#field-smb-path-label").hidden=!c3;
  $("#field-smb-server").maxLength=c3?253:15;
  $("#field-smb-save-text").textContent=c3?"Salva destinazione":"Configura share in RAM";
  networkPanel.hidden=secure||activeSettingsCategory!==7;
  networkTestTitle.textContent="Configurazione rete temporanea";
  secureRender();
  if(refresh&&secure&&secureCsrf&&settingsDialog.open&&!secureBusy&&!secureRefreshing&&!field.status?.ota_active&&!secureFirmware?.monitor?.active)void secureAdminRefresh();
}
function secureReset(){
  ++otaReadEpoch;otaMonitorReadAllowed=false;if(otaWatch&&otaMonitorLast)otaMonitorStale=true;
  ntpStatus=null;ntpEditing=false;$("#ntp-mode").value="dhcp";$("#ntp-server").value="";
  releaseOta=null;$("#release-ota-info").textContent="Nessun controllo eseguito.";
  secureCsrf="";secureOtaToken="";secureStatus=null;secureFirmware=null;c3BackupLoaded=false;c3BackupAttempted=false;++logoDraftEpoch;logoDraft=null;logoDraftRevision=null;
  $("#secure-credential").value="";$("#secure-wifi-pass").value="";$("#secure-ota-file").value="";$("#secure-tls-file").value="";
  secureUiSync(false);
}
async function secureRequest(path,method="GET",body,contentType,extra={},timeout=8000){
  if(!secureMode())throw Error("Amministrazione non disponibile");
  const headers={...extra};if(contentType)headers["Content-Type"]=contentType;
  if(method==="POST"&&secureCsrf)headers["X-CSRF-Token"]=secureCsrf;
  return fetch(path,{method,headers,body,credentials:"same-origin",cache:"no-store",redirect:"error",mode:"same-origin",signal:AbortSignal.timeout(timeout)});
}
let adminRefreshFailure=false;
async function secureAdminRefresh(){
  if(!secureMode()||!secureCsrf||secureRefreshing||secureBusy)return;
  ++otaReadEpoch;secureRefreshing=true;
  try{
    const r=await secureRequest("/api/admin/status");
    if(r.status===403){secureReset();secureMessage("Sessione terminata. Accedere nuovamente.", "warning");return;}
    if(!r.ok)throw Error("Stato amministrativo");
    secureStatus=await r.json();
    if(secureStatus.ota===true){
      const o=await secureRequest("/api/admin/firmware");
      if(o.status===403){secureReset();secureMessage("Sessione terminata.", "warning");return;}
      if(!o.ok)throw Error("Stato OTA");
      secureFirmware=await o.json();otaMonitorAccept(secureFirmware);if(!secureFirmware.lease)secureOtaToken="";
    }else secureFirmware=null;
    if(c3Mode()){
      if(!c3BackupAttempted){c3BackupAttempted=true;try{await loadBackupSchedule();}catch(e){c3BackupLoaded=false;}}
      try{
        const r=await secureRequest("/api/admin/ntp/settings");
        if(r.ok)ntpAccept(await r.json());else ntpStatus=null;
      }catch(e){ntpStatus=null;}
    }
    adminRefreshFailure=false;
  }catch(e){secureStatus=null;secureFirmware=null;ntpStatus=null;if(otaWatch&&otaMonitorLast)otaMonitorStale=true;if(!adminRefreshFailure)secureMessage("Stato non verificato. Aggiornare prima di ripetere comandi.", "error");adminRefreshFailure=true;}
  finally{secureRefreshing=false;secureUiSync(false);}
}
async function secureExclusive(fn){
  if(secureBusy||secureRefreshing)return;
  ++otaReadEpoch;secureBusy=true;secureRender();
  try{await fn();}catch(e){secureMessage("Esito non verificato. Controllare lo stato prima di ripetere.", "error");}
  finally{++otaReadEpoch;secureBusy=false;secureUiSync(false);await secureAdminRefresh();void fieldRefresh();}
}
$("#secure-login-form").addEventListener("submit",e=>{e.preventDefault();void secureExclusive(async()=>{
  let secret=$("#secure-credential").value;$("#secure-credential").value="";
  secureLoginPending=true;secureMessage("Verifica della password in corso…", "progress");secureRender();
  const c3=c3Mode();
  let r;try{
    let extra={};
    if(c3Mode()){
      const challenge=await secureRequest("/api/c3/challenge","GET",undefined,undefined,{"X-C3-Request":"yes"});
      if(!challenge.ok)throw Error("Challenge");
      const data=await challenge.json();
      if(data.configured!==true||!(/^[0-9a-f]{64}$/.test(data.challenge)))throw Error("Challenge");
      if(!$("#secure-host").value&&typeof data.hostname==="string")$("#secure-host").value=data.hostname;
      extra={"X-C3-Challenge":data.challenge};
    }
    // C3 PBKDF2-HMAC-SHA256 (120000 rounds) may exceed the normal 8 s
    // request timeout on ESP32-S3. Do not weaken the KDF to fix the UI.
    r=await secureRequest("/api/admin/login","POST",secret,"text/plain",extra,c3?60000:8000);
    if(!r.ok){secureReset();secureMessage(r.status===409?"Aggiornamento in corso: nuovo accesso non disponibile fino al termine.":"Accesso rifiutato ("+r.status+").", "error");return;}
    const j=await r.json();if(typeof j.csrf!=="string"||!/^[0-9a-f]{64}$/.test(j.csrf))throw Error("session");
    secureCsrf=j.csrf;secureMessage("Accesso eseguito.", "success");
  }catch(e){
    secureMessage(e.name==="TimeoutError"?"Tempo di verifica scaduto. Accedere nuovamente.":"Accesso non verificato. Riprovare.", "error");
  }finally{secret="";secureLoginPending=false;}
});});
$("#secure-logout").addEventListener("click",()=>void secureExclusive(async()=>{
  try{const r=await secureRequest("/api/admin/logout","POST");secureMessage(r.ok?"Sessione chiusa.":"Chiusura non confermata.", r.ok?"success":"error");}finally{secureReset();}
}));
$("#secure-network-form").addEventListener("submit",e=>{e.preventDefault();void secureExclusive(async()=>{
  if(!await appConfirm(c3Mode()?"Usare esclusivamente una rete locale autorizzata, dall’AP protetto?":"Usare esclusivamente una rete autorizzata di prova?"))return;
  const values={ssid:$("#secure-ssid").value,password:$("#secure-wifi-pass").value,hostname:$("#secure-host").value};
  $("#secure-wifi-pass").value="";
  let body=JSON.stringify(values);values.password="";
  let r;try{r=await secureRequest("/api/admin/network/trial","POST",body,"application/json");}finally{body="";}
  secureMessage(r.ok?"Prova avviata. Attendere l'indirizzo STA.":"Prova non accettata.", r.ok?"info":"error");
});});
$("#secure-network-confirm").addEventListener("click",()=>void secureExclusive(async()=>{
  const r=await secureRequest("/api/admin/network/confirm","POST");
  secureMessage(r.ok?"Profilo salvato e riletto.":"Salvataggio non confermato.", r.ok?"success":"error");
}));
$("#c3-ap-off").addEventListener("click",()=>void secureExclusive(async()=>{
  const r=await secureRequest("/api/admin/network/ap-off","POST");
  secureMessage(r.ok?"Disattivazione AP richiesta. Verificare lo stato.":"Disattivazione non confermata.", r.ok?"info":"error");
}));
$("#c3-password-form").addEventListener("submit",e=>{e.preventDefault();void secureExclusive(async()=>{
  const ids=["c3-current-pw","c3-new-pw","c3-again-pw"];
  const values=ids.map(id=>$("#"+id).value);ids.forEach(id=>$("#"+id).value="");
  if(values[1]!==values[2]){values.fill("");secureMessage("Password non coincidenti.", "warning");return;}
  let body=values.join("\n");values.fill("");
  try{
    const r=await secureRequest("/api/admin/password/change","POST",body,"text/plain",{},60000);
    secureReset();secureMessage(r.ok?"Password modificata. Accedere nuovamente.":"Cambio non confermato ("+r.status+"). Accedere nuovamente.", r.ok?"success":"error");
  }finally{body="";}
});});
$("#secure-network-cancel").addEventListener("click",()=>void secureExclusive(async()=>{
  const r=await secureRequest("/api/admin/network/cancel","POST");secureMessage(r.ok?"Prova annullata.":"Annullamento non confermato.", r.ok?"success":"error");
}));
$("#ntp-mode").addEventListener("change",()=>{ntpEditing=true;secureRender();});
$("#ntp-server").addEventListener("input",()=>{ntpEditing=true;secureRender();});
$("#ntp-save").addEventListener("click",()=>void secureExclusive(async()=>{
  const mode=$("#ntp-mode").value,server=mode==="manual"?$("#ntp-server").value.trim():"";
  if(mode==="manual"&&!server){secureMessage("Inserire il server NTP.", "warning");return;}
  const r=await secureRequest("/api/admin/ntp/settings","POST",JSON.stringify({mode,server}),"application/json");
  if(!r.ok){secureMessage("Configurazione NTP non confermata ("+r.status+").", "error");return;}
  ntpAccept(await r.json(),true);secureMessage("Configurazione NTP salvata; verificare la sincronizzazione.", "success");
}));
$("#ntp-sync").addEventListener("click",()=>void secureExclusive(async()=>{
  const r=await secureRequest("/api/admin/ntp/sync","POST");
  if(!r.ok){secureMessage(r.status===429?"Attendere 15 secondi tra richieste NTP.":"Sincronizzazione non avviata ("+r.status+").", "error");return;}
  ntpAccept(await r.json());secureMessage("Sincronizzazione NTP richiesta.", "info");
}));
$("#secure-tls-file").addEventListener("change",secureRender);
$("#secure-tls-stage").addEventListener("click",()=>void secureExclusive(async()=>{
  const file=$("#secure-tls-file").files?.[0];if(!file||file.size<100||file.size>=4096)throw Error("PEM");
  if(c3Mode())return;
  if(!await appConfirm("Preparare il certificato verificato sul PC? Non riavviare durante acquisizione o scrittura."))return;
  const r=await secureRequest("/api/admin/tls/stage","POST",file,"application/octet-stream",{},20000);
  $("#secure-tls-file").value="";secureMessage(r.ok?"Certificato preparato. Riavviare solo a strumento fermo.":"Certificato non accettato: controllare CA, chiave e SAN.", r.ok?"info":"error");
}));
$("#secure-tls-confirm").addEventListener("click",()=>void secureExclusive(async()=>{
  if(c3Mode()||!await appConfirm("Il browser valida il nuovo certificato senza avvisi?"))return;
  const r=await secureRequest("/api/admin/tls/confirm","POST");
  secureMessage(r.ok?"Certificato confermato.":"Conferma non verificata.", r.ok?"success":"error");
}));
$("#secure-tls-cancel").addEventListener("click",()=>void secureExclusive(async()=>{
  if(c3Mode())return;
  const r=await secureRequest("/api/admin/tls/cancel","POST");secureMessage(r.ok?"Preparazione annullata.":"Annullamento non verificato.", r.ok?"success":"error");
}));
$("#c3-history-save").addEventListener("click",()=>void secureExclusive(async()=>{
  const month=$("#c3-history-through").value;
  if(!await appConfirm("Confermi di avere verificato tutte le destinazioni SMB precedenti, comprese copie parziali? "+(month?"Mese massimo: "+month:"Nessuna pubblicazione precedente.")+" Il limite non potrà diminuire."))return;
  const r=await secureRequest("/api/admin/backup/settings","POST",JSON.stringify({history_through:month,history_confirmed:true}),"application/json");
  fieldOutcome(await r.text(),r.ok,"Storico backup","admin");void fieldRefresh();
}));
async function loadBackupSchedule(){
  c3BackupLoaded=false;
  const r=await secureRequest("/api/admin/backup/settings");if(!r.ok)throw Error("Configurazione backup");
  const v=await r.json();c3BackupLoaded=v.valid===true&&Number.isInteger(v.day)&&v.day>=1&&v.day<=28;
  if(c3BackupLoaded){$("#c3-backup-enabled").checked=v.enabled===true;$("#c3-backup-day").value=v.day;}
}
$("#c3-backup-load").addEventListener("click",()=>void secureExclusive(async()=>{
  await loadBackupSchedule();
}));
$("#c3-backup-save").addEventListener("click",()=>void secureExclusive(async()=>{
  if(!c3BackupLoaded)return;
  const day=Number($("#c3-backup-day").value);
  if(!Number.isInteger(day)||day<1||day>28)throw Error("Giorno non valido");
  const r=await secureRequest("/api/admin/backup/settings","POST",JSON.stringify({enabled:$("#c3-backup-enabled").checked,day}),"application/json");
  if(!r.ok){c3BackupLoaded=false;throw Error("Salvataggio non confermato");}
  secureMessage("Pianificazione salvata.", "success");
}));
$("#c3-backup-now").addEventListener("click",()=>void secureExclusive(async()=>{
  const month=$("#c3-backup-test-month").value;
  if(!field.status?.pc_workflow||!/^\d{4}-(0[1-9]|1[0-2])$/.test(month)||!await appConfirm("Copiare e verificare il mese della SD di prova nella destinazione SMB dedicata?"))return;
  const r=await secureRequest("/api/field/backup-test?month="+month,"POST",undefined,undefined,{"X-Field-Read":"yes","X-Field-Write":"backup-test","X-Field-Revision":field.status.revision},90000);
  fieldOutcome(await r.text(),r.ok,"Verifica backup","admin");
}));
$("#c3-recover-test").addEventListener("click",()=>void secureExclusive(async()=>{
  if(!c3Mode()||!field.status?.consultation_interrupted||!await appConfirm("Hai ispezionato la SD sacrificabile fuori dal dispositivo? Confermi il recupero del solo lavoro già preparato, senza dati produttivi?"))return;
  const r=await secureRequest("/api/admin/storage/recover-test","POST",undefined,undefined,{"X-C3-Recovery":"inspected-test-sd"},60000);
  const result=await r.text();
  secureMessage(r.ok?(result==="RECOVERED_USB_RESTORED"?"Memoria recuperata; acquisizione ripristinata.":"Controllo completato. HOLD mantenuto."):"Controllo non riuscito: "+result, r.ok?"success":"error");
}));
$("#release-ota-check").addEventListener("click",()=>void secureExclusive(async()=>{
  releaseOta=null;$("#release-ota-info").textContent="Verifica release in corso…";
  const r=await secureRequest("/api/admin/firmware/release-check","POST",undefined,undefined,{},45000);
  if(!r.ok){
    const reason=await r.text();
    const detail=reason.startsWith("RELEASE_UNAVAILABLE_OR_INVALID | ")?reason.slice("RELEASE_UNAVAILABLE_OR_INVALID | ".length,480):"";
    $("#release-ota-info").textContent=reason==="TLS_CLOCK_REQUIRED"?"Ora NTP non confermata: download HTTPS non disponibile. Usare il BIN manuale.":"Release non raggiungibile o non valida. Caricamento manuale disponibile."+(detail?" Diagnostica: "+detail:"");
    return;
  }
  const m=await r.json();
  if(!/^ota-l1-c3-[0-9a-f]{12}$/.test(m.version)||!/^[0-9a-f]{64}$/.test(m.sha256)||!Number.isInteger(m.bytes)||m.bytes<8192||m.bytes>3145728||m.bytes%4096!==0)throw Error("release manifest");
  releaseOta=m;
  $("#release-ota-info").textContent=m.version+(m.different?" · versione pubblicata diversa da quella installata":" · già installata")+" · "+m.bytes+" byte";
}));
function otaCanPrepare(){return c3Mode()&&secureFirmware?.can_prepare===true;}
async function prepareOtaPcHandoff(){
  if(!otaCanPrepare())return !!secureFirmware?.can_begin;
  const current=await secureRequest("/api/admin/firmware");
  if(!current.ok)throw Error("Stato OTA non verificato");
  secureFirmware=await current.json();
  if(!otaCanPrepare())throw Error("Preparazione non autorizzata");
  const status=await fetch("/api/status",{cache:"no-store"});
  if(!status.ok)throw Error("Stato memoria non verificato");
  const before=await status.json();
  if(before.owner!=="USB_HOST"||before.busy||before.error||!before.operator_pc_ready||!before.revision)throw Error("Memoria non disponibile o stato cambiato");
  const response=await fetch("/api/operator/consult",{method:"POST",cache:"no-store",headers:{"X-Field-Revision":before.revision,"X-PoC-Host-Ejected":"yes",...await c3OperatorHeaders()}});
  if(!response.ok){secureMessage("Sospensione acquisizione non autorizzata: "+response.status+" "+await response.text(), "error");return false;}
  const after=await fetch("/api/status",{cache:"no-store"});
  if(!after.ok)throw Error("Rilettura memoria non riuscita");
  const memory=await after.json();
  if(memory.owner!=="FIRMWARE"||memory.busy||memory.error||!memory.operator_pc_ready)throw Error("Rilascio PC non confermato");
  const verified=await secureRequest("/api/admin/firmware");
  if(!verified.ok)throw Error("Rilettura OTA non riuscita");
  secureFirmware=await verified.json();
  if(!secureFirmware.can_begin||secureFirmware.phase!=="IDLE"||secureFirmware.lease){secureMessage("Memoria sospesa; manutenzione OTA non autorizzata.", "error");return false;}
  return true;
}
async function withOtaPreparation(fn){
  const preparing=otaCanPrepare();
  if(preparing){
    if(field.loading||field.commanding)throw Error("Memoria occupata");
    field.commanding=true;++field.refreshSeq;fieldSyncView(false);
  }
  try{if(preparing&&!await prepareOtaPcHandoff())return;await fn();}
  finally{if(preparing){field.commanding=false;++field.refreshSeq;fieldSyncView(false);}}
}
$("#release-ota-download").addEventListener("click",()=>void secureExclusive(async()=>{
  const m=releaseOta;
  if(!m?.different||(!secureFirmware?.can_begin&&!otaCanPrepare())||secureFirmware.state!=="READY"||secureOtaToken)return;
  const offline=secureFirmware.offline_ota_entry===true;
  const pc=secureFirmware.phase==="IDLE"&&!offline;
  if(!await appConfirm("Scaricare e verificare "+m.version+" da GitHub? "+(offline?"Memoria non disponibile: acquisizione sospesa. ":pc?"Solo PC: confermare espulsione sicura Windows già eseguita. La memoria sarà sospesa. Non eseguire questa manutenzione sul TL2310. ":"")+"Se verificato, il dispositivo si riavvia automaticamente."))return;
  await withOtaPreparation(async()=>{
  const r=await secureRequest("/api/admin/firmware/maintenance","POST",undefined,undefined,pc?{"X-OTA-PC-Ejected":"yes"}:{},60000);
  if(!r.ok){secureMessage("Manutenzione non autorizzata.", "error");return;}
  const j=await r.json();if(typeof j.token!=="string"||!/^[0-9a-f]{64}$/.test(j.token))throw Error("maintenance token");
  secureOtaToken=j.token;
  const status=await secureRequest("/api/admin/firmware");
  if(!status.ok)throw Error("OTA state after maintenance");
  secureFirmware=await status.json();
  if(!secureFirmware.lease||!secureFirmware.can_upload){secureMessage("HOLD attivo; download non autorizzato.", "error");return;}
  secureMessage("Download HTTPS richiesto; seguire lo stato del dispositivo.", "progress");
  otaBeginTransfer();
  try{
    const download=await secureRequest("/api/admin/firmware/release-download","POST",undefined,undefined,{
      "X-OTA-Token":secureOtaToken,"X-OTA-Release-Version":m.version,"X-OTA-Release-SHA256":m.sha256,"X-OTA-Release-Bytes":String(m.bytes)
    },250000);
    secureMessage(download.status===202?"Download ammesso. Attendere la verifica sul dispositivo.":download.ok?"Risposta ricevuta. Verificare lo stato prima del riavvio.":"Download non verificato; controllare HOLD. Caricamento manuale disponibile quando autorizzato.", download.ok?"info":"error");
  }finally{otaEndTransfer();}
  });
}));
$("#secure-ota-file").addEventListener("change",secureRender);
function validOtaFile(file){return !!file&&file.size>=8192&&file.size<=3145728&&file.size%4096===0;}
async function uploadVerifiedOta(file){
  if(!secureOtaToken||!secureFirmware?.can_upload||!validOtaFile(file))return false;
  secureMessage("Invio e verifica in corso; seguire il monitor.", "progress");
  const monitored=c3Mode();if(monitored)otaBeginTransfer();
  try{
    const r=await secureRequest("/api/admin/firmware/upload","POST",file,"application/octet-stream",{"X-OTA-Token":secureOtaToken},210000);
    secureMessage(r.status===202?"Trasferimento ricevuto; attendere lo stato finale del dispositivo.":r.ok?"Risposta ricevuta. Seguire lo stato del dispositivo.":"Immagine non confermata.", r.ok?"info":"error");
    return r.ok;
  }finally{if(monitored)otaEndTransfer();}
}
$("#secure-ota-enter").addEventListener("click",()=>void secureExclusive(async()=>{
  if(!secureFirmware?.can_begin&&!otaCanPrepare())return;
  const offline=secureFirmware.offline_ota_entry===true;
  const pc=secureFirmware.phase==="IDLE"&&!offline;
  const combined=c3Mode()&&secureFirmware.state==="READY";
  const file=$("#secure-ota-file").files?.[0];
  if(combined&&!validOtaFile(file)){secureMessage("Selezionare un BIN firmato di dimensione valida.", "warning");return;}
  if(combined){
    if(!await appConfirm("Installare "+file.name+" nello slot inattivo? "+(offline?"Memoria non disponibile: acquisizione sospesa. ":pc?"Solo PC: confermare espulsione sicura Windows già eseguita. La memoria sarà sospesa. Non eseguire questa manutenzione sul TL2310. ":"")+"Se verificato, il dispositivo si riavvia automaticamente."))return;
  }else if(pc&&!await appConfirm("Solo PC e SD di prova: espulsione sicura Windows già completata e consultazione aperta? Non usare sul TL2310."))return;
  await withOtaPreparation(async()=>{
  const r=await secureRequest("/api/admin/firmware/maintenance","POST",undefined,undefined,pc?{"X-OTA-PC-Ejected":"yes"}:{},60000);
  if(!r.ok){secureMessage("Manutenzione non autorizzata.", "error");return;}
  const j=await r.json();if(typeof j.token!=="string"||!/^[0-9a-f]{64}$/.test(j.token))throw Error("maintenance token");
  secureOtaToken=j.token;secureMessage("HOLD attivo; USB non esposta.", "info");
  if(combined){
    // Re-read server permissions before upload. No optimistic state transition.
    const status=await secureRequest("/api/admin/firmware");
    if(!status.ok)throw Error("OTA state after maintenance");
    secureFirmware=await status.json();
    if(!secureFirmware.lease||!secureFirmware.can_upload){
      secureMessage("Manutenzione avviata; caricamento non autorizzato. Verificare lo stato.", "error");return;
    }
    await uploadVerifiedOta(file);
  }
  });
}));
$("#secure-ota-upload").addEventListener("click",()=>void secureExclusive(async()=>{
  const file=$("#secure-ota-file").files?.[0];
  if(!secureOtaToken||!secureFirmware?.can_upload||!file)return;
  if(!validOtaFile(file)){secureMessage("Dimensione BIN non valida.", "warning");return;}
  if(!await appConfirm("Installare il firmware nello slot inattivo? Se verificato, seguirà il riavvio automatico."))return;
  await uploadVerifiedOta(file);
}));
$("#secure-ota-reboot").addEventListener("click",()=>void secureExclusive(async()=>{
  if(otaMonitorStale||!secureOtaToken||!secureFirmware?.can_reboot||!await appConfirm("Confermare selezione dello slot e riavvio?"))return;
  const r=await secureRequest("/api/admin/firmware/reboot","POST",undefined,undefined,{"X-OTA-Token":secureOtaToken,"X-OTA-Confirm":"reboot"},60000);
  if(r.ok){secureReset();secureMessage("Riavvio richiesto. Ricollegarsi alla STA e autenticarsi per la conferma.", "info");}
  else secureMessage("Riavvio non confermato. Controllare lo stato.","error");
}));
$("#secure-ota-confirm").addEventListener("click",()=>void secureExclusive(async()=>{
  if(otaMonitorStale||!secureFirmware?.can_confirm||!await appConfirm("Confermare il firmware in esecuzione come VALID?"))return;
  const r=await secureRequest("/api/admin/firmware/confirm","POST",undefined,undefined,{"X-OTA-Confirm":"confirm"},60000);
  if(!r.ok){secureMessage("Conferma non verificata.", "error");return;}
  secureMessage("Firmware VALID; HOLD mantenuto.", "success");
  if(c3Mode()){
    const status=await secureRequest("/api/admin/firmware");
    if(!status.ok)throw Error("OTA state after confirmation");
    secureFirmware=await status.json();
    if(secureFirmware.state==="CONFIRMED"&&secureFirmware.can_ack&&!secureFirmware.lease){
      const ack=await secureRequest("/api/admin/firmware/acknowledge","POST",undefined,undefined,{"X-OTA-Confirm":"ack"},60000);
      secureMessage(ack.ok?"Firmware confermato e record riconciliato. Avviare acquisizione separatamente.":"Firmware confermato; riconciliazione non verificata.", ack.ok?"success":"error");
    }
  }
}));
$("#secure-ota-cancel").addEventListener("click",()=>{
  const m=secureFirmware?.monitor;
  if(m?.active){
    if(otaCancelPending||otaMonitorStale||!secureCsrf||!secureOtaToken||!secureFirmware.can_cancel||!m.op_id)return;
    otaCancelPending=true;secureRender();
    void (async()=>{
      try{
        const r=await secureRequest("/api/admin/firmware/cancel","POST",undefined,undefined,{"X-OTA-Token":secureOtaToken,"X-OTA-Operation":m.op_id});
        secureMessage(r.status===202?"Annullamento richiesto; attendere conferma del dispositivo.":r.ok?"Risposta ricevuta; verificare lo stato.":"Annullamento non confermato.", r.ok?"info":"error");
      }catch(e){secureMessage("Esito annullamento non verificato; leggere lo stato.", "error");}
      finally{otaCancelPending=false;otaMonitorNext=0;secureRender();void otaMonitorPoll(true);}
    })();return;
  }
  void secureExclusive(async()=>{
    if(!secureOtaToken||!secureFirmware?.can_cancel||otaMonitorStale)return;
    const r=await secureRequest("/api/admin/firmware/cancel","POST",undefined,undefined,{"X-OTA-Token":secureOtaToken});
    if(r.ok){secureOtaToken="";$("#secure-ota-file").value="";}
    secureMessage(r.ok?"Manutenzione annullata; HOLD mantenuto.":"Annullamento non confermato.", r.ok?"info":"error");
  });
});
$("#secure-ota-ack").addEventListener("click",()=>void secureExclusive(async()=>{
  if(otaMonitorStale||!secureFirmware?.can_ack||!await appConfirm("Riconciliare il record dell'aggiornamento? USB rimane disabilitata."))return;
  const r=await secureRequest("/api/admin/firmware/acknowledge","POST",undefined,undefined,{"X-OTA-Confirm":"ack"},60000);
  secureMessage(r.ok?"Record riconciliato.":"Riconciliazione non confermata.", r.ok?"success":"error");
}));
$("#secure-ota-accept").addEventListener("click",()=>void secureExclusive(async()=>{
  if(otaMonitorStale||!secureFirmware?.can_accept)return;
  const compatible=secureFirmware.trial_compatible===true;
  if(!await appConfirm(compatible?"Concludere la prova funzionale e accettare il firmware?":secureFirmware.trial_phase==="TRIAL_PC_ONLY"?"Concludere la prova su PC e accettare il firmware senza garanzia di rollback?":"Accettare il solo firmware ponte senza prova funzionale completa e senza garanzia di rollback? Non usare su dati produttivi."))return;
  const r=await secureRequest("/api/admin/firmware/accept","POST",undefined,undefined,{"X-OTA-Confirm":compatible?"accept":"accept-no-rollback"},60000);
  fieldOutcome(await r.text(),r.ok,"Accettazione firmware","admin");
}));
$("#secure-ota-restore").addEventListener("click",()=>void secureExclusive(async()=>{
  if(otaMonitorStale||!secureFirmware?.can_restore||!await appConfirm("Ripristinare la versione precedente verificata? Confermare PC e SD di prova, espulsione sicura Windows già eseguita; non usare sul TL2310."))return;
  const r=await secureRequest("/api/admin/firmware/restore","POST",undefined,undefined,{"X-OTA-Confirm":"restore","X-OTA-PC-Ejected":"yes"},60000);
  if(r.ok){secureReset();secureMessage("Ripristino richiesto; ricollegarsi e verificare lo slot.", "info");}
  else secureMessage("Ripristino non confermato; rileggere lo stato, non ripetere alla cieca.", "error");
}));
$("#serial-recovery-form").addEventListener("submit",e=>{e.preventDefault();void secureExclusive(async()=>{
  const hash=secureFirmware?.running_sha256||"";
  if(otaMonitorStale||!statusFresh()||!secureFirmware?.can_reconcile_serial||!(/^[a-f0-9]{64}$/.test(hash)))return;
  if(!await appConfirm("Confermi il flash seriale autorizzato e la verifica indipendente del BIN e della rilettura flash con la chiave pubblica del progetto conservata sul PC? Riconciliare la sola immagine già nota; nessun rollback, acquisizione ancora sospesa."))return;
  // Echo the observed identity only to bind the request to this snapshot.
  // Backend must independently match the prior OTA evidence.
  const r=await secureRequest("/api/admin/firmware/acknowledge","POST",undefined,undefined,{"X-OTA-Confirm":"reconcile-known-serial","X-OTA-Image-SHA256":hash},60000);
  const detail=await r.text();secureMessage(r.ok?"Firmware riconciliato. Avviare acquisizione da Sistema e diagnostica.":"Riconciliazione non confermata ("+r.status+"): "+detail, r.ok?"success":"error");
});});
$("#secure-ota-release").addEventListener("click",()=>void secureExclusive(async()=>{
  if(otaMonitorStale||!secureFirmware?.can_release)return;
  const pcTrial=secureFirmware.trial_phase==="TRIAL_PC_ONLY";
  if(!await appConfirm(pcTrial?"Avviare la prova prima dell’accettazione, esclusivamente su PC e SD di prova? Il rollback non è disponibile.":"Uscire dalla manutenzione e riprendere l’acquisizione USB?"))return;
  const r=await secureRequest("/api/admin/firmware/release","POST",undefined,undefined,{"X-OTA-Confirm":pcTrial?"release-test":"release",...(c3Mode()&&pcTrial?{"X-OTA-PC-Ejected":"yes"}:{})},60000);
  const detail=await r.text();
  secureMessage(r.ok?"USB disponibile; verificare acquisizione sullo strumento collegato.":"Rilascio non confermato ("+r.status+"): "+detail, r.ok?"info":"error");
}));
gear.addEventListener("click",()=>{
  if(c3Mode()&&(field.status?.ota_active||secureFirmware?.monitor?.active||(!secureCsrf&&otaMonitorReadAllowed&&otaMonitorNeeded()))){openOtaMonitor();return;}
  category(0);settingsDialog.showModal();secureUiSync();if(c3Mode()&&statusFresh())void draftLoad(true);
});
$("#field-settings-close").addEventListener("click",()=>settingsDialog.close());
settingsDialog.addEventListener("close",()=>{document.body.append(fieldToastRoot);gear.focus();});
document.querySelector(".nav-caption").textContent="Pre-rilascio";
// Operator workspace: same DOM controls/core, without engineering panels in the work area.
const measurements=$("#measurements-view"),archiveView=$("#archive-view");
const reportCard=$("#report-grid").closest("section"),rawCard=$("#raw-files").closest("details");
const localImport=$("#csv-input").closest("section"),localMessage=$("#message");
const diagnosticTools=document.createElement("details");diagnosticTools.className="card lab-config";
diagnosticTools.innerHTML='<summary>Importazione ed esportazione diagnostica</summary><div class="field-diagnostic-tools"></div>';
systemTests.querySelector("div").append(diagnosticTools);
const toolsBox=diagnosticTools.querySelector("div");
toolsBox.append(localImport,$("#field-export"),$("#field-originals"),$("#field-raw-exports"));
const archiveLocal=$("#archive-folder").closest(".lab-files");toolsBox.append(archiveLocal);
const safety=measurements.querySelector(".lab-notice"),archiveSafety=archiveView.querySelector(".lab-notice");
// Isolated trial restrictions remain enforced by the device; ordinary local
// operations do not require a disposable-card marker.
safety.hidden=true;archiveSafety.hidden=true;
const reportHead=reportCard.querySelector(".card-head"),sectionTitle=reportHead.firstElementChild;
sectionTitle.classList.add("section-title");
const titleText=document.createElement("div");titleText.append(...sectionTitle.childNodes);
sectionTitle.innerHTML=fieldIcon("table");sectionTitle.append(titleText);
const reportActions=document.createElement("div");reportActions.className="inline-actions";
const closeTest=document.createElement("button");closeTest.type="button";closeTest.id="c3-close-test";closeTest.className="btn primary";closeTest.textContent="Archivia e torna in acquisizione";closeTest.hidden=true;closeTest.disabled=true;
let closePending=null;
// Compare the confirmed report content, not a transient render object. Include
// mutable session metadata and notes, which may change without replacing state.report.
function closeReportSnapshot(){
  const r=state.report;if(!r)return null;
  return JSON.stringify({scope:state.scope,files:state.files.map(f=>f.fileKey),issues:r.issues,corrections:r.corrections,rows:r.rows.map(x=>[x.key,x.id,x.kind,x.included,x.valid,x.selected.recordKey,x.selected.source.timestamp,x.display,x.note??""]),operator:$("#report-operator").value,date:$("#print-date").value,asset:reportValue("print-asset")});
}
reportActions.append(closeTest);
closeTest.addEventListener("click",async()=>{
  if(field.loading||field.commanding||field.owner!=="FIRMWARE"||!field.status?.operator_pc_ready)return;
  let phase="conferma";
  try{
    const headers={"X-Field-Read":"yes","X-Field-Write":"close-test","Content-Type":"application/json"};
    if(!closePending){
      if(!field.revision||!state.report||!state.files.length)throw Error("Caricare e confermare i CSV dal dispositivo.");
      const epoch=state.epoch,report=state.report,rev=field.revision,snapshot=closeReportSnapshot();
      if(field.status?.revision!==rev)throw Error("Revisione CSV non più corrente: verificare stato e archivio prima di rileggere i CSV");
      const sameReport=()=>state.epoch===epoch&&closeReportSnapshot()===snapshot;
      const operator=c3Mode()&&field.status?.operator_pc_ready;
      if(!operator)throw Error("Flusso operatore non abilitato nello stato corrente");
      if(field.status?.backup_history_known!==true)throw Error("Storico SMB da verificare una sola volta nelle impostazioni Backup SMB.");
      const summary="Archiviare "+state.files.length+" CSV, con i soli risultati selezionati ("+report.counts.included+") e "+report.corrections.length+" correzioni ID confermate?"+(field.status?.pc_trial_only?" Solo PC e SD di prova.":"");
      let closureDate;
      if(field.status?.clock_ready&&field.status?.local_date){
        closureDate=field.status.local_date;
        if(!await appConfirm(summary+"\nDestinazione: "+closureDate.slice(0,7)+" · Data dispositivo: "+closureDate))return;
      }else{
        const parts=new Intl.DateTimeFormat("en-CA",{timeZone:"Europe/Rome",year:"numeric",month:"2-digit",day:"2-digit"}).formatToParts(new Date());
        const part=k=>parts.find(p=>p.type===k)?.value;
        const proposed=part("year")+"-"+part("month")+"-"+part("day");
        closureDate=await operationAsk(summary+"\nOra del dispositivo non verificata. Confermare la data di chiusura: il mese scelto determina la destinazione.",{title:"Archivia e torna in acquisizione",date:proposed,accept:"Conferma archiviazione"});
        if(closureDate===null)return;
      }
      const month=closureDate.slice(0,7);
      if(!/^\d{4}-(0[1-9]|1[0-2])$/.test(month))throw Error("Mese non valido");
      if(field.status?.backup_through&&month<=field.status.backup_through)throw Error("Mese già interessato da una pubblicazione SMB. CSV conservati.");
      if(field.commanding||field.loading||field.owner!=="FIRMWARE"||field.status?.revision!==rev)throw Error("Stato memoria o revisione cambiati: verificare stato e archivio");
      if(!sameReport())throw Error("Contenuto del report modificato: ricontrollare prima di archiviare");
      field.commanding=true;++field.refreshSeq;fieldSyncView(false);
      phase="verifica elenco";fieldMsg("Verifica dei CSV in corso…", "progress");
      const data=await fieldList("logger");
      if(data.revision!==rev||data.entries.length!==state.files.length)throw Error("Elenco modificato o importazione non completa");
      const sources=[];phase="verifica contenuto CSV";
      for(const entry of data.entries){
        const name=entry.path.split("/").pop(),original=field.originals.get(name);
        if(!original||!state.files.some(f=>f.fileKey===name))throw Error("Sorgente non consultata: "+name);
        const before=new Uint8Array(await original.arrayBuffer()),current=await fieldBytes(entry,rev);
        if(before.length!==current.length||!before.every((v,i)=>v===current[i]))throw Error("Sorgente modificata: "+name);
        sources.push({name,size:entry.size});
      }
      if(!sameReport()||field.owner!=="FIRMWARE"||field.status?.revision!==rev)throw Error("Report o revisione modificati durante la verifica");
      sources.sort((a,b)=>a.name<b.name?-1:a.name>b.name?1:0);
      const byFile=new Map();
      for(const edit of report.corrections){
        if(!byFile.has(edit.fileKey))byFile.set(edit.fileKey,[]);
        byFile.get(edit.fileKey).push({recordIndex:edit.recordIndex,expectedComment:edit.expectedComment,newComment:edit.newComment});
      }
      const corrections=[...byFile].sort(([a],[b])=>a<b?-1:a>b?1:0).map(([name,edits])=>({name,edits:edits.sort((a,b)=>a.recordIndex-b.recordIndex)}));
      phase="verifica formato cumulativo";
      const months=await fieldList("archive-months");if(months.revision!==rev)throw Error("Revisione archivio cambiata");
      let schema="v2";
      if(months.entries.includes(month)){const dest=await fieldList("archive&month="+month);if(dest.revision!==rev)throw Error("Revisione archivio cambiata");if(!["none","legacy","v2"].includes(dest.cumulative_schema))throw Error("Formato cumulativo non riconosciuto");if(dest.cumulative_schema==="legacy"){schema="legacy";if(report.rows.some(r=>r.included&&r.note)&&!await appConfirm("Il mese contiene un cumulativo precedente senza colonna Note. Le note rimangono nel PDF, non verranno archiviate in questo cumulativo. Continuare?"))return;}}
      if(!sameReport()||field.owner!=="FIRMWARE"||field.status?.revision!==rev)throw Error("Report o revisione modificati durante la verifica");
      const payload=serializeCumulative(state.report,{operator:$("#report-operator").value,reportDate:$("#print-date").value,site:"",asset:reportValue("print-asset")},{schema});
      const job=Array.from(crypto.getRandomValues(new Uint8Array(4)),x=>x.toString(16).padStart(2,"0")).join("");
      const body=JSON.stringify({job,month,closureDate,dateConfirmed:true,payload,sources,corrections});
      if(new TextEncoder().encode(body).length>49152)throw Error("Chiusura oltre limite del dispositivo");
      closePending={rev,body,operator};
    }else if(!await appConfirm("Ripetere esattamente il lavoro persistente precedente?"))return;
    if(field.owner!=="FIRMWARE"||field.status?.revision!==closePending.rev)throw Error("Revisione cambiata; verificare archivio e stato prima del recupero");
    field.commanding=true;++field.refreshSeq;fieldSyncView(false);
    phase="autorizzazione";
    if(!field.status?.operator_pc_ready)throw Error("Flusso operatore non abilitato nello stato corrente");
    const auth=await c3OperatorHeaders();
    phase="invio chiusura";fieldMsg("Archiviazione e verifica in corso…", "progress");
    const response=await fetch("/api/operator/close",{method:"POST",headers:{...headers,...auth,"X-Field-Revision":closePending.rev},body:closePending.body,cache:"no-store"});
    phase="lettura esito chiusura";
    const result=await response.text();
    fieldOutcome(result,response.ok,"Archiviazione");
    // These server results are returned before a NEW job is admitted.
    // Reopen the confirmation only after a definite rejection; keep the
    // exact body on transport failure or ambiguous/partly completed work.
    if(response.ok||result==="ARCHIVE_DONE_USB_NOT_RESTORED"||result==="ARCHIVE_DONE_CLEANUP_PENDING"||
       ["CUMULATIVE_SCHEMA_CONFLICT","CLOSURE_DATE_REQUIRED_OR_CHANGED","BACKUP_HISTORY_REQUIRED","BACKUP_MONTH_CONFLICT","JOB_ALREADY_ARCHIVED","JOB_RECEIPT_CONFLICT","LEGACY_JOB_ID_RESERVED"].includes(result))closePending=null;
  }catch(e){fieldMsg("Chiusura non confermata ("+phase+"): "+e.message+" · Verificare stato e archivio prima di ripetere.", "error");}
  finally{field.commanding=false;void fieldRefresh();}
});
const reload=$("#field-load");reload.className="btn quiet";reload.innerHTML=fieldIcon("refresh")+'<span>Rileggi CSV</span>';
reportActions.prepend(reload,$("#print-report"));reportHead.append(reportActions);
reportHead.classList.add("consult-page-heading");
reportHead.querySelector("h3").textContent="Risultati elaborati";
$("#counts").classList.add("consult-metrics");reportCard.before(reportHead,$("#counts"));
$("#print-report").innerHTML=fieldIcon("file")+'<span>Stampa / PDF</span>';
$("#copy-results").innerHTML=fieldIcon("table")+'<span>Copia risultati</span>';
$("#copy-table").innerHTML=fieldIcon("table")+'<span>Copia tabella</span>';
rawCard.querySelector("summary").textContent="CSV originali";
reportCard.before(localMessage,$("#field-message"));
toolsBox.append($("#field-status"),archiveNotice);fieldPanel.remove();
// Retired browser consultation draft: purge only its legacy storage key.
try{localStorage.removeItem("smartusb.consult.draft.v1");}catch(e){console.warn("Legacy consultation draft cleanup unavailable",e);}
const fieldCoreRender=render;
render=function(){
  fieldCoreRender();
  const metrics=[...$("#counts").children];
  metrics.forEach((metric,i)=>{const pic=document.createElement("div");pic.className="metric-icon";pic.innerHTML=fieldIcon(["list","flask","file"][i],22);metric.prepend(pic);});
  $("#file-summary").textContent=state.files.length+" CSV disponibili · "+(state.report?.counts.raw??0)+" misure grezze";
  rawCard.querySelector("summary").textContent="CSV originali ("+state.files.length+")";
  for(const td of $("#raw-files").querySelectorAll("tr>td:first-child")){const span=document.createElement("span");span.className="file-label";span.innerHTML=fieldIcon("file",19);span.append(document.createTextNode(td.textContent));td.replaceChildren(span);}
};
render();
for(const [id,key,label] of [["tab-measurements","list","Misurazioni"],["tab-archive","archive","Archivio"]])$("#"+id).innerHTML=fieldIcon(key,20)+' '+label;
$("#field-return").className="btn header-outline";
document.querySelector(".nav-caption").remove();
// Group monthly archive entries, retaining the existing lazy reader/search and preview.
const archiveListCard=$("#archive-files").closest("section"),searchCard=$("#archive-search").closest("section");
const archiveMonths=document.createElement("div");archiveMonths.className="archive-list";archiveMonths.id="field-months";
const archiveSummary=document.createElement("div");archiveSummary.className="archive-summary";
archiveSummary.innerHTML='<span id="field-month-count" class="muted"></span><div class="page-actions archive-actions"><label class="sr-only" for="field-year">Anno</label><select id="field-year"><option value="all">Tutti gli anni</option></select></div>';
const yearSelect=archiveSummary.querySelector("select");
const searchMonth=$("#archive-month").closest("label");
$("#archive-search").insertBefore(searchMonth,$("#archive-search").querySelector("button"));
$("#archive-status").before(archiveSummary);
searchCard.classList.add("archive-search-compact");searchCard.querySelector(".card-head").hidden=true;
const archiveBrowser=document.createElement("div");archiveBrowser.className="archive-browser";
const archiveTree=document.createElement("div");archiveTree.className="archive-tree card";
const archiveTreeTitle=document.createElement("div");archiveTreeTitle.className="card-head archive-tree-title";archiveTreeTitle.innerHTML='<h3 class="section-title">'+fieldIcon("archive")+' Archivio mensile</h3>';
archiveTree.append(archiveTreeTitle,archiveSummary,$("#archive-status"),archiveMonths);
archiveBrowser.append(archiveTree,$("#archive-preview"));searchCard.after(archiveBrowser);
archiveListCard.hidden=true;archiveListCard.style.display="none";
const archiveRead=$("#field-archive");archiveRead.className="btn quiet";archiveRead.innerHTML=fieldIcon("refresh")+'<span>Rileggi archivio</span>';
const archiveHeading=document.createElement("div");archiveHeading.className="card-head consult-page-heading";archiveHeading.innerHTML='<div class="section-title"><div><h3>Archivio</h3><p class="small muted">Consultazione dei CSV archiviati sulla microSD</p></div></div>';archiveHeading.append(archiveRead);searchCard.before(archiveHeading);
fieldArchive.remove();
const originalDrawArchive=drawArchiveFiles;
const openFieldMonths=new Set(),openFieldYears=new Set(),openFieldOriginals=new Set();
let archiveTreeInitialized=false;
function rememberTree(set,selector,key){
  for(const d of archiveMonths.querySelectorAll(selector)){if(d.open)set.add(d.dataset[key]);else set.delete(d.dataset[key]);}
}
drawArchiveFiles=function(){
  originalDrawArchive(); // local core tests/legacy adapter retain its original table
  const years=[...new Set(archiveState.entries.map(e=>e.month.slice(0,4)))].sort().reverse();
  const old=yearSelect.value;
  yearSelect.replaceChildren(new Option("Tutti gli anni","all"),...years.map(y=>new Option(y,y)));
  yearSelect.value=years.includes(old)?old:"all";
  const months=[...new Set(archiveState.entries.map(e=>e.month))].sort().reverse().filter(m=>yearSelect.value==="all"||m.startsWith(yearSelect.value));
  $("#field-month-count").textContent=months.length+" mesi · "+archiveState.entries.filter(e=>months.includes(e.month)).length+" CSV";
  rememberTree(openFieldYears,"details[data-year]","year");
  rememberTree(openFieldMonths,"details[data-month]","month");
  rememberTree(openFieldOriginals,"details[data-original-month]","originalMonth");
  if(!archiveTreeInitialized&&months.length){openFieldYears.add(months[0].slice(0,4));openFieldMonths.add(months[0]);archiveTreeInitialized=true;}
  if(!archiveState.entries.length){archiveTreeInitialized=false;openFieldYears.clear();openFieldMonths.clear();openFieldOriginals.clear();}
  const entryActions=e=>'<div class="archive-file-actions"><button type="button" class="btn quiet" data-archive-open="'+esc(e.path)+'" title="Apri '+esc(e.name)+'" aria-label="Apri '+esc(e.name)+'">'+fieldIcon("eye",16)+'</button><button type="button" class="btn quiet" data-archive-download="'+esc(e.path)+'" title="Scarica '+esc(e.name)+'" aria-label="Scarica '+esc(e.name)+'">'+fieldIcon("download",16)+'</button></div>';
  const treeSummary=(name,count)=>'<summary class="month-toggle"><span class="archive-folder">'+fieldIcon("folder",18)+'</span><strong>'+esc(name)+'</strong><small>'+esc(count)+'</small></summary>';
  const fileMarkup=e=>{
    const raw=e.kind==="raw";
    return '<div class="'+(raw?'session-file':'monthly-file')+' archive-file-row"><span class="archive-file-type '+(raw?'raw':'cumulative')+'">'+fieldIcon(raw?"file":"table",18)+'</span><div class="archive-file-name"><strong>'+esc(e.name)+'</strong>'+(raw?'':'<small>Cumulativo elaborato</small>')+'</div>'+entryActions(e)+'</div>';
  };
  const monthMarkup=m=>{
    const entries=archiveState.entries.filter(e=>e.month===m),cumulative=entries.find(e=>e.kind==="cumulative"),raw=entries.filter(e=>e.kind==="raw");
    const name=new Intl.DateTimeFormat("it-IT",{month:"long",timeZone:"UTC"}).format(new Date(m+"-01T00:00:00Z"));
    return '<details class="month-card" data-month="'+esc(m)+'" '+(openFieldMonths.has(m)?"open":"")+'>'+treeSummary(name,entries.length+' CSV')+'<div class="month-body archive-branch">'+(cumulative?fileMarkup(cumulative):'<p class="muted small">Nessun cumulativo disponibile.</p>')+(raw.length?'<details class="archive-originals" data-original-month="'+esc(m)+'" '+(openFieldOriginals.has(m)?"open":"")+'>'+treeSummary("Originali",String(raw.length))+'<div class="archive-branch">'+raw.map(fileMarkup).join("")+'</div></details>':"")+'</div></details>';
  };
  archiveMonths.innerHTML=months.length?[...new Set(months.map(m=>m.slice(0,4)))].map(y=>'<details class="card archive-year" data-year="'+esc(y)+'" '+(openFieldYears.has(y)?"open":"")+'>'+treeSummary(y,months.filter(m=>m.startsWith(y)).length+' mesi')+'<div class="archive-year-body archive-branch">'+months.filter(m=>m.startsWith(y)).map(monthMarkup).join("")+'</div></details>').join(""):'<div class="card empty-small">'+fieldIcon("archive",28)+'<strong>Nessun archivio disponibile</strong></div>';
  if(archiveState.preview&&!$("#archive-preview").hidden){
    for(const button of archiveMonths.querySelectorAll("[data-archive-open]"))button.closest(".archive-file-row").classList.toggle("archive-selected",button.dataset.archiveOpen===archiveState.preview.path);
  }
};
archiveRevealPath=path=>{
  const entry=archiveState.entries.find(e=>e.path===path);if(!entry)return;
  const month=entry.month,year=month.slice(0,4);
  if(yearSelect.value!=="all"&&yearSelect.value!==year){yearSelect.value=year;drawArchiveFiles();}
  const yearNode=archiveMonths.querySelector('details[data-year="'+year+'"]'),monthNode=archiveMonths.querySelector('details[data-month="'+month+'"]');
  if(yearNode)yearNode.open=true;if(monthNode)monthNode.open=true;
  if(entry.kind==="raw"){const folder=monthNode?.querySelector(".archive-originals");if(folder)folder.open=true;}
  for(const button of archiveMonths.querySelectorAll("[data-archive-open]"))button.closest(".monthly-file,.session-file")?.classList.toggle("archive-selected",button.dataset.archiveOpen===path);
};
yearSelect.addEventListener("change",drawArchiveFiles);
$("#archive-close").addEventListener("click",()=>archiveMonths.querySelectorAll(".archive-selected").forEach(row=>row.classList.remove("archive-selected")));
archiveMonths.addEventListener("click",e=>{const b=e.target.closest("[data-archive-open],[data-archive-download]");if(!b)return;if(b.dataset.archiveOpen){archiveRevealPath(b.dataset.archiveOpen);void openArchivePreview(b.dataset.archiveOpen);}else downloadArchive(b.dataset.archiveDownload);});
drawArchiveFiles();
// Field-only rules: author styles must not override state-driven hidden attributes.
const operatorStyle=document.createElement("style");
operatorStyle.textContent="#field-gate[hidden],.field-workspace[hidden],#field-gate-action[hidden],#field-notices[hidden],.lab-notice[hidden]{display:none!important}.field-diagnostic-tools{display:grid;gap:12px;padding:12px}.field-diagnostic-tools .lab-card{margin:0}#field-message:empty,#message:empty,#field-gate-message:empty{display:none}#field-message,#message{margin:0 0 10px}#field-months .month-toggle{cursor:pointer;list-style:none}#field-months .month-toggle::-webkit-details-marker{display:none}#field-months details:not([open]) .month-tail svg{transform:rotate(-90deg)}#field-months .session-file{padding:8px 0;border-top:1px solid var(--line)}";
operatorStyle.textContent+=`
.archive-search-compact{padding:10px 14px!important}
.archive-search-compact .report-tools{display:flex;align-items:end;gap:8px;flex-wrap:wrap;margin:0}
.archive-search-compact .report-tools label{min-width:120px;flex:0 1 155px}
.archive-search-compact .report-tools label.grow{flex:1 1 200px}
#archive-search-status:empty{display:none}
#archive-results-wrap{display:none!important}
.archive-browser{display:grid;grid-template-columns:minmax(0,1fr);gap:12px;align-items:start}
.archive-tree{min-width:0}
.archive-browser:has(#archive-preview:not([hidden])){grid-template-columns:minmax(240px,1fr) minmax(0,2fr)}
.archive-browser #archive-preview{min-width:0;margin:0}
.archive-browser #archive-preview-body{max-height:55vh;overflow:auto}
#field-months{display:grid;gap:6px}
#field-months .archive-year{padding:4px 8px}
#field-months .month-toggle{display:flex;align-items:center;gap:7px;padding:7px 4px;min-width:0}
#field-months .month-toggle>strong{flex:1;min-width:0}
#field-months details:not([open])>summary>svg:last-child{transform:rotate(-90deg)}
#field-months .archive-year-body,#field-months .month-body,#field-months .archive-originals{margin-left:10px;padding-left:9px;border-left:1px solid var(--line)}
#field-months .month-card{padding:0}
#field-months .monthly-file,#field-months .session-file{display:flex;align-items:center;gap:5px;padding:7px 4px;flex-wrap:wrap;min-width:0}
#field-months .monthly-file .grow,#field-months .session-file .file-label{min-width:0;overflow-wrap:anywhere;flex:1}
#field-months .archive-file-actions{display:flex;gap:2px;flex-wrap:wrap}
#field-months .archive-file-actions .btn{padding:4px 6px;min-height:28px;font-size:12px}
#field-months .archive-selected{background:#e8f1ff;border-radius:6px}
@media(min-width:701px){.archive-browser:has(#archive-preview:not([hidden])) .archive-file-actions .btn span{display:none}}
@media(max-width:700px){.archive-browser:has(#archive-preview:not([hidden])){grid-template-columns:minmax(0,1fr)}}
`;
operatorStyle.textContent+= "\n/* Approved compact consultation layout; presentation only. */\n#field-toasts{max-height:calc(100dvh - 32px);overflow:auto}\n.field-toast{animation:field-toast-enter .16s ease-out;align-items:flex-start}\n.field-toast.progress{border-left-color:var(--blue)}\n.field-toast>span{min-width:0}\n@keyframes field-toast-enter{from{opacity:0;transform:translateY(-5px)}to{opacity:1;transform:translateY(0)}}\n#field-notices{position:fixed;inset:70px max(12px,calc((100% - 1212px)/2)) auto auto;box-sizing:border-box;margin:0;width:420px;max-width:calc(100% - 24px);min-width:0;height:480px;max-height:calc(100% - 82px);min-height:0;display:flex;flex-direction:column;overflow:hidden}\n#field-notices>.card-head{flex:0 0 auto;padding:10px 16px}\n#field-notices .notice-scroll{box-sizing:border-box;min-width:0;min-height:0;flex:1 1 0;overflow-y:auto;overflow-x:hidden;overscroll-behavior:contain;padding:16px;display:grid;grid-template-columns:minmax(0,1fr);align-content:start;gap:8px}\n#field-notices h4{margin:0;font-size:13px}\n#field-notices .notice-scroll>.card-head{padding:8px 0 0;border:0}\n#field-notices .notice-row{padding:9px 10px;gap:8px;border:1px solid var(--line);border-radius:7px;overflow-wrap:anywhere}\n#field-notices .notice-row.recent{border-left:3px solid var(--blue)}\n#field-notices .notice-row.recent.success{border-left-color:var(--green)}\n#field-notices .notice-row.recent.warning{border-left-color:var(--amber)}\n#field-notices .notice-row.recent.error{border-left-color:var(--red)}\n#field-notices .notice-row p{margin:2px 0 0;color:var(--text)}\n#field-notices .notice-row>div{min-width:0;flex:1}\n#field-notices .notice-scroll>.card-head{flex-wrap:wrap}\n@media(max-height:260px){#field-notices{top:12px;max-height:calc(100% - 24px)}}\n.compact-header .consult-timer{display:flex;align-items:center;gap:7px;background:#ffffff0b;border:1px solid #52677b;border-radius:7px;padding:7px 10px;color:#e7f2ff;white-space:nowrap;line-height:1.25;text-align:left;flex:none}\n.consult-timer small{display:block;color:inherit;font-size:10px}\n.consult-timer strong{display:block;font-variant-numeric:tabular-nums;font-size:15px}\n.compact-header .consult-timer.warning{color:#f3c664;border-color:#ab884c}\n.compact-header .consult-timer.blocked{color:#ff9792;border-color:#bd726d}\n.compact-header .status-group{gap:12px;min-width:0;padding-left:12px}\n.compact-header{gap:12px}\n.main:has(.field-workspace){padding-top:19px;padding-bottom:24px}\n.field-workspace .consult-page-heading{padding:0 0 12px;border:0;align-items:center;flex-wrap:wrap}\n.consult-page-heading .section-title h3{font-size:21px;letter-spacing:-.4px}\n.consult-page-heading .section-title>svg{display:none}\n.consult-page-heading .inline-actions{gap:7px}\n.field-workspace .consult-metrics{gap:0;border:1px solid var(--line);background:var(--surface);border-radius:9px;margin:0 0 13px;overflow:hidden}\n.field-workspace .consult-metrics .metric{border:0;border-radius:0;padding:11px 15px;gap:10px;min-width:0}\n.field-workspace .consult-metrics .metric+.metric{border-left:1px solid var(--line)}\n.field-workspace .consult-metrics .metric-icon{width:31px;height:31px;border-radius:7px}\n.field-workspace .consult-metrics .metric strong{font-size:22px}\n.field-workspace .consult-metrics .metric:nth-child(3) .metric-icon{background:var(--amber-bg);color:var(--amber)}\n.field-workspace .lab-card{margin-bottom:12px;border-radius:9px}\n.field-workspace .report-tools{padding:12px 15px;gap:12px}\n#measurements-view .report-tools{display:grid;grid-template-columns:1.3fr 1fr 1.15fr}\n#measurements-view .report-tools label{min-width:0}\n#measurements-view .report-tools select,#measurements-view .report-tools input{min-width:0;min-height:34px;padding:6px 9px}\n.field-workspace .report-foot{padding:10px 15px}\n.field-workspace .report-source{margin-top:12px;padding:0}\n.field-workspace .report-source summary{padding:10px 15px}\n.field-workspace #report-grid th{padding:7px 8px}\n.field-workspace #report-grid tbody tr,.field-workspace #report-grid tbody td{height:34px}\n.archive-search-compact{padding:0!important}\n.archive-search-compact .report-tools{border:0;padding:12px 15px;gap:10px}\n#archive-search-status:not(:empty),#archive-match-nav:not([hidden]){padding:0 15px 10px;margin:0}\n.archive-browser{gap:14px}\n.archive-browser:has(#archive-preview:not([hidden])){grid-template-columns:minmax(270px,.95fr) minmax(0,2.05fr)}\n.archive-tree .archive-summary{margin:0;padding:10px 13px;border-bottom:1px solid var(--line);gap:8px}\n.archive-tree .archive-summary>.archive-actions{flex-wrap:wrap;gap:6px}\n.archive-tree #archive-status{padding:7px 13px;font-size:12px}\n#field-months{padding:6px 10px 12px;gap:2px}\n#field-months .archive-year,#field-months .month-card,#field-months .archive-originals{border:0;border-radius:0;box-shadow:none;background:transparent;padding:0}\n#field-months .archive-year-body,#field-months .month-body,#field-months .archive-originals{margin-left:10px;padding-left:9px;border-left:1px solid var(--line)}\n#field-months .month-toggle{padding:8px 7px;border-radius:5px}\n#field-months .monthly-file{padding:7px 5px;background:var(--surface2);border:0;border-radius:5px}\n#field-months .file-type{width:27px;height:27px;border-radius:5px}\n#field-months .monthly-file strong{font-size:13px}\n#field-months .session-file{padding:6px 4px}\n#field-months .archive-file-actions .btn{min-height:30px}\n#field-months .archive-selected{background:var(--blue-bg)}\n.archive-browser #archive-preview>.card-head{padding:11px 14px}\n.archive-browser #archive-preview th,.archive-browser #archive-preview td{padding:7px 10px;white-space:nowrap}\n.archive-browser #archive-preview th{position:sticky;top:0;z-index:1}\n#field-settings-dialog .operator-admin{padding:0;margin:0}\n#field-settings-dialog .operator-admin-body{padding:12px;display:grid;gap:10px}\n#field-settings-dialog #report-operator-rows{display:grid;gap:8px;min-width:0}\n#field-settings-dialog .operator-admin-row{display:grid;grid-template-columns:minmax(0,1fr) minmax(0,3fr) auto;gap:8px;align-items:end;min-width:0}\n#field-settings-dialog .operator-admin-row label{display:grid;gap:4px;min-width:0}\n#field-settings-dialog .operator-admin-row input{min-width:0;width:100%}\n#field-settings-dialog .operator-delete{background:var(--red-bg);color:var(--red);border-color:var(--red);padding:7px 10px;min-height:38px;white-space:nowrap;width:auto}\n#field-settings-dialog .operator-delete:hover:not(:disabled){background:var(--red);color:white}\n@media(max-width:800px){.compact-header .consult-timer{order:1}.compact-header .compact-device{order:1}.field-workspace .consult-metrics .metric:last-child{grid-column:auto}.field-workspace .consult-metrics{grid-template-columns:repeat(3,minmax(0,1fr))}}\n@media(max-width:700px){.archive-browser:has(#archive-preview:not([hidden])){grid-template-columns:minmax(0,1fr)}}\n@media(max-width:520px){.compact-header .consult-timer{padding:5px 7px}.compact-header .consult-timer strong{font-size:13px}.field-workspace .consult-metrics .metric{padding:8px;gap:5px;flex-direction:column;align-items:flex-start}.field-workspace .consult-metrics .metric-icon{display:none}.field-workspace .consult-metrics .metric span{font-size:11px}.field-workspace .consult-metrics .metric strong{font-size:20px}#measurements-view .report-tools{grid-template-columns:minmax(0,1fr)}.field-workspace .consult-page-heading .inline-actions{justify-content:flex-start}.field-workspace .consult-page-heading .btn{white-space:normal}.archive-tree .archive-summary>.archive-actions{flex-basis:auto}#field-settings-dialog .operator-admin-body{padding:8px}#field-settings-dialog .operator-admin-row{gap:5px}#field-settings-dialog .operator-admin-row input{padding:6px}#field-settings-dialog .operator-delete{padding:6px}}\n";
operatorStyle.textContent+= "\n.field-workspace .consult-metrics .metric>div:last-child{display:flex;flex-direction:row-reverse;align-items:center;justify-content:flex-end;gap:10px;min-width:0}\n.field-workspace .consult-metrics .metric>div:last-child span{line-height:1.3}\n#field-notices .notice-detail{margin-top:5px;padding:4px 6px;background:var(--surface2)}\n#field-notices .notice-detail summary{font-size:11px;color:var(--muted)}\n.archive-tree-title{padding:10px 14px}\n.archive-tree .archive-summary{justify-content:space-between;align-items:center}\n.archive-tree .archive-summary .archive-actions{margin-left:auto}\n.archive-tree .archive-summary select{width:auto;min-width:0;max-width:100%;min-height:34px;padding:6px 9px;font-size:12px}\n#archive-preview #archive-close{border-color:transparent;background:transparent;color:var(--blue)}\n.field-workspace #report-grid .choice{max-width:100%}\n.field-workspace .consult-page-heading .btn{min-height:34px}\n@media(min-width:1051px){.compact-header .status-group{flex:1 1 270px}.compact-header .compact-device{gap:7px}.compact-header .device-name{padding-left:12px}}\n@media(max-width:520px){.field-workspace .consult-metrics .metric>div:last-child{flex-direction:column-reverse;align-items:flex-start;gap:3px}.archive-tree .archive-summary{flex-wrap:wrap}}\n";
operatorStyle.textContent+= "\n/* Archive tree: copy the approved offline mockup's hierarchy and spacing. */\n#field-months{display:block;padding:8px 10px 12px}\n#field-months details{margin:0;padding:0;border:0;border-radius:0;background:transparent;box-shadow:none}\n#field-months .month-toggle{display:flex;align-items:center;gap:8px;padding:8px 7px;min-width:0;border-radius:5px;list-style:none;text-transform:none}\n#field-months .month-toggle:hover{background:var(--surface2)}\n#field-months .month-toggle::before{content:'›';font-size:17px;color:var(--muted);line-height:1;flex:none;width:9px}\n#field-months details[open]>summary::before{transform:rotate(90deg)}\n#field-months .month-toggle>strong{font-size:13px;font-weight:620;flex:1;min-width:0;overflow-wrap:anywhere}\n#field-months .month-card>summary>strong{text-transform:capitalize}\n#field-months .month-toggle>small{font-size:12px;color:var(--muted);white-space:nowrap;flex:none}\n#field-months .archive-folder{color:#b18235;display:flex;align-items:center;flex:none}\n#field-months .archive-branch{margin:0 0 0 14px;padding:0 0 0 7px;border:0;border-left:1px solid var(--line);border-radius:0}\n#field-months details.archive-originals{margin:0;padding:0;border:0}\n#field-months .archive-file-row{display:flex;align-items:center;gap:7px;min-width:0;padding:7px;border:0;border-radius:5px;background:transparent;flex-wrap:nowrap}\n#field-months .archive-file-row:hover{background:var(--surface2)}\n#field-months .archive-file-row.archive-selected{background:var(--blue-bg)}\n#field-months .archive-file-name{flex:1;min-width:0;font-size:12px;line-height:1.3;overflow-wrap:anywhere}\n#field-months .archive-file-name strong{font-size:12px;font-weight:620}\n#field-months .archive-file-name small{display:block;font-size:11px;color:var(--muted)}\n#field-months .archive-file-type{display:flex;align-items:center;color:var(--green);flex:none}\n#field-months .archive-file-type.raw{color:var(--muted)}\n#field-months .archive-file-actions{display:flex;align-items:center;gap:0;flex-wrap:nowrap;flex:none}\n#field-months .archive-file-actions .btn{width:28px;height:28px;min-height:28px;padding:0;color:var(--blue);border:0;border-radius:5px;background:transparent}\n#field-months .archive-file-actions .btn:hover{background:var(--blue-bg)}\n#field-months .archive-file-actions .btn svg{width:16px;height:16px}\n";
document.head.append(operatorStyle);
// Reuse the same guarded consultation action for both tabs.
const fieldGate=document.createElement("section");fieldGate.className="card hero acquisition-view";fieldGate.id="field-gate";
fieldGate.innerHTML='<div id="field-gate-icon" class="hero-icon"></div><span id="field-gate-pill" class="pill neutral"><i></i><span></span></span><h2 id="field-gate-title"></h2><p id="field-gate-text"></p><div id="field-gate-action"></div><small id="field-gate-hint"></small><p id="field-gate-message" class="small muted" role="status"></p>';
fieldGate.querySelector("#field-gate-action").append(commands.querySelector("#field-consult"));
const workspaces=new Map();
for(const view of [measurements,archiveView]){
  const work=document.createElement("div");work.className="field-workspace";work.append(...view.childNodes);view.append(work);workspaces.set(view,work);
}
const consultTimer=document.createElement("button");consultTimer.id="consult-continue";consultTimer.type="button";consultTimer.className="consult-timer";consultTimer.hidden=true;
consultTimer.innerHTML=fieldIcon("clock",19)+'<span><small>Ritorno tra</small><strong id="consult-warning-text">—</strong></span>';
consultTimer.title="Continua consultazione";consultTimer.setAttribute("aria-label","Continua consultazione");
compactHeader.querySelector(".mode").after(consultTimer);
let consultActivityAt=0,consultActivityBusy=false;
async function consultActivity(force=false){
  if(consultActivityBusy||!c3Mode()||field.owner!=="FIRMWARE"||!field.status?.operator_pc_ready||!field.status?.consult_timeout_minutes)return;
  const now=Date.now();if(!force&&now-consultActivityAt<10000)return;
  consultActivityAt=now;consultActivityBusy=true;consultTimer.disabled=true;
  const revision=field.status.revision;
  try{const r=await fetch("/api/operator/activity",{method:"POST",headers:{...await c3OperatorHeaders(),"X-Field-Revision":revision,"X-C3-Activity":"operator"},cache:"no-store"});if(force){if(!r.ok)fieldOutcome(await r.text(),false,"Prolungamento consultazione");else await fieldRefresh();}}
  catch(e){if(force)fieldMsg("Attività non confermata: "+e.message, "error");}
  finally{consultActivityBusy=false;consultTimer.disabled=consultTimer.hidden||!!field.status?.busy;}
}
consultTimer.onclick=()=>void consultActivity(true);
for(const view of [measurements,archiveView])for(const event of ["input","change","click"])
  view.addEventListener(event,e=>{if(e.isTrusted&&e.target.closest("button,input,select,textarea"))void consultActivity();});
const fieldBell=document.createElement("button");fieldBell.className="icon-btn";fieldBell.type="button";fieldBell.setAttribute("aria-label","Notifiche");fieldBell.setAttribute("aria-expanded","false");fieldBell.innerHTML=fieldIcon("bell",22);actions.prepend(fieldBell);
const fieldNotices=document.createElement("section");fieldNotices.className="notifications card";fieldNotices.hidden=true;fieldNotices.id="field-notices";document.querySelector("#app").append(fieldNotices);
fieldNoticeReady=true;
function readFieldNotices(){fieldToastHistory.forEach(n=>n.unread=false);fieldActiveUnread.clear();}
let fieldNoticeSignature="";
function renderFieldNotices(){
  const scroll=fieldNotices.querySelector(".notice-scroll")?.scrollTop||0;
  if(!fieldNotices.hidden)readFieldNotices();
  fieldNoticeUnread=fieldToastHistory.filter(n=>n.unread).length+fieldActiveUnread.size;
  fieldBell.querySelector(".notification-count")?.remove();
  if(fieldNoticeUnread){const count=document.createElement("span");count.className="notification-count";count.textContent=fieldNoticeUnread;fieldBell.append(count);}
  const signature=JSON.stringify([fieldActiveNotices,fieldToastHistory.map(({text,kind,detail,time})=>[text,kind,detail,time])]);
  if(signature===fieldNoticeSignature)return;
  fieldNoticeSignature=signature;
  fieldNotices.innerHTML='<div class="card-head"><h3>Notifiche</h3><button data-notice-close type="button" class="icon-btn neutral-btn" aria-label="Chiudi notifiche">'+fieldIcon("close")+'</button></div><div class="notice-scroll"><h4>Segnalazioni attive</h4>'+fieldActiveNotices.map(([ic,title,text,color])=>'<div class="notice-row"><span class="'+color+'">'+fieldIcon(ic,20)+'</span><div><strong>'+esc(title)+'</strong><p>'+esc(text)+'</p></div></div>').join("")+(!fieldActiveNotices.length?'<p class="small muted">Nessuna segnalazione attiva.</p>':'')+'<div class="card-head"><h4>Notifiche recenti</h4><button data-notice-clear type="button" class="btn quiet" '+(!fieldToastHistory.length?'disabled':'')+'>Svuota storico</button></div>'+fieldToastHistory.map(n=>'<div class="notice-row recent '+esc(n.kind)+'"><div><strong>'+esc(n.time)+'</strong><p>'+esc(n.text)+'</p>'+(n.detail?'<details class="notice-detail"><summary>Dettaglio tecnico</summary><p>'+esc(n.detail)+'</p></details>':'')+'</div></div>').join("")+(!fieldToastHistory.length?'<p class="small muted">Nessuna notifica recente.</p>':'')+'</div>';
  fieldNotices.querySelector(".notice-scroll").scrollTop=scroll;
}
fieldBell.addEventListener("click",()=>{fieldNotices.hidden=!fieldNotices.hidden;fieldBell.setAttribute("aria-expanded",String(!fieldNotices.hidden));renderFieldNotices();});
fieldNotices.addEventListener("click",e=>{if(e.target.closest("[data-notice-clear]")){fieldToastHistory.length=0;fieldToastLatest.clear();renderFieldNotices();return;}if(e.target.closest("[data-notice-close]")){fieldNotices.hidden=true;fieldBell.setAttribute("aria-expanded","false");fieldBell.focus();}});
function fieldSyncView(auto){
  const archiveActive=!archiveView.hidden,view=archiveActive?archiveView:measurements,owner=field.owner,status=field.status;
  const consulting=owner==="FIRMWARE";
  const seconds=status?.consult_remaining_seconds;
  const timerState=status?.consult_timer_result;
  const suspended=["WORK_BLOCKED","DEFERRED","RETURN_FAILED"].includes(timerState);
  consultTimer.hidden=!consulting||!status?.operator_pc_ready||!status?.consult_timeout_minutes||!Number.isFinite(seconds)||seconds<0;
  consultTimer.classList.toggle("warning",!suspended&&seconds<=60);
  consultTimer.classList.toggle("blocked",suspended);
  consultTimer.disabled=consultTimer.hidden||consultActivityBusy||!!status?.busy;
  consultTimer.querySelector("small").textContent=suspended?"Ritorno sospeso":"Ritorno tra";
  $("#consult-warning-text").textContent=suspended?"Da verificare":String(Math.floor(seconds/60)).padStart(2,"0")+":"+String(Math.floor(seconds%60)).padStart(2,"0");
  consultTimer.title=suspended?"Ritorno sospeso: verificare lo stato. Continua consultazione.":"Continua consultazione";
  if(owner==="USB_HOST")closePending=null;
  closeTest.hidden=!c3Mode()||!consulting;
  closeTest.disabled=!consulting||!!status?.busy||field.commanding||field.loading||!status?.operator_pc_ready||(!closePending&&(!field.revision||!state.report||!state.files.length));
  closeTest.textContent=closePending?"Riprova archiviazione":"Archivia e torna in acquisizione";
  for(const work of workspaces.values())work.hidden=!consulting;
  view.prepend(fieldGate);fieldGate.hidden=consulting;
  const acquiring=owner==="USB_HOST"&&!status?.busy&&!field.commanding;
  const waiting=field.commanding||status?.busy;
  const color=acquiring?"green":waiting?"amber":owner==="ERROR"?"red":"neutral";
  const title=status?.ota_active?"Aggiornamento firmware":waiting?"Attendere":status?.storage_recovery_required?"Ripristino memoria":status?.maintenance_hold&&owner==="NONE"?"Manutenzione firmware":acquiring?(archiveActive?"Archivio in attesa di consultazione":"Acquisizione in corso"):owner==="ERROR"?"Memoria non disponibile":owner===null?"Dispositivo non raggiungibile":"Memoria non assegnata";
  $("#field-gate-icon").className="hero-icon "+color;$("#field-gate-icon").innerHTML=fieldIcon(acquiring?(archiveActive?"archive":"usb"):waiting?"refresh":"alert",36);
  $("#field-gate-pill").className="pill "+color;$("#field-gate-pill span").textContent=acquiring?"Acquisizione disponibile":waiting?"Operazione in corso":"Non disponibile";
  $("#field-gate-title").textContent=title;
  $("#field-gate-text").textContent=acquiring?"La microSD è assegnata allo strumento. I CSV sono accessibili durante la consultazione.":waiting?"Attendere il completamento dell’operazione.":status?.storage_recovery_required?"Consultazione interrotta. Verificare la memoria offline, quindi usare Impostazioni → Sistema e diagnostica.":status?.maintenance_hold?"USB e microSD non esposte. Aprire Impostazioni → Firmware o Sistema e diagnostica, secondo il motivo.":"Verificare lo stato del dispositivo.";
  $("#field-gate-action").hidden=!acquiring;
  $("#field-consult").textContent=archiveActive?"Accedi all’archivio":"Consulta misure";
  const recoveryReason={
    FAT32_AUDIT_UNSUPPORTED:"Formato o struttura non supportati dal controllo automatico.",
    FAT32_AUDIT_INCONSISTENT:"Filesystem non coerente: nessuna scrittura automatica.",
    FAT32_AUDIT_IO_OR_TIMEOUT:"Controllo memoria non completato.",
    FAT32_AUDIT_RESOURCE_LIMIT:"Controllo oltre i limiti del dispositivo.",
    FAT32_AUDIT_CID_MISMATCH:"La microSD non corrisponde a quella della consultazione.",
    AUTO_RECOVERY_WORK_OR_IDENTITY_BLOCKED:"Lavoro o identità non verificabili; dati conservati."
  }[status?.storage_recovery_result]||"Verifica memoria richiesta.";
  $("#field-gate-hint").textContent=status?.storage_recovery_required?recoveryReason:acquiring&&!status?.operator_pc_ready?"Consultazione non disponibile nello stato corrente. Verificare lo stato della memoria o della manutenzione.":"";
  const notices=[];
  if(status?.last_close_matches_card&&status.last_close_job){
    const labels={PREPARING:"Accettazione non confermata",READY:"Lavoro preparato",ARCHIVED:"Archivio verificato",USB_RESTORED:"Ultima chiusura completata"};
    notices.unshift(["file",labels[status.last_close_phase]||"Esito da verificare","Mese "+status.last_close_month+" · Lavoro "+status.last_close_job+(status.last_close_uncertain?" · Persistenza da verificare":""),"neutral"]);
  }
  if(owner===null)notices.unshift(["wifi","Dispositivo non raggiungibile","Verificare la connessione.","red"]);
  else if(status?.storage_recovery_required)notices.unshift(["sd","Ripristino memoria richiesto",recoveryReason,"amber"]);
  else if(owner==="ERROR")notices.unshift(["sd","Errore memoria","Controllare la microSD.","red"]);
  else if(!status?.sta_connected&&!status?.ap_active)notices.unshift(["wifi","Rete non confermata","Verificare lo stato di connessione.","amber"]);
  const keys=new Set(notices.map(n=>JSON.stringify(n)));
  for(const key of keys)if(!fieldActiveKeys.has(key)&&fieldNotices.hidden)fieldActiveUnread.add(key);
  for(const key of fieldActiveUnread)if(!keys.has(key))fieldActiveUnread.delete(key);
  fieldActiveKeys=keys;fieldActiveNotices=notices;renderFieldNotices();
  if(auto&&consulting&&!status?.busy&&!field.loading&&!field.commanding){
    const scope=archiveActive?"archive":"logger",button=$(archiveActive?"#field-archive":"#field-load");
    if(!field.auto[scope]&&!button.disabled){field.auto[scope]=true;automaticFieldRead=true;try{button.click();}finally{automaticFieldRead=false;}}
  }
}
for(const id of ["tab-measurements","tab-archive"])$("#"+id).addEventListener("click",()=>fieldSyncView(true));
fieldSyncView(false);
void fieldRefresh();setInterval(fieldRefresh,3000);
setInterval(()=>void otaMonitorPoll(),1000);
