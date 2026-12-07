// Isolated reference implementation; no filesystem or storage side effects.
// Caller must supply the exact original bytes observed during consultation.
// The real firmware must separately validate its input revision and commit safely.
import { decodeCsv, parseTl2310 } from "./tl2310.mjs";

function asBytes(value){
  if(!(value instanceof Uint8Array))throw Error("Expected UTF-8 bytes");
  return value;
}
function equalBytes(a,b){
  return a.length===b.length&&a.every((v,i)=>v===b[i]);
}
function wellFormed(s){
  for(let i=0;i<s.length;i++){
    const c=s.charCodeAt(i);
    if(c>=0xd800&&c<=0xdbff){
      const next=s.charCodeAt(++i);if(!(next>=0xdc00&&next<=0xdfff))return false;
    }else if(c>=0xdc00&&c<=0xdfff)return false;
  }
  return true;
}
function encodeComment(value,wasQuoted){
  if(typeof value!=="string"||!wellFormed(value)||/[\u0000\ufffd]/.test(value))throw Error("Invalid new comment");
  return wasQuoted||/[",\r\n]/.test(value)?'"'+value.replaceAll('"','""')+'"':value;
}
export function correctRawIds({fileKey,originalBytes,currentBytes,corrections}){
  const before=asBytes(originalBytes),current=asBytes(currentBytes);
  if(!equalBytes(before,current))throw Error("Stale original bytes");
  if(!Array.isArray(corrections))throw Error("Explicit correction list required");
  // ignoreBOM=true retains the BOM as a character; encoding then restores it.
  const source=new TextDecoder("utf-8",{fatal:true,ignoreBOM:true}).decode(current);
  const parsed=parseTl2310(source,fileKey),rows=decodeCsv(source,{trackSpans:true});
  const encoder=new TextEncoder();
  if(!equalBytes(encoder.encode(source),current))throw Error("Non-roundtrippable source encoding");
  const byIndex=new Map(),patches=[];
  const allowed=["recordKey","fileKey","recordIndex","expectedComment","newComment"];
  for(const item of corrections){
    if(!item||Object.keys(item).length!==allowed.length||allowed.some(k=>!Object.hasOwn(item,k)))throw Error("Invalid correction fields");
    const {recordIndex,recordKey,expectedComment,newComment}=item;
    if(item.fileKey!==fileKey||!Number.isSafeInteger(recordIndex)||recordIndex<1||recordIndex>parsed.records.length)throw Error("Invalid correction source");
    if(byIndex.has(recordIndex))throw Error("Duplicate correction");
    const record=parsed.records[recordIndex-1];
    if(record.key!==recordKey||record.logType!=="Reading Log"||record.commentRaw!==expectedComment)throw Error("Stale or unsupported record");
    const [start,end]=rows[recordIndex+4].spans[22];
    const replacement=encodeComment(newComment,source[start]==='"');
    byIndex.set(recordIndex,newComment);
    if(newComment!==expectedComment)patches.push({start,end,replacement});
  }
  // Patch only exact original Commento field spans, leaving delimiters and
  // all other source characters, quoting and line endings untouched.
  patches.sort((a,b)=>a.start-b.start);
  const chunks=[];let cursor=0;
  for(const p of patches){chunks.push(source.slice(cursor,p.start),p.replacement);cursor=p.end;}
  chunks.push(source.slice(cursor));
  const output=chunks.join("");
  const verified=decodeCsv(output);
  if(verified.length!==rows.length)throw Error("Record count changed");
  for(let i=0;i<rows.length;i++){
    if(verified[i].fields.length!==rows[i].fields.length)throw Error("Record width changed");
    for(let j=0;j<rows[i].fields.length;j++){
      const expected=i>=5&&j===22&&byIndex.has(i-4)?byIndex.get(i-4):rows[i].fields[j];
      if(verified[i].fields[j]!==expected)throw Error("Unauthorized field change");
    }
  }
  return encoder.encode(output);
}
