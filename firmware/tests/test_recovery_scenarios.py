"""Synthetic recovery acceptance examples, NOT firmware recovery tests or FAT evidence."""
import unittest
from dataclasses import dataclass

@dataclass(frozen=True)
class Plan:
    month: str
    original_name: str
    original: bytes
    old_cumulative: bytes
    payload: bytes | None

    @property
    def expected(self):
        if self.payload is None:
            raise ValueError("missing payload, distinct from explicit zero results")
        return self.old_cumulative + self.payload

def collision_name(name, existing):
    stem, suffix = name.rsplit(".", 1)
    occupied = {value.casefold() for value in existing}
    candidate = name
    i = 1
    while candidate.casefold() in occupied:
        candidate = f"{stem}_{i:03}.{suffix}"
        i += 1
    return candidate

class RecoveryScenarios(unittest.TestCase):
    def setUp(self):
        self.plan = Plan("2026/12", "Report.csv", b"raw-A\nraw-B\n", b"header\nold\n", b"selected\n")

    def test_missing_and_explicit_empty_payload_are_distinct(self):
        with self.assertRaises(ValueError):
            Plan("2026/12", "a.csv", b"raw", b"header\n", None).expected
        self.assertEqual(Plan("2026/12", "a.csv", b"raw", b"header\n", b"").expected, b"header\n")

    def test_case_insensitive_collision(self):
        self.assertEqual(collision_name("Report.csv", ["REPORT.CSV", "report_001.CSV"]), "Report_002.csv")

    def test_month_fixed_after_midnight(self):
        # Retry occurs in a different month; immutable persisted destination is the oracle.
        retry_month = "2027/01"
        self.assertNotEqual(self.plan.month, retry_month)
        self.assertEqual(self.plan.month, "2026/12")

    def test_recovery_oracles_at_each_cut(self):
        p = self.plan
        # Model only: durable plan precedes destructive steps. Retry publishes
        # the same expected bytes, never appends to whichever version is found.
        for cut in range(5):
            with self.subTest(cut=cut):
                source = p.original if cut < 2 else None
                original = p.original if cut >= 1 else None
                cumulative = p.expected if cut >= 3 else p.old_cumulative
                if original is None:
                    self.assertEqual(source, p.original)
                    original = source
                self.assertEqual(original, p.original)
                source = None
                self.assertIn(cumulative, (p.old_cumulative, p.expected))
                cumulative = p.expected
                for _ in range(3):
                    self.assertEqual(cumulative, p.expected)
                self.assertEqual(cumulative.count(b"selected\n"), 1)
                self.assertIsNone(source)

    def test_conflicting_destination_is_not_validated(self):
        self.assertNotEqual(b"unrelated raw", self.plan.original)
        self.assertNotIn(b"foreign results", (self.plan.old_cumulative, self.plan.expected))

if __name__ == "__main__":
    unittest.main(verbosity=2)
