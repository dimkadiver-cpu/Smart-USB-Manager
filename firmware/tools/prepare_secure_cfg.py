"""Offline P5 provisioning image. No device I/O, no eFuse operation.

Run in the ESP-IDF 5.5.4 Python environment on the authorized local PC.
All input and output secrets must stay in a private directory outside Git.
"""
import argparse
import csv
import hashlib
import ipaddress
import os
from pathlib import Path
import secrets
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def external(path):
    p = Path(path).expanduser().resolve()
    if p == ROOT or ROOT in p.parents:
        raise ValueError("Secret material must be outside the repository")
    return p


def pem(path):
    data = path.read_bytes()
    if b"\0" in data or not data.startswith(b"-----BEGIN ") or len(data) >= 4096:
        raise ValueError("Invalid PEM or exceeds firmware buffer")
    return data


def prepare(hmac_key, cert, key, ca_cert, sta_ip, output):
    from cryptography import x509
    from cryptography.hazmat.primitives import serialization
    hmac_key, cert, key, ca_cert, output = map(external, (hmac_key, cert, key, ca_cert, output))
    if len(hmac_key.read_bytes()) != 32:
        raise ValueError("HMAC input must be exactly 32 bytes")
    ap_ip = ipaddress.IPv4Address("192.168.4.1")
    sta_ip = ipaddress.IPv4Address(sta_ip) if sta_ip else None
    if sta_ip and sta_ip in ipaddress.IPv4Network("192.168.4.0/24"):
        raise ValueError("STA and AP network overlap")
    c, k, ca = pem(cert), pem(key), pem(ca_cert)
    if c.count(b"-----BEGIN CERTIFICATE-----") != 1 or ca.count(b"-----BEGIN CERTIFICATE-----") != 1:
        raise ValueError("Single leaf and single issuing root required")
    certificate = x509.load_pem_x509_certificate(c)
    private = serialization.load_pem_private_key(k, password=None)
    root = x509.load_pem_x509_certificate(ca)
    if certificate.extensions.get_extension_for_class(x509.BasicConstraints).value.ca:
        raise ValueError("TLS leaf must have BasicConstraints CA:FALSE")
    if not root.extensions.get_extension_for_class(x509.BasicConstraints).value.ca:
        raise ValueError("CA certificate must be an issuing root")
    check = subprocess.run(["openssl", "verify", "-purpose", "sslserver", "-CAfile", str(ca_cert), str(cert)],
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, check=False)
    if check.returncode:
        raise ValueError("Certificate is not currently valid under the supplied CA")
    def pub(obj):
        return obj.public_key().public_bytes(serialization.Encoding.DER,
                                             serialization.PublicFormat.SubjectPublicKeyInfo)
    if pub(certificate) != pub(private):
        raise ValueError("Certificate/private key mismatch")
    san = certificate.extensions.get_extension_for_class(x509.SubjectAlternativeName).value
    ips = set(san.get_values_for_type(x509.IPAddress))
    names = set(san.get_values_for_type(x509.DNSName))
    if ap_ip not in ips or "turb-01.local" not in names:
        raise ValueError("Certificate must cover recovery IP and stable DNS identity")
    if sta_ip and sta_ip not in ips:
        raise ValueError("Optional STA IPv4 missing from certificate")
    generator = Path(os.environ["IDF_PATH"]) / "components/nvs_flash/nvs_partition_generator/nvs_partition_gen.py"
    if not generator.is_file():
        raise ValueError("ESP-IDF NVS generator missing")
    if output.exists():
        raise ValueError("Output directory must not already exist")
    output.mkdir(mode=0o700, parents=False)
    admin = secrets.token_hex(32)
    ap = secrets.token_hex(24)
    # CSV and generated XTS keys are sensitive. Work inside the private output
    # filesystem and never print subprocess output (may include local paths).
    with tempfile.TemporaryDirectory(prefix="nvs-local-", dir=output) as temp:
        tmp = Path(temp)
        rows = [("key", "type", "encoding", "value"), ("https_probe", "namespace", "", "")]
        for name, value in (("cert", c+b"\0"), ("key", k+b"\0"), ("ca", ca+b"\0"),
                            ("admin_sha256", hashlib.sha256(admin.encode("ascii")).digest()),
                            ("ap_password", ap.encode("ascii"))):
            rows.append((name, "data", "hex2bin", value.hex()))
        with (tmp/"secure.csv").open("w", newline="", encoding="ascii") as f:
            csv.writer(f).writerows(rows)
        cmd = [sys.executable, str(generator), "encrypt", str(tmp/"secure.csv"),
               "secure_cfg.bin", "0x10000", "--keygen", "--key_protect_hmac",
               "--kp_hmac_inputkey", str(hmac_key), "--outdir", str(tmp)]
        result = subprocess.run(cmd, cwd=tmp, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, check=False)
        image = tmp/"secure_cfg.bin"
        if result.returncode or not image.is_file() or image.stat().st_size != 0x10000:
            raise RuntimeError("NVS generator failed; no valid provisioning image")
        # Save credentials locally, never to terminal/log. Do not write STA
        # credentials here: the actual authenticated trial must confirm them.
        (output/"credentials.txt").write_text(
            "AP SSID: SmartUSB-Secure-Test\nAP password: "+ap+
            "\nAdmin token: "+admin+"\nHTTPS identity: turb-01.local\n"+
            ("Optional STA IPv4: "+str(sta_ip)+"\n" if sta_ip else ""),
            encoding="ascii")
        (output/"secure_cfg.bin").write_bytes(image.read_bytes())
    # POSIX permissions are best effort; on Windows use a private NTFS ACL.
    for name in ("credentials.txt", "secure_cfg.bin"):
        (output/name).chmod(0o600)
    print("Prepared encrypted secure_cfg (65536 bytes); credentials stored locally.")
    print("No flash or eFuse action performed.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--hmac-key", required=True, help="Local 32-byte authorized key file")
    parser.add_argument("--cert", required=True, help="Local trusted leaf/chain PEM")
    parser.add_argument("--tls-key", required=True, help="Matching unencrypted PEM key")
    parser.add_argument("--ca-cert", required=True, help="Public issuing CA PEM; never the CA private key")
    parser.add_argument("--sta-ip", help="Optional extra IPv4 SAN; never required for DHCP")
    parser.add_argument("--output", required=True, help="New private directory outside Git")
    args = parser.parse_args()
    # Do not expose paths, credential values, or generator diagnostic output.
    try:
        prepare(args.hmac_key, args.cert, args.tls_key, args.ca_cert, args.sta_ip, args.output)
    except Exception as exc:
        print("Preparation failed ("+type(exc).__name__+"); inspect locally. Do not flash.",
              file=sys.stderr)
        sys.exit(1)
