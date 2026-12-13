// Preview-only controls, kept outside operator UI.
document.title="Smart USB Manager — mockup allineato al firmware";
const previewStrip=document.createElement("aside");
previewStrip.setAttribute("aria-label","Controlli anteprima");
previewStrip.style.cssText="position:sticky;bottom:0;z-index:90;display:flex;flex-wrap:wrap;gap:8px;align-items:center;padding:8px 16px;background:#fff3d4;color:#392a0b;border-top:1px solid #d5bb78;font:13px system-ui";
previewStrip.innerHTML='<strong>MOCKUP OFFLINE · dati sintetici</strong><span>Credenziale demo: demo1234. Nessuna comunicazione con il dongle.</span><button type="button" class="btn secondary" id="preview-demo-config">Prepara dati dimostrativi</button><button type="button" class="btn secondary" id="preview-reset">Ripristina anteprima</button>';
document.body.append(previewStrip);
document.getElementById("preview-demo-config").addEventListener("click",()=>{
  document.getElementById("field-admin-key").value="demo1234";
  document.getElementById("test-settings").click();
  document.getElementById("report-operator").value="Operatore demo";
  document.getElementById("print-site").value="Sede demo";
  document.getElementById("print-asset").value="TURB-01";
});
document.getElementById("preview-reset").addEventListener("click",()=>location.reload());
for(const a of document.querySelectorAll('a[href="/diagnostics"]')){
  a.addEventListener("click",e=>{e.preventDefault();void operationAsk("Diagnostica simulata: nessun dispositivo collegato.",{title:"Diagnostica",accept:"Chiudi",notice:true});});
}
