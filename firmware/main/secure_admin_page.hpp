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
</section><p id="message" role="status" aria-live="polite"></p></main></body></html>)HTML";

inline constexpr char secure_admin_js[]=R"JS(
"use strict";
const $=id=>document.getElementById(id);
let csrf="",pending=false,refreshing=false,status=null;
const labels={IDLE:"In attesa",CONNECTING:"Connessione in corso",AWAITING_STA_CONFIRM:"Attesa conferma STA",PERSISTED:"Salvato e verificato",PREVIOUS_RESTORED:"Configurazione precedente ripristinata",RESTORE_FAILED:"Ripristino non riuscito",SAVE_UNCERTAIN:"Salvataggio da verificare",LOADED:"Profilo caricato",LOAD_FAILED:"Lettura profilo non riuscita",LOAD_CONFIG_FAILED:"Applicazione profilo non riuscita",RETRY:"Riconnessione"};
function message(s){$("message").textContent=s;}
function reset(){csrf="";status=null;$("credential").value="";$("password").value="";$("network").hidden=true;$("login").hidden=false;}
async function request(path,method="GET",body,contentType){
  const headers={};if(contentType)headers["Content-Type"]=contentType;
  if(method==="POST"&&csrf)headers["X-CSRF-Token"]=csrf;
  return fetch(path,{method,headers,body,credentials:"same-origin",cache:"no-store",redirect:"error",mode:"same-origin",signal:AbortSignal.timeout(8000)});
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
  }catch(e){status=null;$("confirm").disabled=true;$("cancel").disabled=true;$("trial").disabled=true;message("Stato non verificabile. Ricollegarsi e aggiornare.");}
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
$("refresh").addEventListener("click",()=>void refresh());
setInterval(()=>void refresh(),2000);
)JS";
}
