"""Check signed c2/c3 build evidence offline. Never accesses a device."""
import argparse
import hashlib
import json
from pathlib import Path
import os
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SLOT_SIZE = 0x300000
EXPECTED = {
    "0x0": "bootloader/bootloader.bin",
    "0x8000": "partition_table/partition-table.bin",
    "0x10000": "smart_usb_manager.bin",
    "0x610000": "ota_data_initial.bin",
}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--build", required=True)
    p.add_argument("--config", required=True)
    p.add_argument("--public-key", required=True)
    p.add_argument("--profile", choices=("c2", "c3"), default="c2")
    p.add_argument("--package", help="Optional new private directory with verified flash files and manifest")
    args = p.parse_args()
    build = Path(args.build).resolve()
    cfg = set(Path(args.config).read_text().splitlines())
    yes = ("SMART_USB_OTA_FOUNDATION", "SMART_USB_SIGNED_OTA_PROBE",
           "SMART_USB_POC_HANDOFF", "SMART_USB_POC_LCD",
           "SMART_USB_POC_LED", "SMART_USB_POC_BUTTON", "SMART_USB_POC_ARCHIVE_TEST",
           "SECURE_SIGNED_ON_UPDATE", "SECURE_SIGNED_APPS_RSA_SCHEME",
           "BOOTLOADER_APP_ROLLBACK_ENABLE")
    if args.profile == "c3":
        yes += ("SMART_USB_C3_FOUNDATION", "SMART_USB_C3_HTTP_SETUP", "SMART_USB_C3_INTEGRATED")
        for flag in ("SMART_USB_OTA_INTEGRATED", "SMART_USB_SECURE_STORE_PROBE", "SMART_USB_HTTPS_PROBE"):
            if "CONFIG_"+flag+"=y" in cfg:
                raise ValueError("Forbidden c3 flag "+flag)
    else:
        yes += ("SMART_USB_OTA_INTEGRATED", "SMART_USB_SECURE_STORE_PROBE", "SMART_USB_HTTPS_PROBE")
    for flag in yes:
        if "CONFIG_"+flag+"=y" not in cfg:
            raise ValueError("Missing "+flag)
    for flag in ("SECURE_BOOT", "BOOTLOADER_APP_ANTI_ROLLBACK", "NVS_ENCRYPTION"):
        if "CONFIG_"+flag+"=y" in cfg:
            raise ValueError("Forbidden "+flag)
    for flag in ("AP_PASSWORD", "STA_SSID", "STA_PASSWORD", "SMB_SERVER",
                 "SMB_SHARE", "SMB_USER", "SMB_PASSWORD", "SMB_DOMAIN"):
        if 'CONFIG_SMART_USB_POC_'+flag+'=""' not in cfg:
            raise ValueError("PoC credential must be blank: "+flag)
    with (build/"flasher_args.json").open() as f:
        flash = json.load(f)
    actual = {hex(int(addr, 0)): Path(name).as_posix()
              for addr, name in flash["flash_files"].items()}
    if actual != EXPECTED:
        raise ValueError("Unexpected flash plan; inspect manually: "+str(actual))
    app = build/EXPECTED["0x10000"]
    size = app.stat().st_size
    if size < 8192 or size > SLOT_SIZE or size % 4096:
        raise ValueError("Signed image size invalid")
    # ESP-IDF app descriptor starts after the 24-byte image header and
    # 8-byte segment header. Its version field begins 16 bytes into the descriptor.
    header = app.read_bytes()[:80]
    if header[32:36] != bytes.fromhex("3254cdab"):
        raise ValueError("Unexpected app descriptor")
    version = header[48:80].split(b"\0", 1)[0].decode("ascii")
    if not re.fullmatch(r"ota-l1-"+args.profile+r"-[0-9a-f]{7,16}", version):
        raise ValueError("Integrated "+args.profile+" identity contract required: "+version)
    print("Signed integrated version:", version)
    if (build/EXPECTED["0x0"]).stat().st_size > 0x8000:
        raise ValueError("Bootloader overlaps partition table")
    ota = build/EXPECTED["0x610000"]
    if ota.stat().st_size != 0x2000 or any(b != 255 for b in ota.read_bytes()):
        raise ValueError("Initial OTA data is not erased")
    with tempfile.TemporaryDirectory() as d:
        csv = Path(d)/"layout.csv"
        gen = Path(os.environ["IDF_PATH"])/"components/partition_table/gen_esp32part.py"
        subprocess.run([sys.executable, str(gen), str(build/EXPECTED["0x8000"]), str(csv)], check=True)
        subprocess.run([sys.executable, str(ROOT/"tests/test_ota_layout.py"), str(csv)], check=True)
    subprocess.run([sys.executable, "-m", "espsecure", "verify_signature", "--version", "2",
                    "--keyfile", args.public_key, str(app)], check=True)
    # Check actual linked functionality, not only Kconfig flags.
    if args.profile == "c3":
        symbols = subprocess.check_output(
            ["xtensa-esp32s3-elf-nm", str(build/"smart_usb_manager.elf")], text=True)
        for symbol in ("httpd_start", "esp_ota_begin", "tinyusb_driver_install",
                       "esp_vfs_fat_sdmmc_mount", "smb2_connect_share"):
            if not re.search(r"\\s[Tt]\\s+"+symbol+r"$", symbols, re.M):
                raise ValueError("Missing linked c3 symbol: "+symbol)
        if re.search(r"\\s[Tt]\\s+httpd_ssl_start$", symbols, re.M):
            raise ValueError("Unexpected linked HTTPS transport")
    manifest = {"profile": args.profile, "version": version,
                "purpose": "PC_TEST_ONLY", "files": []}
    for addr, rel in EXPECTED.items():
        data = (build/rel).read_bytes()
        digest = hashlib.sha256(data).hexdigest()
        manifest["files"].append({"offset": addr, "path": rel, "bytes": len(data), "sha256": digest})
        print(addr, len(data), digest, rel)
    if args.package:
        output = Path(args.package).resolve()
        # No overwrite and no source tree / signing key / sdkconfig included.
        if output == ROOT or ROOT in output.parents:
            raise ValueError("Package must be outside firmware source directory")
        if output.exists():
            raise ValueError("Package directory already exists")
        output.mkdir(parents=True)
        for item in manifest["files"]:
            target = output/item["path"]
            target.parent.mkdir(parents=True, exist_ok=True)
            data = (build/item["path"]).read_bytes()
            if hashlib.sha256(data).hexdigest() != item["sha256"]:
                raise ValueError("Build changed during package creation")
            target.write_bytes(data)
            if hashlib.sha256(target.read_bytes()).hexdigest() != item["sha256"]:
                raise ValueError("Package readback failed")
        (output/"manifest.json").write_text(json.dumps(manifest, indent=2)+"\n", encoding="utf-8")
        print("Verified PC-test package:", output)
    print("Offline evidence only. No device or eFuse action performed.")


if __name__ == "__main__":
    main()
