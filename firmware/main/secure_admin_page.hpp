#pragma once
// Isolated secure administration test UI. No external resources or stored secrets.
namespace smartusb {
inline constexpr char secure_admin_html[]=R"HTML(<!doctype html>
<html lang="it"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>Smart USB Manager — amministrazione</title>
<style>
*{box-sizing:border-box}body{margin:0;background:#f4f6f9;color:#172b3b;font:15px system-ui,sans-serif}
main{max-width:680px;margin:32px auto;padding:0 16px}h1{font-size:23px;margin:0 0 8px}h2{font-size:17px;margin:0 0 12px}
section{background:white;border:1px solid #dce4ec;border-radius:12px;padding:20px;margin-top:16px}
p{line-height:1.5}label{display:grid;gap:6px;margin:12px 0;font-weight:600}input{width:100%;padding:10px;border:1px solid #9aabba;border-radius:6px;font:inherit}
button{border:1px solid #2165a4;background:#2165a4;color:white;border-radius:6px;padding:10px 14px;font:inherit;cursor:pointer}
button.secondary{color:#2165a4;background:white}button:disabled{opacity:.5;cursor:default}
.actions{display:flex;flex-wrap:wrap;gap:8px}.muted{color:#627488;font-size:13px}.notice{background:#fff4db;border:1px solid #e8d5a5;padding:12px;border-radius:8px}
dl{display:grid;grid-template-columns:1fr 1fr;gap:8px}dt{color:#627488}dd{margin:0;font-weight:600;overflow-wrap:anywhere}
[hidden]{display:none!important}#message{min-height:44px;overflow-wrap:anywhere}
</style><script src="/admin.js" defer></script></head><body><main>
<h1>Smart USB Manager</h1><p class="muted">Amministrazione HTTPS — collaudo isolato</p>
<p class="notice">USB e microSD non esposte. Utilizzare esclusivamente una rete di prova autorizzata. Non proseguire se il certificato HTTPS non è attendibile.</p>
<section id="login"><h2>Accesso amministrativo</h2><form id="login-form" autocomplete="off">
<label>Credenziale di amministrazione<input id="credential" type="password" minlength="64" maxlength="64" pattern="[0-9a-f]{64}" required autocomplete="off"></label>
<button type="submit">Accedi</button></form></section>
<section id="network" hidden><h2>Rete Wi-Fi</h2>
<dl><dt>Indirizzo STA</dt><dd id="sta-ip">—</dd><dt>Stato</dt><dd id="result">—</dd><dt>Access point</dt><dd id="ap">—</dd><dt>Tempo residuo prova</dt><dd id="remaining">—</dd></dl>
<form id="network-form" autocomplete="off">
<label>SSID<input id="ssid" maxlength="32" required></label>
<label>Password Wi-Fi<input id="password" type="password" minlength="8" maxlength="63" required autocomplete="off"></label>
<label>Hostname DHCP<input id="hostname" value="smartusb-test" maxlength="31" required pattern="[A-Za-z0-9][A-Za-z0-9-]*"></label>
<button id="trial" type="submit">Prova connessione</button></form>
<p id="sta-instructions" hidden>Collegarsi alla rete STA di prova e aprire l'indirizzo HTTPS indicato sopra. Autenticarsi di nuovo. Confermare dalla STA prima della scadenza. L'AP resta attivo.</p>
<div class="actions"><button id="confirm" type="button" disabled>Conferma e salva</button><button id="cancel" class="secondary" type="button" disabled>Annulla prova</button><button id="refresh" class="secondary" type="button">Aggiorna</button><button id="logout" class="secondary" type="button">Esci</button></div>
</section>
<section id="firmware" hidden><h2>Firmware — manutenzione OTA</h2>
<p class="notice">Profilo isolato: USB e microSD non esposte. Nessun ritorno in acquisizione da questo pannello. Utilizzare soltanto immagini firmate compatibili e una connessione STA autorizzata.</p>
<dl><dt>Versione</dt><dd id="ota-version">—</dd><dt>Slot in esecuzione / selezionato</dt><dd id="ota-slots">—</dd><dt>Stato</dt><dd id="ota-state">—</dd><dt>Immagine verificata</dt><dd id="ota-size">—</dd><dt>SHA-256</dt><dd id="ota-sha">—</dd><dt>Conferma residua</dt><dd id="ota-remaining">—</dd></dl>
<label>Firmware firmato (.bin)<input id="ota-file" type="file" accept=".bin,application/octet-stream"></label>
<div class="actions"><button id="ota-enter" type="button" disabled>Attiva manutenzione</button><button id="ota-upload" type="button" disabled>Carica e verifica BIN</button><button id="ota-reboot" type="button" disabled>Seleziona e riavvia</button><button id="ota-confirm" type="button" disabled>Conferma firmware</button><button id="ota-cancel" class="secondary" type="button" disabled>Annulla</button><button id="ota-ack" class="secondary" type="button" disabled>Riconcilia esito</button></div>
<p class="muted" id="ota-hint">Prima verificare lo stato e la connessione STA.</p>
</section><p id="message" role="status" aria-live="polite"></p></main></body></html>)HTML";

inline constexpr char secure_admin_js[]=R"JS(
"use strict";
const $=id=>document.getElementById(id);
let csrf="",pending=false,refreshing=false,status=null,otaToken="",otaStatus=null;
const labels={IDLE:"In attesa",CONNECTING:"Connessione in corso",AWAITING_STA_CONFIRM:"Attesa conferma STA",PERSISTED:"Salvato e verificato",PREVIOUS_RESTORED:"Configurazione precedente ripristinata",RESTORE_FAILED:"Ripristino non riuscito",SAVE_UNCERTAIN:"Salvataggio da verificare",LOADED:"Profilo caricato",LOAD_FAILED:"Lettura profilo non riuscita",LOAD_CONFIG_FAILED:"Applicazione profilo non riuscita",RETRY:"Riconnessione"};
function message(s){$("message").textContent=s;}
function reset(){csrf="";status=null;otaToken="";otaStatus=null;$("firmware").hidden=true;$("ota-file").value="";$("credential").value="";$("password").value="";$("network").hidden=true;$("login").hidden=false;}
async function request(path,method="GET",body,contentType,extraHeaders={},timeout=8000){
  const headers={...extraHeaders};if(contentType)headers["Content-Type"]=contentType;
  if(method==="POST"&&csrf)headers["X-CSRF-Token"]=csrf;
  return fetch(path,{method,headers,body,credentials:"same-origin",cache:"no-store",redirect:"error",mode:"same-origin",signal:AbortSignal.timeout(timeout)});
}
const otaLabels={BOOTSTRAP_REQUIRED:"Prima convalida slot A",READY:"Pronto",REBOOT_SELECTED:"Slot selezionato, riavvio richiesto",PENDING_BOOTSTRAP:"Convalida iniziale A",PENDING_UPDATE:"Convalida aggiornamento",CONFIRMED:"Confermato",ROLLED_BACK:"Rollback rilevato",INTERRUPTED:"Operazione interrotta",ERROR:"Errore — HOLD"};
function renderOta(){
  const o=otaStatus;
  $("ota-enter").disabled=!o?.can_begin||!!otaToken;
  $("ota-upload").disabled=!o?.can_upload||!otaToken||!$("ota-file").files?.[0];
  $("ota-reboot").disabled=!o?.can_reboot||!otaToken;
  $("ota-confirm").disabled=!o?.can_confirm;
  $("ota-cancel").disabled=!o?.can_cancel||!otaToken;
  $("ota-ack").disabled=!o?.can_ack;
  if(!o){$("ota-hint").textContent="Stato non verificabile.";return;}
  $("ota-version").textContent=o.version||"—";
  $("ota-slots").textContent=(o.running===0?"A":o.running===1?"B":"—")+" / "+(o.selected===0?"A":o.selected===1?"B":"—");
  $("ota-state").textContent=(otaLabels[o.state]||"Stato non riconosciuto")+" · "+o.phase;
  $("ota-size").textContent=o.bytes?String(o.bytes)+" byte":"—";
  $("ota-sha").textContent=o.sha256||"—";
  $("ota-remaining").textContent=o.timed_out?"Scaduta":o.remaining_s?String(o.remaining_s)+" s":"—";
  $("ota-hint").textContent=o.lease&&!otaToken?"Sessione manutenzione già attiva. Uscire e autenticarsi nuovamente per annullare una sessione non più accessibile.":
    o.state==="BOOTSTRAP_REQUIRED"?"Prima convalidare A con manutenzione, riavvio e conferma dalla STA; non caricare B prima di VALID.":
    o.state==="REBOOT_SELECTED"?"Selezione già persistita. Verificare lo stato; non inviare nuovamente il BIN.":
    "Il salvataggio di un BIN non seleziona il boot. Riavvio e conferma sono azioni distinte.";
}
async function refreshOta(){
  $("firmware").hidden=status?.ota!==true;
  if(status?.ota!==true){otaStatus=null;otaToken="";return;}
  const r=await request("/api/admin/firmware");
  if(!r.ok){otaStatus=null;renderOta();return;}
  otaStatus=await r.json();if(!otaStatus.lease)otaToken="";renderOta();
  if(otaStatus.lease||!["READY","BOOTSTRAP_REQUIRED"].includes(otaStatus.state)){
    $("trial").disabled=true;$("confirm").disabled=true;$("cancel").disabled=true;
  }
}
async function refresh(){
  if(!csrf||pending||refreshing)return;refreshing=true;
  try{
    const r=await request("/api/admin/status");
    if(r.status===403){reset();message("Sessione terminata. Accedere nuovamente.");return;}
    if(!r.ok)throw Error("Stato non disponibile");
    status=await r.json();$("sta-ip").textContent=status.sta_ip||"—";
    $("result").textContent=labels[status.result]||"Stato non riconosciuto";
    $("ap").textContent=status.ap_retained?"Attivo":"Non attivo";
    $("remaining").textContent=status.trial?String(status.remaining_s)+" s":"—";
    $("trial").disabled=status.trial;
    $("cancel").disabled=!status.trial;
    $("confirm").disabled=!(status.trial&&status.result==="AWAITING_STA_CONFIRM"&&status.sta_ip===location.hostname);
    $("sta-instructions").hidden=!status.trial;
    await refreshOta();
  }catch(e){status=null;otaStatus=null;renderOta();$("confirm").disabled=true;$("cancel").disabled=true;$("trial").disabled=true;message("Stato non verificabile. Ricollegarsi e aggiornare.");}
  finally{refreshing=false;}
}
async function exclusive(fn){if(pending||refreshing)return;pending=true;try{await fn();}catch(e){message("Esito non verificabile. Aggiornare lo stato prima di ripetere.");}finally{pending=false;await refresh();}}
$("login-form").addEventListener("submit",e=>{e.preventDefault();void exclusive(async()=>{
  let secret=$("credential").value;$("credential").value="";
  let r;try{r=await request("/api/admin/login","POST",secret,"text/plain");}finally{secret="";}
  if(!r.ok){message(r.status===429?"Accesso temporaneamente bloccato.":"Accesso rifiutato.");return;}
  const j=await r.json();if(typeof j.csrf!=="string"||!/^[0-9a-f]{64}$/.test(j.csrf))throw Error("session");
  csrf=j.csrf;$("login").hidden=true;$("network").hidden=false;message("Accesso eseguito.");
});});
$("network-form").addEventListener("submit",e=>{e.preventDefault();void exclusive(async()=>{
  const p={ssid:$("ssid").value,password:$("password").value,hostname:$("hostname").value};$("password").value="";
  let body=JSON.stringify(p);p.password="";
  let r;try{r=await request("/api/admin/network/trial","POST",body,"application/json");}finally{body="";}
  message(r.ok?"Prova avviata. Attendere l'indirizzo STA.":"Prova non accettata. Verificare lo stato.");
});});
$("confirm").addEventListener("click",()=>void exclusive(async()=>{
  if(!status||status.sta_ip!==location.hostname)return;
  const r=await request("/api/admin/network/confirm","POST");
  message(r.ok?"Configurazione salvata e riletta.":"Salvataggio non confermato. Verificare lo stato.");
}));
$("cancel").addEventListener("click",()=>void exclusive(async()=>{
  const r=await request("/api/admin/network/cancel","POST");
  message(r.ok?"Prova annullata.":"Annullamento non confermato.");
}));
$("logout").addEventListener("click",()=>void exclusive(async()=>{
  try{const r=await request("/api/admin/logout","POST");message(r.ok?"Sessione chiusa.":"Chiusura non confermata; sessione in scadenza.");}
  finally{reset();}
}));
$("ota-file").addEventListener("change",renderOta);
$("ota-enter").addEventListener("click",()=>void exclusive(async()=>{
  if(!otaStatus?.can_begin)return;
  const r=await request("/api/admin/firmware/maintenance","POST");
  if(!r.ok){message("Manutenzione non autorizzata. Verificare stato e STA.");return;}
  const j=await r.json();
  if(typeof j.token!=="string"||!/^[0-9a-f]{64}$/.test(j.token))throw Error("maintenance token");
  otaToken=j.token;message("Manutenzione attiva; USB resta disabilitata.");
}));
$("ota-upload").addEventListener("click",()=>void exclusive(async()=>{
  const file=$("ota-file").files?.[0];
  if(!otaToken||!otaStatus?.can_upload||!file)return;
  if(file.size<8192||file.size>3145728||file.size%4096!==0){message("Dimensione BIN firmato non valida.");return;}
  if(!confirm("Caricare e verificare il firmware nello slot inattivo? Il boot non cambia."))return;
  message("Invio e verifica in corso; nessuna percentuale server simulata.");
  const r=await request("/api/admin/firmware/upload","POST",file,"application/octet-stream",{"X-OTA-Token":otaToken},210000);
  message(r.ok?"Immagine verificata. Controllare SHA-256 prima del riavvio.":"Immagine non confermata. Aggiornare lo stato.");
}));
$("ota-reboot").addEventListener("click",()=>void exclusive(async()=>{
  if(!otaToken||!otaStatus?.can_reboot)return;
  if(!confirm("Confermare selezione dello slot e riavvio? Sarà necessario autenticarsi di nuovo dalla STA."))return;
  const r=await request("/api/admin/firmware/reboot","POST",undefined,undefined,{"X-OTA-Token":otaToken,"X-OTA-Confirm":"reboot"},60000);
  if(r.ok){reset();message("Riavvio richiesto. Ricollegarsi alla STA e autenticarsi per la conferma.");}
  else message("Riavvio non confermato. Verificare lo stato prima di ripetere.");
}));
$("ota-confirm").addEventListener("click",()=>void exclusive(async()=>{
  if(!otaStatus?.can_confirm||!confirm("Confermare il firmware in esecuzione come VALID?"))return;
  const r=await request("/api/admin/firmware/confirm","POST",undefined,undefined,{"X-OTA-Confirm":"confirm"},60000);
  message(r.ok?"Firmware VALID; HOLD mantenuto.":"Conferma non verificata.");
}));
$("ota-cancel").addEventListener("click",()=>void exclusive(async()=>{
  if(!otaToken||!otaStatus?.can_cancel)return;
  const r=await request("/api/admin/firmware/cancel","POST",undefined,undefined,{"X-OTA-Token":otaToken});
  if(r.ok){otaToken="";$("ota-file").value="";}
  message(r.ok?"Manutenzione annullata; HOLD mantenuto.":"Annullamento non confermato.");
}));
$("ota-ack").addEventListener("click",()=>void exclusive(async()=>{
  if(!otaStatus?.can_ack||!confirm("Riconciliare il record dell'aggiornamento? USB rimane disabilitata."))return;
  const r=await request("/api/admin/firmware/acknowledge","POST",undefined,undefined,{"X-OTA-Confirm":"ack"},60000);
  message(r.ok?"Record riconciliato; HOLD mantenuto.":"Riconciliazione non confermata.");
}));
$("refresh").addEventListener("click",()=>void refresh());
setInterval(()=>void refresh(),2000);
)JS";
}
