from pathlib import Path
import re
import subprocess
import sys
import tempfile

preview, firmware = (Path(arg).read_text(encoding="utf-8") for arg in sys.argv[1:])
assert "MOCKUP OFFLINE" in preview and "simulation.invalid" in preview
assert "MOCKUP OFFLINE" not in firmware and "simulation.invalid" not in firmware
assert "const fetch=(()=>{" in preview
assert "API non simulata" in preview
assert "demo1234" not in firmware
transport = Path("../report-manager/field-preview/transport.js").read_text(encoding="utf-8")
parser = Path("../report-manager/src/tl2310.mjs").read_text(encoding="utf-8")
checks = r"""
const assert = (ok, message) => {if(!ok) throw Error(message)};
let res = await fetch("/api/status");
assert((await res.json()).owner==="USB_HOST","initial owner");
res = await fetch("/api/field/list?scope=logger",{headers:{"X-Field-Read":"yes"}});
assert(res.status===409,"read while host owns SD");
res = await fetch("/api/consult",{method:"POST",headers:{"X-Test-Admin":"wrong","X-PoC-Host-Ejected":"yes"}});
assert(res.status===403,"wrong credentials");
res = await fetch("/api/consult",{method:"POST",headers:{"X-Test-Admin":"demo1234","X-PoC-Host-Ejected":"yes"}});
assert(res.ok,"consult");
const listing = await (await fetch("/api/field/list?scope=logger",{headers:{"X-Field-Read":"yes"}})).json();
assert(listing.entries.length===2,"synthetic files");
for(const entry of listing.entries){
    const hex=Array.from(new TextEncoder().encode(entry.path),v=>v.toString(16).padStart(2,"0")).join("");
    const response=await fetch("/api/field/file?id="+hex,{headers:{"X-Field-Read":"yes","X-Field-Revision":listing.revision}});
    const content=await response.text();
    assert(response.ok&&new TextEncoder().encode(content).length===entry.size,"file size");
    assert(parseTl2310(content,entry.path).records.length>0,"real parser accepts synthetic file");
}
res=await fetch("/api/return",{method:"POST",headers:{"X-Test-Admin":"demo1234","X-PoC-Command":"return"}});
assert(res.ok,"return");
assert((await (await fetch("/api/status")).json()).owner==="USB_HOST","return owner");
res=await fetch("https://example.invalid/");
assert(res.status===403,"external access blocked");
"""
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/"preview.mjs"
    p.write_text(re.search(r'<script type="module">([\s\S]*?)</script>',preview).group(1),encoding="utf-8")
    subprocess.run(["node","--check",str(p)],check=True)
    p.write_text(transport+"\n"+parser+"\n"+checks,encoding="utf-8")
    subprocess.run(["node",str(p)],check=True)
print("PASS aligned preview: reproducible bundle, isolated transport, JS syntax, synthetic file parser and ownership")
