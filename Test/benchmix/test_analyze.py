"""Exercise the analyzer with complete PCM and altered guest counter records."""

from contextlib import redirect_stdout
import io
from pathlib import Path
import struct
import tempfile
import unittest

from analyze import check_run


def fixture_pcm():
    # The guest's four voices, advanced independently of analyze.py's oracle.
    wave = (0, 24, 45, 59, 64, 59, 45, 24, 0, -24, -45, -59, -64, -59, -45, -24)
    phases = [0, 0, 0, 0]
    increments = [frequency * 65536 // 22050 for frequency in (8000, 11025, 16000, 20000)]
    data = bytearray()
    for _ in range(2048):
        a, b, c, d = (wave[phase // 65536 % 16] for phase in phases)
        data.extend(struct.pack(">hh", 8 * a + 6 * b + 2 * c, 2 * b + 6 * c + 8 * d))
        phases = [phase + step for phase, step in zip(phases, increments)]
    return data


class AnalyzeTest(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.directory = Path(temporary.name)
        pcm = fixture_pcm()
        for mode in (7, 8):
            (self.directory / f"benchmix{mode}.pcm").write_bytes(pcm)
        # CASE: mode, voices, rate, idle/playing work, output/nonzero counts,
        # EClock frequency, first-output delay and maximum gap.
        self.cases = [[mode, 4, 22050, 9000, 6000, 27, 27, 709379, 200, 14000]
                      for mode in (0x20007, 0x20008)]
        # PROF: pre/mix counts, pre/mix/output ticks, capture metadata,
        # calibration ticks/trials, flags, eight optional scratch fields, skips.
        # Paula CONVERT_PRE can call its mixer repeatedly to fill a buffer.
        self.profiles = [[25, 27, 100000, 90000, 10000, 8192, 3, 440,
                          640, 64, 0] + [0] * 8 + [0] for _ in self.cases]

    def analyze(self):
        lines = []
        for case, profile in zip(self.cases, self.profiles):
            for label, fields in (("CASE", case), ("PROF", profile)):
                lines.append(label + " " + " ".join(f"{field:08X}" for field in fields))
        lines.append("PASS probe")
        (self.directory / "measure.log").write_text("\n".join(lines) + "\n")
        output = io.StringIO()
        with redirect_stdout(output):
            check_run(self.directory)
        return output.getvalue()

    def test_valid_prefill_and_single_mix_per_timer(self):
        for calls in (25, 26, 27):
            with self.subTest(mixer_calls=calls):
                for case, profile in zip(self.cases, self.profiles):
                    case[5] = case[6] = profile[1] = calls
                summary = self.analyze()
                self.assertIn("mode=20007", summary)
                self.assertIn("mode=20008", summary)
                self.assertEqual(summary.count("skips=0"), 2)

    def test_one_or_two_skips_hidden_by_prefill_are_rejected(self):
        for skips in (1, 2):
            with self.subTest(skips=skips):
                # Captured PCM stays correct; prefill still makes mix >= pre.
                self.profiles[0][19] = skips
                self.profiles[0][1] = self.cases[0][5] = self.cases[0][6] = 27 - skips
                with self.assertRaisesRegex(ValueError, "PreTimer skipped"):
                    self.analyze()

    def test_output_must_match_mixer_count(self):
        for output_count in (26, 28):
            with self.subTest(output_count=output_count):
                self.cases[0][5] = self.cases[0][6] = output_count
                with self.assertRaisesRegex(ValueError, "output count"):
                    self.analyze()

    def test_each_output_buffer_must_be_nonzero(self):
        self.cases[0][6] -= 1
        with self.assertRaisesRegex(ValueError, "silent output"):
            self.analyze()

    def test_mixer_cannot_lag_successful_pretimers(self):
        self.profiles[0][0] = 28
        with self.assertRaisesRegex(ValueError, "fewer mixer calls"):
            self.analyze()

    def test_zero_required_counters_are_rejected(self):
        for fields, indices in ((self.cases[0], range(2, 10)),
                                (self.profiles[0], range(10))):
            for index in indices:
                with self.subTest(record="CASE" if fields is self.cases[0] else "PROF",
                                  index=index):
                    original = fields[index]
                    fields[index] = 0
                    with self.assertRaisesRegex(ValueError, "zero workload/timing"):
                        self.analyze()
                    fields[index] = original

    def test_missing_fields_are_rejected(self):
        for records in (self.cases, self.profiles):
            with self.subTest(record="CASE" if records is self.cases else "PROF"):
                original = records[0]
                records[0] = original[:-1]
                with self.assertRaisesRegex(ValueError, "complete CASE/PROF"):
                    self.analyze()
                records[0] = original

    def test_duplicate_mode_is_rejected(self):
        for mode in (0x20007, 0x20008):
            with self.subTest(mode=mode):
                self.cases[0][0] = self.cases[1][0] = mode
                with self.assertRaisesRegex(ValueError, "one normal and one fast"):
                    self.analyze()

    def test_missing_mode_is_rejected(self):
        self.cases.pop()
        self.profiles.pop()
        with self.assertRaisesRegex(ValueError, "complete CASE/PROF"):
            self.analyze()


if __name__ == "__main__":
    unittest.main()
