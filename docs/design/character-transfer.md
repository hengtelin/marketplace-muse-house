# Phone → device character transfer

Status: built and shipped in v1.5 as hotspot File Transfer
(.mchar / .mp3 / Taiko-pack .zip self-unpack to SD; see
[hotspot-file-transfer.md](hotspot-file-transfer.md)); the Wi-Fi
transfer test succeeded on hardware 2026-12-16. Phone-transfer
board checks beyond that are still owed.
SD-card loading remains the verified path
([sd-characters.md](sd-characters.md)). Trial scope vs design:
dedicated Settings → Character → "Character transfer (phone)"
entry reusing the setup hotspot (per-session password, no radio
changes); QR1 joins hotspot, screen swaps to QR2
(http://192.168.4.1/upload) once the phone joins so iPhone users
land in real Safari — whether the captive popup's file picker
works is an open hardware question, the upload page is reachable
either way; SSID/password text fallback stays. SD card required
(no flash fallback yet — plain error without one); new character
hot-reloads into the Character page, a confirmed replace takes
effect after reboot (registry views are pointer-stable).
Duplicate id: validated bytes stashed in PSRAM, explicit
on-page confirm naming the character, nonce + 5-minute expiry.
Multipart parsing is length-based (embedded-NUL/oversized/
truncated reject, host-tested with ASan/UBSan); upload buffers
PSRAM; atomic tmp+rename via .bak hop (FatFs rename cannot
replace).

Goal: a user creates a character in their own Muse, then
transmits it to their ESP32 unit from their phone — no card
reader, no ESP-IDF, no reflash.

## User steps

### Plan 1 — hotspot upload page (recommended first)

1. Ask your Muse to create the character, following
   `skill/character_creation/SKILL.md` (standard frame reuse,
   gates, likeness check). Your Muse exports a `.mchar` file.
2. Download the `.mchar` file to your phone (Files/Downloads).
3. On the gadget: Settings → Character → "Character transfer
   (phone)". Scan QR1 on screen to join the gadget hotspot.
4. The screen swaps to QR2; scan it to open the upload page in
   the browser (captive popup may also work; fallback
   http://192.168.4.1/upload). Choose the `.mchar` file from
   Files/Downloads, tap Upload.
5. The device validates the file and shows success — or a plain
   failure reason with retry. Nothing is half-installed.
6. The character appears in Settings → Character. Double-tap its
   card to select it.

### Plan 2 — home-LAN upload page (later, nicer daily use)

1. Create and download the `.mchar` as above.
2. Gadget already on home Wi-Fi: Settings shows its address
   (mDNS name / IP) and a short PIN.
3. Phone on the same Wi-Fi opens that address, enters the PIN,
   chooses the file, uploads.
4. Same validation, success screen, and double-tap selection.

## Plans evaluated

| # | Plan | Verdict |
|---|---|---|
| 1 | Hotspot upload page — reuse the setup hotspot + HTTP server, add a file-upload field | **Build first.** No app changes, works with stock phones, auth = per-session hotspot password. Cost: joining the hotspot is a few taps. |
| 2 | Home-LAN upload page — HTTP server in STA mode, mDNS name, on-screen PIN | Build second for daily use. No hotspot switch, but the server is reachable by the whole LAN, so PIN auth and short-lived sessions are mandatory. |
| 3 | QR code | Link only, never payload. A `.mchar` is ~4 KB (Sketchy: 3,937 B); one QR holds ~3 KB binary max, and the board has no camera to scan a phone-shown code. QR's job is joining the hotspot / opening the page (plans 1–2). |
| 4 | Paired Muse app / cloud relay — "send to gadget" over the existing paired channel | Ideal end state, blocked on Muse app/server support for custom gadget payloads — not ours to ship. Device side should accept a character blob over the link so we're ready if/when it lands. |
| 5 | BLE file write from phone | Rejected for now: needs a phone-side sender; without Muse app support users need a generic BLE file app. Chunked writes also duplicate plan 1's validation surface for worse UX. |

## Requirements

- R1. Transfer carries exactly one `.mchar` file (v1 format,
  [sd-characters.md](sd-characters.md) R2): data-only,
  CRC32-checked, ≤64 KiB. No other file types, no archives,
  no executable content ever.
- R2. Same validation as SD loading, reused not reimplemented:
  strict sizes/palette/mask/landmarks, reserved-id rejection,
  ≤8 transferred/SD characters total. An upload that would
  exceed the cap is rejected with the reason, not silently
  dropped or evicting another character.
- R3. Storage: write to SD `/characters/<id>.mchar` when a card
  is present; internal-flash fallback (same id namespace) when
  no card. Either way the character survives reboot and appears
  after the built-ins. Filename/id sanitized to `[a-z0-9_-]`;
  display name from file metadata, strict UTF-8.
- R4. Duplicate id: uploading an id that already exists replaces
  it only after explicit on-page confirmation naming the
  character being replaced. Reserved built-in ids can never be
  replaced.
- R5. Auth: plan 1 inherits the per-session hotspot password
  shown on screen; plan 2 requires the on-screen PIN, expires
  with the session, and the server is off unless the user opened
  the transfer screen. No unauthenticated upload path.
- R6. Every upload terminates: success screen naming the
  character, or failure with a plain reason (too large, invalid
  file, reserved id, storage full, cap reached) and retry.
  Deadline on the transfer itself; a stalled upload times out
  and frees the session.
- R7. Upload page shows no token, no saved Wi-Fi password, no
  pairing state beyond what's needed; nothing secret is logged.
  Character transfer must not become a token-exfiltration or
  token-injection path (token entry stays as designed in
  [token-and-pairing.md](token-and-pairing.md)).
- R8. After success the character is selectable without manual
  card handling: hot-reload into the character list if safe,
  else prompt reboot. Selection semantics unchanged — single
  tap highlights, double-tap selects; selected-but-missing
  fallback/restore per [sd-characters.md](sd-characters.md) R4.
- R9. Works with stock iOS/Android browsers and the captive
  portal flow; file picker accepts `.mchar` from Files/Downloads
  (no MIME-type rejection of an unknown extension).

## Invariants

- I1. Validation before commit: the file is fully parsed and
  CRC-checked in a staging buffer/temp file first; only a valid
  character is moved into `/characters/` or flash. A rejected
  or interrupted upload leaves storage byte-identical. Origin:
  SD loader rule (invalid skipped, never crash) — transfer must
  not be weaker than the card path.
- I2. Atomic replace: power loss or reset mid-write never leaves
  a truncated character that loads, and never destroys the
  previous character with the same id before the new one is
  valid (write-temp-then-rename, or equivalent).
- I3. Upload buffers live in PSRAM, never internal RAM statics.
  Origin: Step 0d root cause — ~58 KB of avatar/SD buffers in
  internal RAM exhausted the heap (audio/QR failures). A 64 KiB
  upload buffer in internal RAM would reintroduce it. RAM
  budget check (`tools/check_ram_budget.py`) must still pass.
- I4. Transfer never hangs: deadline armed at upload start,
  progress or countdown visible, failure returns to a retryable
  page with the hotspot/session still usable. Origin: "Joining…"
  hung >5 min when the deadline was never armed at submit
  ([wifi-setup.md](wifi-setup.md) I1) — same bug class, same fix
  shape.
- I5. One change at a time in the hotspot path: the upload field
  rides the verified wizardfix2/Step 0d hotspot baseline; no
  bundled AP-mode, password, or radio changes. Origin:
  wizardfix3–5 layered fixes each regressed hotspot join
  ([wifi-setup.md](wifi-setup.md) I4).
- I6. Auth is never optional and never long-lived: hotspot
  password is per-session; LAN PIN is shown only on the device
  screen, rate-limited, and dies with the session/timeout.
  Anyone on the LAN without the PIN gets nothing — not even the
  character list.
- I7. No secret crosses the page in either direction: no token
  or Wi-Fi password rendered, echoed, or logged; uploaded bytes
  are never logged. Origin: setup-page rule
  ([wifi-setup.md](wifi-setup.md) I5).
- I8. Id resolution and selection semantics unchanged by source:
  a transferred character is indistinguishable from an SD-loaded
  one (same id namespace, same fallback/restore, append-only
  built-in NVS values untouched). Deleting/replacing the
  currently selected character falls back per
  [sd-characters.md](sd-characters.md) R4, never a blank face.
- I9. Oversized or malformed bodies are rejected at the HTTP
  layer (declared length >64 KiB, missing/truncated multipart)
  without allocating unbounded memory or truncating silently
  into a "valid-looking" file. Origin: Step 1 reviewer
  hardening notes on form decoding (embedded-NUL and
  oversized-body truncation) — fix in the shared parser, not
  per-field.

## Tests

| Invariant | Test |
|---|---|
| R1, R2, I1, I9 | Host test `tests/test_char_upload.py` (12 cases, ASan/UBSan): valid/corrupt/oversized/truncated/embedded-NUL-header/wrong-field + reserved/duplicate/cap decisions. Storage-unchanged on reject is by construction (validate before store) — HARDWARE-GATED to confirm. Was GAP — host test feeding valid/corrupt/oversized/truncated `.mchar` bodies through the upload handler + shared parser (ASan/UBSan, mutation fuzz as in sd-characters I1); assert reject reasons and zero storage change. |
| I2 | GAP — host/simulated test: kill during staged write and during rename; previous character intact, no truncated file loadable. HARDWARE-GATED: pull power mid-upload, reboot, character list sane. |
| I3 | `tools/check_ram_budget.py <build>/muse-gadget.map` run on the trial build (result in trial report); upload/body/idx/msk buffers are heap_caps PSRAM allocations. |
| I4, R6 | HARDWARE-GATED — upload valid file (success screen), invalid file (reason + retry), stall upload mid-transfer (timeout, session reusable), wrong/expired PIN on LAN. GAP: host test of deadline logic with fake clock. |
| I5 | Process invariant — diff review against hotspot baseline; no automated test. |
| I6, I7, R5, R7 | GAP — host test asserting unauthenticated request gets no page/list and no secret appears in page or log. HARDWARE-GATED: second phone on LAN without PIN cannot upload or list. |
| R3, R4, R8, I8 | HARDWARE-GATED — upload with card (lands in `/characters/`, survives reboot), without card (flash fallback), duplicate id with/without confirmation, reserved id rejected, 9th character rejected with reason, double-tap select, replace selected character → fallback/restore. |
| R9 | HARDWARE-GATED — iOS + Android stock browsers via captive portal and direct 192.168.4.1; `.mchar` selectable from Files/Downloads. |
