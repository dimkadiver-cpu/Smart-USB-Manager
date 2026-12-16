// Read-only historical archive. No analytical processing or persistence.
import { decodeCsv, parseTl2310 } from "./tl2310.mjs";
import { CUMULATIVE_HEADER, CUMULATIVE_HEADER_V2 } from "./cumulative.mjs";

export const ARCHIVE_MAX_BYTES=8*1024*1024;
export function archiveEntry(path){
  if(typeof path!=="string")throw Error("Invalid archive path");
  const m=/^(?:Backup\/)?(\d{4})\/(0[1-9]|1[0-2])\/(?:(Originali)\/)?([^/\\\x00-\x1f]+\.csv)$/i.exec(path);
  if(!m||m[1]==="0000")throw Error("Unsupported archive path: "+path);
  const month=m[1]+"-"+m[2],kind=m[3]?"raw":"cumulative";
  if(kind==="cumulative"&&m[4]!==month+".csv")throw Error("Unexpected monthly filename: "+path);
  return {path,month,kind,name:m[4]};
}
export function archiveDecode(bytes){
  if(!(bytes instanceof Uint8Array)||bytes.byteLength>ARCHIVE_MAX_BYTES)throw Error("Archive file exceeds limit or invalid bytes");
  return new TextDecoder("utf-8",{fatal:true}).decode(bytes);
}
function cumulativeArchiveData(text){
  const rows=decodeCsv(text,{delimiter:";"});
  const same=(fields,header)=>fields.length===header.length&&header.every((v,i)=>fields[i]===v);
  const header=rows.length&&[CUMULATIVE_HEADER,CUMULATIVE_HEADER_V2].find(h=>same(rows[0].fields,h));
  if(!header)throw Error("Unsupported cumulative header");
  const records=rows.slice(1).map(({fields,line},index)=>{
    if(fields.length!==header.length)throw Error("Invalid cumulative record at line "+line);
    if([CUMULATIVE_HEADER,CUMULATIVE_HEADER_V2].some(h=>same(fields,h)))throw Error("Repeated cumulative header at line "+line);
    return {recordIndex:index+1,line,fields};
  });
  return {header:[...header],records};
}
export function parseCumulativeArchive(text){return cumulativeArchiveData(text).records;}
export function previewArchive(entry,bytes,{offset=0,limit=100}={}){
  const source=archiveEntry(entry.path);
  if(!Number.isSafeInteger(offset)||offset<0||!Number.isSafeInteger(limit)||limit<1||limit>200)throw Error("Invalid preview page");
  const text=archiveDecode(bytes);
  if(source.kind==="raw"){
    const raw=parseTl2310(text,source.path);
    return {header:raw.header,metadata:raw.metadata,total:raw.records.length,rows:raw.records.slice(offset,offset+limit).map(r=>r.fields)};
  }
  const {header,records}=cumulativeArchiveData(text);
  return {header,metadata:null,total:records.length,rows:records.slice(offset,offset+limit).map(r=>r.fields)};
}
export async function searchArchive(entries,read,{id,month="all",limit=500,signal}={}){
  if(typeof id!=="string"||!id.trim())throw Error("Enter complete sample ID");
  if(month!=="all"&&!/^\d{4}-(0[1-9]|1[0-2])$/.test(month))throw Error("Invalid archive month");
  if(!Number.isSafeInteger(limit)||limit<1||limit>5000)throw Error("Invalid search limit");
  const target=id.trim().toLowerCase(),results=[],errors=[];
  const selected=entries.map(e=>archiveEntry(e.path)).filter(e=>e.kind==="cumulative"&&(month==="all"||e.month===month)).sort((a,b)=>a.path<b.path?-1:a.path>b.path?1:0);
  if(new Set(selected.map(e=>e.month)).size!==selected.length)throw Error("Multiple cumulative files for one month");
  let scanned=0,total=0,cancelled=false;
  for(const entry of selected){
    if(signal?.aborted){cancelled=true;break;}
    try{
      const data=await read(entry,signal);
      if(signal?.aborted){cancelled=true;break;}
      const rows=parseCumulativeArchive(archiveDecode(data));
      for(const row of rows){
        if(row.fields[2].trim().toLowerCase()!==target)continue;
        total++;
        if(results.length<limit)results.push({month:entry.month,path:entry.path,recordIndex:row.recordIndex,line:row.line,fields:row.fields});
      }
      scanned++;
    }catch(e){if(signal?.aborted){cancelled=true;break;}errors.push({path:entry.path,message:String(e.message||e)});}
  }
  return {results,total,scanned,requested:selected.length,errors,cancelled,truncated:total>results.length,complete:!cancelled&&!errors.length};
}
