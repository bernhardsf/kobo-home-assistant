"""Check the reader report against synthetic intervals only."""
import io
import json
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import battery_report as battery


class BatteryReport(unittest.TestCase):
    def test_report(self):
        with tempfile.TemporaryDirectory() as tmp:
            settings = Path(tmp)

            def sample(mode, minutes, loss, quality="ok"):
                return json.dumps({"mode": mode, "ms": minutes * 60000, "from": 70,
                                   "to": 70 - loss, "quality": quality}) + "\n"

            (settings / (battery.LOG + ".1")).write_text(sample("E", 30, 0))
            (settings / battery.LOG).write_text(
                sample("E", 15, 3) + sample("B", 10, 2) + sample("eco-idle", 120, 1)
                + sample("sleep", 240, 2) + sample("P", 10, 2, "cable")
                + sample("E", 50, 8, "powered") + sample("E", 5, -1) + '{"mode":')
            times, losses, skipped = battery.summarize(settings)
            self.assertEqual(times["E"], 45 * 60000)
            self.assertEqual(losses["E"], 3)
            self.assertEqual(skipped, {"excluded": 2, "invalid": 2})
            out = io.StringIO()
            with redirect_stdout(out):
                battery.report(settings)
            rows = [row.split()[-1] for row in out.getvalue().splitlines()[1:6]]
            self.assertEqual(rows, ["—", "—", "4.00", "—", "0.50"])


if __name__ == "__main__":
    unittest.main()
