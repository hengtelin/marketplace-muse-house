"""QEMU smoke harness: runner assertions and fixture generation.

The QEMU run itself is CI (qemu-smoke job); these host tests pin the
parts that must not silently rot: the log checker really fails on a
reboot loop / assert / low heap, and the otadata fixture CRC matches
the bootloader's esp_rom_crc32_le(UINT32_MAX, &ota_seq, 4).
"""
import importlib.util
import os
import struct
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def load(name):
    path = os.path.join(ROOT, "tools/qemu-smoke", name)
    spec = importlib.util.spec_from_file_location(name[:-3], path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


runner = load("run_qemu_smoke.py")
fixtures = load("make_fixtures.py")

GOOD = """
I boot: Loaded app from partition at offset 0x20000
I qemu_smoke: QEMU_SMOKE wizard setup_done=1
I qemu_smoke: QEMU_SMOKE wizard paired=1
I qemu_smoke: QEMU_SMOKE heap int=120K largest=90K
I qemu_smoke: QEMU_SMOKE PASS
"""


class RunnerCheck(unittest.TestCase):
    def test_good_log_passes(self):
        self.assertEqual(runner.check(GOOD, "old-data"), [])

    def test_reboot_loop_fails(self):
        log = GOOD + "\nI boot: Loaded app from partition at offset 0x20000\n"
        self.assertTrue(any("booted 2" in f
                            for f in runner.check(log, "old-data")))

    def test_assert_fails(self):
        log = GOOD + "\nassert failed: cache_utils.c:126\n"
        self.assertTrue(runner.check(log, "old-data"))

    def test_low_heap_fails(self):
        log = GOOD.replace("int=120K largest=90K", "int=10K largest=4K")
        self.assertTrue(any("heap" in f
                            for f in runner.check(log, "old-data")))

    def test_missing_marker_fails(self):
        self.assertTrue(runner.check(GOOD, "ota-pending"))


class Fixtures(unittest.TestCase):
    def test_otadata_entry(self):
        img = fixtures.otadata_image(1)  # PENDING_VERIFY
        self.assertEqual(len(img), 0x2000)
        seq, = struct.unpack("<I", img[:4])
        state, crc = struct.unpack("<II", img[24:32])
        self.assertEqual(seq, 1)
        self.assertEqual(state, 1)
        self.assertEqual(crc, fixtures.crc32_le(0xFFFFFFFF, img[:4]))
        self.assertEqual(img[0x1000:0x1004], b"\xff" * 4)

    def test_old_data_carries_old_markers(self):
        rows = fixtures.FIXTURES["old-data"]
        self.assertIn(("homehub", "intro_seen", "string", "1"), rows)
        self.assertIn(("homehub", "wifi_setup_done", "string", "1"), rows)


if __name__ == "__main__":
    unittest.main()
