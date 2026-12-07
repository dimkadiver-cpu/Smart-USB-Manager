import { HEADER, decodeCsv, parseTl2310 } from "../src/tl2310.mjs";
import { buildReport, finalRows, copyIncluded } from "../src/report.mjs";
import { CUMULATIVE_HEADER, serializeCumulative } from "../src/cumulative.mjs";

function encodeField(v){return /[",\r\n]/.test(v)?'"'+v.replaceAll('"','""')+'"':v;}

function fixture(records){
  const row=({id="",value="0.5",unit="NTU",calUnit="",date="2026/01/01 08:00:00",log="Reading Log",error="",operator="",hachOperator=""}={})=>{
    const r=Array(34).fill("");Object.assign(r,{0:date,1:log,2:value,3:unit,9:error,10:hachOperator,11:operator,21:calUnit,22:id,32:calUnit});return r;
  };
  return "\ufeff"+[["TL2310"],["Numero di serie","SYNTHETIC"],["Location:","TEST"],["Versione strumento:","TEST"],HEADER,...records.map(row)].map(r=>r.map(encodeField).join(",")).join("\r\n")+"\r\n";
}

function runTests(){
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
  test("deterministic multi-file order, same ID in two files blocks final output",()=>{const a=file([{id:"A"}],"a"),b=file([{id:"B"}],"b");eq(buildReport([b,a],settings).rows.map(r=>r.id),["A","B"]);const r=buildReport([a,file([{id:"A"}],"b")],settings);eq(r.issues[0].code,"DUPLICATE_SCOPE_UNCONFIRMED");throws(()=>finalRows(r),"scope");throws(()=>buildReport([a,a],settings),"Duplicate file");});
  test("same QC on different days blocks final even within one file",()=>{const r=report([{id:"QC_10"},{id:"QC_10",date:"2026/01/02 08:00:00"}]);eq(r.issues[0].code,"DUPLICATE_SCOPE_UNCONFIRMED");throws(()=>copyIncluded(r,"results"),"scope");});
  test("unsupported log retained, no invented reading or final export",()=>{const r=report([{id:"A"},{id:"Z",log:"Unknown Log"}]);eq(r.otherRecords.length,1);eq(r.rows.length,1);eq(r.counts.raw,2);throws(()=>finalRows(r),"scope");});
  test("timestamp date validation, no timezone invented",()=>{const f=file([{id:"A",date:"2024/02/29 23:59:59"},{id:"B",date:"2026/02/29 12:00:00"}]);eq(f.records[0].timestamp,{date:"2024-02-29",time:"23:59:59"});eq(f.records[1].timestamp,null);});
  test("explicit settings, no invented defaults",()=>{throws(()=>report([{id:"A"}],{},{}),"Explicit");throws(()=>report([],{}, {...settings,qc10:{...settings.qc10,min:"11"}}),"QC configuration");throws(()=>report([],{}, {...settings,qc02:{...settings.qc02,id:"QC_10"}}),"QC configuration");});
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
  test("cumulative empty selection header only, metadata required",()=>{
    const r=report([]);
    eq(serializeCumulative(r,meta),CUMULATIVE_HEADER.join(";")+"\r\n");
    throws(()=>serializeCumulative(r,{...meta,operator:" "}),"operator");
    throws(()=>serializeCumulative(r,{...meta,reportDate:"2026-02-29"}),"date");
    throws(()=>serializeCumulative(r,{...meta,site:null}),"site");
  });
  test("cumulative unresolved duplicate scope cannot export",()=>{
    const r=buildReport([file([{id:"A"}],"a"),file([{id:"A"}],"b")],settings);
    throws(()=>serializeCumulative(r,meta),"scope");
  });
  return {passed,failures,results};
}

const result=runTests();
console.log(result.results.join("\n"));
console.log(`${result.passed}/${result.passed+result.failures.length} tests passed`);
if(result.failures.length)process.exitCode=1;
