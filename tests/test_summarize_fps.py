import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "scripts"))
from summarize_fps import summarize


def row(t, n, fps, avg, p95, maximum, total, res="960x600"):
    return (
        f"t={t} n={n} res={res} avg_fps={fps} min_fps=10.0 "
        f"avg_ms={avg} p95_ms={p95} max_ms={maximum} total={total}"
    )


class SummaryTests(unittest.TestCase):
    def test_weighted_and_transition(self):
        rows = [
            "MARKER:SPLIT_ACTIVE",
            row(1.0, 100, 50.0, 20.0, 20.0, 30.0, 100),
            row(2.0, 20, 20.0, 50.0, 60.0, 210.0, 120),
        ]
        result, = summarize(rows)
        self.assertEqual(result["frames"], 120)
        self.assertEqual(result["approx_weighted_fps"], 40.0)
        self.assertEqual(result["estimated_sample_seconds"], 3.0)
        self.assertEqual(result["min_window_avg_fps"], 20.0)
        self.assertEqual(result["worst_window_p95_ms"], 60.0)
        self.assertEqual(result["max_frame_ms"], 210.0)

    def test_phase_and_resolution(self):
        results = summarize([
            row(1.0, 100, 50.0, 20.0, 20.0, 30.0, 100),
            "MARKER:TITLE",
            row(3.0, 100, 50.0, 20.0, 20.0, 30.0, 200, "1024x640"),
        ])
        self.assertEqual([x["phase"] for x in results], ["UNMARKED", "TITLE"])
        self.assertEqual(results[1]["resolution"], "1024x640")

    def test_invalid(self):
        for rows in ([], ["typo"], [
            row(1.0, 100, 50.0, 20.0, 20.0, 30.0, 100),
            row(3.0, 100, 50.0, 20.0, 20.0, 30.0, 300),
        ]):
            with self.subTest(rows=rows), self.assertRaises(ValueError):
                summarize(rows)

    def test_archived_samples(self):
        files = sorted((ROOT / "experiments/games/ittakestwo").glob("fsr_*_fps.log"))
        self.assertEqual(len(files), 4)
        for path in files:
            with self.subTest(path=path), path.open(encoding="utf-8") as log:
                active, = [x for x in summarize(log) if x["phase"] == "SPLIT_ACTIVE"]
                self.assertGreaterEqual(active["windows"], 7)
                self.assertLess(active["estimated_sample_seconds"], 30)
                self.assertGreater(active["max_frame_ms"], 16)


if __name__ == "__main__":
    unittest.main()
