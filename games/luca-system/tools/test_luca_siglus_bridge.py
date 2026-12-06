import csv
from pathlib import Path
import tempfile
import unittest

from luca_siglus_bridge import bridge, EXPORT_COLUMNS, read_siglus


class BridgeTest(unittest.TestCase):
    def test_unique_only_and_review(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            source = root / "luca.tsv"
            siglus = root / "siglus"
            siglus.mkdir()
            with source.open("w", encoding="utf-8", newline="") as f:
                writer = csv.writer(f, delimiter="\t")
                writer.writerow(EXPORT_COLUMNS)
                for i, text in enumerate(("Hello", "Repeat", "Repeat", "Nearby", "Only")):
                    writer.writerow([1, i * 8, 0, "MESSAGE", "scene".encode().hex(),
                                     text.encode().hex(), "old".encode().hex()])
            (siglus / "scene.ss.txt").write_text(
                "○0000000001○Hello\n●0000000001●Bonjour\n"
                "○0000000002○Repeat\n●0000000002●Encore\n"
                "○0000000003○Near by\n●0000000003●Proche\n",
                encoding="utf-8")
            count, _ = bridge(source, siglus, root / "result")
            self.assertEqual(count, 1)
            with (root / "result/edits.tsv").open(encoding="utf-8") as f:
                rows = list(csv.DictReader(f, delimiter="\t"))
            self.assertEqual(bytes.fromhex(rows[0]["target_hex"]).decode(), "Bonjour")
            self.assertEqual(bytes.fromhex(rows[0]["current_hex"]).decode(), "old")
            self.assertEqual(rows[0]["field"], "0")
            with (root / "result/review.tsv").open(encoding="utf-8") as f:
                statuses = [r["status"] for r in csv.DictReader(f, delimiter="\t")]
            self.assertIn("ambiguous", statuses)
            self.assertIn("review-fuzzy", statuses)
            self.assertIn("luca-only", statuses)
            self.assertIn("siglus-unmatched", statuses)
            with self.assertRaises(ValueError):
                bridge(source, siglus, root / "result")

    def test_duplicate_marker_rejected(self):
        with tempfile.TemporaryDirectory() as tmp:
            p = Path(tmp) / "s.ss.txt"
            p.write_text("○0000000001○a\n○0000000001○b\n", encoding="utf-8")
            with self.assertRaises(ValueError):
                read_siglus(p)


if __name__ == "__main__":
    unittest.main()
