"""Static partition contract; not a substitute for ESP-IDF generator/linker checks."""
import csv
from pathlib import Path
import unittest
import sys

COMPILED = Path(sys.argv.pop(1)) if len(sys.argv) > 1 and not sys.argv[1].startswith('-') else None

def number(s):
    if s[-1:].lower() == 'k': return int(s[:-1], 0) * 1024
    if s[-1:].lower() == 'm': return int(s[:-1], 0) * 1024 * 1024
    return int(s, 0)

ROOT = Path(__file__).resolve().parents[1]
EXPECTED = {
    "nvs": ("data", "nvs", 0x9000, 0x6000),
    "phy_init": ("data", "phy", 0xF000, 0x1000),
    "ota_0": ("app", "ota_0", 0x10000, 0x300000),
    "ota_1": ("app", "ota_1", 0x310000, 0x300000),
    "otadata": ("data", "ota", 0x610000, 0x2000),
    "secure_cfg": ("data", "nvs", 0x612000, 0x10000),
}


class LayoutTests(unittest.TestCase):
    def test_exact_contract(self):
        with (COMPILED or ROOT / "partitions_ota.csv").open(newline="", encoding="utf-8") as f:
            rows = list(csv.reader(line for line in f if line.strip()
                                   and not line.lstrip().startswith("#")))
        actual = {}
        for row in rows:
            self.assertEqual(len(row), 6)
            name, kind, subtype, offset, size, flags = map(str.strip, row)
            self.assertNotIn(name, actual)
            self.assertEqual(flags, "")
            actual[name] = (kind, subtype, number(offset), number(size))
        self.assertEqual(actual, EXPECTED)
        previous_end = 0x9000  # bootloader and partition table reserved
        for kind, _, start, size in sorted(actual.values(), key=lambda p: p[2]):
            self.assertGreaterEqual(start, previous_end)
            self.assertGreater(size, 0)
            self.assertEqual(start % (0x10000 if kind == "app" else 0x1000), 0)
            self.assertEqual(size % 0x1000, 0)
            previous_end = start + size
            self.assertLessEqual(previous_end, 0x1000000)
        self.assertEqual(0x1000000 - previous_end, 0x9DE000)

    def test_integrated_opt_in(self):
        profile = (ROOT / "sdkconfig.ota-integrated.defaults").read_text().splitlines()
        for flag in ("OTA_INTEGRATED", "SECURE_STORE_PROBE", "HTTPS_PROBE",
                     "POC_HANDOFF", "POC_LED", "POC_LCD", "POC_BUTTON", "POC_ARCHIVE_TEST"):
            self.assertIn("CONFIG_SMART_USB_" + flag + "=y", profile)
        legacy = (ROOT / "sdkconfig.defaults").read_text().splitlines()
        self.assertNotIn("CONFIG_SMART_USB_OTA_INTEGRATED=y", legacy)
        self.assertNotIn("CONFIG_SECURE_BOOT=y", profile)
        self.assertNotIn("CONFIG_NVS_ENCRYPTION=y", profile)

    def test_legacy_not_switched(self):
        defaults = (ROOT / "sdkconfig.defaults").read_text(encoding="utf-8")
        self.assertIn("CONFIG_PARTITION_TABLE_SINGLE_APP_LARGE=y", defaults.splitlines())
        self.assertNotIn("CONFIG_PARTITION_TABLE_CUSTOM=y", defaults.splitlines())
        self.assertNotIn("CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y", defaults.splitlines())


if __name__ == "__main__":
    unittest.main()
