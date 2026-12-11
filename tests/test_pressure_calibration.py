import io
import tempfile
import time
import unittest
from pathlib import Path
from unittest.mock import Mock

from dashboard.pressure import PressureMonitor


class PressureCalibrationTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.path = Path(directory.name) / "calibration" / "pressure-levels.json"
        self.monitor = PressureMonitor(self.path)

    def use_sample(self, indexes):
        self.monitor.sample = {"indexes": indexes, "levels": [None] * 3}
        self.monitor.received_at = time.monotonic()

    def test_save_latest_value_and_reload_each_car(self):
        self.use_sample([12, 27, 43])
        self.assertEqual(self.monitor.save_stage(1, "green"), 12)
        self.assertEqual(self.monitor.save_stage(2, "green"), 27)
        self.use_sample([115, 27, 43])
        self.monitor.save_stage(1, "orange")
        self.use_sample([303, 27, 43])
        self.monitor.save_stage(1, "red")
        self.assertEqual(PressureMonitor(self.path).snapshot()["calibration"],
                         [{"green": 12, "orange": 115, "red": 303}, {"green": 27}, {}])
        self.assertEqual(self.monitor.snapshot()["zeroed"], [291, 0, None])

    def test_reject_stale_capture_and_reversed_color_order(self):
        with self.assertRaises(ValueError):
            self.monitor.save_stage(1, "green")
        self.use_sample([500, 0, 0])
        self.monitor.save_stage(1, "green")
        original = self.path.read_bytes()
        self.use_sample([200, 0, 0])
        with self.assertRaises(ValueError):
            self.monitor.save_stage(1, "red")
        self.assertEqual(self.path.read_bytes(), original)

    def test_rf1_sums_and_independent_color_boundaries(self):
        self.monitor.calibration = [{"green": 0, "orange": 306, "red": 500},
                                    {"green": 0, "orange": 300, "red": 606}, {"green": 0}]
        frames = "".join(f"RF1,{sequence},{100 * sequence},101,102,201,203,301,302,103,202,1023\n"
                         for sequence in range(5))
        process = Mock(stdout=io.StringIO(frames))
        self.monitor.process = process
        self.monitor._read(process)
        snapshot = self.monitor.snapshot()
        self.assertEqual(snapshot["indexes"], [306, 606, 1626])
        self.assertEqual(snapshot["peaks"], [306, 606, 1626])
        self.assertEqual(snapshot["levels"], ["orange", "red", None])
        self.assertEqual([call.args[0] for call in process.stdin.write.call_args_list],
                         ["RFL1,000\n"] * 4 + ["RFL1,AR0\n"])


if __name__ == "__main__":
    unittest.main()
