"""Build the signed C3 PC-test package locally, without accessing hardware.

Run in the ESP-IDF 5.5.4 environment. Uses an existing RSA-3072 project key.
All build artifacts and the private SDKCONFIG stay outside the source checkout.
No new signing key, credential provisioning, flash, or release publication.
"""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
SMB_COMMIT = "d67e213a5c4e7e4969fd81f0b95e4ca5831fbba1"
DEFAULTS = (
    "sdkconfig.defaults",
    "sdkconfig.ota-foundation.defaults",
    "sdkconfig.ota-signed-probe.defaults",
    "sdkconfig.ota-c3-foundation.defaults",
    "sdkconfig.ota-c3-setup.defaults",
    "sdkconfig.ota-c3-integrated.defaults",
)


def command(*args, cwd=None, capture=False):
    return subprocess.run(
        [str(x) for x in args], cwd=cwd, check=True, text=True,
        stdout=subprocess.PIPE if capture else None,
    ).stdout


def outside(path, root):
    return path != root and root not in path.parents


def checked_path(text):
    p = Path(text).expanduser().resolve()
    # ESP-IDF/CMake use semicolon-separated lists and quoted Kconfig strings.
    if any(c in str(p) for c in (';', '"', '\r', '\n')):
        raise ValueError("Unsupported path characters")
    return p


def check_keys(private_key, public_key):
    from cryptography.hazmat.primitives import serialization
    from cryptography.hazmat.primitives.asymmetric import rsa
    if private_key == public_key:
        raise ValueError("Use distinct existing private and public PEM files")
    private = serialization.load_pem_private_key(private_key.read_bytes(), password=None)
    public = serialization.load_pem_public_key(public_key.read_bytes())
    if not isinstance(private, rsa.RSAPrivateKey) or private.key_size != 3072:
        raise ValueError("Existing RSA-3072 signing key required")
    if not isinstance(public, rsa.RSAPublicKey) or private.public_key().public_numbers() != public.public_numbers():
        raise ValueError("Public key does not match the signing key")


def idf_args(idf, firmware, work, smb, commit, key_defaults):
    defaults = [firmware / d for d in DEFAULTS] + [key_defaults]
    return [
        sys.executable, str(idf), "-B", str(work / "build"),
        "-D", "PROJECT_VER=ota-l1-c3-" + commit[:12],
        "-D", "SDKCONFIG=" + (work / "sdkconfig.c3-local").as_posix(),
        "-D", "SDKCONFIG_DEFAULTS=" + ";".join(d.as_posix() for d in defaults),
        "-D", "SMARTUSB_SMB_TEST=ON",
        "-D", "EXTRA_COMPONENT_DIRS=" + smb.as_posix(),
        "-D", "COMPONENTS=main;libsmb2", "build",
    ]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--signing-key", required=True, help="Existing project private PEM, outside repo")
    parser.add_argument("--public-key", required=True, help="Existing matching public PEM, outside repo")
    parser.add_argument("--work-dir", required=True, help="New private directory outside repo, without spaces")
    parser.add_argument("--commit", default="HEAD", help="Full commit SHA or local HEAD to build")
    parser.add_argument("--libsmb2-source", help="Optional local Git repository containing the pinned libsmb2 tag")
    args = parser.parse_args()
    work = checked_path(args.work_dir)
    private_key = checked_path(args.signing_key)
    public_key = checked_path(args.public_key)
    repo = ROOT.resolve()
    if not all(outside(p, repo) for p in (work, private_key, public_key)):
        raise ValueError("Keep work directory and both keys outside the repository")
    if work.exists() or any(ch.isspace() for ch in str(work)):
        raise ValueError("Work directory must be new and have no spaces")
    if not private_key.is_file() or not public_key.is_file():
        raise ValueError("Existing signing and public PEM files required")
    check_keys(private_key, public_key)
    if args.commit != "HEAD" and not re.fullmatch(r"[0-9a-f]{40}", args.commit):
        raise ValueError("Use HEAD or a full 40-character commit SHA")
    commit = command("git", "-C", repo, "rev-parse", args.commit + "^{commit}", capture=True).strip()
    if not re.fullmatch(r"[0-9a-f]{40}", commit):
        raise ValueError("Invalid source commit")
    idf_path = os.environ.get("IDF_PATH")
    if not idf_path:
        raise ValueError("Open the ESP-IDF 5.5.4 terminal first")
    idf = Path(idf_path).resolve() / "tools/idf.py"
    version = command(sys.executable, idf, "--version", capture=True).strip()
    if not re.search(r"\bESP-IDF v5\.5\.4(?:\s|$)", version):
        raise ValueError("ESP-IDF v5.5.4 required; found " + version)
    print("Source commit:", commit, flush=True)
    # Isolate all generated files and the dependency lock from the user's repo.
    # No key copies into the repository or the output package.
    work.mkdir(parents=True, mode=0o700)
    checkout = work / "source"
    command("git", "clone", "--no-hardlinks", "--no-checkout", repo, checkout)
    command("git", "-C", checkout, "checkout", "--detach", commit)
    firmware = checkout / "firmware"
    if not (firmware / "sdkconfig.ota-c3-integrated.defaults").is_file():
        raise ValueError("Selected commit lacks integrated C3 defaults")
    smb = work / "libsmb2"
    source = str(checked_path(args.libsmb2_source)) if args.libsmb2_source else "https://github.com/sahlberg/libsmb2.git"
    command("git", "clone", "--depth", "1", "--branch", "libsmb2-6.2", source, smb)
    actual = command("git", "-C", smb, "rev-parse", "HEAD", capture=True).strip()
    if actual != SMB_COMMIT:
        raise ValueError("libsmb2 commit does not match the pinned dependency")
    shutil.copyfile(firmware / "tools/libsmb2-probe.cmake", smb / "CMakeLists.txt")
    key_defaults = work / "signing.defaults"
    key_defaults.write_text('CONFIG_SECURE_BOOT_SIGNING_KEY="' + private_key.as_posix() + '"\n', encoding="utf-8")
    import yaml
    lock = firmware / "dependencies.lock"
    baseline = yaml.safe_load(lock.read_text(encoding="utf-8"))
    command(*idf_args(idf, firmware, work, smb, commit, key_defaults), cwd=firmware)
    resolved = yaml.safe_load(lock.read_text(encoding="utf-8"))
    for data in (baseline, resolved):
        data.pop("manifest_hash", None)
    if baseline != resolved:
        raise ValueError("Dependency resolution changed; package refused")
    command(sys.executable, firmware / "tools/verify_p5_candidate.py",
            "--profile", "c3", "--build", work / "build",
            "--config", work / "sdkconfig.c3-local",
            "--public-key", public_key, "--package", work / "package", cwd=firmware)
    manifest = json.loads((work / "package/manifest.json").read_text(encoding="utf-8"))
    if manifest["version"] != "ota-l1-c3-" + commit[:12]:
        raise ValueError("Package identity does not match selected commit")
    print("Verified PC-test package:", work / "package")
    print("No device operations performed. Do not publish the private workspace or keys.")


if __name__ == "__main__":
    main()
