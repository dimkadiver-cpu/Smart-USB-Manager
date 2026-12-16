import { HEADER, decodeCsv, parseTl2310 } from "../src/tl2310.mjs";
import { buildReport, finalRows, copyIncluded } from "../src/report.mjs";
import { CUMULATIVE_HEADER, CUMULATIVE_HEADER_V2, serializeCumulative } from "../src/cumulative.mjs";
import { correctRawIds } from "../src/raw-corrections.mjs";
import { archiveEntry, parseCumulativeArchive, previewArchive, searchArchive } from "../src/archive.mjs";

function encodeField(v){return /[",\r\n]/.test(v)?'"'+v.replaceAll('"','""')+'"':v;}

function fixture(records){
  const row=({id="",value="0.5",unit="NTU",calUnit="",date="2026/01/01 08:00:00",log="Reading Log",error="",operator="",hachOperator=""}={})=>{
    const r=Array(34).fill("");Object.assign(r,{0:date,1:log,2:value,3:unit,9:error,10:hachOperator,11:operator,21:calUnit,22:id,32:calUnit});return r;
  };
  return "\ufeff"+[["TL2310"],["Numero di serie","SYNTHETIC"],["Location:","TEST"],["Versione strumento:","TEST"],HEADER,...records.map(row)].map(r=>r.map(encodeField).join(",")).join("\r\n")+"\r\n";
}

async function runTests(){
  let passed=0;const failures=[];const results=[];
  function eq(a,b){if(JSON.stringify(a)!==JSON.stringify(b))throw Error(`Expected ${JSON.stringify(b)}, got ${JSON.stringify(a)}`);}
  function ok(a){if(!a)throw Error("Expected truthy");}
  function throws(fn,match){let error;try{fn();}catch(e){error=e;}if(!error||!String(error.message).includes(match))throw Error(`Expected error ${match}, got ${error?.message}`);}
  function test(name,fn){try{fn();passed++;results.push("PASS "+name);}catch(e){failures.push(name+": "+e.message);results.push("FAIL "+name+": "+e.message);}}
  const settings={decimals:2,order:"original",qc10:{id:"QC_10",target:"10",min:"9",max:"11"},qc02:{id:"QC_02",min:null,max:"0.20"},loq:{enabled:true,value:"0.10"},high:{enabled:true,value:"2.00"}};
  const file=(records,key="synthetic.csv")=>parseTl2310(fixture(records),key);
  const report=(records,opts={},cfg=settings)=>buildReport([file(records)],cfg,opts);
  test("BOM/CRLF metadata, 34 columns, operator distinct from comment",()=>{const f=file([{id:"00012",operator:"OP_TEST",hachOperator:"OTHER",calUnit:"FNU"}]);eq(f.header.length,34);eq(f.records[0].sampleId,"00012");eq(f.records[0].hachSampleId,"OP_TEST");eq(f.records[0].hachOperatorId,"OTHER");eq(f.records[0].unit,"NTU");eq(f.records[0].line,6);eq(f.records[0].recordIndex,1);eq(f.metadata.serial,"SYNTHETIC");});
  test("quoting, commas, escaped quotes, multiline and physical line",()=>{const f=file([{id:'A,"B"\r\nC'},{id:"D"}]);eq(f.records[0].commentRaw,'A,"B"\r\nC');eq(f.records[1].line,8);eq(f.records[1].recordIndex,2);});
  test("missing BOM and LF accepted; no phantom final record",()=>{eq(parseTl2310(fixture([{id:"A"}]).slice(1).replaceAll("\r\n","\n"),"lf").records.length,1);eq(file([]).records.length,0);});
  test("malformed CSV and unknown header fail explicitly",()=>{throws(()=>decodeCsv('a,"b'),"Unclosed");throws(()=>decodeCsv('"x"z'),"Unexpected");throws(()=>decodeCsv('a"b'),"Unexpected");throws(()=>parseTl2310(fixture([]).replace("Risultato","Other"),"bad"),"header");throws(()=>parseTl2310(fixture([{id:"A"}]).replace(/,\r\n$/,"\r\n"),"bad"),"width");throws(()=>parseTl2310(fixture([]).replace("TL2310","TL2300"),"bad"),"metadata");});
  test("result unit exclusively column 4; absent/FNU never interpreted as NTU",()=>{const r=report([{id:"A",unit:"FNU",calUnit:"NTU"},{id:"B",unit:"",calUnit:"NTU"},{id:"C",unit:"NTU",calUnit:"FNU"}]);eq(r.rows.map(x=>x.valid),[false,false,true]);eq(finalRows(r).map(x=>x.id),["C"]);});
  test("ordinary duplicate first valid; zero preserved; alternatives retained",()=>{const r=report([{id:"A",value:""},{id:"A",value:"0"},{id:"A",value:"0.9"}]);eq(r.rows.length,1);eq(r.rows[0].candidates.length,3);eq(r.rows[0].selected.resultText,"0");eq(r.rows[0].display,"<0.10");});
  test("QC10 minimum exact distance; ties keep original; no LOQ QC",()=>{const r=report([{id:"QC_10",value:"9.90"},{id:"QC_10",value:"10.10"},{id:"QC_10",value:"10.20"},{id:"QC_02",value:"0.03"},{id:"QC_02",value:"0.01"}]);eq(r.rows.map(x=>x.selected.resultText),["9.90","0.03"]);eq(r.rows[1].display,"0.03");});
  test("QC10 nearest unrounded; QC limits inclusive, flags don't exclude",()=>{const r=report([{id:"QC_10",value:"9.999"},{id:"QC_10",value:"10.0001"},{id:"QC_02",value:"0.20"}]);eq(r.rows[0].selected.resultText,"10.0001");eq(r.rows[1].selected.flags,[]);const x=report([{id:"QC_10",value:"11.01"},{id:"QC_02",value:"0.201"}]);eq(x.rows.map(z=>z.selected.flags),[["QC_OUT_OF_RANGE"],["QC_OUT_OF_RANGE"]]);eq(finalRows(x).length,2);});
  test("LOQ/high before rounding, decimal half-up, fixed digits",()=>{const r=report([{id:"A",value:"0.0999"},{id:"B",value:"0.10"},{id:"C",value:"2.001"},{id:"D",value:"2.00"},{id:"E",value:"1.005"}]);eq(r.rows.map(x=>x.display),["<0.10","0.10","2.00","2.00","1.01"]);eq(r.rows[2].selected.flags,["HIGH"]);eq(r.rows[3].selected.flags,[]);});
  test("negative original numeric preserved; no negative zero",()=>{const r=report([{id:"A",value:"-0.001"},{id:"B",value:"-1.005"}],{}, {...settings,loq:{enabled:false}});eq(r.rows.map(x=>x.display),["0.00","-1.01"]);});
  test("bad values and Hach errors remain visible, never zero",()=>{const r=report(["","NaN","0,12","Infinity","1e3","<0.1"].map((value,i)=>({id:String(i),value})).concat([{id:"E",value:"0.2",error:"ERR"}]));eq(r.counts.anomalies,7);eq(finalRows(r),[]);});
  test("missing IDs are separate; natural sort and leading zeros",()=>{const r=report([{id:"10"},{id:""},{id:"2"},{id:"02"},{id:""},{id:"1",value:""}],{}, {...settings,order:"id"});eq(r.rows.map(x=>x.id),["02","2","10","","","1"]);eq(r.counts.anomalies,3);});
  test("ID edit merges duplicate with exact source reference, source unchanged",()=>{const f=file([{id:"A"},{id:""},{id:"B"}]);const before=JSON.stringify(f);const r=buildReport([f],settings,{edits:[{recordKey:f.records[1].key,id:"A"}]});eq(r.rows[0].candidates.length,2);eq(r.corrections,[{recordKey:f.records[1].key,fileKey:f.fileKey,recordIndex:2,expectedComment:"",newComment:"A"}]);eq(JSON.stringify(f),before);});
  test("manual NTU and clearing only affect elaborated result",()=>{const f=file([{id:"A",value:""},{id:"B",value:"0.5"}]);const r=buildReport([f],settings,{edits:[{recordKey:f.records[0].key,ntu:"0.32"},{recordKey:f.records[1].key,ntu:null}]});eq(r.rows.map(x=>x.valid),[true,false]);eq(finalRows(r)[0].ntu,"0.32");eq(f.records[0].resultRaw,"");eq(r.corrections,[]);});
  test("unit/error can't be cleared via manual NTU or ID edit",()=>{const f=file([{id:"A",unit:"FNU"},{id:"B",error:"ERR"}]);const r=buildReport([f],settings,{edits:f.records.map(x=>({recordKey:x.key,ntu:"0.4"}))});eq(r.rows.map(x=>x.valid),[false,false]);});
  test("choose duplicate, exclude independently, button copy no header/unit",()=>{const f=file([{id:"A",value:"0.5"},{id:"A",value:"0.8"},{id:"B",value:"0.4"}]);const initial=buildReport([f],settings);const r=buildReport([f],settings,{choices:{[initial.rows[0].key]:f.records[1].key},excluded:[initial.rows[1].key]});eq(copyIncluded(r,"results"),"0.80");eq(copyIncluded(r,"table"),"A\t0.80");eq(r.rows.length,2);});
  test("stale edit, unknown choice and forbidden fields rejected",()=>{const f=file([{id:"A"},{id:"A",value:""}]);const r=buildReport([f],settings);throws(()=>buildReport([f],settings,{edits:[{recordKey:"bad",id:"X"}]}),"stale");throws(()=>buildReport([f],settings,{edits:[{recordKey:f.records[0].key,unit:"NTU"}]}),"Invalid");throws(()=>buildReport([f],settings,{choices:{[r.rows[0].key]:f.records[1].key}}),"candidate");throws(()=>buildReport([f],settings,{excluded:["bad"]}),"Stale");});
  test("deterministic multi-file order and ordinary duplicate across dates",()=>{const a=file([{id:"A"}],"a"),b=file([{id:"B"}],"b");eq(buildReport([b,a],settings).rows.map(r=>r.id),["A","B"]);const second=file([{id:"A",value:"0.8",date:"2026/01/02 09:00:00",hachOperator:"SECOND"}],"b");const r=buildReport([a,second],settings);eq(r.issues,[]);eq(r.rows.length,1);eq(r.rows[0].candidates.length,2);const chosen=buildReport([a,second],settings,{choices:{[r.rows[0].key]:second.records[0].key}});eq(finalRows(chosen)[0].timestamp,second.records[0].timestamp);eq(finalRows(chosen)[0].hachOperatorId,"SECOND");eq(finalRows(chosen)[0].ntu,"0.80");throws(()=>buildReport([a,a],settings),"Duplicate file");});
  test("QC grouped per day across files; target only within the day",()=>{const a=file([{id:"QC_10",value:"9.5"},{id:"QC_02",value:"0.12"},{id:"QC_10",value:"10.1",date:"2026/01/02 08:00:00"},{id:"QC_02",value:"0.15",date:"2026/01/02 08:00:00"}],"a");const b=file([{id:"QC_10",value:"9.99"},{id:"QC_02",value:"0.18"},{id:"QC_10",value:"10.3",date:"2026/01/02 09:00:00"}],"b");const r=buildReport([a,b],settings);eq(r.issues,[]);eq(r.rows.map(x=>[x.kind,x.selected.source.timestamp.date,x.selected.resultText]),[["qc10","2026-01-01","9.99"],["qc02","2026-01-01","0.12"],["qc10","2026-01-02","10.1"],["qc02","2026-01-02","0.15"]]);const chosen=buildReport([a,b],settings,{choices:{[r.rows[0].key]:a.records[0].key}});eq(chosen.rows[0].selected.resultText,"9.5");eq(chosen.rows[2].selected.resultText,"10.1");});
  test("QC without verified date stays separate, never guessed",()=>{const r=report([{id:"QC_10",date:"invalid"},{id:"QC_10",date:"invalid"}]);eq(r.rows.length,2);eq(r.issues,[]);ok(r.rows.every(x=>x.selected.flags.includes("TIMESTAMP_UNVERIFIED")));});
  test("unsupported log retained, no invented reading or final export",()=>{const r=report([{id:"A"},{id:"Z",log:"Unknown Log"}]);eq(r.otherRecords.length,1);eq(r.rows.length,1);eq(r.counts.raw,2);throws(()=>finalRows(r),"scope");});
  test("timestamp date validation, no timezone invented",()=>{const f=file([{id:"A",date:"2024/02/29 23:59:59"},{id:"B",date:"2026/02/29 12:00:00"}]);eq(f.records[0].timestamp,{date:"2024-02-29",time:"23:59:59"});eq(f.records[1].timestamp,null);});
  test("explicit settings, no invented defaults",()=>{throws(()=>report([{id:"A"}],{},{}),"Explicit");throws(()=>report([],{}, {...settings,qc10:{...settings.qc10,min:"11"}}),"QC configuration");throws(()=>report([],{}, {...settings,qc02:{...settings.qc02,id:"QC_10"}}),"QC configuration");});
  test("C3 absent settings retain exact precision and allow final output",()=>{
    const r=report([{id:"A",value:"0.0430"},{id:"A",value:"0.08"},{id:"QC_10",value:"9.8"},{id:"BAD",unit:"FNU"}],{},{allowMissing:true});
    eq(r.rows.map(x=>x.display),["0.0430","9.8",""]);eq(r.counts.samples,2);eq(r.counts.qc,0);
    eq(finalRows(r).map(x=>x.ntu),["0.0430","9.8"]);ok(r.warnings.length);eq(r.issues,[]);
  });
  test("C3 partial QC, LOQ and high independently applied",()=>{
    const r=report([{id:"QC_10",value:"9.5"},{id:"QC_10",value:"10.1"},{id:"A",value:"0.043"},{id:"QC_02",value:"0.3"}],{},
      {allowMissing:true,decimals:null,qc10:{id:"QC_10",min:"9.7"},qc02:{id:"QC_02",max:"0.2"},loq:{enabled:true,value:""},high:{enabled:true,value:""}});
    eq(r.rows.map(x=>x.display),["9.5","0.043","0.3"]);eq(r.rows[0].selected.flags,["QC_OUT_OF_RANGE"]);eq(r.rows[2].selected.flags,["QC_OUT_OF_RANGE"]);
    eq(finalRows(r).length,3);ok(r.warnings.length);
    throws(()=>report([{id:"A"}],{},{allowMissing:true,decimals:11}),"Decimali");
    throws(()=>report([{id:"A"}],{},{allowMissing:true,qc10:{id:"QC_10",min:"11",max:"9"}}),"minimo");
  });
  test("C3 optional QC limits are silent; configured target selects nearest before rounding",()=>{
    const cfg={allowMissing:true,decimals:3,qc10:{id:"QC_10",target:"10"},qc02:{id:"QC_02",max:"0.20"}};
    const f=file([{id:"QC_10",value:"9.5"},{id:"QC_10",value:"9.9999"},{id:"QC_10",value:"10.00001"},{id:"QC_02",value:"0.21"}]);
    const r=buildReport([f],cfg);
    eq(r.warnings,[]);eq(r.rows[0].selected.resultText,"10.00001");eq(r.rows[1].selected.flags,["QC_OUT_OF_RANGE"]);
    const manual=buildReport([f],cfg,{choices:{[r.rows[0].key]:f.records[0].key}});
    eq(manual.rows[0].selected.resultText,"9.5");
    eq(buildReport([f],{...cfg,qc10:{id:"QC_10"}}).rows[0].selected.resultText,"9.5");
    throws(()=>buildReport([f],{...cfg,qc10:{...cfg.qc10,max:"9"}}),"target fuori");
  });
  test("row delete and independent copies affect all elaborated output but not original corrections",()=>{
    const f=file([{id:"A",value:"0.5"},{id:"A",value:"0.8"},{id:"B",value:"0.4"}]);const before=JSON.stringify(f);
    const copies=[{key:"copy:1",sourceKey:f.records[0].key,id:"C",ntu:"1.2"},{key:"copy:2",sourceKey:f.records[0].key,id:"A",ntu:"0.5"}];
    const r=buildReport([f],settings,{copies,deleted:[f.records[0].key,f.records[1].key],edits:[{recordKey:f.records[2].key,id:"B2"}]});
    eq(r.rows.map(x=>x.id),["B2","C","A"]);eq(r.counts.raw,3);eq(r.counts.samples,3);eq(r.corrections.length,1);eq(r.corrections[0].newComment,"B2");
    eq(copyIncluded(r,"table"),"B2\t0.40\nC\t1.20\nA\t0.50");eq(JSON.stringify(f),before);
    const x=buildReport([f],settings,{copies,deleted:["copy:1"]});eq(x.rows.length,3);eq(x.corrections,[]);
    eq(finalRows(x).find(z=>z.recordKey==="copy:2").timestamp,f.records[0].timestamp);
    ok(serializeCumulative(r,{operator:"TEST",reportDate:"2026-12-07",site:"",asset:""}).includes(";C;1.20;"));
  });
  test("TSV control characters rejected in ID, no injected rows",()=>{const r=report([{id:"A\tB"}]);throws(()=>copyIncluded(r,"table"),"TSV");});
  test("synthetic 31-record profile matches observed cardinalities",()=>{const rows=[...["9.4","10.9","9.8"].map(value=>({id:"QC_10",value})),{id:"QC_02",value:"0.18"},...Array.from({length:21},(_,i)=>({id:`SYN${String(i+1).padStart(3,"0")}`,value:"0.123"})),{id:"SYN001",value:"0.321"},...Array.from({length:5},()=>({id:"",operator:"TEST"}))];const r=report(rows);eq(r.counts,{raw:31,readings:31,other:0,samples:21,qc:2,anomalies:5,included:23});eq(r.rows.length,28);});
  const meta={operator:"REPORT_OP",reportDate:"2026-12-07",site:"LAB",asset:"TURB-001"};
  test("cumulative exact schema, report operator only, dates and LOQ",()=>{
    const r=report([{id:"QC_10",value:"9.77",operator:"HACH_A"},{id:"000001",value:"0.001",operator:"HACH_B",date:"2026/11/30 09:11:12"}]);
    eq(serializeCumulative(r,meta),"Data misura;Ora;ID campione;NTU;Operatore;Data report;Sede;Cespite\r\n01/01/2026;08:00:00;QC_10;9.77;REPORT_OP;07/12/2026;LAB;TURB-001\r\n30/11/2026;09:11:12;000001;<0.10;REPORT_OP;07/12/2026;LAB;TURB-001\r\n");
  });
  test("cumulative uses selected rows and current order, no hidden raw values",()=>{
    const f=file([{id:"10",value:"1"},{id:"2",value:"0.5"},{id:"2",value:"0.8"},{id:"BAD",unit:"FNU"},{id:""}]);
    const cfg={...settings,order:"id"},initial=buildReport([f],cfg);
    const chosen=buildReport([f],cfg,{choices:{[initial.rows[0].key]:f.records[2].key},excluded:[initial.rows[1].key]});
    eq(serializeCumulative(chosen,meta).split("\r\n").filter(Boolean).slice(1),["01/01/2026;08:00:00;2;0.80;REPORT_OP;07/12/2026;LAB;TURB-001"]);
  });
  test("cumulative escaping preserves separators, quotes and multiline IDs",()=>{
    const r=report([{id:'A;"B"\nC',value:"0.25"}]);
    eq(serializeCumulative(r,{...meta,site:'LAB;"A"'}),CUMULATIVE_HEADER.join(";")+'\r\n01/01/2026;08:00:00;"A;""B""\nC";0.25;REPORT_OP;07/12/2026;"LAB;""A""";TURB-001\r\n');
  });
  test("cumulative manual result retains source date, unknown timestamp blank",()=>{
    const f=file([{id:"A",value:"0.5"},{id:"B",date:"invalid"}]);
    const r=buildReport([f],settings,{edits:[{recordKey:f.records[0].key,ntu:"0.75"}]});
    eq(serializeCumulative(r,meta).split("\r\n").filter(Boolean).slice(1),["01/01/2026;08:00:00;A;0.75;REPORT_OP;07/12/2026;LAB;TURB-001",";;B;0.50;REPORT_OP;07/12/2026;LAB;TURB-001"]);
  });
  test("new cumulative contains note instead of site and historical reader accepts both",()=>{const r=report([{id:"A"}]);r.rows[0].note='nota; "test"';const csv=serializeCumulative(r,{...meta,site:"MUST NOT APPEAR"},{schema:"v2"});ok(csv.startsWith(CUMULATIVE_HEADER_V2.join(";")+"\r\n")&&!csv.includes("MUST NOT APPEAR"));eq(parseCumulativeArchive(csv)[0].fields[6],'nota; "test"');});
  test("cumulative empty selection header only, metadata required",()=>{
    const r=report([]);
    eq(serializeCumulative(r,meta),CUMULATIVE_HEADER.join(";")+"\r\n");
    throws(()=>serializeCumulative(r,{...meta,operator:" "}),"operator");
    throws(()=>serializeCumulative(r,{...meta,reportDate:"2026-02-29"}),"date");
    throws(()=>serializeCumulative(r,{...meta,site:null}),"site");
  });
  test("cumulative ordinary duplicate exports only the chosen measurement",()=>{
    const r=buildReport([file([{id:"A"}],"a"),file([{id:"A",date:"2026/01/02 09:00:00"}],"b")],settings);
    eq(serializeCumulative(r,meta).split("\r\n").filter(Boolean).length,2);
    eq(r.rows[0].candidates.length,2);
  });
  const bytes=s=>new TextEncoder().encode(s),unbytes=b=>new TextDecoder("utf-8",{ignoreBOM:true}).decode(b);
  function correct(source,edits,key="original.csv",current=source){
    const f=parseTl2310(source,key),r=buildReport([f],settings,{edits:edits.map(e=>({recordKey:f.records[e.index-1].key,...e.values}))});
    return correctRawIds({fileKey:key,originalBytes:bytes(source),currentBytes:bytes(current),corrections:r.corrections});
  }
  test("raw correction exact bytes, BOM, CRLF, unrelated quotes and values unchanged",()=>{
    const source=fixture([{id:"OLD_ID",value:"0.00100",operator:"OP",hachOperator:"HOP"},{id:"KEEP",value:"0.55000"}]).replace("0.00100",'"0.00100"');
    eq(unbytes(correct(source,[{index:1,values:{id:"000123",ntu:"3.20"}}])),source.replace("OLD_ID","000123"));
  });
  test("raw correction uses record identity, not duplicate ID or ordered table row",()=>{
    const source=fixture([{id:"DUP",value:"0.20"},{id:"DUP",value:"0.30"},{id:"DUP",value:"0.40"}]);
    const expected=source.split("\r\n");expected[6]=expected[6].replace("DUP","NEW");
    eq(unbytes(correct(source,[{index:2,values:{id:"NEW"}}])),expected.join("\r\n"));
  });
  test("raw comment escaping and preserved original quote style",()=>{
    const source=fixture([{id:'A,"B"\r\nC'},{id:"END"}]);
    const output=unbytes(correct(source,[{index:1,values:{id:'Nuovo, "ID"\nΩ'}}]));
    eq(output,source.replace('"A,""B""\r\nC"','"Nuovo, ""ID""\nΩ"'));
    eq(parseTl2310(output,"original.csv").records[0].commentRaw,'Nuovo, "ID"\nΩ');
    eq(unbytes(correct(source,[{index:1,values:{id:"SIMPLE"}}])),source.replace('"A,""B""\r\nC"','"SIMPLE"'));
  });
  test("raw blank comment insertion and explicit clearing, multiple edits",()=>{
    const source=fixture([{id:""},{id:"OLD"}]);
    const expected=fixture([{id:"00001"},{id:""}]);
    eq(unbytes(correct(source,[{index:2,values:{id:""}},{index:1,values:{id:"00001"}}])),expected);
  });
  test("raw no-op and NTU-only edit byte-identical across LF/no BOM/no final newline",()=>{
    const source=fixture([{id:"KEEP",value:"0.12300"}]).slice(1).replaceAll("\r\n","\n").slice(0,-1);
    eq(Array.from(correct(source,[])),Array.from(bytes(source)));
    eq(Array.from(correct(source,[{index:1,values:{ntu:"9.99"}}])),Array.from(bytes(source)));
    eq(unbytes(correct(source,[{index:1,values:{id:"NEW"}}])),source.replace("KEEP","NEW"));
  });
  test("raw stale bytes rejected even if target comment unchanged",()=>{
    const source=fixture([{id:"A",value:"0.5"}]);
    throws(()=>correct(source,[{index:1,values:{id:"B"}}],"original.csv",source.replace("0.5","0.6")),"Stale original");
  });
  test("raw rejects wrong file, stale comment, wrong record identity and duplicate correction",()=>{
    const source=fixture([{id:"A"},{id:"B"}]),key="original.csv",f=parseTl2310(source,key);
    const c={fileKey:key,recordIndex:1,recordKey:f.records[0].key,expectedComment:"A",newComment:"C"};
    const run=corrections=>correctRawIds({fileKey:key,originalBytes:bytes(source),currentBytes:bytes(source),corrections});
    throws(()=>run([{...c,fileKey:"other.csv"}]),"source");
    throws(()=>run([{...c,expectedComment:"B"}]),"Stale");
    throws(()=>run([{...c,recordKey:f.records[1].key}]),"Stale");
    throws(()=>run([c,c]),"Duplicate");
    throws(()=>run([{...c,ntu:"0.3"}]),"fields");
    throws(()=>run([{...c,newComment:"\u0000"}]),"comment");
    throws(()=>run([{...c,newComment:"\ud800"}]),"comment");
    throws(()=>run([{...c,recordIndex:99}]),"source");
  });
  test("raw rejects invalid UTF-8 and unrecognized log correction",()=>{
    const bad=new Uint8Array([0xff,0xff]);
    throws(()=>correctRawIds({fileKey:"bad.csv",originalBytes:bad,currentBytes:bad,corrections:[]}),"encoded");
    const source=fixture([{id:"A",log:"Unknown Log"}]),key="original.csv",f=parseTl2310(source,key);
    throws(()=>correctRawIds({fileKey:key,originalBytes:bytes(source),currentBytes:bytes(source),corrections:[{fileKey:key,recordIndex:1,recordKey:f.records[0].key,expectedComment:"A",newComment:"B"}]}),"unsupported");
  });
  test("raw unicode and mixed line endings preserved outside comment",()=>{
    const source=fixture([{id:"A",operator:"Équipe 🧪"},{id:"B"}]).replace("TL2310\r\n","TL2310\n").replace("SYNTHETIC\r\n","SYNTHETIC\r");
    eq(unbytes(correct(source,[{index:2,values:{id:"00002"}}])),source.replace(",B,",",00002,"));
  });
  const jan=archiveEntry("Backup/2026/01/2026-01.csv"),feb=archiveEntry("Backup/2026/02/2026-02.csv"),raw=archiveEntry("Backup/2026/01/Originali/Report.csv");
  const historical=CUMULATIVE_HEADER.join(";")+"\r\n31/12/2025;08:00:00;0001;<0.100;DN;01/01/2026;LAB;T\r\n31/12/2025;08:01:00;0001;0.1200;DN;01/01/2026;LAB;T\r\n31/12/2025;08:02:00;1;9.00;DN;01/01/2026;LAB;T\r\n";
  test("archive path strict and month from directory not measurement",()=>{eq(jan.month,"2026-01");eq(raw.kind,"raw");throws(()=>archiveEntry("Backup/2026/01/2026-02.csv"),"filename");throws(()=>archiveEntry("Backup/2026/13/x.csv"),"path");});
  test("archive historic strings and leading zeros preserved",()=>{const r=parseCumulativeArchive(historical);eq(r.map(x=>x.fields[3]),["<0.100","0.1200","9.00"]);eq(r[0].fields[2],"0001");});
  test("archive CSV quoting and strict header/width",()=>{eq(parseCumulativeArchive(CUMULATIVE_HEADER.join(";")+'\r\n;;"A;""B""\nC";0.2;DN;01/01/2026;;\r\n')[0].fields[2],'A;"B"\nC');throws(()=>parseCumulativeArchive("wrong;header\r\n"),"header");throws(()=>parseCumulativeArchive(CUMULATIVE_HEADER.join(";")+"\r\nA;B\r\n"),"record");throws(()=>parseCumulativeArchive(CUMULATIVE_HEADER.join(";")+"\r\n"+CUMULATIVE_HEADER.join(";")+"\r\n"),"Repeated");});
  test("archive preview read only pagination, raw values intact",()=>{const p=previewArchive(jan,bytes(historical),{offset:1,limit:1});eq(p.total,3);eq(p.rows[0][3],"0.1200");const r=previewArchive(raw,bytes(fixture([{id:"A",value:"0.12300"}])));eq(r.rows[0][2],"0.12300");eq(r.metadata.model,"TL2310");});
  async function asyncTest(name,fn){try{await fn();passed++;results.push("PASS "+name);}catch(e){failures.push(name+": "+e.message);results.push("FAIL "+name+": "+e.message);}}
  await asyncTest("archive search sequential, all occurrences, raw excluded, exact ID",async()=>{const calls=[];const r=await searchArchive([feb,raw,jan],async e=>{calls.push(e.path);return bytes(historical);},{id:" 0001 "});eq(calls,[jan.path,feb.path]);eq(r.total,4);eq(r.results.map(x=>x.month),["2026-01","2026-01","2026-02","2026-02"]);ok(r.complete);});
  await asyncTest("archive month scope, case insensitive complete ID, bounded results",async()=>{const r=await searchArchive([jan,feb],async()=>bytes(historical.replaceAll("0001","Qc_10")),{id:"qc_10",month:"2026-02",limit:1});eq(r.total,2);eq(r.results.length,1);ok(r.truncated&&r.complete);eq(r.scanned,1);});
  await asyncTest("archive partial error and cancellation reported",async()=>{const r=await searchArchive([jan,feb],async e=>{if(e===undefined||e.month==="2026-02")throw Error("read failure");return bytes(historical);},{id:"0001"});eq(r.total,2);eq(r.errors.length,1);ok(!r.complete);const c=new AbortController();const stopped=await searchArchive([jan,feb],async()=>{c.abort();return bytes(historical);},{id:"0001",signal:c.signal});ok(stopped.cancelled&&!stopped.complete);eq(stopped.scanned,0);});
  return {passed,failures,results};
}

const result=await runTests();
console.log(result.results.join("\n"));
console.log(`${result.passed}/${result.passed+result.failures.length} tests passed`);
if(result.failures.length)process.exitCode=1;
