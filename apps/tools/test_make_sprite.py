#!/usr/bin/env python3
"""Tests for make_sprite.py (host_api v2 phase 3, beta.26).

Run: python3 apps/tools/test_make_sprite.py
"""
import hashlib
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_sprite as ms  # noqa: E402

from PIL import Image  # noqa: E402


def png(path, size, pixels):
    img = Image.new("RGBA", size)
    img.putdata(pixels)
    img.save(path)
    return path


class Convert(unittest.TestCase):
    def test_deterministic_and_palette_order(self):
        with tempfile.TemporaryDirectory() as td:
            p = png(Path(td) / "a.png", (3, 1),
                    [(0, 0, 255, 255), (255, 0, 0, 255),
                     (0, 0, 255, 255)])
            data1, info1 = ms.png_to_mspr(p)
            data2, _ = ms.png_to_mspr(p)
            self.assertEqual(data1, data2)
            self.assertEqual(
                hashlib.sha256(data1).hexdigest(),
                hashlib.sha256(data2).hexdigest())
            # First-appearance order: blue before red.
            self.assertEqual(info1["palette"],
                             [ms.rgb565(0, 0, 255),
                              ms.rgb565(255, 0, 0)])
            _info, px = ms.decode_mspr(data1)
            self.assertEqual(px, [0, 1, 0])

    def test_alpha_threshold_1bit(self):
        with tempfile.TemporaryDirectory() as td:
            p = png(Path(td) / "a.png", (4, 1),
                    [(255, 0, 0, 0), (255, 0, 0, 127),
                     (255, 0, 0, 128), (255, 0, 0, 255)])
            data, _info = ms.png_to_mspr(p)
            _info, px = ms.decode_mspr(data)
            self.assertEqual(px, [255, 255, 0, 0])

    def test_rgb565_collapse_shares_palette(self):
        with tempfile.TemporaryDirectory() as td:
            # Differ only below RGB565 precision.
            p = png(Path(td) / "a.png", (2, 1),
                    [(255, 0, 0, 255), (248, 0, 0, 255)])
            _data, info = ms.png_to_mspr(p)
            self.assertEqual(len(info["palette"]), 1)

    def test_over_64_colors_rejected(self):
        with tempfile.TemporaryDirectory() as td:
            pixels = [((i % 32) * 8, (i // 32) * 64, 0, 255)
                      for i in range(65)]
            p = png(Path(td) / "a.png", (65, 1), pixels)
            with self.assertRaises(ValueError):
                ms.png_to_mspr(p)

    def test_frames_vertical_sheet(self):
        with tempfile.TemporaryDirectory() as td:
            p = png(Path(td) / "a.png", (2, 4),
                    [(255, 0, 0, 255)] * 4 + [(0, 255, 0, 255)] * 4)
            data, info = ms.png_to_mspr(p, frames=2)
            self.assertEqual((info["width"], info["height"],
                              info["frames"]), (2, 2, 2))
            _i, px = ms.decode_mspr(data)
            self.assertEqual(px, [0] * 4 + [1] * 4)
            data2, _ = ms.png_to_mspr(p, frame_height=2)
            self.assertEqual(data, data2)
            with self.assertRaises(ValueError):
                ms.png_to_mspr(p, frames=3)

    def test_caps(self):
        with tempfile.TemporaryDirectory() as td:
            wide = png(Path(td) / "w.png", (129, 1),
                       [(255, 0, 0, 255)] * 129)
            with self.assertRaises(ValueError):
                ms.png_to_mspr(wide)
            tall = png(Path(td) / "t.png", (1, 129),
                       [(255, 0, 0, 255)] * 129)
            with self.assertRaises(ValueError):
                ms.png_to_mspr(tall)  # frame height 129
            many = png(Path(td) / "m.png", (1, 17),
                       [(255, 0, 0, 255)] * 17)
            with self.assertRaises(ValueError):
                ms.png_to_mspr(many, frames=17)

    def test_fully_transparent(self):
        with tempfile.TemporaryDirectory() as td:
            p = png(Path(td) / "a.png", (2, 2), [(0, 0, 0, 0)] * 4)
            data, info = ms.png_to_mspr(p)
            self.assertEqual(len(info["palette"]), 1)
            _i, px = ms.decode_mspr(data)
            self.assertEqual(px, [255] * 4)


class Parse(unittest.TestCase):
    def good(self):
        return ms.encode_mspr(4, 3, 2,
                              [ms.rgb565(255, 0, 0),
                               ms.rgb565(0, 255, 0)],
                              [0, 255, 1, 1] * 6)

    def test_roundtrip(self):
        info, px = ms.decode_mspr(self.good())
        self.assertEqual((info["width"], info["height"],
                          info["frames"], info["decoded"]),
                         (4, 3, 2, 24))
        self.assertEqual(px, [0, 255, 1, 1] * 6)

    def test_rejects(self):
        good = self.good()
        cases = [b"", good[:15], good[:-1], good + b"\0",
                 b"XXXX" + good[4:]]
        for pos, val in ((4, 2), (5, 0), (5, 65), (6, 0), (6, 17),
                         (7, 1)):
            bad = bytearray(good)
            bad[pos] = val
            cases.append(bytes(bad))
        bad = bytearray(good)
        struct.pack_into("<H", bad, 8, 129)   # width over cap
        cases.append(bytes(bad))
        bad = bytearray(good)
        struct.pack_into("<I", bad, 12, 1)    # reserved nonzero
        cases.append(bytes(bad))
        bad = bytearray(good)
        bad[16 + 4] = 5                       # run overruns row
        cases.append(bytes(bad))
        bad = bytearray(good)
        bad[16 + 4] = 0                       # zero run
        cases.append(bytes(bad))
        bad = bytearray(good)
        bad[16 + 5] = 9                       # index outside palette
        cases.append(bytes(bad))
        for data in cases:
            info, err = ms.parse_mspr(data)
            self.assertIsNotNone(err, data[:16])

    def test_cli_convert_and_info(self):
        with tempfile.TemporaryDirectory() as td:
            src = png(Path(td) / "a.png", (2, 2),
                      [(255, 0, 0, 255)] * 4)
            out = Path(td) / "a.mspr"
            tool = Path(__file__).resolve().parent / "make_sprite.py"
            r = subprocess.run([sys.executable, str(tool), str(src),
                                str(out)], capture_output=True,
                               text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertIn("2x2", r.stdout)
            r = subprocess.run([sys.executable, str(tool), "--info",
                                str(out)], capture_output=True,
                               text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertIn("sha256=", r.stdout)


if __name__ == "__main__":
    unittest.main()
