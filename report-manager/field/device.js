// Field-test transport: existing V9 browser core, no SD writes.
const field = {revision:null,archiveRevision:null,archiveRequest:0,loading:false,owner:null,originals:new Map()};
const fieldPanel=document.createElement("section");
fieldPanel.className="card lab-card";
fieldPanel.innerHTML='<div class="card-head"><div><h3>Dispositivo — collaudo integrato</h3><p class="small muted">Solo microSD sacrificabile e PC. Non usare dati produttivi. Nessun comando di chiusura o backup.</p></div><a class="btn secondary" href="/diagnostics">Diagnostica PoC</a></div><p id="field-status" role="status">Connessione…</p><div class="lab-files"><button id="field-load" class="btn primary" disabled>Leggi CSV dal dongle</button><button id="field-export" class="btn secondary">Esporta cumulativo di prova</button><button id="field-originals" class="btn secondary">Prepara originali corretti</button></div><div id="field-raw-exports" class="lab-files"></div><p id="field-message" class="small muted" role="status"></p>';
document.querySelector("#measurements-view").prepend(fieldPanel);
const fieldArchive=document.createElement("div");
fieldArchive.className="lab-files";
fieldArchive.innerHTML='<button id="field-archive" class="btn primary" disabled>Leggi archivio dal dongle</button><a class="btn secondary" href="/diagnostics">Diagnostica PoC</a>';
$("#archive-view").prepend(fieldArchive);
document.querySelector(".brand-sub").textContent="Report Manager · collaudo integrato";
document.querySelector(".mode strong").textContent="Connessione…";
document.querySelector(".status-group strong").textContent="SMB non attivo";
document.querySelector(".nav-caption").textContent="Impostazioni report · bozza dispositivo";
document.querySelector(".lab-notice strong").textContent="Collaudo — lettura SD protetta e file di prova locali";
document.querySelector(".lab-notice p").textContent="I CSV del dongle sono accessibili solo in consultazione PoC da PC. Modifiche, stampa e cumulativo rimangono nel browser; nessuna archiviazione sul dispositivo.";
const fieldMsg=t=>$("#field-message").textContent=t;
function testAdminHeaders(){
  const password=$("#field-admin-key").value;
  if(password.length<8||password.length>63)throw Error("Inserire la password AP di prova nel pannello Impostazioni rete");
  return {"X-Test-Admin":password};
}
const networkPanel=document.createElement("details");networkPanel.className="card lab-config";
networkPanel.innerHTML='<summary><strong>Impostazioni rete e amministrazione — test</strong></summary><div style="padding:14px;display:grid;gap:12px"><p class="small muted">Collegarsi direttamente a SmartUSB-PoC. Solo rete di prova autorizzata, non credenziali aziendali. Password non salvate su flash; occorre riconfigurare dopo riavvio.</p><label>Password amministrazione test (password AP) <input id="field-admin-key" type="password" autocomplete="off"></label><form id="field-network-form"><div class="lab-fields"><label>SSID di prova<input id="field-network-ssid" maxlength="32" required></label><label>Password Wi-Fi<input id="field-network-pass" type="password" autocomplete="off" minlength="8" maxlength="63" required></label><label>Hostname DHCP<input id="field-network-host" value="smartusb-poc" maxlength="31" required></label></div><button class="btn primary" type="submit">Connetti rete di prova</button></form><form id="field-smb-form"><div class="lab-fields"><label>IPv4 server<input id="field-smb-server" maxlength="15" required></label><label>Share dedicata<input id="field-smb-share" maxlength="64" required></label><label>Utente test<input id="field-smb-user" maxlength="64" required></label><label>Password SMB<input id="field-smb-pass" type="password" autocomplete="off" maxlength="127"></label><label>Dominio (opz.)<input id="field-smb-domain" maxlength="64"></label></div><button class="btn secondary" type="submit">Configura share in RAM</button></form><p id="field-setup-msg" class="small muted" role="status"></p></div>';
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
const nav=document.querySelector(".tabs");
const gear=document.createElement("button");gear.type="button";gear.className="tab";gear.textContent="Impostazioni";gear.setAttribute("aria-label","Impostazioni report");
nav.append(gear);
gear.addEventListener("click",()=>{archiveTab(false);networkPanel.open=true;networkPanel.scrollIntoView({block:"start"});$("#field-admin-key").focus();});
const commands=document.createElement("div");commands.className="lab-files";
commands.innerHTML='<button id="field-consult" class="btn primary" disabled>Consulta misure (solo PC)</button><button id="field-return" class="btn secondary" disabled>Torna in acquisizione</button>';
fieldPanel.append(commands);
async function fieldCommand(url,headers){
  try{const r=await fetch(url,{method:"POST",headers,cache:"no-store"});fieldMsg(r.status+" "+await r.text());}
  catch(e){fieldMsg("Esito non confermato: "+e.message);}
  finally{void fieldRefresh();}
}
$("#field-consult").addEventListener("click",()=>{
  if(confirm("Solo PC e SD di prova: espulsione sicura Windows già completata? Non usare sul TL2310."))void fieldCommand("/api/consult",{"X-PoC-Host-Ejected":"yes"});
});
$("#field-return").addEventListener("click",()=>{if(confirm("Tornare in acquisizione senza archiviare?"))void fieldCommand("/api/return",{"X-PoC-Command":"return"});});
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
draftPanel.innerHTML='<div class="card-head"><div><h3>Impostazioni report — bozza persistente</h3><p class="small muted">Parametri analitici e intestazione non segreti. NVS del dongle, senza microSD. Logo immagine, operatore e data report restano temporanei. Non è il pannello admin definitivo.</p></div></div><div class="lab-files"><button id="draft-load" class="btn secondary">Carica bozza</button><button id="draft-save" class="btn primary" disabled>Salva bozza</button></div><p id="draft-status" class="small muted" role="status">Caricare prima la versione corrente.</p>';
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
    const mode={USB_HOST:"Acquisizione USB",FIRMWARE:"Consultazione PoC",NONE:"Memoria non disponibile",ERROR:"Errore memoria"}[field.owner]||"Stato sconosciuto";
    document.querySelector(".mode strong").textContent=mode;
    $("#field-status").textContent=mode+" · IP "+(status.ip||"—")+" · STA "+(status.sta_connected?"connessa":"non connessa")+" · heap libero "+status.heap_free+" B";
    const ready=field.owner==="FIRMWARE"&&!status.busy;
    $("#field-consult").disabled=field.owner!=="USB_HOST"||status.busy||!status.experimental_handoff||field.loading;
    $("#field-return").disabled=!ready||field.loading||!status.experimental_handoff;
    $("#field-load").disabled=!ready||field.loading;$("#field-archive").disabled=!ready||field.loading;
  }catch(e){field.owner=null;$("#field-status").textContent="Dispositivo non raggiungibile";document.querySelector(".mode strong").textContent="Offline";$("#field-load").disabled=true;$("#field-archive").disabled=true;$("#field-consult").disabled=true;$("#field-return").disabled=true;}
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
    archiveStatus(entries.length+" CSV sul dongle · lettura su richiesta, sola consultazione PoC");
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
void fieldRefresh();setInterval(fieldRefresh,3000);
