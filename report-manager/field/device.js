// Field-test transport: existing V9 browser core, no SD writes.
const field = {revision:null,archiveRevision:null,archiveRequest:0,loading:false,owner:null,originals:new Map()};
const fieldPanel=document.createElement("section");
fieldPanel.className="card lab-card";
fieldPanel.innerHTML='<div class="card-head"><div><h3>Misurazioni dal dispositivo</h3><p class="small muted">Leggi i CSV disponibili durante la consultazione.</p></div></div><p id="field-status" role="status">Connessione…</p><div class="lab-files"><button id="field-load" class="btn primary" disabled>Leggi CSV dal dongle</button><button id="field-export" class="btn secondary">Scarica cumulativo sul PC</button><button id="field-originals" class="btn secondary">Prepara originali corretti</button></div><div id="field-raw-exports" class="lab-files"></div><p id="field-message" class="small muted" role="status"></p>';
document.querySelector("#measurements-view").prepend(fieldPanel);
const fieldArchive=document.createElement("div");
fieldArchive.className="lab-files";
fieldArchive.innerHTML='<button id="field-archive" class="btn primary" disabled>Leggi archivio dal dongle</button>';
$("#archive-view").prepend(fieldArchive);
document.title="Smart USB Manager — Torbidità";
document.querySelector(".mode small").textContent="STATO OPERATIVO";
document.querySelector(".mode strong").textContent="Connessione…";
const group=document.querySelector(".status-group");
group.replaceChildren();
for(const [id,label] of [["usb","USB"],["wifi","Wi-Fi"],["sd","microSD"],["backup","Backup"]]){
  const el=document.createElement("span");el.className="status neutral";el.id="field-pill-"+id;
  el.innerHTML='<i class="mode-dot"></i><span><small>'+label+'</small><strong>—</strong></span>';
  group.append(el);
}
function fieldPill(id,value,color){
  const el=$("#field-pill-"+id);el.className="status "+color;el.querySelector("strong").textContent=value;
}
document.querySelector(".nav-caption").textContent="";
document.querySelector(".lab-notice strong").textContent="Versione pre-rilascio — operazioni limitate";
document.querySelector(".lab-notice p").textContent="Usare solo PC e microSD di prova; consultazione TL2310 non validata. Report e download sono locali. Archiviazione e backup operativi non ancora disponibili.";
const fieldMsg=t=>$("#field-message").textContent=t;
function testAdminHeaders(){
  const password=$("#field-admin-key").value;
  if(password.length<8||password.length>63)throw Error("Inserire la password AP di prova in Impostazioni");
  return {"X-Test-Admin":password};
}
const networkPanel=document.createElement("details");networkPanel.className="card lab-config";
networkPanel.innerHTML='<summary><strong>Rete e backup — configurazione temporanea di prova</strong></summary><div style="padding:14px;display:grid;gap:12px"><p class="small muted">Collegarsi direttamente a SmartUSB-PoC. Solo rete di prova autorizzata, non credenziali aziendali. Password non salvate su flash; occorre riconfigurare dopo riavvio.</p><label>Password amministrazione test (password AP) <input id="field-admin-key" type="password" autocomplete="off"></label><form id="field-network-form"><div class="lab-fields"><label>SSID di prova<input id="field-network-ssid" maxlength="32" required></label><label>Password Wi-Fi<input id="field-network-pass" type="password" autocomplete="off" minlength="8" maxlength="63" required></label><label>Hostname DHCP<input id="field-network-host" value="smartusb-poc" maxlength="31" required></label></div><button class="btn primary" type="submit">Connetti rete di prova</button></form><form id="field-smb-form"><div class="lab-fields"><label>IPv4 server<input id="field-smb-server" maxlength="15" required></label><label>Share dedicata<input id="field-smb-share" maxlength="64" required></label><label>Utente test<input id="field-smb-user" maxlength="64" required></label><label>Password SMB<input id="field-smb-pass" type="password" autocomplete="off" maxlength="127"></label><label>Dominio (opz.)<input id="field-smb-domain" maxlength="64"></label></div><button class="btn secondary" type="submit">Configura share in RAM</button></form><p id="field-setup-msg" class="small muted" role="status"></p></div>';
fieldPanel.after(networkPanel);
async function testSetup(path,body,clear){
  const msg=$("#field-setup-msg");
  try{
    if(!confirm("Confermi che si tratta soltanto di credenziali e rete di prova autorizzate?"))return;
    const r=await fetch(path,{method:"POST",headers:{"X-Field-Read":"yes",...testAdminHeaders(),"Content-Type":"application/json"},body:JSON.stringify(body)});
    msg.textContent=r.status+" "+await r.text();
  }catch(e){msg.textContent="Esito non confermato: "+e.message;}
  finally{$("#"+clear).value="";void fieldRefresh();}
}
$("#field-network-form").addEventListener("submit",e=>{e.preventDefault();void testSetup("/api/field/network-test",{ssid:$("#field-network-ssid").value,password:$("#field-network-pass").value,hostname:$("#field-network-host").value},"field-network-pass");});
$("#field-smb-form").addEventListener("submit",e=>{e.preventDefault();void testSetup("/api/field/smb-config-test",{server:$("#field-smb-server").value,share:$("#field-smb-share").value,user:$("#field-smb-user").value,password:$("#field-smb-pass").value,domain:$("#field-smb-domain").value},"field-smb-pass");});
const archiveTestPanel=document.createElement("details");archiveTestPanel.className="card lab-config";
archiveTestPanel.innerHTML='<summary><strong>Chiusura persistente — test isolato</strong></summary><div style="padding:14px;display:grid;gap:8px"><p class="small muted">Solo PC, FAT32 sacrificabile, firmware test abilitato. Preparare FieldTest/ENABLE-TEST.txt con SMARTUSB-FIELD-TEST e LF, FieldTest/logger con copie sintetiche. Non tocca logger Hach. Non applica correzioni ID ai file SD.</p><div class="lab-fields"><label>Mese test<input id="archive-test-month" type="month"></label><label>Codice lavoro (8 hex)<input id="archive-test-job" maxlength="8"></label></div><button id="archive-test-run" class="btn secondary">Archivia copie sintetiche</button><p id="archive-test-message" role="status"></p></div>';
fieldPanel.after(archiveTestPanel);
const smbPanel=document.createElement("details");smbPanel.className="card lab-config";
smbPanel.innerHTML='<summary><strong>Backup SMB — test isolato</strong></summary><div style="padding:14px;display:grid;gap:8px"><p class="small muted">Solo share dedicata autorizzata, build SMB test e rete STA di prova. Copia FieldTest/Backup nel percorso remoto SmartUSB-FieldTest; verifica in lettura. Non cancella dati.</p><label>Mese test <input id="smb-test-month" type="month"></label><button id="smb-test-run" class="btn secondary">Copia e verifica mese test</button><p id="smb-test-message" role="status"></p></div>';
archiveTestPanel.after(smbPanel);
$("#smb-test-run").addEventListener("click",async()=>{
    if(!confirm("Confermi rete e share di prova autorizzate? Nessun dato produttivo."))return;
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
    if(!confirm("Confermi esclusivamente copie sintetiche in FieldTest/logger, con SD sacrificabile?"))return;
    btn.disabled=true;
    try{
      if(!state.report||state.edits.size)throw Error("Report richiesto; correzioni non ammesse in questa prova persistente");
      const data=await fieldList("logger");
      const payload=serializeCumulative(state.report,{operator:$("#report-operator").value,reportDate:$("#print-date").value,site:$("#print-site").value,asset:$("#print-asset").value});
      const r=await fetch("/api/field/archive-test",{method:"POST",headers:{"X-Field-Read":"yes",...testAdminHeaders(),"X-Field-Write":"archive-test","X-Field-Revision":data.revision,"Content-Type":"application/json"},body:JSON.stringify({job:$("#archive-test-job").value,month:$("#archive-test-month").value,payload})});
      msg.textContent=r.status+" "+await r.text()+" · Conservare stesso codice, mese e payload per retry.";
    }catch(e){msg.textContent="Esito non confermato: "+e.message;}
    finally{btn.disabled=false;void fieldRefresh();}
});
const gear=document.createElement("button");gear.type="button";gear.className="icon-btn";gear.title="Impostazioni";gear.textContent="⚙";gear.style.fontSize="23px";gear.setAttribute("aria-label","Impostazioni");
const actions=document.createElement("div");actions.className="header-actions";actions.append(gear);
const commands=document.createElement("div");commands.className="lab-files";
commands.innerHTML='<button id="field-consult" class="btn primary" disabled>Consulta misure (solo PC)</button><button id="field-return" class="btn secondary" disabled>Torna in acquisizione</button>';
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
async function fieldCommand(url,headers){
  try{const r=await fetch(url,{method:"POST",headers,cache:"no-store"});fieldMsg(r.status+" "+await r.text());}
  catch(e){fieldMsg("Esito non confermato: "+e.message);}
  finally{void fieldRefresh();}
}
$("#field-consult").addEventListener("click",()=>{
  try{if(confirm("Solo PC e SD di prova: espulsione sicura Windows già completata? Non usare sul TL2310."))void fieldCommand("/api/consult",{"X-PoC-Host-Ejected":"yes",...testAdminHeaders()});}catch(e){fieldMsg(e.message);}
});
$("#field-return").addEventListener("click",()=>{try{if(confirm("Tornare in acquisizione senza archiviare?"))void fieldCommand("/api/return",{"X-PoC-Command":"return",...testAdminHeaders()});}catch(e){fieldMsg(e.message);}});
// Preserve original File handles only after a successful import. No file writes.
const localLoadFiles=loadFiles;
loadFiles=async function(fileList){
  const previous=state.files,expected=state.epoch+1;
  await localLoadFiles(fileList);
  if(state.epoch===expected&&state.files!==previous){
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
    fieldMsg("Copie di prova preparate per il PC (istantanea: rigenerare dopo ogni modifica). Solo Commento/ID modificato; nessun originale SD sovrascritto.");
  }catch(e){fieldMsg("Preparazione non riuscita: "+e.message);}
  finally{$("#field-originals").disabled=false;}
});
const draftIds=["qc10","target","q10min","q10max","qc02","q02min","q02max","decimals","loq","high",
  "report-order","print-company","print-site","print-instrument","print-asset","print-logo-layout","loq-on","high-on","print-signature"];
const draftPanel=document.createElement("section");draftPanel.className="card lab-card";
draftPanel.innerHTML='<div class="card-head"><div><h3>Salvataggio impostazioni report</h3><p class="small muted">Parametri analitici e intestazione condivisi sul dispositivo. Logo immagine, operatore e data report restano temporanei.</p></div></div><div class="lab-files"><button id="draft-load" class="btn secondary">Carica configurazione</button><button id="draft-save" class="btn primary" disabled>Salva configurazione</button></div><p id="draft-status" class="small muted" role="status">Caricare prima la versione corrente.</p>';
fieldPanel.after(draftPanel);
let draftRevision=null,draftBusy=false;
const draftStatus=t=>$("#draft-status").textContent=t;
function draftApply(values){
  if(!values||Object.keys(values).length!==draftIds.length||!draftIds.every(id=>Object.hasOwn(values,id)&&typeof values[id]===($("#"+id).type==="checkbox"?"boolean":"string")))throw Error("Bozza non compatibile");
  for(const id of draftIds){const el=$("#"+id);if(el.type==="checkbox")el.checked=values[id];else el.value=values[id];}
  clearSelections();render();
}
function draftControls(){ $("#draft-load").disabled=draftBusy;$("#draft-save").disabled=draftBusy||draftRevision===null; }
$("#draft-load").addEventListener("click",async()=>{
  if(draftBusy)return;
  draftBusy=true;draftControls();
  try{
    if(!confirm("Caricare la bozza? I parametri attualmente visualizzati saranno sostituiti se esiste una bozza salvata."))return;
    const res=await fieldFetch("/api/field/settings");
    const values=await res.json(),rev=res.headers.get("X-Config-Revision");
    if(!rev)throw Error("Revisione assente");
    if(values!==null)draftApply(values);
    draftRevision=rev;draftStatus(values===null?"Nessuna bozza salvata; inserire i parametri.":"Bozza letta dal dispositivo.");
  }catch(e){draftRevision=null;draftStatus("Caricamento non riuscito: "+e.message);}
  finally{draftBusy=false;draftControls();}
});
$("#draft-save").addEventListener("click",async()=>{
  if(draftBusy||draftRevision===null)return;
  draftBusy=true;draftControls();
  try{
    config(settings()); // same validation as the analytical engine; no demo defaults added
    const values=Object.fromEntries(draftIds.map(id=>{const el=$("#"+id);return [id,el.type==="checkbox"?el.checked:el.value];}));
    const res=await fetch("/api/field/settings",{method:"POST",cache:"no-store",headers:{"X-Field-Read":"yes",...testAdminHeaders(),"X-Field-Write":"report-draft","X-Config-Revision":draftRevision,"Content-Type":"application/json"},body:JSON.stringify(values)});
    if(!res.ok)throw Error(res.status+" "+await res.text());
    const rev=res.headers.get("X-Config-Revision");await res.json();
    if(!rev)throw Error("Conferma di revisione assente");
    draftRevision=rev;draftStatus("Bozza salvata nella NVS del dispositivo. Verificare dopo riavvio.");
  }catch(e){draftRevision=null;draftStatus("Salvataggio non confermato: "+e.message+" · Ricaricare prima di riprovare.");}
  finally{draftBusy=false;draftControls();}
});
async function fieldFetch(url,headers={}){
  const res=await fetch(url,{headers:{"X-Field-Read":"yes",...headers},cache:"no-store"});
  if(!res.ok)throw Error(res.status+" "+await res.text());
  return res;
}
function fieldHex(path){return [...new TextEncoder().encode(path)].map(v=>v.toString(16).padStart(2,"0")).join("");}
async function fieldList(scope){
  const data=await (await fieldFetch("/api/field/list?scope="+scope)).json();
  if(!Array.isArray(data.entries)||typeof data.revision!=="string")throw Error("Elenco non valido");
  return data;
}
async function fieldBytes(entry,revision){
  if(!revision||entry.size>1024*1024)throw Error("File oltre limite PoC 1 MiB o revisione assente");
  const res=await fieldFetch("/api/field/file?id="+fieldHex(entry.path),{"X-Field-Revision":revision});
  const data=new Uint8Array(await res.arrayBuffer());
  if(data.length!==entry.size)throw Error("Dimensione file differente dall'elenco");
  return data;
}
async function fieldRefresh(){
  try{
    const status=await (await fetch("/api/status",{cache:"no-store"})).json();
    field.owner=status.error?"ERROR":status.owner;
    const mode={USB_HOST:"Acquisizione USB",FIRMWARE:"Consultazione",NONE:"Memoria non disponibile",ERROR:"Errore memoria"}[field.owner]||"Stato sconosciuto";
    document.querySelector(".mode strong").textContent=mode;
    document.querySelector(".mode").className="mode "+({USB_HOST:"green",FIRMWARE:"blue",ERROR:"red",NONE:"amber"}[field.owner]||"neutral");
    fieldPill("usb",field.owner==="USB_HOST"?"Disponibile":field.owner==="FIRMWARE"?"In pausa":"Non disponibile",field.owner==="USB_HOST"?"green":field.owner==="ERROR"?"red":"amber");
    fieldPill("wifi",status.sta_connected?"STA connessa":status.ap_active?"Access point":"Assente",status.sta_connected||status.ap_active?"green":"amber");
    fieldPill("sd",status.error?"Errore":field.owner==="FIRMWARE"?"Montata":field.owner==="USB_HOST"?"Host USB":"Non assegnata",status.error?"red":field.owner==="FIRMWARE"?"green":"neutral");
    fieldPill("backup","Non operativo","neutral");
    $("#field-status").textContent=mode+" · IP "+(status.ip||"—")+(status.busy?" · Operazione in corso":"");
    $("#field-technical-status").textContent="Heap libero "+status.heap_free+" B · Rete: "+(status.network_result||"—")+(status.button_ready?" · Pulsante: "+(status.button_result||"—"):"");
    $("#field-archive-unavailable").hidden=false;
    const ready=field.owner==="FIRMWARE"&&!status.busy;
    $("#archive-test-run").disabled=!ready||!status.archive_test;
    $("#smb-test-run").disabled=!ready||!status.smb_test||!status.sta_connected;
    $("#field-consult").disabled=field.owner!=="USB_HOST"||status.busy||!status.experimental_handoff||field.loading;
    modeAction.hidden=field.owner!=="FIRMWARE";
    $("#field-return").textContent=status.busy?"Attendere":"Torna in acquisizione";
    $("#field-return").disabled=!ready||field.loading||!status.experimental_handoff;
    $("#field-load").disabled=!ready||field.loading;$("#field-archive").disabled=!ready||field.loading;
  }catch(e){field.owner=null;modeAction.hidden=true;$("#field-technical-status").textContent="Dispositivo non raggiungibile";$("#field-status").textContent="Dispositivo non raggiungibile";document.querySelector(".mode strong").textContent="Offline";$("#field-load").disabled=true;$("#field-archive").disabled=true;$("#field-consult").disabled=true;$("#field-return").disabled=true;$("#archive-test-run").disabled=true;$("#smb-test-run").disabled=true;for(const k of ["usb","wifi","sd","backup"])fieldPill(k,"—","neutral");}
}
$("#field-load").addEventListener("click",async()=>{
  if(field.loading)return;
  field.loading=true;$("#field-load").disabled=true;$("#field-archive").disabled=true;
  const epoch=state.epoch;
  try{
    const data=await fieldList("logger");
    if(data.entries.reduce((n,e)=>n+e.size,0)>8*1024*1024)throw Error("Totale CSV oltre limite collaudo 8 MiB");
    const incoming=[];
    for(const entry of data.entries){
      const bytes=await fieldBytes(entry,data.revision);
      incoming.push(new File([bytes],entry.path.split("/").pop(),{type:"text/csv"}));
    }
    if(epoch!==state.epoch)throw Error("Importazione annullata: dati modificati nel frattempo");
    if(!incoming.length){fieldMsg("Nessun CSV in logger; dati precedenti conservati.");return;}
    await loadFiles(incoming);field.revision=data.revision;
    fieldMsg("Lettura dal dongle completata. Controllare l'esito di importazione nel riquadro CSV.");
  }catch(e){fieldMsg("Lettura interrotta: "+e.message);}
  finally{field.loading=false;void fieldRefresh();}
});
$("#field-archive").addEventListener("click",async()=>{
  if(field.loading)return;field.loading=true;$("#field-load").disabled=true;$("#field-archive").disabled=true;
  const epoch=archiveState.epoch;
  try{
    const data=await fieldList("archive");
    const entries=data.entries.map(entry=>({...archiveEntry(entry.path),size:entry.size}));
    if(epoch!==archiveState.epoch)throw Error("Archivio cambiato nel frattempo");
    // Lazy adapters: existing V9 preview and search read only requested bytes.
    const adapters=entries.map(entry=>({
      name:entry.name,webkitRelativePath:entry.path,size:entry.size,
      async arrayBuffer(){return (await fieldBytes(entry,data.revision)).buffer;}
    }));
    selectArchiveFiles(adapters);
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
    const data=serializeCumulative(state.report,{operator:$("#report-operator").value,reportDate:$("#print-date").value,site:$("#print-site").value,asset:$("#print-asset").value});
    const url=URL.createObjectURL(new Blob([data],{type:"text/csv;charset=utf-8"}));
    const a=document.createElement("a");a.href=url;a.download="cumulativo-COLLAUDO.csv";a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);
    fieldMsg("Cumulativo di prova scaricato sul PC. Nessuna scrittura SD.");
  }catch(e){fieldMsg("Esportazione non riuscita: "+e.message);}
});
// One settings panel based on approved mockup CSS; keep existing V9 controls and listeners.
const settingsDialog=document.createElement("dialog");settingsDialog.id="field-settings-dialog";
settingsDialog.className="dialog settings-dialog";
settingsDialog.setAttribute("aria-label","Impostazioni Smart USB Manager");
settingsDialog.style.cssText="margin:auto;color:var(--text);padding:0;max-width:calc(100vw - 24px)";
settingsDialog.innerHTML='<div class="dialog-head"><h2>Impostazioni</h2><button class="btn secondary" id="field-settings-close" type="button">Chiudi</button></div><div class="settings-grid"><nav class="settings-nav" aria-label="Categorie"></nav><div class="settings-form" id="field-settings-content"></div></div><div class="dialog-foot"><span class="small muted">Profilo pre-rilascio: usare esclusivamente credenziali di prova.</span></div>';
document.body.append(settingsDialog);
const style=document.createElement("style");style.textContent="#field-settings-dialog:not([open]){display:none!important}#field-settings-dialog::backdrop{background:#192c40aa}#field-settings-dialog [hidden]{display:none!important}@media(max-width:700px){#field-settings-dialog .settings-grid{display:block}#field-settings-dialog .settings-nav{flex-direction:row;flex-wrap:wrap;border-right:0}}";
document.head.append(style);
const analytic=$("#lab-settings").closest("details"),print=$("#print-company").closest("details");
const devicePanel=document.createElement("section");devicePanel.className="card lab-config";
devicePanel.innerHTML='<div style="padding:14px;display:grid;gap:12px"><h3>Display e LED</h3><p class="small muted">Luminosità, risparmio energetico, rotazione e LED di stato.</p><form id="device-form"><div class="lab-fields"><label>Luminosità LCD (%)<input id="dev-normal" type="number" min="1" max="100" required></label><label>Luminosità ridotta (%)<input id="dev-dim" type="number" min="0" max="100" required></label><label>Timeout (s)<input id="dev-timeout" type="number" min="1" max="3600" required></label><label><input id="dev-save" type="checkbox">Risparmio LCD</label><label><input id="dev-led-on" type="checkbox">LED attivo</label><label>Luminosità LED (0–31)<input id="dev-led" type="number" min="0" max="31" required></label><label>Rotazione LCD<select id="dev-rotation"><option value="0">0°</option><option value="180">180°</option></select></label></div><div class="lab-files"><button type="button" class="btn secondary" id="dev-load">Carica</button><button type="submit" class="btn primary" id="dev-store" disabled>Salva</button></div></form><p id="dev-msg" role="status"></p></div>';
let deviceRevision=null,deviceBusy=false;
function deviceApply(s){
  if(typeof s.revision!=="string"||!s.valid)throw Error("Configurazione non valida");
  const lcd=Boolean(s.lcd_pwm&&s.auto_refresh),led=Boolean(s.led_ready);
  for(const [id,key] of [["dev-normal","lcd_normal"],["dev-dim","lcd_dim"],["dev-timeout","timeout_seconds"],["dev-led","led_brightness"]])$("#"+id).value=s[key];
  $("#dev-save").checked=s.power_save;$("#dev-led-on").checked=s.led_enabled;$("#dev-rotation").value=s.rotated?"180":"0";$("#dev-rotation").disabled=!s.lcd_ready;
  for(const id of ["dev-normal","dev-dim","dev-timeout","dev-save"])$("#"+id).disabled=!lcd;
  for(const id of ["dev-led","dev-led-on"])$("#"+id).disabled=!led;
  deviceRevision=s.revision;
  $("#dev-msg").textContent="LCD PWM: "+(lcd?"disponibile":"non disponibile")+" · LED: "+(led?"disponibile":"non disponibile")+" · verifica fisica necessaria";
}
async function deviceRequest(save){
  if(deviceBusy||save&&!deviceRevision)return;
  deviceBusy=true;$("#dev-store").disabled=true;$("#dev-load").disabled=true;
  try{
    const headers={"X-Field-Read":"yes",...testAdminHeaders()};
    const options={cache:"no-store",headers};
    if(save){options.method="POST";Object.assign(headers,{"X-Field-Write":"device-settings","X-Config-Revision":deviceRevision,"Content-Type":"application/json"});
      options.body=JSON.stringify({lcd_normal:Number($("#dev-normal").value),lcd_dim:Number($("#dev-dim").value),timeout_seconds:Number($("#dev-timeout").value),power_save:$("#dev-save").checked,led_enabled:$("#dev-led-on").checked,led_brightness:Number($("#dev-led").value),rotated:$("#dev-rotation").value==="180"});}
    const res=await fetch("/api/field/device-settings",options);
    if(!res.ok)throw Error(res.status+" "+await res.text());
    deviceApply(await res.json());
    if(save)$("#dev-msg").textContent="Salvataggio confermato dal dispositivo. Verificare display e riavvio.";
  }catch(e){deviceRevision=null;$("#dev-msg").textContent="Esito non confermato: "+e.message;}
  finally{deviceBusy=false;$("#dev-load").disabled=false;$("#dev-store").disabled=!deviceRevision;}
}
devicePanel.querySelector("#dev-load").addEventListener("click",()=>void deviceRequest(false));
devicePanel.querySelector("#device-form").addEventListener("submit",e=>{e.preventDefault();void deviceRequest(true);});
// Preserve existing listeners and backend guards; move engineering controls
// out of operator pages. This is presentation separation, not authorization.
const technicalPanel=document.createElement("section");technicalPanel.className="card lab-config";
technicalPanel.innerHTML='<div style="padding:14px"><h3>Diagnostica e collaudo</h3><p class="small muted">Funzioni riservate alla verifica tecnica. Solo PC e dati sintetici. Nessuna autorizzazione produttiva.</p><p id="field-technical-status" role="status">Connessione…</p><div class="lab-files"><a class="btn secondary" href="/diagnostics">Diagnostica firmware</a></div></div>';
technicalPanel.querySelector(".lab-files").append($("#test-settings"));
const keyLabel=$("#field-admin-key").closest("label");
const authBar=document.createElement("div");authBar.className="lab-fields";
authBar.style.cssText="padding:10px 14px;border-bottom:1px solid var(--line)";
authBar.append(keyLabel);settingsDialog.querySelector(".dialog-head").after(authBar);
const networkNotice=document.createElement("section");networkNotice.className="card lab-config";
networkNotice.innerHTML='<div style="padding:14px"><h3>Rete e backup</h3><p>Configurazione permanente protetta non disponibile in questa build.</p><p class="small muted">Le prove temporanee sono nella categoria Diagnostica e collaudo. Non utilizzare credenziali aziendali.</p></div>';
const archiveNotice=document.createElement("p");archiveNotice.id="field-archive-unavailable";archiveNotice.className="small muted";
archiveNotice.textContent="Lettura archivio disponibile in consultazione PC; chiusura e backup operativi non ancora abilitati.";
fieldArchive.after(archiveNotice);
const localHeading=$("#csv-input").closest("section").querySelector("h3");localHeading.textContent="Importazione CSV da PC";
analytic.querySelector("summary").textContent="Parametri analitici e QC — configurare i valori approvati";
print.querySelector("summary").textContent="Intestazione e stampa";
const categoryNodes=[["Report e QC",[analytic,draftPanel]],["Stampa e logo",[print]],["Display e LED",[devicePanel]],["Rete e backup",[networkNotice]],["Diagnostica e collaudo",[technicalPanel,networkPanel,archiveTestPanel,smbPanel]]];
const categoryButtons=[];
function category(index){
  categoryNodes.forEach(([,nodes],i)=>{for(const n of nodes)n.hidden=i!==index;categoryButtons[i].classList.toggle("active",i===index);});
}
for(const [index,[label,nodes]] of categoryNodes.entries()){
  const b=document.createElement("button");b.type="button";b.textContent=label;
  b.addEventListener("click",()=>category(index));settingsDialog.querySelector(".settings-nav").append(b);categoryButtons.push(b);
  for(const n of nodes){settingsDialog.querySelector(".settings-form").append(n);if(n.tagName==="DETAILS")n.open=true;}
}
category(0);
gear.addEventListener("click",()=>{category(0);settingsDialog.showModal();});
$("#field-settings-close").addEventListener("click",()=>settingsDialog.close());
settingsDialog.addEventListener("close",()=>{gear.focus();});
document.querySelector(".nav-caption").textContent="Pre-rilascio";
void fieldRefresh();setInterval(fieldRefresh,3000);
