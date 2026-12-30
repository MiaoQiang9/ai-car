import unittest
from unittest.mock import Mock, patch

from tools.diagnostic_boot import wait_for_boot


class BootTest(unittest.TestCase):
    def boot(self, events):
        port = Mock()
        now = 0

        def read():
            nonlocal now
            now += 1
            return events.get(now, b"")

        port.readline.side_effect = read
        with patch("tools.diagnostic_boot.time.sleep"):
            wait_for_boot(port, lambda: now)
        return now

    def test_stale_ready_alone(self):
        with self.assertRaises(TimeoutError):
            self.boot({1: b"SPEECH_READY"})

    def test_reset_during_stabilization(self):
        self.assertEqual(self.boot({1: b"SPEECH_READY", 3: b"SPEECH_READY",
                                    4: b"rst:0x1", 7: b"SPEECH_READY"}), 9)

    def test_no_rom_banner_required(self):
        self.assertEqual(self.boot({4: b"SPEECH_READY"}), 6)

    def test_halt(self):
        with self.assertRaises(RuntimeError):
            self.boot({3: b"SPEECH_READY", 4: b"HALT audio"})
