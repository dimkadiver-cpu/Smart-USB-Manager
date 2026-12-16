// Isolated serializer for a single confirmed set of report rows, not a file append API.
import { finalRows } from "./report.mjs";

export const CUMULATIVE_HEADER=Object.freeze(["Data misura","Ora","ID campione","NTU","Operatore","Data report","Sede","Cespite"]); // legacy
export const CUMULATIVE_HEADER_V2=Object.freeze(["Data misura","Ora","ID campione","NTU","Operatore","Data report","Note","Cespite"]);

function reportDateText(value){
  const m=typeof value==="string"&&/^(\d{4})-(\d{2})-(\d{2})$/.exec(value);
  if(!m)throw Error("Invalid report date");
  const y=Number(m[1]),mo=Number(m[2]),d=Number(m[3]);
  const leap=y%4===0&&(y%100!==0||y%400===0);
  if(!y||mo<1||mo>12||d<1||d>[31,leap?29:28,31,30,31,30,31,31,30,31,30,31][mo-1])throw Error("Invalid report date");
  return m[3]+"/"+m[2]+"/"+m[1];
}
function text(value,name,required=false){
  if(typeof value!=="string"||value.includes("\0")||(required&&!value.trim()))throw Error("Invalid "+name);
  return value.trim();
}
function encode(value){
  if(typeof value!=="string"||value.includes("\0"))throw Error("Invalid CSV field");
  return /[;"\r\n]/.test(value)?'"'+value.replaceAll('"','""')+'"':value;
}
export function serializeCumulative(report,metadata,{schema="legacy"}={}){
  if(!["legacy","v2"].includes(schema))throw Error("Invalid cumulative schema");
  const rows=finalRows(report);
  const operator=text(metadata?.operator,"report operator",true);
  const day=reportDateText(metadata?.reportDate);
  const site=schema==="legacy"?text(metadata?.site,"site"):"";
  const notes=new Map(report.rows.map(r=>[r.selected.recordKey,r.note??""]));
  const asset=text(metadata?.asset,"asset");
  return [schema==="v2"?CUMULATIVE_HEADER_V2:CUMULATIVE_HEADER,...rows.map(row=>[
    row.timestamp?reportDateText(row.timestamp.date):"",
    row.timestamp?.time??"",row.id,row.ntu,operator,day,schema==="v2"?text(notes.get(row.recordKey)??"","note"):site,asset
  ])].map(row=>row.map(encode).join(";")).join("\r\n")+"\r\n";
}
