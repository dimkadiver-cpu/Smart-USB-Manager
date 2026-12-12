from pathlib import Path
import sys
sys.path.insert(0, str(Path("tools").resolve()))
from build_c3_package import DEFAULTS, idf_args, outside, checked_path

root = Path("/private").resolve()
assert outside(root / "package", root / "repo")
assert not outside(root / "repo" / "build", root / "repo")
assert not outside(root / "repo", root / "repo")
try:
    checked_path("invalid;path")
except ValueError:
    pass
else:
    raise AssertionError("CMake list separator accepted")
args = idf_args(root / "idf.py", root / "source/firmware", root / "work",
                root / "libsmb2", "abcdef012345" + "0" * 28, root / "signing.defaults")
assert "PROJECT_VER=ota-l1-c3-abcdef012345" in args
assert "COMPONENTS=main;libsmb2" in args
assert "SMARTUSB_SMB_TEST=ON" in args
defaults = next(a for a in args if a.startswith("SDKCONFIG_DEFAULTS="))
assert [Path(p).name for p in defaults.split("=", 1)[1].split(";")] == [*DEFAULTS, "signing.defaults"]
assert args[-1] == "build" and "flash" not in args
print("PASS C3 offline build command and path contract (no actual local build)")
