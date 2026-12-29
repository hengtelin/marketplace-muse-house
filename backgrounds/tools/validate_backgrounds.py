#!/usr/bin/env python3
"""Final walkthrough for background pool: catalog, hashes, bg.json, rgb565 size."""
import json,hashlib,pathlib,sys
root=pathlib.Path(__file__).resolve().parents[1]
cat=json.loads((root/"catalog.json").read_text()); ok=True
for e in cat["backgrounds"]:
    d=root/e["id"]; bg=json.loads((d/"bg.json").read_text())
    assert bg["id"]==e["id"] and bg["name"]==e["label"], "id/label mismatch"
    assert (d/"bg.rgb565").stat().st_size==153600, "rgb565 must be 153600"
    assert bg["horizon_y"]>=168 and bg["feet_y"]==183
    for f in e["files"]:
        p=d/f["path"]; assert p.stat().st_size==f["size"]
        assert hashlib.sha256(p.read_bytes()).hexdigest()==f["sha256"]
    print("PASS",e["id"],e["label"])
print("ALL PASS")
