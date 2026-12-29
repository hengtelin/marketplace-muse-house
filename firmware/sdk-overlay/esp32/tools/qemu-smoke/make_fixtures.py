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
"""Generate QEMU smoke flash fixtures (NVS + otadata images).

Fixtures model the persisted state real units carry into an upgrade --
the state a fresh board never has, which is exactly where the
beta.38 onboarding reboot loop hid (intro_seen present in NVS).

  fresh      erased NVS, erased otadata (first boot ever)
  old-data   paired unit from an older firmware: onboarding markers,
             saved Wi-Fi, setup_complete, device tokens (fake values)
  incomplete-boot  old markers + incomplete-boot counter present
  ota-pending  otadata names ota_0 PENDING_VERIFY (just-upgraded image)

NVS images are built with ESP-IDF's nvs_partition_gen.py so the page
format is the real one. Sizes/offsets match partitions_muse.csv:
nvs 0x11000/0xC000, otadata 0x1D000/0x2000.
"""
import argparse
import os
import struct
import subprocess
import sys
import tempfile

NVS_SIZE = 0xC000
OTADATA_SIZE = 0x2000

# Fake credentials: shape only, never real. The smoke firmware must
# not try to use them (no radio in QEMU); they exist so provisioned
# boot branches run.
FAKE = {
    "ssid": "SmokeTestNet",
    "password": "smoke-test-password",
    "access_token": "smoke-fake-access-token",
    "refresh_token": "smoke-fake-refresh-token",
}


def nvs_csv(rows):
    lines = ["key,type,encoding,value"]
    for ns, key, enc, val in rows:
        lines.append(f"{ns},namespace,,")
        lines.append(f"{key},data,{enc},{val}")
    return "\n".join(lines) + "\n"


FIXTURES = {
    "fresh": [],
    "old-data": [
        ("homehub", "intro_seen", "string", "1"),
        ("homehub", "onboard_done", "string", "1"),
        ("homehub", "talk_done", "string", "1"),
        ("homehub", "setup_complete", "string", "1"),
        ("homehub", "wifi_setup_done", "string", "1"),
        ("homehub", "ssid", "string", FAKE["ssid"]),
        ("homehub", "password", "string", FAKE["password"]),
        ("homehub", "access_token", "string", FAKE["access_token"]),
        ("homehub", "refresh_token", "string", FAKE["refresh_token"]),
    ],
    "incomplete-boot": [
        ("homehub", "intro_seen", "string", "1"),
        ("homehub", "wifi_setup_done", "string", "1"),
        ("ota", "incomp", "u8", "10"),
    ],
    "ota-pending": [
        ("homehub", "intro_seen", "string", "1"),
        ("homehub", "onboard_done", "string", "1"),
    ],
}


def crc32_le(init, data):
    """Bootloader otadata CRC: esp_rom_crc32_le(UINT32_MAX, &seq, 4),
    which IDF's otatool.py computes as binascii.crc32(data, 0xFFFFFFFF)."""
    import binascii
    return binascii.crc32(data, init) & 0xFFFFFFFF


def otadata_image(state):
    """One valid select entry in sector 0, sector 1 erased.

    state: esp_ota_img_states_t (PENDING_VERIFY=1, VALID=2).
    ota_seq=1 selects ota_0 ((seq-1) % app_count).
    """
    img = bytearray(b"\xff" * OTADATA_SIZE)
    entry = struct.pack("<I20sII", 1, b"\xff" * 20, state, 0)
    crc = crc32_le(0xFFFFFFFF, entry[:4])
    entry = entry[:28] + struct.pack("<I", crc)
    img[:32] = entry
    return bytes(img)


def build_nvs(rows, out_path, idf_path):
    if not rows:
        with open(out_path, "wb") as f:
            f.write(b"\xff" * NVS_SIZE)
        return
    gen = os.path.join(
        idf_path, "components/nvs_flash/nvs_partition_generator",
        "nvs_partition_gen.py")
    with tempfile.NamedTemporaryFile(
            "w", suffix=".csv", delete=False) as tf:
        # nvs_partition_gen wants one namespace row, then its keys.
        lines = ["key,type,encoding,value"]
        cur = None
        for ns, key, enc, val in rows:
            if ns != cur:
                lines.append(f"{ns},namespace,,")
                cur = ns
            lines.append(f"{key},data,{enc},{val}")
        tf.write("\n".join(lines) + "\n")
        csv_path = tf.name
    try:
        proc = subprocess.run(
            [sys.executable, gen, "generate", csv_path, out_path,
             hex(NVS_SIZE)],
            capture_output=True, text=True)
        if proc.returncode != 0:
            sys.exit("nvs_partition_gen failed (run under the IDF "
                     f"python env, i.e. after export.sh):\n{proc.stderr}")
    finally:
        os.unlink(csv_path)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True, help="output directory")
    ap.add_argument("--idf-path", default=os.environ.get("IDF_PATH", ""))
    args = ap.parse_args()
    if not args.idf_path:
        sys.exit("IDF_PATH not set (source export.sh first)")
    os.makedirs(args.out, exist_ok=True)
    for name, rows in FIXTURES.items():
        build_nvs(rows, os.path.join(args.out, f"nvs-{name}.bin"),
                  args.idf_path)
        # fresh gets a VALID otadata entry, not erased, and
        # ota-pending writes PENDING_VERIFY directly: with rollback
        # enabled the bootloader rewrites otadata for erased/NEW/
        # PENDING state and Espressif QEMU segfaults on that flash
        # write (observed 2026-12-28, qemu esp_develop_9.2.2). The
        # smoke overlay therefore disables bootloader rollback;
        # the app-side pending-verify read is still covered.
        state = 1 if name == "ota-pending" else 2
        ota = otadata_image(state)
        with open(os.path.join(args.out, f"otadata-{name}.bin"),
                  "wb") as f:
            f.write(ota)
        print(f"fixture {name}: nvs-{name}.bin otadata-{name}.bin")


if __name__ == "__main__":
    main()
