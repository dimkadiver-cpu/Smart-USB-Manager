// Browser-compatible ES module; exact observed Hach TL2310 schema.
export const HEADER = Object.freeze([
  "Data:",
  "Log:",
  "Risultato",
  "Unità",
  "Evaluation:",
  "Media",
  "Ratio",
  "Bubble Reject",
  "Modalità lettura",
  "Errore",
  "ID operatore:",
  "ID campione:",
  "Numero campione",
  "Data prelievo:",
  "Operatori prelievo:",
  "Adattatore",
  "Secondary Standard 1:",
  "Secondary Standard 2:",
  "Secondary Standard 3:",
  "Secondary Standard 4:",
  "Secondary Standard 5:",
  "Unità",
  "Commento:",
  "Curvacal",
  "Tempocal",
  "Statocal",
  "Standard 1:",
  "Standard 2:",
  "Standard 3:",
  "Standard 4:",
  "Standard 5:",
  "Standard 6:",
  "Unità",
  ""
]);

export function decodeCsv(text, {trackSpans=false,delimiter=","}={}) {
  if(delimiter!==","&&delimiter!==";")throw Error("Unsupported delimiter");
  if(typeof text!=="string") throw new TypeError("CSV text required");
  const offset=text.charCodeAt(0)===0xfeff?1:0;
  if(offset) text=text.slice(1);
  if(text.includes("\u0000")||text.includes("\ufffd")) throw new Error("Unsupported CSV encoding");
  const rows=[]; let fields=[],field="",quoted=false,closed=false,started=false,line=1,start=1;
  let spans=[],fieldStart=0;
  function pushField(end){fields.push(field);if(trackSpans)spans.push([fieldStart+offset,end+offset]);field="";closed=false;started=false;fieldStart=end+1;}
  function pushRow(end){pushField(end);rows.push(trackSpans?{line:start,fields,spans}:{line:start,fields});fields=[];spans=[];}
  for(let i=0;i<text.length;i++){
    const c=text[i];
    if(quoted){
      if(c==='"'){if(text[i+1]==='"'){field+='"';i++;}else{quoted=false;closed=true;}}
      else {field+=c;if(c==="\n"||(c==="\r"&&text[i+1]!=="\n"))line++;}
      continue;
    }
    if(c===delimiter){pushField(i);continue;}
    if(c==="\r"||c==="\n"){pushRow(i);if(c==="\r"&&text[i+1]==="\n")i++;fieldStart=i+1;line++;start=line;continue;}
    if(closed)throw new Error(`Unexpected character after quote at line ${line}`);
    if(c==='"'){if(started)throw new Error(`Unexpected quote at line ${line}`);quoted=true;started=true;}
    else{field+=c;started=true;}
  }
  if(quoted)throw new Error(`Unclosed quote at line ${start}`);
  if(fields.length||started||closed||field.length)pushRow(text.length);
  return rows;
}

function timestamp(raw){
  const m=/^(\d{4})\/(\d{2})\/(\d{2}) (\d{2}):(\d{2}):(\d{2})$/.exec(raw);
  if(!m)return null;
  const [y,mo,d,h,mi,s]=m.slice(1).map(Number);
  const leap=y%4===0&&(y%100!==0||y%400===0);
  if(y===0||mo<1||mo>12||d<1||d>[31,leap?29:28,31,30,31,30,31,31,30,31,30,31][mo-1]||h>23||mi>59||s>59)return null;
  return {date:`${m[1]}-${m[2]}-${m[3]}`,time:`${m[4]}:${m[5]}:${m[6]}`};
}

export function parseTl2310(text,fileKey){
  if(typeof fileKey!=="string"||!fileKey.trim())throw new Error("Explicit file key required");
  const rows=decodeCsv(text);
  if(rows.length<5||rows[0].fields.length!==1||rows[0].fields[0]!=="TL2310")throw new Error("Unsupported TL2310 metadata");
  for(const [i,label] of [[1,"Numero di serie"],[2,"Location:"],[3,"Versione strumento:"]]){
    if(rows[i].fields.length!==2||rows[i].fields[0]!==label)throw new Error(`Unsupported TL2310 metadata at line ${rows[i].line}`);
  }
  if(rows[4].fields.length!==HEADER.length||HEADER.some((v,i)=>rows[4].fields[i]!==v))throw new Error("Unsupported TL2310 header");
  const records=rows.slice(5).map(({fields,line},index)=>{
    if(fields.length!==HEADER.length)throw new Error(`Invalid record width at line ${line}: ${fields.length}`);
    return {key:JSON.stringify([fileKey,index+1]),fileKey,recordIndex:index+1,line,fields:[...fields],timestampRaw:fields[0],timestamp:timestamp(fields[0]),logType:fields[1],resultRaw:fields[2],unit:fields[3],errorRaw:fields[9],hachOperatorId:fields[10],hachSampleId:fields[11],commentRaw:fields[22],sampleId:fields[22].trim()};
  });
  return {fileKey,metadata:{model:rows[0].fields[0],serial:rows[1].fields[1],location:rows[2].fields[1],version:rows[3].fields[1]},header:[...HEADER],records};
}
