# Hotspot welcome page and file transfer

Status: shipped in v1.5. Wi-Fi transfer test succeeded on hardware
2026-12-16; popup-once / token / Wi-Fi board checks still owed.
Wi-Fi setup itself: [wifi-setup.md](wifi-setup.md); character
upload validation: [character-transfer.md](character-transfer.md).

## Requirements

- R1. Joining the setup hotspot lands on a welcome page with three
  separate pages: **Setup Wi-Fi**, **Setup Muse Token**, and
  **File Transfer**. The captive popup fires once; a copyable
  `192.168.4.1` link is shown on-device for a computer that cannot
  scan the QR code.
- R2. The hotspot password is fixed per device (stored in NVS, not
  rotating), and SSID/password are shown in large type so a
  computer can join manually. Fastest first setup: computer joins
  the hotspot, enters token + Wi-Fi, then the phone Muse pairs.
- R3. File Transfer accepts `.mchar` characters, `.mp3` music,
  Taiko song-pack `.zip`s and background pack `.zip`s; uploads
  self-unpack/install to the SD card (characters to
  `/characters/`, packs to `/music/taiko/<slug>/`, backgrounds to
  `/backgrounds/<id>/` from a `backgrounds/<id>/bg.json` +
  `bg.rgb565` pair in the zip, hot-loaded into Settings →
  Background with no restart; shipped v1.6.0). Invalid files are
  rejected with a plain reason and retry; storage is unchanged on
  reject.
- R4. Every page terminates in success or a failure reason with
  retry — never a silent hang.
- R5. Pages never echo a saved Wi-Fi password or token back, and
  neither is logged. Settings shows token source + last 4 only.
- R6. All hotspot UI is visualized and inspected before delivery
  (rendered preview, real character assets; check text overflow,
  clipping, alignment, occlusion). Origin: upload-page text
  overflowed its frame, 2026-12-16.

## Invariants

- I1. The captive popup fires once per hotspot session, not on
  every page load. Origin: repeated popups trap phone setup.
- I2. A rejected upload changes nothing on the card (validate
  before store; see character-transfer I1/I2).
- I3. File transfer must not regress Wi-Fi join: one change at a
  time in the hotspot path (wifi-setup I4).

## Tests

- Host: upload-handler tests (`tests/test_file_upload.py`,
  `tests/test_hotspot_form.py` in the SDK tree) — valid / corrupt /
  oversized bodies, reject reasons.
- HARDWARE-GATED: join hotspot from phone and computer, confirm
  welcome page + popup-once, set Wi-Fi and token, upload a
  `.mchar`, an `.mp3` and a Taiko `.zip`, confirm each lands and
  plays/selects after reboot; wrong password shows reason + retry.
