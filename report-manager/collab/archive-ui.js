// Archive test adapter: reads user-selected File objects on demand, never writes.
const archiveState={entries:[],files:new Map(),epoch:0,previewEpoch:0,controller:null,preview:null,matches:[],matchIndex:-1};
const archiveStatus=s=>$("#archive-status").textContent=s;
function archiveTab(active){
  $("#measurements-view").hidden=active;$("#archive-view").hidden=!active;
  for(const [id,on] of [["tab-measurements",!active],["tab-archive",active]]){$("#"+id).classList.toggle("active",on);$("#"+id).setAttribute("aria-selected",String(on));}
  if(!active)cancelArchiveSearch();
}
$("#tab-measurements").addEventListener("click",()=>archiveTab(false));
$("#tab-archive").addEventListener("click",()=>archiveTab(true));
function closeArchivePreview(){archiveState.previewEpoch++;archiveState.preview=null;$("#archive-preview").hidden=true;$("#archive-preview-body").replaceChildren();}
function cancelArchiveSearch(){archiveState.controller?.abort();}
function clearArchiveSearch(){cancelArchiveSearch();archiveState.controller=null;archiveState.matches=[];archiveState.matchIndex=-1;$("#archive-results-wrap").hidden=true;$("#archive-match-nav").hidden=true;$("#archive-results").replaceChildren();$("#archive-search-status").textContent="";$("#archive-cancel").disabled=true;}
function drawArchiveFiles(){
  const scope=$("#archive-month").value;
  $("#archive-files").innerHTML=archiveState.entries.filter(e=>scope==="all"||e.month===scope).map(e=>'<tr><td>'+esc(e.month)+'</td><td>'+esc(e.name)+'</td><td>'+(e.kind==="raw"?"Originale":"Cumulativo")+'</td><td><button class="btn quiet" data-archive-open="'+esc(e.path)+'">Apri</button> <button class="btn quiet" data-archive-download="'+esc(e.path)+'">Scarica</button></td></tr>').join("");
}
function selectArchiveFiles(files){
  // Ignore unrelated files; explicitly report malformed CSV paths.
  const entries=[],map=new Map(),ignored=[];
  for(const file of files){
    if(!/\.csv$/i.test(file.name))continue;
    const path=file.webkitRelativePath||"";
    try{
      const entry=archiveEntry(path);
      if(map.has(path))throw Error("Duplicate path");
      map.set(path,file);entries.push(entry);
    }catch(e){ignored.push(path||file.name);}
  }
  archiveState.epoch++;clearArchiveSearch();closeArchivePreview();
  archiveState.entries=entries.sort((a,b)=>a.path<b.path?-1:a.path>b.path?1:0);archiveState.files=map;
  const months=[...new Set(entries.map(e=>e.month))].sort().reverse();
  $("#archive-month").innerHTML='<option value="all">Tutti i mesi</option>'+months.map(m=>'<option>'+esc(m)+'</option>').join("");
  archiveStatus(entries.length+" CSV · "+months.length+" mesi"+(ignored.length?" · CSV ignorati (percorso non conforme): "+ignored.join(", "):""));
  drawArchiveFiles();
}
$("#archive-folder").addEventListener("change",e=>{selectArchiveFiles([...e.target.files]);e.target.value="";});
$("#archive-clear").addEventListener("click",()=>{selectArchiveFiles([]);$("#archive-id").value="";});
$("#archive-month").addEventListener("change",()=>{clearArchiveSearch();closeArchivePreview();drawArchiveFiles();});
async function readArchiveFile(entry){
  const file=archiveState.files.get(entry.path);
  if(!file)throw Error("File non disponibile");
  if(file.size>ARCHIVE_MAX_BYTES)throw Error("File oltre 8 MiB");
  return new Uint8Array(await file.arrayBuffer());
}
async function openArchivePreview(path,offset=0,match=null){
  const token=++archiveState.previewEpoch,epoch=archiveState.epoch;
  archiveState.preview=null;$("#archive-preview").hidden=false;$("#archive-preview-title").textContent=path;$("#archive-preview-body").replaceChildren();$("#archive-preview-meta").textContent="Lettura…";$("#archive-prev").disabled=true;$("#archive-next").disabled=true;$("#archive-page-info").textContent="";
  try{
    const entry=archiveEntry(path),view=previewArchive(entry,await readArchiveFile(entry),{offset,limit:100});
    if(token!==archiveState.previewEpoch||epoch!==archiveState.epoch)return;
    if(match){const row=view.rows[match.recordIndex-1-offset];if(!row||row.length!==match.fields.length||row.some((v,i)=>v!==match.fields[i]))throw Error("Record non più corrispondente; ripetere la ricerca.");}
    archiveState.preview={path,offset,total:view.total};
    $("#archive-preview-meta").textContent=view.metadata?Object.entries(view.metadata).map(([k,v])=>k+": "+v).join(" · "):"Anteprima · Sola lettura";
    $("#archive-preview-body").innerHTML='<table><thead><tr>'+view.header.map(v=>'<th>'+esc(v)+'</th>').join("")+'</tr></thead><tbody>'+view.rows.map((row,i)=>'<tr'+(match&&offset+i+1===match.recordIndex?' class="archive-match" aria-current="true"':'')+'>'+row.map(v=>'<td>'+esc(v)+'</td>').join("")+'</tr>').join("")+'</tbody></table>';
    $("#archive-page-info").textContent=(view.total?offset+1:0)+"–"+Math.min(offset+100,view.total)+" di "+view.total;
    $("#archive-prev").disabled=offset===0;$("#archive-next").disabled=offset+100>=view.total;
    if(match)$("#archive-preview-body .archive-match")?.scrollIntoView({block:"nearest",inline:"nearest"});
  }catch(e){if(token===archiveState.previewEpoch&&epoch===archiveState.epoch)$("#archive-preview-meta").textContent="Errore: "+e.message;}
}
$("#archive-close").addEventListener("click",closeArchivePreview);
$("#archive-prev").addEventListener("click",()=>{const p=archiveState.preview;if(p)void openArchivePreview(p.path,Math.max(0,p.offset-100));});
$("#archive-next").addEventListener("click",()=>{const p=archiveState.preview;if(p)void openArchivePreview(p.path,p.offset+100);});
function downloadArchive(path){
  const f=archiveState.files.get(path);if(!f)return;
  const url=URL.createObjectURL(f),a=document.createElement("a");a.href=url;a.download=f.name;a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);
}
for(const id of ["archive-files","archive-results"])$("#"+id).addEventListener("click",e=>{
  const b=e.target.closest("[data-archive-open],[data-archive-download]");if(!b)return;
  if(b.dataset.matchIndex!==undefined)void openArchiveMatch(Number(b.dataset.matchIndex));else if(b.dataset.archiveOpen)void openArchivePreview(b.dataset.archiveOpen);else downloadArchive(b.dataset.archiveDownload);
});
let archiveRevealPath=()=>{};
async function openArchiveMatch(index){
  const match=archiveState.matches[index];if(!match)return;
  archiveState.matchIndex=index;
  $("#archive-match-position").textContent=(index+1)+" / "+archiveState.matches.length+" occorrenze disponibili · "+match.month;
  $("#archive-match-prev").disabled=index===0;$("#archive-match-next").disabled=index===archiveState.matches.length-1;
  archiveRevealPath(match.path);
  await openArchivePreview(match.path,Math.floor((match.recordIndex-1)/100)*100,match);
}
$("#archive-match-prev").addEventListener("click",()=>void openArchiveMatch(archiveState.matchIndex-1));
$("#archive-match-next").addEventListener("click",()=>void openArchiveMatch(archiveState.matchIndex+1));
async function runArchiveSearch(){
  clearArchiveSearch();closeArchivePreview();const controller=new AbortController();archiveState.controller=controller;
  $("#archive-cancel").disabled=false;$("#archive-search-status").textContent="Ricerca in corso…";
  try{
    const result=await searchArchive(archiveState.entries,readArchiveFile,{id:$("#archive-id").value,month:$("#archive-month").value,signal:controller.signal});
    if(archiveState.controller!==controller)return;
    $("#archive-results").innerHTML=result.results.map((r,i)=>'<tr>'+r.fields.slice(0,5).map(v=>'<td>'+esc(v)+'</td>').join("")+'<td>'+esc(r.month)+'</td><td><button class="btn quiet" data-archive-open="'+esc(r.path)+'" data-match-index="'+i+'">Apri CSV</button></td></tr>').join("");
    $("#archive-search-status").textContent=(result.complete?"Ricerca completata":"Ricerca incompleta")+": "+result.total+" occorrenze nei "+result.scanned+"/"+result.requested+" cumulativi letti"+(result.truncated?" · prime "+result.results.length+" mostrate":"")+(result.cancelled?" · annullata":"")+(result.errors.length?" · errori: "+result.errors.map(e=>e.path+": "+e.message).join("; "):"")+". Solo file locali selezionati.";
    archiveState.matches=result.results;$("#archive-results-wrap").hidden=!result.results.length;$("#archive-match-nav").hidden=!result.results.length;
    if(result.results.length)await openArchiveMatch(0);else closeArchivePreview();
  }catch(e){if(archiveState.controller===controller)$("#archive-search-status").textContent="Ricerca non eseguita: "+e.message;}
  finally{if(archiveState.controller===controller){archiveState.controller=null;$("#archive-cancel").disabled=true;}}
}
$("#archive-search").addEventListener("submit",e=>{e.preventDefault();void runArchiveSearch();});
$("#archive-cancel").addEventListener("click",cancelArchiveSearch);
