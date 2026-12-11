// Preview only: in-memory synthetic API. No real fetch fallback.
const fetch=(()=>{
  let owner="USB_HOST",revision=1,connected=true,reportValues=null,reportRev=1,deviceRev=1;
  let device={lcd_normal:100,lcd_dim:20,timeout_seconds:60,power_save:false,led_enabled:true,led_brightness:2,rotated:false,valid:true,lcd_pwm:true,auto_refresh:true,led_ready:true,lcd_ready:true};
  const rev=()=>revision.toString(16).padStart(8,"0");
  const configRev=n=>n.toString(16).padStart(16,"0");
  const files=new Map();
  function raw(date,records){
    const header=["Data:","Log:","Risultato","Unità","Evaluation:","Media","Ratio","Bubble Reject","Modalità lettura","Errore","ID operatore:","ID campione:","Numero campione","Data prelievo:","Operatori prelievo:","Adattatore","Secondary Standard 1:","Secondary Standard 2:","Secondary Standard 3:","Secondary Standard 4:","Secondary Standard 5:","Unità","Commento:","Curvacal","Tempocal","Statocal","Standard 1:","Standard 2:","Standard 3:","Standard 4:","Standard 5:","Standard 6:","Unità",""];
    return ["TL2310","Numero di serie,DEMO","Location:,SIMULAZIONE","Versione strumento:,DEMO",header.join(","),...records.map(([id,value,error=""],i)=>{
      const row=Array(header.length).fill("");row[0]=date+" 10:"+String(i).padStart(2,"0")+":00";row[1]="Reading Log";row[2]=value;row[3]="NTU";row[9]=error;row[10]="OP01";row[22]=id;return row.join(",");
    })].join("\r\n")+"\r\n";
  }
  files.set("logger/TL2310_20261211_101000.csv",raw("2026/12/11",[["QC_10","9.42"],["QC_10","10.03"],["QC_02","0.19"],["1133951","0.043"],["","0.38"],["1133949","1.42"],["1133952",""],["1133955","ERR","ERR"]]));
  files.set("logger/TL2310_20261211_143500.csv",raw("2026/12/11",[["1133953","0.22"],["1133953","0.24"],["1133954","5.82"]]));
  for(const [month,id,value] of [["2026-11","1133800","0.56"],["2026-12","1133900","0.22"]]){
    const [y,m]=month.split("-"),folder="Backup/"+y+"/"+m+"/";
    files.set(folder+"Originali/TL2310_"+y+m+"01.csv",raw(y+"/"+m+"/01",[[id,value]]));
    files.set(folder+month+".csv","Data misura;Ora;ID campione;NTU;Operatore;Data report;Sede;Cespite\r\n01/"+m+"/"+y+";10:00:00;"+id+";"+value+";OP01;01/"+m+"/"+y+";DEMO;TURB-01\r\n");
  }
  const reply=(value,status=200,headers={})=>new Response(typeof value==="string"?value:JSON.stringify(value),{status,headers:{"Content-Type":typeof value==="string"?"text/plain":"application/json",...headers}});
  return async (input,opts={})=>{
    const url=new URL(String(input),"https://simulation.invalid"),path=url.pathname,method=opts.method||"GET",headers=new Headers(opts.headers||{});
    if(url.origin!=="https://simulation.invalid")return reply("Preview: no external requests",403);
    const admin=()=>headers.get("X-Test-Admin")==="demo1234";
    const fieldRead=()=>headers.get("X-Field-Read")==="yes";
    const bad=()=>reply("SIMULAZIONE: utilizzare demo1234 come credenziale di prova.",403);
    if(path==="/api/status"&&method==="GET")return reply({owner,busy:false,error:false,heap_free:239004,ip:connected?"192.168.1.50":"192.168.4.1",sta_connected:connected,ap_active:true,archive_test:true,smb_test:true,experimental_handoff:true,button_ready:true,button_result:"NONE",network_result:"SIMULATO"});
    if(path==="/api/consult"&&method==="POST"){
      if(!admin())return bad();
      if(owner!=="USB_HOST"||headers.get("X-PoC-Host-Ejected")!=="yes")return reply("Consultazione non disponibile",409);
      owner="FIRMWARE";revision++;return reply("SIMULAZIONE: consultazione attiva; nessun dispositivo collegato.");
    }
    if(path==="/api/return"&&method==="POST"){
      if(!admin())return bad();
      if(owner!=="FIRMWARE"||headers.get("X-PoC-Command")!=="return")return reply("Ritorno non disponibile",409);
      owner="USB_HOST";revision++;return reply("SIMULAZIONE: acquisizione ripristinata.");
    }
    if(path==="/api/field/list"&&method==="GET"){
      if(!fieldRead()||owner!=="FIRMWARE")return reply("FAT non disponibile",409);
      const scope=url.searchParams.get("scope");
      if(!["logger","archive"].includes(scope))return reply("Invalid scope",400);
      return reply({revision:rev(),entries:[...files].filter(([p])=>p.startsWith(scope==="logger"?"logger/":"Backup/")).map(([path,value])=>({path,size:new TextEncoder().encode(value).length}))});
    }
    if(path==="/api/field/file"&&method==="GET"){
      if(!fieldRead()||owner!=="FIRMWARE"||headers.get("X-Field-Revision")!==rev())return reply("Revisione non valida",409);
      const key=url.searchParams.get("id")||"";
      if(!/^(?:[0-9a-f]{2})+$/.test(key))return reply("Invalid path",400);
      const p=new TextDecoder().decode(Uint8Array.from(key.match(/../g),v=>parseInt(v,16)));
      return files.has(p)?reply(files.get(p),200,{"Content-Type":"text/csv"}):reply("File non trovato",404);
    }
    if(path==="/api/field/settings"){
      if(!fieldRead())return bad();
      if(method==="POST"){
        if(!admin())return bad();
        if(headers.get("X-Config-Revision")!==configRev(reportRev))return reply("Revisione non valida",409);
        reportValues=JSON.parse(opts.body);reportRev++;
      }else if(method!=="GET")return reply("Metodo non disponibile",405);
      return reply(reportValues===null?"null":reportValues,200,{"Content-Type":"application/json","X-Config-Revision":configRev(reportRev)});
    }
    if(path==="/api/field/device-settings"){
      if(!fieldRead()||!admin())return bad();
      if(method==="POST"){
        if(headers.get("X-Config-Revision")!==configRev(deviceRev))return reply("Revisione non valida",409);
        device={...device,...JSON.parse(opts.body)};deviceRev++;
      }else if(method!=="GET")return reply("Metodo non disponibile",405);
      return reply({...device,revision:configRev(deviceRev)});
    }
    if(method==="POST"&&["/api/field/network-test","/api/field/smb-config-test","/api/field/archive-test","/api/field/smb-test"].includes(path)){
      if(!fieldRead()||!admin())return bad();
      if(path==="/api/field/network-test")connected=true;
      if(["/api/field/archive-test","/api/field/smb-test"].includes(path)&&owner!=="FIRMWARE")return reply("FAT non disponibile",409);
      return reply("SIMULAZIONE: richiesta ricevuta; nessuna scrittura persistente, rete o backup reale.",202);
    }
    return reply("API non simulata: "+path,404);
  };
})();
