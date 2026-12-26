#!/usr/bin/env python3
"""Tests for validate_apps.py (host_api v2 phases 2-4,
beta.25-27, plus the beta.28 avatar action pack).

Run: python3 -m unittest apps.tools.test_validate_apps
or:  python3 apps/tools/test_validate_apps.py
"""
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import validate_apps as v  # noqa: E402
from make_sprite import encode_mspr, rgb565  # noqa: E402


def atlas(cps):
    out = (b"MGLY" + bytes([1, 16, 16, 0])
           + struct.pack("<H", len(cps)) + b"\0" * 6)
    for cp in sorted(cps):
        out += struct.pack("<I", cp) + b"\xff" * 32
    return out


def make_app(root, app_id="testapp", manifest=None, code=None,
             glyphs=None, extra_files=(), sprites=None):
    app = Path(root) / app_id
    app.mkdir(parents=True)
    m = {"id": app_id, "name": "Test", "version": "0.1.0",
         "author": "test", "description": "Test app.",
         "entry": "main.lua", "host_api": 2,
         "features": ["text2"], "permissions": []}
    if manifest:
        m.update(manifest)
    (app / "manifest.json").write_text(json.dumps(m))
    (app / "main.lua").write_text(
        code if code is not None
        else 'function frame(dt) host.text2(0,0,"你好",0xFFFFFF,1) end\n')
    if glyphs is not None:
        (app / "assets").mkdir(exist_ok=True)
        (app / "assets" / "glyphs.mgly").write_bytes(glyphs)
    if sprites:
        (app / "assets").mkdir(exist_ok=True)
        for name, data in sprites.items():
            (app / "assets" / f"{name}.mspr").write_bytes(data)
    for rel in extra_files:
        p = app / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(b"x")
    return app


NIHAO = [ord(c) for c in "你好"]


def hero_mspr():
    return encode_mspr(2, 2, 1, [rgb565(255, 0, 0)], [0, 255, 255, 0])


class LiteralScan(unittest.TestCase):
    def test_short_long_and_escapes(self):
        src = (
            '-- host.sprite in a comment, "假" too\n'
            'local a = "你好\\u{4e16}\\xE7\\x95\\x8C"\n'
            "local b = 'it\\'s \\228\\189\\160'\n"
            'local c = [[长字符串 host.avatar]]\n'
            'local d = [==[嵌套 ]] 仍在字符串]==]\n'
            '--[[ 长注释 "引" ]]\n'
            'function frame(dt) host.text2(0,0,a,0,1) end\n')
        literals, stripped = v.lua_string_literals(src)
        cps = v.glyph_codepoints(literals)
        for ch in "你好世界长字符串嵌套仍在":
            self.assertIn(ord(ch), cps, ch)
        self.assertNotIn(ord("假"), cps)   # comment, not a literal
        self.assertNotIn(ord("引"), cps)   # long comment
        self.assertNotIn("host.sprite", stripped)
        self.assertNotIn("host.avatar", stripped)
        self.assertIn("host.text2", stripped)

    def test_atlas_parse(self):
        have, err = v.parse_glyph_atlas(atlas(NIHAO))
        self.assertIsNone(err)
        self.assertEqual(have, set(NIHAO))
        for bad in (b"", b"MGLY", atlas(NIHAO)[:-1],
                    atlas([0x41]), atlas([0xD800]),
                    atlas([0x110000]), b"X" + atlas(NIHAO)[1:]):
            have, err = v.parse_glyph_atlas(bad)
            self.assertIsNotNone(err, bad[:8])
        unsorted = (b"MGLY" + bytes([1, 16, 16, 0])
                    + struct.pack("<H", 2) + b"\0" * 6
                    + struct.pack("<I", NIHAO[1]) + b"\0" * 32
                    + struct.pack("<I", NIHAO[0]) + b"\0" * 32)
        self.assertIsNotNone(v.parse_glyph_atlas(unsorted)[1])
        oversize = atlas(range(0x4E00, 0x4E00 + 2000))
        self.assertIsNotNone(v.parse_glyph_atlas(oversize)[1])


class Check(unittest.TestCase):
    def check(self, **kw):
        with tempfile.TemporaryDirectory() as td:
            return v.check(make_app(td, **kw))

    def test_text2_app_with_atlas_ok(self):
        r = self.check(glyphs=atlas(NIHAO))
        self.assertEqual(r["errors"], [])
        paths = [f["path"] for f in r["files"]]
        self.assertEqual(paths, ["assets/glyphs.mgly", "main.lua",
                                 "manifest.json"])
        self.assertEqual(r["features"], ["text2"])

    def test_missing_glyph_is_error(self):
        r = self.check(glyphs=atlas(NIHAO[:1]))
        self.assertTrue(any("missing" in e for e in r["errors"]),
                        r["errors"])

    def test_no_atlas_is_error(self):
        r = self.check()
        self.assertTrue(any("glyphs.mgly" in e for e in r["errors"]),
                        r["errors"])

    def test_manifest_strings_covered(self):
        r = self.check(
            manifest={"strings": ["世界"]},
            glyphs=atlas(NIHAO + [ord(c) for c in "世界"]))
        self.assertEqual(r["errors"], [])
        r = self.check(manifest={"strings": ["世界"]},
                       glyphs=atlas(NIHAO))
        self.assertTrue(any("missing" in e for e in r["errors"]))

    def test_text2_in_host_api1_rejected(self):
        r = self.check(manifest={"host_api": 1, "features": []},
                       glyphs=atlas(NIHAO))
        self.assertTrue(any("host_api 2" in e for e in r["errors"]),
                        r["errors"])

    def test_text2_feature_must_be_declared(self):
        r = self.check(manifest={"features": []},
                       glyphs=atlas(NIHAO))
        self.assertTrue(any("text2" in e for e in r["errors"]),
                        r["errors"])

    def test_avatar_feature_accepted(self):
        # beta.27: avatar ships; declaring it without using it
        # warns (unused feature + no cast), never errors.
        r = self.check(manifest={"features": ["avatar"]},
                       code="function frame(dt) host.clear(0) end\n")
        self.assertEqual(r["errors"], [])

    def test_ascii_text2_needs_no_atlas(self):
        r = self.check(
            code='function frame(dt) host.text2(0,0,"hi",0,1) '
                 'host.text_width("hi") end\n')
        self.assertEqual(r["errors"], [])

    def test_extra_files_rejected(self):
        # An undeclared .mspr is an assets-match error now.
        r = self.check(glyphs=atlas(NIHAO),
                       sprites={"hero": hero_mspr()})
        self.assertTrue(any("not declared" in e for e in r["errors"]),
                        r["errors"])
        r = self.check(glyphs=atlas(NIHAO),
                       extra_files=["assets/hero.png"])
        self.assertTrue(any("must contain" in e for e in r["errors"]))
        r = self.check(glyphs=atlas(NIHAO),
                       extra_files=["assets/sub/hero.mspr"])
        self.assertTrue(any("assets/" in e for e in r["errors"]),
                        r["errors"])
        r = self.check(glyphs=atlas(NIHAO), extra_files=["notes.txt"])
        self.assertTrue(any("must contain" in e for e in r["errors"]))

    def test_strings_shape(self):
        r = self.check(manifest={"strings": "你好"},
                       glyphs=atlas(NIHAO))
        self.assertTrue(any("strings" in e for e in r["errors"]))
        r = self.check(manifest={"features": [], "strings": ["你"]},
                       code="function frame(dt) host.clear(0) end\n")
        self.assertTrue(any("strings" in e for e in r["errors"]))

    def test_v1_app_unchanged(self):
        r = self.check(
            manifest={"host_api": 1, "features": []},
            code='function frame(dt) host.text(0,0,"hi",0,1) end\n')
        self.assertEqual(r["errors"], [])
        self.assertEqual([f["path"] for f in r["files"]],
                         ["main.lua", "manifest.json"])

    def test_unused_glyph_warns(self):
        r = self.check(glyphs=atlas(NIHAO + [ord("世")]))
        self.assertEqual(r["errors"], [])
        self.assertTrue(any("unused" in w for w in r["warnings"]))


SPRITE_CODE = ('function frame(dt) host.sprite("hero", 0, 0) '
               'host.sprite_size("hero") end\n')
SPRITE_MANIFEST = {"features": ["sprites"], "assets": ["hero"]}


class Sprites(unittest.TestCase):
    def check(self, **kw):
        kw.setdefault("manifest", dict(SPRITE_MANIFEST))
        kw.setdefault("code", SPRITE_CODE)
        kw.setdefault("sprites", {"hero": hero_mspr()})
        with tempfile.TemporaryDirectory() as td:
            return v.check(make_app(td, **kw))

    def test_sprite_app_ok_catalog_files(self):
        r = self.check()
        self.assertEqual(r["errors"], [])
        self.assertEqual([f["path"] for f in r["files"]],
                         ["assets/hero.mspr", "main.lua",
                          "manifest.json"])
        self.assertEqual(r["features"], ["sprites"])

    def test_declared_missing_and_undeclared_file(self):
        r = self.check(sprites={})
        self.assertTrue(any("missing files" in e
                            for e in r["errors"]), r["errors"])
        r = self.check(sprites={"hero": hero_mspr(),
                                "extra": hero_mspr()})
        self.assertTrue(any("not declared" in e
                            for e in r["errors"]), r["errors"])

    def test_feature_assets_require_each_other(self):
        r = self.check(manifest={"features": [], "assets": ["hero"]})
        self.assertTrue(any("sprites" in e for e in r["errors"]))
        r = self.check(manifest={"features": ["sprites"]},
                       sprites={})
        self.assertTrue(any("assets is empty" in e
                            for e in r["errors"]), r["errors"])

    def test_asset_id_rules(self):
        for bad in (["../evil"], ["Hero"], ["a" * 25], [""],
                    ["hero", "hero"],
                    [f"s{i}" for i in range(25)]):
            r = self.check(manifest={"features": ["sprites"],
                                     "assets": bad})
            self.assertTrue(r["errors"], bad)

    def test_sprite_in_host_api1_rejected(self):
        r = self.check(manifest={"host_api": 1, "features": [],
                                 "assets": []})
        self.assertTrue(any("host_api 2" in e for e in r["errors"]),
                        r["errors"])

    def test_sprite_feature_must_be_declared(self):
        r = self.check(manifest={"features": [], "assets": []},
                       sprites={})
        self.assertTrue(any("sprites" in e for e in r["errors"]),
                        r["errors"])

    def test_literal_name_must_be_declared(self):
        r = self.check(
            code='function frame(dt) host.sprite("villain", 0, 0) '
                 'end\n')
        self.assertTrue(any("villain" in e for e in r["errors"]),
                        r["errors"])
        # In a comment it does not count.
        r = self.check(code='-- host.sprite("villain", 0, 0)\n'
                            + SPRITE_CODE)
        self.assertEqual(r["errors"], [])

    def test_dynamic_name_warns_not_errors(self):
        r = self.check(
            code='function frame(dt) local n = "hero" '
                 'host.sprite(n, 0, 0) end\n')
        self.assertEqual(r["errors"], [])
        self.assertTrue(any("dynamic" in w for w in r["warnings"]))

    def test_corrupt_mspr_rejected(self):
        good = hero_mspr()
        for bad in (b"XXXX" + good[4:], good[:-1], good + b"\0"):
            r = self.check(sprites={"hero": bad})
            self.assertTrue(any("hero.mspr" in e
                                for e in r["errors"]), r["errors"])

    def test_total_assets_cap(self):
        # Checkerboard 128x128x16: valid .mspr, RLE ~512 KiB+.
        px = [(x + y) % 2 for y in range(128 * 16)
              for x in range(128)]
        big = encode_mspr(128, 128, 16,
                          [rgb565(255, 0, 0), rgb565(0, 255, 0)], px)
        self.assertGreater(len(big), 512 * 1024)
        r = self.check(sprites={"hero": big})
        self.assertTrue(any("total assets" in e
                            for e in r["errors"]), r["errors"])

    def test_glyphs_and_sprites_together(self):
        r = self.check(
            manifest={"features": ["text2", "sprites"],
                      "assets": ["hero"]},
            code='function frame(dt) host.text2(0,0,"你好",0,1) '
                 'host.sprite("hero", 0, 20) end\n',
            glyphs=atlas(NIHAO))
        self.assertEqual(r["errors"], [])


AVATAR_CODE = ('function frame(dt) '
               'host.avatar("player", 80, 170, 100, "idle", 0) '
               'host.avatar("ana", 220, 170, 100, "wave", 0, true, 1) '
               'local l = host.avatar_list() end\n')
AVATAR_MANIFEST = {"features": ["avatar"],
                   "avatar_cast": ["player", "ana"]}


class Avatar(unittest.TestCase):
    def check(self, **kw):
        kw.setdefault("manifest", dict(AVATAR_MANIFEST))
        kw.setdefault("code", AVATAR_CODE)
        with tempfile.TemporaryDirectory() as td:
            return v.check(make_app(td, **kw))

    def test_avatar_app_ok_catalog_cast(self):
        r = self.check()
        self.assertEqual(r["errors"], [])
        self.assertEqual(r["features"], ["avatar"])
        self.assertEqual(r["avatar_cast"], ["player", "ana"])

    def test_cast_rules(self):
        for bad in (["player", "player"], ["../evil"], ["Ana"],
                    ["a" * 32], [""],
                    ["player", "ana", "girl", "mapupu", "sketchy"]):
            r = self.check(manifest={"features": ["avatar"],
                                     "avatar_cast": bad})
            self.assertTrue(r["errors"], bad)
        r = self.check(manifest={"features": [],
                                 "avatar_cast": ["player"]})
        self.assertTrue(any("avatar_cast" in e
                            for e in r["errors"]), r["errors"])

    def test_no_cast_warns_not_errors(self):
        r = self.check(manifest={"features": ["avatar"]})
        self.assertEqual(r["errors"], [])
        self.assertTrue(any("avatar_cast" in w
                            for w in r["warnings"]), r["warnings"])
        self.assertNotIn("avatar_cast", r)

    def test_avatar_in_host_api1_rejected(self):
        r = self.check(manifest={"host_api": 1, "features": []})
        self.assertTrue(any("host_api 2" in e for e in r["errors"]),
                        r["errors"])

    def test_avatar_feature_must_be_declared(self):
        r = self.check(manifest={"features": []})
        self.assertTrue(any("avatar" in e for e in r["errors"]),
                        r["errors"])

    def test_literal_action_whitelist(self):
        for action in sorted(v.AVATAR_ACTIONS):
            r = self.check(
                code='function frame(dt) host.avatar("player", '
                     f'80, 170, 100, "{action}", 0) end\n')
            self.assertEqual(r["errors"], [], action)
        for action in ("fly", "dance2", "lie"):
            r = self.check(
                code='function frame(dt) host.avatar("player", '
                     f'80, 170, 100, "{action}", 0) end\n')
            self.assertTrue(any("whitelist" in e
                                for e in r["errors"]),
                            (action, r["errors"]))

    def test_literal_who_must_be_in_cast(self):
        r = self.check(
            code='function frame(dt) host.avatar("girl", 80, 170, '
                 '100, "idle", 0) end\n')
        self.assertTrue(any("girl" in e and "avatar_cast" in e
                            for e in r["errors"]), r["errors"])
        # In a comment it does not count.
        r = self.check(code='-- host.avatar("girl", 0, 0, 1, '
                            '"sit", 0)\n' + AVATAR_CODE)
        self.assertEqual(r["errors"], [])

    def test_dynamic_who_action_warns(self):
        r = self.check(
            code='function frame(dt) local who, act = "ana", '
                 '"wave" host.avatar(who, 80, 170, 100, act, 0) '
                 'end\n')
        self.assertEqual(r["errors"], [])
        self.assertTrue(any("dynamic" in w for w in r["warnings"]))

    def test_beta28_actions_accepted(self):
        self.assertEqual(len(v.AVATAR_ACTIONS), 22)
        self.assertEqual(len(v.AVATAR_ACTIONS_BETA28), 12)
        for action in sorted(v.AVATAR_ACTIONS_BETA28):
            r = self.check(
                code='local acts = {} if host.avatar_actions '
                     'then for _, a in '
                     'ipairs(host.avatar_actions()) do '
                     'acts[a] = true end end '
                     'function frame(dt) host.avatar("player", '
                     f'80, 170, 100, "{action}", 0) end\n')
            self.assertEqual(r["errors"], [], action)
            self.assertFalse(any("avatar_actions" in w
                                 for w in r["warnings"]),
                             (action, r["warnings"]))

    def test_beta28_action_without_guard_warns(self):
        r = self.check(
            code='function frame(dt) host.avatar("player", 80, '
                 '170, 100, "water", 0) end\n')
        self.assertEqual(r["errors"], [])
        self.assertTrue(any("water" in w
                            and "avatar_actions" in w
                            and "beta.27" in w
                            for w in r["warnings"]), r["warnings"])
        # A comment mention is not a guard.
        r = self.check(
            code='-- host.avatar_actions guard TODO\n'
                 'function frame(dt) host.avatar("player", 80, '
                 '170, 100, "sit", 0) end\n')
        self.assertTrue(any("avatar_actions" in w
                            for w in r["warnings"]), r["warnings"])
        # Beta.27 actions never warn.
        r = self.check()
        self.assertFalse(any("avatar_actions" in w
                             for w in r["warnings"]), r["warnings"])

    def test_avatar_actions_feature_mapping(self):
        code = ('function frame(dt) local a = '
                'host.avatar_actions() end\n')
        r = self.check(code=code)
        self.assertEqual(r["errors"], [])
        r = self.check(manifest={"features": []}, code=code)
        self.assertTrue(any("avatar_actions" in e
                            and "avatar" in e
                            for e in r["errors"]), r["errors"])
        r = self.check(manifest={"host_api": 1, "features": []},
                       code=code)
        self.assertTrue(any("host_api 2" in e
                            for e in r["errors"]), r["errors"])

    def test_prop_literal_catalog(self):
        for prop in sorted(v.AVATAR_PROPS) + [""]:
            r = self.check(
                code='function frame(dt) host.avatar("player", '
                     '80, 170, 100, "idle", 0, false, 0, '
                     f'"{prop}") end\n')
            self.assertEqual(r["errors"], [], prop)
        r = self.check(
            code='function frame(dt) host.avatar("player", 80, '
                 '170, 100, "water", 0, false, 0, "sword") '
                 'end\n')
        self.assertTrue(any("sword" in e and "can" in e
                            and "hammer" in e
                            for e in r["errors"]), r["errors"])

    def test_prop_dynamic_warns_not_errors(self):
        r = self.check(
            code='function frame(dt) local p = "can" '
                 'host.avatar("player", 80, 170, 100, "water", '
                 '0, false, 0, p) end\n')
        self.assertEqual(r["errors"], [])
        self.assertTrue(any("dynamic" in w and "prop" in w
                            for w in r["warnings"]), r["warnings"])

    def test_sprite_prop_declared_and_undeclared(self):
        manifest = {"features": ["avatar", "sprites"],
                    "avatar_cast": ["player"],
                    "assets": ["hero"]}
        code = ('function frame(dt) host.avatar("player", 80, '
                '170, 100, "carry", 0, false, 0, '
                '"sprite:hero") end\n')
        r = self.check(manifest=manifest, code=code,
                       sprites={"hero": hero_mspr()})
        self.assertEqual(r["errors"], [])
        # Drawn via the prop: no "declared but never drawn".
        self.assertFalse(any("never drawn" in w
                             for w in r["warnings"]),
                         r["warnings"])
        r = self.check(
            manifest=manifest,
            code=code.replace("sprite:hero", "sprite:villain"),
            sprites={"hero": hero_mspr()})
        self.assertTrue(any("villain" in e
                            for e in r["errors"]), r["errors"])
        # sprite: prop without the sprites feature errors too.
        r = self.check(code=code)
        self.assertTrue(any("sprites" in e
                            for e in r["errors"]), r["errors"])

    def test_sd_who_without_cast_warns(self):
        r = self.check(
            manifest={"features": ["avatar"]},
            code='function frame(dt) host.avatar("bangboo", 80, '
                 '170, 100, "idle", 0) end\n')
        self.assertEqual(r["errors"], [])
        self.assertTrue(any("bangboo" in w for w in r["warnings"]))


if __name__ == "__main__":
    unittest.main()
