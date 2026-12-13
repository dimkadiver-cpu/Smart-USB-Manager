"""Prepare public OTA assets from a locally verified C3 PC-test package.
Does not publish, sign, flash or copy any key or configuration."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--package",required=True)
    p.add_argument("--public-key",required=True)
    p.add_argument("--output",required=True,help="New directory for only BIN and release manifest")
    a=p.parse_args()
    package=Path(a.package).resolve()
    output=Path(a.output).resolve()
    key=Path(a.public_key).resolve()
    if output.exists() or package==output or package in output.parents:
        raise ValueError("Use a new directory outside the package")
    m=json.loads((package/"manifest.json").read_text(encoding="utf-8"))
    version=m["version"]
    if m["profile"]!="c3" or m["purpose"]!="PC_TEST_ONLY" or not re.fullmatch(r"ota-l1-c3-[0-9a-f]{12}",version):
        raise ValueError("Expected C3 PC-test manifest")
    entries=[f for f in m["files"] if f["path"]=="smart_usb_manager.bin"]
    if len(entries)!=1:
        raise ValueError("Expected one app BIN")
    entry=entries[0]
    source=package/"smart_usb_manager.bin"
    data=source.read_bytes()
    size=len(data)
    digest=hashlib.sha256(data).hexdigest()
    if not 8192<=size<=3145728 or size%4096 or entry["bytes"]!=size or entry["sha256"]!=digest:
        raise ValueError("Manifest size/hash mismatch")
    subprocess.run([sys.executable,"-m","espsecure","verify_signature","--version","2","--keyfile",str(key),str(source)],check=True)
    output.mkdir(parents=True)
    shutil.copyfile(source,output/source.name)
    if hashlib.sha256((output/source.name).read_bytes()).hexdigest()!=digest:
        raise ValueError("Copied BIN hash mismatch")
    (output/"smartusb-ota.txt").write_bytes(f"SMARTUSB-OTA-C3-PC-1\nversion={version}\nbytes={size}\nsha256={digest}\n".encode("ascii"))
    print("Release tag: c3-"+version[10:])
    print("Assets:",output)
    print("PC_TEST_ONLY. No GitHub publication performed.")
if __name__=="__main__":
    main()
