#!/usr/bin/env python3
"""Pre-push secrets scan (design: docs/design/token-and-pairing.md I1).

Fails if the tree contains a token-like string, a credential file, or a
private-key block. Bare placeholders (``mgst_…``, ``mgst_<...>``) pass.
Usage: python3 check_secrets.py [tree]   (default: repo root / cwd)
Exit 0 = clean, 1 = findings (paths + rule only, never the secret itself).
"""
import re
import sys
from pathlib import Path

TOKEN_LIKE = re.compile(r"mgst_[A-Za-z0-9_-]{8,}")
PRIVATE_KEY = re.compile(r"-----BEGIN (?:[A-Z ]+ )?PRIVATE KEY-----")
FORBIDDEN_NAMES = {"token.txt", "wifi.txt", ".env"}
FORBIDDEN_SUFFIXES = {".pem", ".key", ".p12", ".pfx"}
SKIP_DIRS = {".git", "__pycache__", "build", "node_modules"}


def scan(root: Path):
    findings = []
    for path in sorted(root.rglob("*")):
        if any(part in SKIP_DIRS for part in path.parts):
            continue
        if path.is_dir():
            continue
        rel = path.relative_to(root)
        if path.name in FORBIDDEN_NAMES or path.suffix in FORBIDDEN_SUFFIXES:
            findings.append((rel, "credential file must not be in the repo"))
            continue
        try:
            text = path.read_text(encoding="utf-8", errors="strict")
        except (UnicodeDecodeError, OSError):
            continue  # binary sample; name rules above still applied
        if TOKEN_LIKE.search(text):
            findings.append((rel, "token-like mgst_ string"))
        if PRIVATE_KEY.search(text):
            findings.append((rel, "private key block"))
    return findings


def main(argv):
    root = Path(argv[1] if len(argv) > 1 else ".").resolve()
    findings = scan(root)
    for rel, rule in findings:
        print(f"FAIL {rel}: {rule}")
    if findings:
        print(f"secrets scan: {len(findings)} finding(s) in {root}")
        return 1
    print(f"secrets scan: clean ({root})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
