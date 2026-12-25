#!/usr/bin/env python3
"""Validate Lua apps in apps/<id>/ and (re)generate apps/catalog.json.

This is the PR gate for the repo apps/ folder: an app that fails here
never reaches the catalog the gadget downloads from. It is a lint, not
a proof -- the real gate is human review of the readable Lua source
(see ../README.md and ../../docs/design/lua-apps.md). The firmware
sandbox (no io/os/package/debug libraries loaded at all, host table
whitelist) is what enforces these rules on device.

Rules (host_api 1 and 2 phase 1; no permissions exist yet):
  - folder name == manifest id (lowercase [a-z0-9-], <= 32 chars),
    entry is main.lua, host_api is 1 or 2 (the minimum API the app
    needs; v1 apps run unchanged on v2 firmware), version is X.Y.Z
  - permissions must be [] (neither v1 nor v2 has a network / file /
    settings / send-to-Muse host API, so there is nothing to grant)
  - v2-only calls (host.touch / host.tap / host.clock) in a
    host_api 1 manifest are rejected: declare host_api 2 instead of
    guarding with `if host.touch` (the beta.23 host.swipe guard is
    frozen history, not a pattern to repeat). Old firmware then
    refuses a v2 app plainly instead of half-running it.
  - optional features[] must declare a superset of the features the
    code actually uses (touch/tap -> "touch", clock -> "clock").
    Future feature names ("sprites", "text2", "avatar") are
    recognized so manifests/catalogs do not need a format change
    when those phases land, but they have no host calls yet, so
    declaring one today is an unused-declaration warning, as is
    declaring "touch"/"clock" without calling it. Warnings do not
    fail validation and are not written to the catalog.
  - exactly two files per app: manifest.json + main.lua
  - main.lua <= 256 KiB, plain-text source (never bytecode)
  - no forbidden globals: io, os, package, debug, load, loadstring,
    loadfile, require, dofile, _G, getfenv, setfenv, getmetatable,
    setmetatable, rawget, rawset
  - only host.* calls from the whitelist for the declared host_api,
    and no dynamic host[...] indexing (which would dodge the scan)

Catalog: catalog_version 2. Each entry carries host_api, features,
and files: [{path, size, sha256}] for manifest.json + main.lua,
plus the v1 size/sha256 fields (of main.lua) so an old Store's
list rendering does not break on a v2 catalog.

Usage:
  python3 apps/tools/validate_apps.py           # validate + write catalog
  python3 apps/tools/validate_apps.py --check   # validate; fail if the
                                                # committed catalog is stale
"""
import hashlib
import json
import re
import sys
from pathlib import Path

APPS = Path(__file__).resolve().parent.parent
CATALOG = APPS / "catalog.json"
RESERVED = {"tools"}  # non-app directories under apps/
MAX_CODE = 256 * 1024
FORBIDDEN = ["io", "os", "package", "debug", "load", "loadstring",
             "loadfile", "require", "dofile", "_G", "getfenv", "setfenv",
             "getmetatable", "setmetatable", "rawget", "rawset"]
HOST_V1 = {"clear", "rect", "circle", "line", "text", "buttons",
           "swipe", "tone", "kv_get", "kv_set", "rand", "now_ms",
           "width", "height"}
# Phase 1 of host_api 2 adds touch coordinates + wall clock only.
HOST_V2_ONLY = {"touch", "tap", "clock"}
HOST_OK = {1: HOST_V1, 2: HOST_V1 | HOST_V2_ONLY}
# Canonical feature order (also the catalog order). "sprites",
# "text2" and "avatar" are later phases: recognized names, no
# host calls yet.
FEATURES = ["touch", "clock"]  # phase 1; sprites/text2/avatar join when their phases ship
FEATURE_OF_CALL = {"touch": "touch", "tap": "touch", "clock": "clock"}
ID_RE = re.compile(r"^[a-z0-9][a-z0-9-]{0,31}$")
VERSION_RE = re.compile(r"^\d+\.\d+\.\d+$")


def _no_duplicate_keys(pairs):
    obj = {}
    for k, v in pairs:
        if k in obj:
            raise ValueError(f"duplicate key {k!r}")
        obj[k] = v
    return obj


def check(app_dir: Path) -> dict:
    errors = []
    warnings = []
    files = sorted(p.name for p in app_dir.iterdir() if p.is_file())
    if files != ["main.lua", "manifest.json"]:
        errors.append(f"app dir must contain exactly main.lua + "
                      f"manifest.json, found {files}")
    manifest_path = app_dir / "manifest.json"
    if not manifest_path.exists():
        return {"id": app_dir.name, "warnings": warnings,
                "errors": errors + ["missing manifest.json"]}
    manifest_bytes = manifest_path.read_bytes()
    try:
        m = json.loads(manifest_bytes,
                       object_pairs_hook=_no_duplicate_keys)
    except (json.JSONDecodeError, ValueError) as e:
        return {"id": app_dir.name, "warnings": warnings,
                "errors": errors + [f"manifest.json: {e}"]}
    if not isinstance(m, dict):
        return {"id": app_dir.name, "warnings": warnings,
                "errors": errors + ["manifest.json must be a JSON object"]}
    if m.get("id") != app_dir.name:
        errors.append(f"id {m.get('id')!r} != folder {app_dir.name!r}")
    if not ID_RE.match(app_dir.name):
        errors.append("id must be lowercase [a-z0-9-], <= 32 chars")
    host_api = m.get("host_api")
    if isinstance(host_api, bool) or host_api not in (1, 2):
        errors.append("host_api must be 1 or 2")
        host_api = 1  # scan against the v1 whitelist for other errors
    if m.get("entry") != "main.lua":
        errors.append("entry must be main.lua")
    if m.get("permissions") != []:
        errors.append("apps must declare no permissions "
                      "(host_api 1 and 2 grant none)")
    declared = m.get("features", [])
    if (not isinstance(declared, list)
            or any(not isinstance(f, str) for f in declared)):
        errors.append("features must be a list of strings")
        declared = []
    else:
        if len(set(declared)) != len(declared):
            errors.append("features must not contain duplicates")
        for f in declared:
            if f not in FEATURES:
                errors.append(f"unknown feature {f!r} "
                              f"(known: {', '.join(FEATURES)})")
        if declared and host_api == 1:
            errors.append("features require host_api 2")
    if not VERSION_RE.match(str(m.get("version", ""))):
        errors.append("version must be X.Y.Z")
    ins = m.get("instructions")
    if ins is not None and (not isinstance(ins, str) or len(ins) > 240
                            or ins.count("\n") > 4):
        errors.append("instructions must be a string <=240 chars, "
                      "<=5 lines (How-to-play page)")
    for field, cap in (("name", 32), ("author", 64), ("description", 140)):
        v = m.get(field)
        if not v or not isinstance(v, str):
            errors.append(f"missing {field}")
        elif len(v) > cap:
            errors.append(f"{field} longer than {cap} chars")
    code_path = app_dir / "main.lua"
    if not code_path.exists():
        errors.append("missing main.lua")
        return {"id": app_dir.name, "warnings": warnings,
                "errors": errors}
    code = code_path.read_bytes()
    if len(code) > MAX_CODE:
        errors.append(f"main.lua {len(code)} B > {MAX_CODE} B cap")
    if code.startswith(b"\x1bLua"):
        errors.append("bytecode not allowed, source only")
    try:
        text = code.decode("utf-8")
    except UnicodeDecodeError:
        errors.append("main.lua is not UTF-8 text")
        text = code.decode("utf-8", errors="replace")
    # strip comments/strings so words inside them don't false-positive
    stripped = re.sub(r"--\[\[.*?\]\]|--[^\n]*", "", text, flags=re.S)
    stripped = re.sub(r'"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', '""', stripped)
    for name in FORBIDDEN:
        if re.search(rf"(?<![\w.]){re.escape(name)}(?![\w])", stripped):
            errors.append(f"forbidden global: {name}")
    if re.search(r"\bhost\s*\[", stripped):
        errors.append("dynamic host[...] access not allowed")
    calls = set(re.findall(r"host\.(\w+)", stripped))
    for call in sorted(calls):
        if call in HOST_V2_ONLY and host_api == 1:
            errors.append(f"host.{call} is host_api 2; manifest "
                          f"declares host_api 1 (declare 2, do not "
                          f"guard with `if host.{call}`)")
        elif call not in HOST_OK[host_api]:
            errors.append(f"host.{call} not in whitelist")
    used = {FEATURE_OF_CALL[c] for c in calls if c in FEATURE_OF_CALL}
    for f in FEATURES:
        if f in used and f not in declared and host_api == 2:
            calls_for = "/".join(f"host.{c}" for c in sorted(calls)
                                  if FEATURE_OF_CALL.get(c) == f)
            errors.append(f"{calls_for} used but feature {f!r} not "
                          f"declared in manifest features[]")
        elif f in declared and f not in used:
            note = (" (recognized future feature; no host call yet)"
                    if f not in FEATURE_OF_CALL.values() else "")
            warnings.append(f"feature {f!r} declared but not used{note}")
    file_entries = [
        {"path": path, "size": len(data),
         "sha256": hashlib.sha256(data).hexdigest()}
        for path, data in sorted((("main.lua", code),
                                  ("manifest.json", manifest_bytes)))
    ]
    return {
        "id": m.get("id"), "name": m.get("name"),
        "version": m.get("version"), "author": m.get("author"),
        "description": m.get("description"), "host_api": m.get("host_api"),
        "features": [f for f in FEATURES if f in declared],
        "permissions": m.get("permissions"),
        # v1 fields, kept so an old Store renders a v2 catalog:
        "size": len(code),
        "sha256": hashlib.sha256(code).hexdigest(),
        "files": file_entries,
        "warnings": warnings,
        "errors": errors,
    }


def main() -> int:
    check_only = "--check" in sys.argv[1:]
    dirs = [d for d in sorted(APPS.iterdir())
            if d.is_dir() and d.name not in RESERVED
            and not d.name.startswith(".")]
    results = [check(d) for d in dirs]
    failed = [r for r in results if r["errors"]]
    for r in results:
        status = "FAIL " + "; ".join(r["errors"]) if r["errors"] else "OK"
        print(f"{r['id']}: {status} ({r.get('size', 0)} B)")
        for w in r.get("warnings", []):
            print(f"{r['id']}: WARN {w}")
    if failed:
        return 1
    catalog = {"catalog_version": 2,
               "apps": [{k: v for k, v in r.items()
                         if k not in ("errors", "warnings")}
                        for r in results]}
    rendered = json.dumps(catalog, indent=2) + "\n"
    if check_only:
        if not CATALOG.exists() or CATALOG.read_text() != rendered:
            print("catalog.json is stale; run validate_apps.py and commit it")
            return 1
        print(f"catalog.json up to date: {len(results)} apps")
        return 0
    CATALOG.write_text(rendered)
    print(f"catalog.json written: {len(results)} apps")
    return 0


if __name__ == "__main__":
    sys.exit(main())
