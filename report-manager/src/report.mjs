// Pure browser-compatible ES module. No firmware, DOM, network or persistence.
function decimal(value){
  if(typeof value!=="string"&&typeof value!=="number")return null;
  const s=String(value).trim(); const m=/^([+-]?)(\d+)(?:\.(\d+))?$/.exec(s);
  if(!m||m[2].length+(m[3]?.length||0)>30)return null;
  return {n:BigInt((m[1]==="-"?"-":"")+m[2]+(m[3]||"")),scale:m[3]?.length||0};
}

function align(a,b){
  const scale=Math.max(a.scale,b.scale);
  return [a.n*10n**BigInt(scale-a.scale),b.n*10n**BigInt(scale-b.scale),scale];
}

function compare(a,b){const [x,y]=align(a,b);return x<y?-1:x>y?1:0;}

function distance(a,b){const [x,y,scale]=align(a,b);return {n:x>=y?x-y:y-x,scale};}

function formatDecimal(a,places){
  let n=a.n<0n?-a.n:a.n;
  if(a.scale>places){const div=10n**BigInt(a.scale-places);n=(n+div/2n)/div;}
  else n*=10n**BigInt(places-a.scale);
  const digits=n.toString().padStart(places+1,"0");
  return (a.n<0n&&n!==0n?"-":"")+(places?digits.slice(0,-places)+"."+digits.slice(-places):digits);
}

// C3 permits absent analytical criteria; do not manufacture a metrological limit.
function optionalConfig(input){
  const missing=v=>v==null||(typeof v==="string"&&!v.trim());
  const warnings=[];
  const number=(v,label)=>{
    if(missing(v))return null;
    const d=decimal(v);if(!d||d.n<0n)throw Error("Valore non valido: "+label);
    return d;
  };
  const id=v=>{if(missing(v))return null;if(typeof v!=="string")throw Error("ID QC non valido");return v.trim();};
  const decimals=missing(input.decimals)?null:input.decimals;
  if(decimals!==null&&(!Number.isInteger(decimals)||decimals<0||decimals>10))throw Error("Decimali: inserire un intero da 0 a 10");
  const order=missing(input.order)?"original":input.order;
  if(!["original","id"].includes(order))throw Error("Ordinamento non valido");
  const a=input.qc10||{},b=input.qc02||{};
  const qc10={id:id(a.id),target:number(a.target,"target QC10"),min:number(a.min,"min QC10"),max:number(a.max,"max QC10")};
  const qc02={id:id(b.id),min:number(b.min,"min QC02"),max:number(b.max,"max QC02")};
  for(const [label,q] of [["QC10",qc10],["QC02",qc02]]){
    if(q.min&&q.max&&compare(q.min,q.max)>0)throw Error(label+": minimo maggiore del massimo");
    if(q.target&&((q.min&&compare(q.min,q.target)>0)||(q.max&&compare(q.target,q.max)>0)))throw Error(label+": target fuori dai limiti configurati");
    if(!q.id)warnings.push(label+": ID non configurato, nessuna classificazione QC");
  }
  if(qc10.id&&qc10.id===qc02.id)throw Error("Gli ID QC10 e QC02 devono essere distinti");
  const loq=input.loq?.enabled===true?number(input.loq.value,"LOQ"):null;
  const high=input.high?.enabled===true?number(input.high.value,"soglia alta"):null;
  if(input.loq?.enabled===true&&!loq)warnings.push("LOQ non configurata: nessuna sostituzione del risultato");
  if(input.high?.enabled===true&&!high)warnings.push("Soglia alta non configurata: nessuna evidenziazione");
  if(decimals===null)warnings.push("Decimali non configurati: precisione originale");
  return {decimals,order,qc10,qc02,loq,high,warnings};
}
function formatReportNumber(value,decimals){return formatDecimal(value,decimals===null?value.scale:decimals);}
function config(input){
  if(input?.allowMissing===true)return optionalConfig(input);
  if(!input||!Number.isInteger(input.decimals)||input.decimals<0||input.decimals>10||!["original","id"].includes(input.order))throw new Error("Explicit decimals (0–10) and order required");
  function number(v,label){const d=decimal(v);if(!d||d.n<0n)throw new Error(`Invalid ${label}`);return d;}
  function id(v){if(typeof v!=="string"||!v.trim())throw new Error("Explicit QC identifiers required");return v.trim();}
  const q10=input.qc10||{},q02=input.qc02||{};
  const qc10={id:id(q10.id),target:number(q10.target,"QC10 target"),min:number(q10.min,"QC10 min"),max:number(q10.max,"QC10 max")};
  const qc02={id:id(q02.id),min:q02.min==null?null:number(q02.min,"QC02 min"),max:number(q02.max,"QC02 max")};
  if(qc10.id===qc02.id||compare(qc10.min,qc10.target)>0||compare(qc10.target,qc10.max)>0||(qc02.min&&compare(qc02.min,qc02.max)>0))throw new Error("Invalid QC configuration");
  if(typeof input.loq?.enabled!=="boolean"||typeof input.high?.enabled!=="boolean")throw new Error("Explicit LOQ/high enable flags required");
  return {decimals:input.decimals,order:input.order,qc10,qc02,loq:input.loq.enabled?number(input.loq.value,"LOQ"):null,high:input.high.enabled?number(input.high.value,"high threshold"):null};
}

function naturalId(a,b){
  const aa=a.match(/\d+|\D+/g)||[],bb=b.match(/\d+|\D+/g)||[];
  for(let i=0;i<Math.min(aa.length,bb.length);i++){
    if(/^\d+$/.test(aa[i])&&/^\d+$/.test(bb[i])){
      const x=BigInt(aa[i]),y=BigInt(bb[i]);if(x!==y)return x<y?-1:1;
    }else if(aa[i]!==bb[i])return aa[i]<bb[i]?-1:1;
  }
  if(aa.length!==bb.length)return aa.length-bb.length;
  return a<b?-1:a>b?1:0;
}

export function buildReport(files,input,options={}){
  const cfg=config(input);
  const sorted=[...files].sort((a,b)=>a.fileKey<b.fileKey?-1:a.fileKey>b.fileKey?1:0);
  if(new Set(sorted.map(f=>f.fileKey)).size!==sorted.length)throw new Error("Duplicate file key");
  const groups=new Map(),otherRecords=[],issues=[],corrections=[],allRecords=sorted.flatMap(f=>f.records),readingKeys=new Set(allRecords.filter(r=>r.logType==="Reading Log").map(r=>r.key));
  if(new Set(allRecords.map(r=>r.key)).size!==allRecords.length)throw new Error("Duplicate record key");
  const edits=new Map();
  for(const edit of options.edits||[]){
    if(!readingKeys.has(edit.recordKey)||edits.has(edit.recordKey)||Object.keys(edit).some(k=>!["recordKey","id","ntu"].includes(k)))throw new Error("Invalid or stale record edit");
    if(Object.hasOwn(edit,"id")&&typeof edit.id!=="string")throw new Error("ID must be a string");
    if(Object.hasOwn(edit,"ntu")&&edit.ntu!==null&&typeof edit.ntu!=="string")throw new Error("Manual NTU must be decimal text or null");
    edits.set(edit.recordKey,edit);
  }
  // Copies belong to the elaborated dataset only. The real source stays
  // immutable and retains its date/operator; synthetic keys cannot enter corrections.
  const sourceByKey=new Map(allRecords.filter(r=>readingKeys.has(r.key)).map(r=>[r.key,r]));
  const copies=new Map();
  for(const copy of options.copies||[]){
    if(typeof copy.key!=="string"||!copy.key.startsWith("copy:")||readingKeys.has(copy.key)||copies.has(copy.key)||
       !sourceByKey.has(copy.sourceKey)||typeof copy.id!=="string"||typeof copy.ntu!=="string")throw Error("Invalid or stale report copy");
    copies.set(copy.key,copy);
  }
  const sources=[...allRecords,...[...copies.values()].map(copy=>({...sourceByKey.get(copy.sourceKey),key:copy.key,sampleId:copy.id.trim(),resultRaw:copy.ntu}))];
  const deleted=new Set(options.deleted||[]);
  for(const key of deleted)if(!readingKeys.has(key)&&!copies.has(key))throw Error("Stale deleted record");
  for(const source of sources){
    if(source.logType!=="Reading Log"){otherRecords.push(source);continue;}
    const edit=edits.get(source.key)||{},id=Object.hasOwn(edit,"id")?edit.id.trim():source.sampleId;
    if(!copies.has(source.key)&&Object.hasOwn(edit,"id")&&edit.id!==source.commentRaw)corrections.push({recordKey:source.key,fileKey:source.fileKey,recordIndex:source.recordIndex,expectedComment:source.commentRaw,newComment:edit.id});
    const kind=cfg.qc10.id&&id===cfg.qc10.id?"qc10":cfg.qc02.id&&id===cfg.qc02.id?"qc02":"sample";
    const raw=Object.hasOwn(edit,"ntu")?(edit.ntu??""):source.resultRaw;
    const value=decimal(raw),reasons=[];
    if(!id)reasons.push("MISSING_ID");
    if(!value)reasons.push("INVALID_RESULT");
    if(source.unit!=="NTU")reasons.push("INVALID_UNIT");
    if(source.errorRaw.trim())reasons.push("HACH_ERROR");
    const valid=reasons.length===0;
    const flags=[];let display="";
    if(value&&source.unit==="NTU"&&!source.errorRaw.trim()){
      if(kind==="sample"&&cfg.loq&&compare(value,cfg.loq)<0){display="<"+formatReportNumber(cfg.loq,cfg.decimals);flags.push("BELOW_LOQ");}
      else display=formatReportNumber(value,cfg.decimals);
      if(kind==="sample"&&cfg.high&&compare(value,cfg.high)>0)flags.push("HIGH");
      if(kind!=="sample"){const q=cfg[kind];if((q.min&&compare(value,q.min)<0)||(q.max&&compare(value,q.max)>0))flags.push("QC_OUT_OF_RANGE");}
    }
    if(!source.timestamp)flags.push("TIMESTAMP_UNVERIFIED");
    const candidate={recordKey:source.key,source,id,kind,resultText:raw,display,valid,reasons,flags,manualNtu:copies.has(source.key)||Object.hasOwn(edit,"ntu")};
    const key=JSON.stringify(copies.has(source.key)?["copy",source.key]:id?["id",id]:["missing",source.key]);
    if(!groups.has(key))groups.set(key,{key,id,kind,candidates:[],originalIndex:groups.size,...(copies.has(source.key)?{copy:copies.get(source.key)}:{})});
    groups.get(key).candidates.push(candidate);
  }
  if(otherRecords.length)issues.push({code:"UNSUPPORTED_LOG_TYPE",count:otherRecords.length});
  const choices=new Map(Object.entries(options.choices||{})),excluded=new Set(options.excluded||[]);
  for(const key of [...choices.keys(),...excluded])if(!groups.has(key))throw new Error("Stale group selection");
  const rows=[...groups.values()].flatMap(g=>{
    // Preserve original duplicate-scope checks even when rows are removed.
    const all=g.candidates,filesSeen=new Set(all.map(c=>c.source.fileKey)),dates=new Set(all.map(c=>c.source.timestamp?.date??null));
    if(all.length>1&&(filesSeen.size>1||dates.size>1||dates.has(null)))issues.push({code:"DUPLICATE_SCOPE_UNCONFIRMED",groupKey:g.key});
    const candidates=all.filter(c=>!deleted.has(c.recordKey)),valid=candidates.filter(c=>c.valid);
    if(!candidates.length)return [];
    let selected=valid[0]||candidates[0];
    if(g.kind==="qc10"&&cfg.qc10.target&&valid.length){
      for(const c of valid.slice(1))if(compare(distance(decimal(c.resultText),cfg.qc10.target),distance(decimal(selected.resultText),cfg.qc10.target))<0)selected=c;
    }
    if(choices.has(g.key)){
      const choice=valid.find(c=>c.recordKey===choices.get(g.key));if(!choice)throw new Error("Invalid or stale candidate choice");selected=choice;
    }
    return [{...g,candidates,selected,valid:selected.valid,included:selected.valid&&!excluded.has(g.key),display:selected.display}];
  });
  if(cfg.order==="id")rows.sort((a,b)=>a.valid!==b.valid?(a.valid?-1:1):!a.valid?a.originalIndex-b.originalIndex:naturalId(a.id,b.id)||a.originalIndex-b.originalIndex);
  return {rows,otherRecords,issues,corrections,warnings:cfg.warnings||[],counts:{raw:allRecords.length,readings:readingKeys.size,other:otherRecords.length,samples:rows.filter(r=>r.kind==="sample"&&r.valid).length,qc:rows.filter(r=>r.kind!=="sample"&&r.valid).length,anomalies:rows.filter(r=>!r.valid).length,included:rows.filter(r=>r.included).length}};
}

export function finalRows(report){
  if(report.issues.length)throw new Error("Unresolved import/scope issues; final output blocked");
  return report.rows.filter(r=>r.included&&r.valid).map(r=>({id:r.id,ntu:r.display,kind:r.kind,recordKey:r.selected.recordKey,timestamp:r.selected.source.timestamp,manualNtu:r.selected.manualNtu,hachSampleId:r.selected.source.hachSampleId,hachOperatorId:r.selected.source.hachOperatorId}));
}

export function copyIncluded(report,mode){
  if(!["results","table"].includes(mode))throw new Error("Unsupported copy mode");
  return finalRows(report).map(r=>{
    if(mode==="table"&&/[\t\r\n]/.test(r.id))throw new Error("ID contains TSV control characters");
    return mode==="table"?r.id+"\t"+r.ntu:r.ntu;
  }).join("\n");
}
