import {readFileSync,writeFileSync,mkdtempSync,rmSync} from "node:fs";
import {tmpdir} from "node:os";
import {join} from "node:path";
import {spawnSync} from "node:child_process";
import {HEADER} from "../src/tl2310.mjs";
const dir=mkdtempSync(join(tmpdir(),"report-pdf-"));
function run(cmd,args){const x=spawnSync(cmd,args,{encoding:"utf8",timeout:60000,maxBuffer:4*1024*1024});if(x.error||x.status!==0)throw Error(cmd+": "+(x.error||x.stderr));return x.stdout;}
try{
 const original=join(dir,"base.html");run(process.execPath,["report-manager/collab/build.mjs",original]);
 const base=readFileSync(original,"utf8");
 for(const [n,layout] of [[30,"above"],[30,"side"],[75,"above"],[75,"side"]]){
  const rows=Array.from({length:n},(_,i)=>{const r=Array(34).fill("");Object.assign(r,{0:"2026/01/01 08:00:00",1:"Reading Log",2:"0.25",3:"NTU",22:"SYN"+String(i+1).padStart(4,"0")});return r;});
  const csv=[["TL2310"],["Numero di serie","SYNTHETIC"],["Location:","TEST"],["Versione strumento:","TEST"],HEADER,...rows].map(r=>r.join(",")).join("\r\n")+"\r\n";
  const script='\n$("#test-settings").click();await loadFiles([new File(['+JSON.stringify(csv)+'],"print.csv")]);$("#report-operator").value="OPERATORE TEST";$("#print-company").value="LAB TEST";$("#print-site").value="SEDE TEST";$("#print-asset").value="ASSET TEST";$("#print-date").value="2026-12-07";$("#print-logo-layout").value='+JSON.stringify(layout)+';const logoCanvas=document.createElement("canvas");logoCanvas.width='+(layout==="side"?80:165)+';logoCanvas.height='+(layout==="side"?80:35)+';const logoCtx=logoCanvas.getContext("2d");logoCtx.fillStyle="#2165a4";logoCtx.fillRect(0,0,logoCanvas.width,logoCanvas.height);logoCtx.fillStyle="white";logoCtx.fillRect(10,10,20,20);printLogo=logoCanvas.toDataURL("image/png");renderPrint();await $(".print-logo").decode();\n';
  const page=join(dir,n+"-"+layout+".html"),pdf=join(dir,n+"-"+layout+".pdf");
  writeFileSync(page,base.replace("</script>",()=>script+"</script>"));
  run(process.env.BROWSER||"google-chrome",["--headless","--no-sandbox","--disable-gpu","--disable-dev-shm-usage","--virtual-time-budget=10000","--no-pdf-header-footer","--print-to-pdf="+pdf,"file://"+page]);
  const info=run("pdfinfo",[pdf]);const count=Number(info.match(/^Pages:\s+(\d+)/m)?.[1]);
  if(n===30?count!==1:!(count>=2))throw Error("Unexpected PDF pagination "+n+": "+count);
  const size=info.match(/Page size:\s+([\d.]+) x ([\d.]+) pts/);if(!size||Math.abs(Number(size[1])-210*72/25.4)>1||Math.abs(Number(size[2])-297*72/25.4)>1)throw Error("Not A4: "+info);
  const txt=run("pdftotext",["-layout",pdf,"-"]);
  for(let i=1;i<=n;i++){const id="SYN"+String(i).padStart(4,"0");if(txt.split(id).length!==2)throw Error("Missing/duplicate PDF ID "+id);}
  for(let i=1;i<=count;i++)if(!txt.includes("Pagina "+i+" di "+count))throw Error("Missing page number "+i);
  const pageTexts=txt.split("\f").filter(t=>t.trim());
  if(pageTexts.length!==count)throw Error("Unexpected PDF text page count");
  for(const label of ["LAB TEST","SEDE TEST","Hach TL2310","ASSET TEST"]){
    if(!pageTexts[0].includes(label)||txt.split(label).length!==2||pageTexts.slice(1).some(t=>t.includes(label)))throw Error("Identification must appear only on first page: "+label);
  }
  if(!txt.includes("TORBIDITÀ NTU")||!txt.includes("ASSET TEST")||txt.split("OPERATORE TEST").length!==2||!txt.includes("01/01/2026"))throw Error("Missing PDF header");
  const bbox=run("pdftotext",["-bbox",pdf,"-"]);
  const left=[...bbox.matchAll(/<word xMin="([\d.]+)"/g)].map(m=>Number(m[1]));
  if(!left.length||Math.min(...left)<20*72/25.4-0.8)throw Error("Left margin violated: "+Math.min(...left));
  const nums=[...bbox.matchAll(/<word xMin="[\d.]+" yMin="([\d.]+)" xMax="[\d.]+" yMax="([\d.]+)">Pagina<\/word>/g)];
  if(nums.length!==count||nums.some(m=>Number(m[2])<280*72/25.4||Number(m[2])>288*72/25.4))throw Error("Page number not at bottom: "+JSON.stringify(nums.map(m=>m[2])));
  const images=run("pdfimages",["-list",pdf]);
  const imagePages=new Set(images.split("\n").map(line=>line.match(layout==="side"?/^\s*(\d+)\s+\d+\s+image\s+80\s+80\s+/:/^\s*(\d+)\s+\d+\s+image\s+165\s+35\s+/)).filter(Boolean).map(m=>Number(m[1])));
  if(imagePages.size!==count||Array.from({length:count},(_,i)=>i+1).some(p=>!imagePages.has(p)))throw Error("Logo missing from printed page: "+images);
  console.log("PASS "+layout+" logo embedded on "+count+" pages");
  console.log("PASS footer position on "+count+" pages");
  console.log("PASS PDF "+n+" rows / "+count+" A4 pages; all IDs exactly once, page numbers, header, left text bound "+Math.min(...left).toFixed(1)+" pt");
 }
}finally{rmSync(dir,{recursive:true,force:true});}
