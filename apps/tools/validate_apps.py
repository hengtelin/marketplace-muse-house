#!/usr/bin/env python3
"""Validate Lua apps in apps/<id>/ and (re)generate apps/catalog.json.

This is the PR gate for the repo apps/ folder: an app that fails here
never reaches the catalog the gadget downloads from. It is a lint, not
a proof -- the real gate is human review of the readable Lua source
(see ../README.md and ../../docs/design/lua-apps.md). The firmware
sandbox (no io/os/package/debug libraries loaded at all, host table
whitelist) is what enforces these rules on device.

Rules (v1; no permissions exist yet):
  - folder name == manifest id (lowercase [a-z0-9-], <= 32 chars),
    entry is main.lua, host_api == 1, version is X.Y.Z
  - permissions must be [] (v1 has no network / file / settings /
    send-to-Muse host API, so there is nothing to grant)
  - exactly two files per app: manifest.json + main.lua
  - main.lua <= 256 KiB, plain-text source (never bytecode)
  - no forbidden globals: io, os, package, debug, load, loadstring,
    loadfile, require, dofile, _G, getfenv, setfenv, getmetatable,
    setmetatable, rawget, rawset
  - only host.* calls from the whitelist, and no dynamic host[...]
    indexing (which would dodge the whitelist scan)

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
HOST_OK = {"clear", "rect", "circle", "line", "text", "buttons",
           "swipe", "tone", "kv_get", "kv_set", "rand", "now_ms",
           "width", "height"}
ID_RE = re.compile(r"^[a-z0-9][a-z0-9-]{0,31}$")
VERSION_RE = re.compile(r"^\d+\.\d+\.\d+$")


def check(app_dir: Path) -> dict:
    errors = []
    files = sorted(p.name for p in app_dir.iterdir() if p.is_file())
    if files != ["main.lua", "manifest.json"]:
        errors.append(f"app dir must contain exactly main.lua + "
                      f"manifest.json, found {files}")
    manifest_path = app_dir / "manifest.json"
    if not manifest_path.exists():
        return {"id": app_dir.name, "errors": errors + ["missing manifest.json"]}
    try:
        m = json.loads(manifest_path.read_text())
    except json.JSONDecodeError as e:
        return {"id": app_dir.name, "errors": errors + [f"manifest.json: {e}"]}
    if m.get("id") != app_dir.name:
        errors.append(f"id {m.get('id')!r} != folder {app_dir.name!r}")
    if not ID_RE.match(app_dir.name):
        errors.append("id must be lowercase [a-z0-9-], <= 32 chars")
    if m.get("host_api") != 1:
        errors.append("host_api must be 1")
    if m.get("entry") != "main.lua":
        errors.append("entry must be main.lua")
    if m.get("permissions") != []:
        errors.append("v1 apps must declare no permissions")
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
        return {"id": app_dir.name, "errors": errors}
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
    for call in sorted(set(re.findall(r"host\.(\w+)", stripped))):
        if call not in HOST_OK:
            errors.append(f"host.{call} not in whitelist")
    return {
        "id": m.get("id"), "name": m.get("name"),
        "version": m.get("version"), "author": m.get("author"),
        "description": m.get("description"), "host_api": m.get("host_api"),
        "permissions": m.get("permissions"),
        "size": len(code),
        "sha256": hashlib.sha256(code).hexdigest(),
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
    if failed:
        return 1
    catalog = {"catalog_version": 1,
               "apps": [{k: v for k, v in r.items() if k != "errors"}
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
