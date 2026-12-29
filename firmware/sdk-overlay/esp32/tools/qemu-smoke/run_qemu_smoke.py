#!/usr/bin/env python3
# Copyright (c) Meta Platforms, Inc. and affiliates.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
"""Run the QEMU smoke firmware against one persisted-state fixture.

Assembles a 16 MB flash image (bootloader + partition table + fixture
NVS/otadata + app in ota_0, offsets from partitions_muse.csv), boots
it in Espressif QEMU (esp32s3), and asserts on the serial log:

  - reaches QEMU_SMOKE PASS (boot + wizard-state poll from a
    PSRAM-stack task + heap snapshot + OTA state read)
  - no assert / panic / Guru Meditation
  - exactly one app boot (a second "Loaded app from partition" is a
    reboot loop -- the beta.30-38 failure class)
  - internal heap at smoke point >= 16 KiB free, largest >= 8 KiB
    (same budget as heap_gate.py; beta.36 pairing died at 10K/4K)
  - fixture markers: setup_done / paired / OTA pending state read
    back as the fixture wrote them

Exit 0 = pass, 1 = assertion failure (log tail printed), 2 = setup.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys

FLASH_SIZE = 16 * 1024 * 1024
OFFSETS = {
    "bootloader": 0x0,
    "nvs": 0x11000,
    "partition_table": 0x10000,
    "otadata": 0x1D000,
    "app": 0x20000,
}
HEAP_MIN_FREE_K = 16
HEAP_MIN_LARGEST_K = 8

FIXTURE_EXPECT = {
    "fresh": [r"QEMU_SMOKE wizard setup_done=0",
              r"QEMU_SMOKE wizard paired=0"],
    "old-data": [r"QEMU_SMOKE wizard setup_done=1",
                 r"QEMU_SMOKE wizard paired=1"],
    "incomplete-boot": [r"QEMU_SMOKE wizard setup_done=1",
                        r"QEMU_SMOKE wizard paired=0"],
    "ota-pending": [r"QEMU_SMOKE ota_state=1"],
}


def find_qemu(explicit):
    if explicit:
        return explicit
    found = shutil.which("qemu-system-xtensa")
    if found:
        return found
    base = os.path.expanduser("~/.espressif/tools/qemu-xtensa")
    if os.path.isdir(base):
        for ver in sorted(os.listdir(base), reverse=True):
            cand = os.path.join(base, ver, "qemu/bin/qemu-system-xtensa")
            if os.path.exists(cand):
                return cand
    return None


def assemble(build_dir, fixture_dir, fixture, out_path):
    parts = {
        "bootloader": os.path.join(build_dir, "bootloader/bootloader.bin"),
        "partition_table": os.path.join(
            build_dir, "partition_table/partition-table.bin"),
        "app": os.path.join(build_dir, "muse-gadget.bin"),
        "nvs": os.path.join(fixture_dir, f"nvs-{fixture}.bin"),
        "otadata": os.path.join(fixture_dir, f"otadata-{fixture}.bin"),
    }
    img = bytearray(b"\xff" * FLASH_SIZE)
    for name, path in parts.items():
        if not os.path.exists(path):
            sys.exit(f"missing {name}: {path} (build + fixtures first)")
        with open(path, "rb") as f:
            data = f.read()
        off = OFFSETS[name]
        img[off:off + len(data)] = data
    with open(out_path, "wb") as f:
        f.write(img)


def run_qemu(qemu, flash_path, timeout):
    cmd = [
        qemu, "-machine", "esp32s3",
        # ES3C28P is ESP32-S3R8: 8 MB octal PSRAM. Without these the
        # app aborts in cpu_start ("PSRAM chip is not connected").
        "-m", "8M",
        "-global", "driver=ssi_psram,property=is_octal,value=true",
        "-drive", f"file={flash_path},if=mtd,format=raw",
        "-serial", "stdio", "-monitor", "none",
        "-display", "none",
    ]
    # Stream output and stop as soon as the verdict is known: PASS,
    # or a second app boot (reboot loop). Waiting out the full
    # timeout per fixture would make CI minutes slower for nothing.
    import time
    proc = subprocess.Popen(cmd, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT)
    chunks = []
    deadline = time.monotonic() + timeout
    try:
        import os
        import select
        fd = proc.stdout.fileno()
        while time.monotonic() < deadline:
            ready, _, _ = select.select(
                [fd], [], [], max(0.0, deadline - time.monotonic()))
            if not ready:
                break
            data = os.read(fd, 65536)
            if not data:
                break
            chunks.append(data.decode(errors="replace"))
            log = "".join(chunks)
            if "QEMU_SMOKE PASS" in log:
                break
            if log.count("Loaded app from partition") > 1:
                break
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=5)
        except subprocess.TimeoutExpired:
            proc.kill()
    return "".join(chunks)


def check(log, fixture):
    failures = []
    if "QEMU_SMOKE PASS" not in log:
        failures.append("never reached QEMU_SMOKE PASS")
    for bad in ("assert failed", "Guru Meditation", "panic'ed", "refused: PSRAM-stack",
                "Rebooting..."):
        if bad in log:
            failures.append(f"log contains {bad!r}")
    boots = log.count("Loaded app from partition")
    if boots != 1:
        failures.append(f"app booted {boots} times (reboot loop?)")
    m = re.search(r"QEMU_SMOKE heap int=(\d+)K largest=(\d+)K", log)
    if not m:
        failures.append("no QEMU_SMOKE heap line")
    else:
        free_k, largest_k = int(m.group(1)), int(m.group(2))
        if free_k < HEAP_MIN_FREE_K or largest_k < HEAP_MIN_LARGEST_K:
            failures.append(
                f"heap int={free_k}K largest={largest_k}K below budget "
                f"{HEAP_MIN_FREE_K}K/{HEAP_MIN_LARGEST_K}K")
    for pat in FIXTURE_EXPECT.get(fixture, []):
        if not re.search(pat, log):
            failures.append(f"fixture marker missing: {pat}")
    return failures


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build-dir", required=True)
    ap.add_argument("--fixture-dir", required=True)
    ap.add_argument("--fixture", required=True,
                    choices=sorted(FIXTURE_EXPECT))
    ap.add_argument("--timeout", type=int, default=60)
    ap.add_argument("--qemu", default="")
    ap.add_argument("--keep-log", default="")
    args = ap.parse_args()

    qemu = find_qemu(args.qemu)
    if not qemu:
        sys.exit("qemu-system-xtensa not found; run "
                 "idf_tools.py install qemu-xtensa")
    flash_path = os.path.join(args.fixture_dir,
                              f"flash-{args.fixture}.bin")
    assemble(args.build_dir, args.fixture_dir, args.fixture, flash_path)
    log = run_qemu(qemu, flash_path, args.timeout)
    if args.keep_log:
        with open(args.keep_log, "w") as f:
            f.write(log)
    failures = check(log, args.fixture)
    if failures:
        print(f"QEMU SMOKE FAIL [{args.fixture}]")
        for f in failures:
            print(f"  - {f}")
        print("--- log tail ---")
        print("\n".join(log.splitlines()[-60:]))
        return 1
    print(f"QEMU SMOKE PASS [{args.fixture}]")
    return 0


if __name__ == "__main__":
    sys.exit(main())
