import csv
from pathlib import Path
import re
import unittest
from unittest.mock import Mock, patch
import tempfile
from tools import acceptance as a

ROOT = Path(__file__).resolve().parents[1]


class PhaseOne(unittest.TestCase):
    def test_single_wake_requires_clean_standby(self):
        port = Mock(in_waiting=0)
        with patch("builtins.print"):
            port.readline.side_effect = [b"WAKE", b"TIMEOUT"]
            self.assertEqual(a.wake_once_trial(port)[1], "correct")
            for bad in (b"WAKE", b"CMD 1 FORWARD", b"REJECT"):
                port.readline.side_effect = [b"WAKE", bad]
                self.assertEqual(a.wake_once_trial(port)[1], "unexpected")

    def test_single_wake_miss_and_late_wake(self):
        port = Mock(in_waiting=0)
        with patch("builtins.print"), patch.object(a.time, "monotonic") as clock:
            clock.side_effect = [0, 5, 5, 7]
            self.assertEqual(a.wake_once_trial(port), ([], "no_wake"))
            clock.side_effect = [0, 5, 5, 6]
            port.readline.return_value = b"WAKE"
            self.assertEqual(a.wake_once_trial(port), (["WAKE"], "unexpected"))

    def test_commands_match_c_and_docs(self):
        source = (ROOT / "firmware/common/core.c").read_text(encoding="utf8")
        pairs = re.findall(r'\{(\d+), "([A-Z]+)"', source)
        self.assertEqual(pairs, [(str(k), v) for k, v in a.CODES.items()])
        readme = (ROOT / "README.md").read_text(encoding="utf8")
        for k, code in a.CODES.items():
            self.assertIn(f"| {a.WORDS[k]} | {code} | {k} |", readme)

    def test_partition_budget(self):
        end = 0x9000
        with (ROOT / "firmware/speech/partitions.csv").open() as f:
            rows = list(csv.reader(f, skipinitialspace=True))[1:]
        for name, kind, subtype, addr, size in rows:
            self.assertEqual(int(addr, 0), end)
            self.assertEqual(end % (65536 if kind == "app" else 4096), 0)
            end += int(size, 0)
        self.assertEqual(rows[-1][0], "model")
        self.assertEqual(end, 16 * 1024 * 1024)

    def test_default_pins_unassigned(self):
        k = (ROOT / "firmware/common/Kconfig.projbuild").read_text()
        self.assertEqual(k.count("default -1"), 3)
        for path in (ROOT / "firmware").glob("**/sdkconfig.defaults"):
            self.assertNotIn("CONFIG_CAR_", path.read_text())

    def test_events(self):
        port = Mock()
        for text, k in a.EVENTS.items():
            port.readline.return_value = (text + "\r\n").encode()
            self.assertEqual(a.read_event(port), k)
        for text in (b"CMD 1 STOP", b"CMD 0 NONE", b"E speech: HALT bad", b"SPEECH_READY"):
            port.readline.return_value = text
            with self.assertRaises(RuntimeError):
                a.read_event(port)

    def test_outcomes(self):
        for events, result in [
            ([], "no_wake"), (["WAKE", 1], "correct"), (["WAKE", 5], "wrong"),
            (["WAKE", "TIMEOUT"], "miss"), (["WAKE", "REJECT"], "miss"),
            ([1], "unexpected"), (["WAKE", 1, 1], "duplicate"),
            (["WAKE", "TIMEOUT", 1], "unexpected"),
        ]:
            self.assertEqual(a.classify(1, events), result)

    def test_simulated_session(self):
        port = Mock()
        port.readline.return_value = b"SPEECH_READY\n"
        with tempfile.TemporaryDirectory() as d, patch("builtins.input"), patch("builtins.print"), \
                patch.object(a, "trial", side_effect=lambda p, k: ["WAKE", k]):
            out = Path(d) / "test.csv"
            a.run(port, out, 10, 0)
            with out.open(encoding="utf-8-sig") as f:
                records = list(csv.DictReader(f))
            self.assertEqual(len(records), 50)
            self.assertTrue(all(r["result"] == "correct" for r in records))
            with self.assertRaises(FileExistsError):
                a.run(port, out, 1, 0)

    def test_custom_wake_prompt_and_result(self):
        port = Mock()
        port.readline.side_effect = [b"WAKE\n", b"CMD 1 FORWARD\n"]
        with patch("builtins.input") as prompt, patch("builtins.print"), \
                patch.object(a.time, "monotonic", side_effect=[0, 1, 1, 2, 2, 3]):
            events = a.trial(port, 1)
        self.assertIn("小车小车", prompt.call_args.args[0])
        self.assertEqual(a.classify(1, events), "correct")
        self.assertNotIn(6, a.CODES)

    def test_continuous(self):
        port = Mock()
        with patch("builtins.input"), patch("builtins.print"):
            port.readline.side_effect = [b"WAKE", b"CMD 1 FORWARD", b"CMD 3 LEFT",
                                         b"CMD 4 RIGHT", b"CMD 2 BACKWARD", b"CMD 5 STOP", b"TIMEOUT"]
            self.assertEqual(a.continuous_trial(port)[1], "correct")
            for bad in (b"WAKE", b"TIMEOUT", b"CMD 5 STOP"):
                port.readline.side_effect = [b"WAKE", b"CMD 1 FORWARD", bad]
                self.assertEqual(a.continuous_trial(port)[1], "unexpected")

    def test_series(self):
        port = Mock()
        with patch("builtins.input"), patch("builtins.print"):
            port.readline.side_effect = [b"WAKE", b"CMD 1 FORWARD", b"CMD 2 BACKWARD",
                                         b"CMD 3 LEFT", b"CMD 4 RIGHT", b"CMD 5 STOP", b"TIMEOUT"]
            records = []
            a.series_trial(port, [1, 2, 3, 4, 5], lambda *row: records.append(row))
            self.assertEqual(records, [(k, k, "correct") for k in range(1, 6)])
            port.readline.side_effect = [b"WAKE", b"CMD 3 LEFT", b"TIMEOUT"]
            self.assertFalse(a.series_trial(port, [1, 2, 3], lambda *row: records.append(row)))
            self.assertEqual(records[-2:], [(1, 3, "wrong"), (2, "TIMEOUT", "miss")])

    def test_series_run(self):
        port = Mock()
        port.readline.side_effect = [b"SPEECH_READY", b"WAKE", *[e.encode() for e in a.EVENTS], b"TIMEOUT"]
        with tempfile.TemporaryDirectory() as d, patch("builtins.input"), patch("builtins.print"), patch.object(a.random, "shuffle"):
            out = Path(d) / "series.csv"
            a.run(port, out, 1, 0, series=True)
            with out.open(encoding="utf-8-sig") as f:
                self.assertEqual([r["result"] for r in csv.DictReader(f)], ["correct"] * 5)

    def test_noise_only_requires_fresh_wake(self):
        for success in (True, False):
            port = Mock()
            type(port).in_waiting = property(lambda _, q=iter([4, 0]): next(q))
            port.readline.side_effect = [b"SPEECH_READY", b"CMD 1 FORWARD", b"WAKE", b"WAKE"]
            times = [0, 1, 2, 3, 302, 310, 311 if success else 331]
            with tempfile.TemporaryDirectory() as d, patch("builtins.input") as prompt, patch("builtins.print"), \
                    patch.object(a.time, "sleep"), patch.object(a.time, "monotonic", side_effect=times):
                out = Path(d) / "noise.csv"
                a.run(port, out, 10, 300, noise_only=True)
                with out.open(encoding="utf-8-sig") as f:
                    rows = list(csv.reader(f))[1:]
                self.assertEqual(prompt.call_count, 2)
                self.assertEqual(len(rows), 2)
                self.assertEqual(rows[0], ["noise", "300", "{1: 1}", "observed"])
                self.assertEqual(rows[1][-1], "verified" if success else "unverified")

    def test_extra_before_idle_preserves_scores_and_next_round(self):
        port = Mock()
        group = [b"WAKE", *[e.encode() for e in a.EVENTS]]
        port.readline.side_effect = [b"SPEECH_READY", *group, b"CMD 1 FORWARD", b"REJECT",
                                     b"TIMEOUT", *group, b"TIMEOUT"]
        with tempfile.TemporaryDirectory() as d, patch("builtins.input"), patch("builtins.print"), patch.object(a.random, "shuffle"):
            out = Path(d) / "extras.csv"
            a.run(port, out, 2, 0, series=True)
            with out.open(encoding="utf-8-sig") as f:
                rows = list(csv.reader(f))[1:]
            self.assertEqual(rows[5:7], [["1", "TIMEOUT", "1", "unexpected"],
                                         ["1", "TIMEOUT", "REJECT", "unexpected"]])
            self.assertEqual([r[3] for r in rows].count("correct"), 10)
            self.assertEqual(rows[-1][0], "2")

    def test_single_enter_and_stale_timeout(self):
        port = Mock()
        port.readline.side_effect = [b"SPEECH_READY", b"TIMEOUT", b"WAKE", *[e.encode() for e in a.EVENTS], b"TIMEOUT"]
        with tempfile.TemporaryDirectory() as d, patch("builtins.input") as prompt, patch("builtins.print"), patch.object(a.random, "shuffle"):
            a.run(port, Path(d) / "first.csv", 1, 0, series=True)
            self.assertEqual(prompt.call_count, 1)
