# Character distribution server (Muse → gadget, private)

Status: backend TRIAL DEPLOYED 2026-12-13 — Worker+D1 live at
https://marketplace-house-chars.marketplace-house.workers.dev
(server/ in repo, helper tools/char_server.py, local E2E
server/test_local.mjs 21/21). The character-service UI is **not
in the v1.5 BIN**; board verification pending. Sandbox egress could not reach the
workers.dev host for live curl tests; deployment verified via
Cloudflare API (script, subdomain enabled, D1 schema applied). Adversarially reviewed 2026-12-13
(fresh-context reviewer); this revision incorporates its
findings — enrollment is gated by physical gadget claim
(no invites; Lin decision 2026-12-13, see Revised decisions),
sync reconciles against actual SD
inventory. See "Review disposition" at the end. Companion paths: SD loading
([sd-characters.md](sd-characters.md), verified),
hotspot phone upload ([character-transfer.md](character-transfer.md),
trial built), GitHub-release OTA ([ota-update.md](ota-update.md),
trial built). This doc is the private, identity-bound distribution
path those three don't cover: a user's Muse uploads a character
once; every gadget bound to that user pulls it over HTTPS.

Goal: user creates a character in their own Muse and says "send it
to my gadget". No file handling, no hotspot join, no card reader,
no usernames/passwords to manage, characters private to the user.

## User steps

### First time — pair a gadget (once per gadget)

1. Gadget on home Wi-Fi. Settings → Character → "Connect
   character service". Screen shows a pairing code, e.g.
   `K7M4-9QX2` (8 chars, unambiguous alphabet, last char is a
   checksum), "valid 15 minutes", and lets you pick a label
   (desk/kitchen/…) on-device so gadgets are distinguishable.
2. Tell your Muse: "Connect my gadget, code K7M4-9QX2."
   No invite or account signup: anyone with a physical gadget
   can enroll — profile creation is gated by claiming the
   code shown on that gadget and approving on the gadget
   itself (see Threats).
3. Muse claims the code and stores the upload credential
   itself (see Identity — Muse is trusted to hold it). A repo
   helper script may do the claiming/uploading as a
   convenience, but it is not a custody boundary. Muse gives
   you a **recovery code** to save in your password manager.
4. Gadget screen shows "Approve connection?" with a short
   claim fingerprint; tap Approve. Only then does it flip to
   "Connected". Done — no codes again unless you reset or
   re-pair.

### Every character after that

1. Ask Muse to create/adjust a character (character creation
   skill, gates, `.mchar` export as today).
2. Say "send it to my gadget" (or "to the kitchen gadget" if you
   have several — labels are set by Muse).
3. Muse uploads the `.mchar` to your profile on the server.
4. Gadget picks it up on its next poll (default: on boot, on
   opening Settings → Character, and every 6 hours while on
   Wi-Fi; "Check now" forces it). It appears in the Character
   page; double-tap to select. Updates to the same character id
   replace in place; the screen notes "1 character updated".

### Recovery / giving a gadget away

- New/reset Muse: give it the recovery code → it re-attaches to
  the same profile, gadgets and characters intact. No recovery
  code: re-pair each gadget (step 1–4 above) to the new Muse;
  installed characters keep working throughout, Muse re-uploads
  from its copies.
- Give away / sell: Settings → Character service → "Disconnect"
  on the gadget (wipes device secret), and/or tell Muse to
  revoke that device. Revoked device can no longer pull.

## Architecture

```
 user's Muse ──HTTPS upload credential──► Cloudflare Worker (API)
                                                │        │
 gadget ──HTTPS device secret (poll)──►  Worker │   D1 (profiles,
                                                │    devices, codes,
                                                ▼    character meta)
                                           R2 (.mchar blobs,
                                               content-addressed
                                               by SHA256)
```

- **Cloudflare Workers** — single Worker, JSON API, no HTML UI
  needed for v1 (a static status page is optional later).
  HTTPS + certs are platform-provided; gadget already trusts the
  public CA bundle (OTA path).
- **D1** (SQLite) — profiles, devices, pairing codes, character
  metadata. Small, relational, transactional claim matters.
- **R2** — `.mchar` blobs keyed by SHA256 (dedupe across users
  is fine: same bytes, same key; access is gated by metadata,
  never by guessing a key — blobs are only served through the
  Worker after auth, R2 bucket stays private).
- **No Muse platform dependency.** Identity is a credential
  held by the user's Muse (below). If Muse later ships real
  "Sign in with Muse" / gadget custom payloads, this server
  becomes the fallback, not a blocker.
- **The server cannot verify a caller is Muse.** The Muse
  platform issues no agent-identity token this server can
  check, and any shared secret embedded in the public skill /
  repo would be public the moment it ships — so "Muse-only
  access" is not an available control and is not claimed.
  Abuse control instead rests on hardware possession (below),
  rate limits, quotas, and a kill switch.
- **Not hosted on Muse.** Spaces publish static public copies
  (data never syncs, no auth API an ESP32 can poll); the agent
  VM has no stable public ingress. Hence Cloudflare.

## Identity model (no usernames)

- A **profile** is created implicitly at first claim. It has no
  username, email, or password. It is identified server-side by
  a random profile id; access is by credential only.
- **Upload credential** (Muse side): 256-bit random, shown
  once at claim/recovery, stored server-side as SHA256 hash.
  **Trust assumption (Lin, 2026-12-13): Muse is trusted to
  hold this credential directly** — "We don't need to have
  'the agent never sees it'. We can trust Muse." Profile
  security therefore rests on the user's Muse custody, and
  that is acceptable. Skill instructions tell Muse to store
  it durably (workspace file, 0600 recommended, agent-readable;
  memory note as a pointer/backup), because the real risk is
  Muse *forgetting* it (compaction/reset), not Muse seeing
  it. Recovery code + re-pair bound that risk (see Threats).
- **Device secret** (gadget side): 256-bit random generated
  on-gadget at pairing start, stored in NVS, sent only over
  HTTPS, stored server-side as SHA256 hash. The gadget invents
  its own credential; pairing teaches the server whose it is.
- **Recovery code**: 128-bit random in grouped base32, shown
  once at first claim (and rotatable), stored hashed. Presenting
  it mints a fresh upload credential and revokes the old one.
- **Pairing code**: short human code for the screen→chat hop
  only. 8 chars from a 32-char unambiguous alphabet (~40 bits),
  grouped `XXXX-XXXX`, single-use, 24 h expiry, new code
  invalidates the old, claim attempts rate-limited + lockout.
- **Muse SDK token (`mgst_…`) never goes to this server** —
  not at pairing, not ever. This service is independent of
  Muse pairing ([token-and-pairing.md](token-and-pairing.md)).

## Pairing protocol (sequence)

1. Gadget: generate device secret (CSPRNG), store in NVS as
   *pending*. `POST /v1/pair/start {device_secret_hash,
   fw_version, board}` → server creates pairing session:
   code, expiry = now+24 h, attempts = 0. Response: code.
   Starting again replaces the session (old code dead) and
   rotates the pending secret.
2. Gadget displays code; polls `POST /v1/pair/status
   {device_secret}` every 15 s while the pairing screen is open
   (backoff to 60 s after 5 min; stops when screen closes —
   status is also checked on next boot / "Check now").
3. Muse: `POST /v1/pair/claim {code}` with either (a) no
   credential → creates profile, or (b) existing upload
   credential → binds to that profile (multi-gadget), or
   (c) recovery code → binds + rotates upload credential.
   Server, in one D1 transaction: verify code unexpired/unused,
   mark used, create/bind profile, create device row (secret
   hash, label default from board), mint upload credential if
   new profile. Response to Muse: upload credential (new
   profiles only), recovery code (new profiles only), device id,
   profile device list.
4. Gadget's next status poll returns `claimed` + profile's
   character manifest version. Gadget promotes pending secret
   to active in NVS. Screen: "Connected".
5. Failure shapes: expired code → gadget shows "Code expired —
   tap for a new one"; wrong code at claim → generic error to
   Muse, attempt counted, 5 wrong attempts locks the session
   (gadget must start a new pairing); already-claimed code →
   generic error (no oracle distinguishing wrong/expired/used
   to the claimer beyond "invalid or expired").

## API

All JSON over HTTPS. Auth: `Authorization: Bearer <credential>`
(upload) or `Bearer <device_secret>` (device). Errors:
`{error: "<plain reason>", code: "<machine_code>"}` with 4xx;
never echo credentials, codes, or uploaded bytes in errors/logs.

Muse-facing (upload credential):

| Endpoint | Purpose |
|---|---|
| `POST /v1/pair/claim` | Claim pairing code (above). |
| `POST /v1/characters` | Upload `.mchar` (raw body, ≤64 KiB) + headers `X-Character-Id`, optional `X-Target-Devices: id,id` (default: all profile devices). Server validates format server-side (below), stores blob by SHA256, upserts metadata, bumps manifest version. Same id = replace (version++). |
| `GET /v1/characters` | List profile characters (id, name, size, sha256, version, targets, updated_at). |
| `DELETE /v1/characters/:id` | Remove from profile; gadgets delete on next poll (selected-character fallback per sd-characters R4). |
| `GET /v1/devices` | List devices (id, label, board, fw, last_seen, manifest_version_seen). |
| `PATCH /v1/devices/:id` | Set label. |
| `DELETE /v1/devices/:id` | Revoke device (secret hash deleted; pulls fail 401). |
| `POST /v1/recovery/rotate` | New recovery code (old dies). |
| `POST /v1/credential/rotate` | New upload credential (old dies). |

Device-facing (device secret):

| Endpoint | Purpose |
|---|---|
| `POST /v1/pair/start` | Begin pairing (unauthenticated, rate-limited; body carries secret hash). |
| `POST /v1/pair/status` | Pending/claimed/expired for this secret. |
| `GET /v1/device/manifest` | `{manifest_version, characters:[{id,name,size,sha256,version}]}` for this device (profile chars targeted at it). `If-None-Match: <manifest_version>` → 304 when unchanged (cheap polls). |
| `GET /v1/device/characters/:id` | `.mchar` bytes; only if in this device's manifest. |
| `POST /v1/device/ack` | `{manifest_version, installed:[ids], failed:[{id,reason}]}` — lets Muse answer "did it arrive?" truthfully. |

## Data model (D1)

- `profiles(id, created_at, upload_cred_hash, recovery_hash,
  manifest_version)`
- `devices(id, profile_id, secret_hash UNIQUE, label, board,
  fw_version, created_at, last_seen_at, manifest_version_seen,
  revoked_at)`
- `pairing_sessions(code_hash, secret_hash, board, fw_version,
  created_at, expires_at, attempts, claimed_at)` — codes stored
  hashed; expired rows swept opportunistically.
- `characters(profile_id, char_id, display_name, sha256, size,
  version, targets_json NULL=all, updated_at,
  PRIMARY KEY(profile_id, char_id))`
- Blob bytes in R2 at `mchar/<sha256>`; orphan sweep when no
  metadata row references a hash (manual/cron, not v1-critical).

## Server-side `.mchar` validation

The gadget re-validates everything (never trust the server),
but the server also validates on upload so junk never reaches
devices and Muse gets an immediate plain error: size ≤64 KiB,
magic/header, CRC32, id slug `[a-z0-9_-]`, reserved built-in
ids rejected, display-name strict UTF-8 — a port of the same
rules as the device parser ([sd-characters.md](sd-characters.md)
R2), shared test vectors with `export_mchar.py` output. Server
validation is a convenience/quotas gate, not a security
boundary for the gadget.

## Firmware changes

- Settings → Character → "Character service": status
  (not connected / code + expiry / connected + last sync),
  Connect, Check now, Disconnect. Pairing code screen with
  plain instructions ("Tell your Muse this code").
- NVS: device secret (pending + active), manifest_version_seen,
  last sync result. Disconnect/reset wipes secret (factory
  reset already wipes NVS; unpair-from-Muse does not touch
  this — separate service, separate disconnect).
- Poll client: HTTPS GET manifest with ETag, on boot (after
  Wi-Fi up, deferred so boot/wizard never block on it), on
  opening Character page, every 6 h, and on Check now.
  Download changed/new blobs to PSRAM staging (≤64 KiB),
  SHA256 verify, full `.mchar` validation reused, atomic
  SD `/characters/` write (tmp+rename via .bak hop as in
  transfer trial), hot-reload; deletions remove file +
  fallback semantics unchanged. Cap: server characters count
  toward the same ≤8 SD/transferred cap — over-cap items are
  skipped with on-screen note + ack failure reason, never
  evicting local characters silently. Local (SD/hotspot)
  characters with the same id: server version wins only if
  the id came from the server before (track origin per id in
  NVS); otherwise skip + report conflict in ack. No silent
  overwrite of a user's local file.
- Progress/failure UI: plain reasons, retry on next poll,
  never a hang (deadlines on every request, total sync
  deadline; radio/SD playback not interrupted — sync defers
  while playing, or pauses like OTA does; decide at build,
  document here).
- RAM: all buffers PSRAM; `tools/check_ram_budget.py` gate.
  TLS heap under load is the known risk (OTA trial tests the
  same stack).

## Skill changes (for other Muses)

`skill/character_creation/SKILL.md` gains a "Send to gadget"
section; repo README/deploy guide gain the server path as
Way 0 (easiest once paired):

1. On first send: ask user for the pairing code from the
   gadget screen; claim it; **store the upload credential
   durably** (workspace credential file, 0600 recommended;
   Muse holding/reading it is fine — see trust assumption in
   Identity); show recovery code once, tell user to save it.
   Don't paste the credential into chat or logs unnecessarily,
   but agent-readable storage is explicitly acceptable.
2. Upload: POST the exported `.mchar`; report server response
   plainly; check `GET /v1/devices` ack before claiming the
   character arrived ("uploaded; gadget picks it up within
   ~6 h or on Check now" until ack says installed).
3. Multi-gadget: list devices/labels, ask or infer target.
4. Credential missing/forgotten: recovery-code flow first,
   re-pair second; never invent a new profile silently when
   devices already exist (that orphans them).
5. Never send the Muse SDK token to this server; never ask
   the user for it for this flow.

A tiny CLI/helper script in the repo (`tools/char_server.py`,
stdlib-only) wraps claim/upload/list so every Muse runs the
same code instead of hand-rolling curl. It is a convenience,
not a custody boundary: Muse may read/pass the credential
itself.

## Threats and mitigations

- **Pairing-code guessing**: 40-bit code, 24 h, single-use,
  5-attempt lockout per session, per-IP rate limit on claim +
  pair/start, codes hashed at rest, generic claim errors.
  Residual: someone who sees the screen within 24 h can claim
  first — mitigated by gadget showing "Connected" state change
  (user notices), claim binds only that device, and user can
  disconnect/revoke. Shorter expiry remains a config knob.
- **Credential loss (Muse forgets)**: durable-storage
  instruction in skill + recovery code + cheap re-pair;
  characters on gadget and server survive; orphaned profile
  data retained (no auto-delete in v1) so recovery stays
  possible. Muse *seeing* the credential is not treated as
  a threat (trust assumption, Identity); losing it is.
- **Credential theft**: upload credential = full profile
  control (upload/delete/revoke). Hash at rest, rotate
  endpoints, HTTPS only, never in URLs/logs. Device secret
  theft = pull that profile's characters + ack spoofing;
  revoke per device. Neither credential can reach the Muse
  SDK token, Wi-Fi password, or other profiles.
- **Fake/malicious `.mchar`**: data-only format, CRC, strict
  parser on device (fuzz-tested per sd-characters I1), size
  caps, reserved ids, no code execution path. Server-side
  validation is defence-in-depth only.
- **Replay**: manifest version monotonic per profile; device
  ignores older/equal manifest versions except explicit
  Check-now re-fetch; blob integrity by SHA256 in manifest;
  TLS prevents in-transit replay/modification. A replayed old
  manifest can't downgrade characters (version per character
  also monotonic; device refuses lower character version).
- **Abuse / storage spam**: enrollment is **not invite-only**
  (Lin decision 2026-12-13). It doesn't need to be: a profile
  can only be created by claiming a pairing code shown on a
  physical gadget *and* approving the claim on that gadget,
  and the upload credential is issued only after that claim.
  A script is indistinguishable from a Muse (see
  Architecture — no Muse identity token exists to check, and
  a shared secret in the public skill would be public), but
  an abuser still needs a real board per profile, which
  bounds fake-profile spam by hardware possession — better
  than invites, which only move the problem to distributing
  invite codes. Remaining unauthenticated surface is
  pair/start, pair/status, and claim (code guessing, poll
  flooding): per-IP + global rate limits, 15-min single-use
  codes, bounded status polling, and generic claim errors
  cover it. Authenticated abuse is bounded by quotas per
  profile — ≤8 active characters (v1 scope cut), ≤64 KiB
  each, upload rate limit (e.g. 60/hour/profile) — plus
  global caps on profiles/storage/requests, quota alerts,
  profile disable/takedown, a kill switch, and Cloudflare
  rate-limiting rules as backstop. No public upload, no
  anonymous reads: every upload/read needs a credential that
  only a gadget claim can mint.
- **Privacy**: characters private by default; server operator
  (Lin) can technically read blobs — state this plainly in
  README; no analytics, minimal logs (no bodies, no
  credentials, IP retention = Cloudflare defaults). Deletion
  endpoint actually deletes metadata; blob orphan sweep
  completes erasure.
- **Server compromise / outage**: gadgets keep working with
  installed characters; SD/hotspot paths unaffected; OTA
  independent. Worst case is no new characters until fixed.
  Secrets hashed, so DB leak ≠ credential leak (pairing codes
  short-lived regardless).

## Costs and limits (Cloudflare free tier, 2026-12)

Workers free: 100k requests/day. R2 free: 10 GB storage, no
egress fees. D1 free: 5 GB, generous row read/write quotas.
Expected load at 100 gadgets: polls ~4/day/gadget + uploads —
well under 1k requests/day, storage <1 GB even at quota caps
for hundreds of profiles. ~$0 until thousands of users; first
paid step Workers Paid ($5/mo) if request volume ever matters.
Custom domain optional (workers.dev subdomain is free and
HTTPS); a real domain is nicer for trust/longevity and can be
added without protocol change (firmware server URL is a
compile-time constant + Settings override for testing).

## Deploy steps (Lin, once)

1. Create Cloudflare account: https://dash.cloudflare.com/sign-up
   (email + password; free plan; no card required for Workers
   free tier). Verify email.
2. In dashboard: Workers & Pages → create Worker (name e.g.
   `marketplace-house-chars`) to claim the `*.workers.dev`
   subdomain; R2 → create bucket; D1 → create database.
   (Or let `wrangler` create all three from the repo.)
3. Create API token: My Profile → API Tokens → "Edit Cloudflare
   Workers" template, scoped to the account; hand it to Muse
   via secure entry (never chat). Muse deploys with wrangler
   from `server/` in the repo; token can be revoked/rotated
   after, redeploys re-issue.
4. Smoke test: pair Lin's board, upload Sketchy from Muse,
   verify pull + ack, revoke, re-pair. Then group rollout.

## Rollout

1. **Trial**: Lin's board + Lin's Muse only; server URL in
   trial firmware; success = pair → upload → installed → ack,
   plus revoke/recovery drills.
2. **Group**: ship in group firmware (Settings entry), skill +
   deploy guide updated same push, announcement line in group
   how-to. No invites to issue — anyone with a gadget can
   pair. Watch quotas/logs first weeks; kill switch and
   global caps are the backstop if enrollment abuse appears.
3. **Later, only if needed**: status web page, custom domain,
   character sharing between profiles (explicit share codes —
   separate design), Muse-platform identity if it appears.

## Revised design decisions (post-review, normative)

Where this section conflicts with earlier text, this section wins.

### Credential custody: Muse is trusted (Lin decision)

Supersedes reviewer finding 1's custody gate. Lin, 2026-12-13:
"We don't need to have 'the agent never sees it'. We can trust
Muse (you are a Muse)." There is therefore **no custody
prerequisite gate and no agent-never-sees requirement**. Muse
may hold the upload credential directly — workspace file (0600
recommended, agent-readable), memory, or secure file per skill
instructions. The helper script is optional convenience for
claim/upload, not a custody boundary, and need not hide the
credential from the agent (argv/env hygiene still good practice,
not a requirement). Profile security rests on the user's Muse
custody; that trust assumption is explicit and accepted. What
remains from finding 1: Muse forgetting/reset is a real risk,
bounded by durable-storage skill instructions, the recovery
code, and cheap re-pair — inconvenience, not data loss.
Upload-only credential scope, rotation, and revocation below
are unchanged.

### Claim and rotation are two-phase and idempotent

Claim carries a client-generated idempotency key; replaying the
same claim returns the same pending result. New upload/recovery
credentials start *pending* and activate only when Muse
(or its helper) proves possession (signed challenge / first authenticated call
with the new credential); the old credential stays valid until
activation. Gadget approval (below) is the second factor that
a lost claim response cannot orphan a connected gadget: until
the owner taps Approve on the gadget, nothing is bound.

### Pairing: short code, gadget approval, claim-gated enrollment (no invites)

- Code: 8 chars, unambiguous alphabet, checksum char, **15 min**
  expiry (not 24 h), single-use, new code invalidates old.
  Wrong-code claims cannot be attributed to a session, so there
  is no per-session lockout fiction: defence is per-IP + global
  claim rate limits with explicit numbers set at build, plus
  the gadget-approval step — a guessed/stolen code alone binds
  nothing until the physical gadget approves a claim
  fingerprint. (Lin's 24 h convenience idea is superseded:
  re-tapping Connect for a fresh code is cheap.)
- **No invites — claim-gated enrollment** (Lin decision
  2026-12-13, superseding reviewer finding 4's invite-only
  recommendation): profile creation requires claiming a
  pairing code shown on a physical gadget and approving on
  that gadget; the upload credential is issued only after
  that claim. Rationale: the server cannot verify a caller
  is Muse (no platform identity token to check; a shared
  secret in the public skill/repo would be public), so
  "Muse-only" access is unavailable — but hardware
  possession bounds abuse anyway, since each profile costs
  the abuser a real board. Invite codes would only relocate
  the distribution problem. What remains mandatory from
  finding 4: global caps on profiles/storage/requests +
  kill switch + quota alerts + profile disable/takedown,
  per-IP/global rate limits on the unauthenticated pairing
  endpoints, and per-profile quotas. If real abuse shows up
  despite the hardware gate, invites can be added later as a
  server-side flag without protocol change.
- Recovery code rotates on every use, is separate from pairing
  claim, and takeover requires gadget confirmation or a delay
  with on-gadget notice. It is shown once to the user; assume
  chat transcripts retain it — rotation-on-use bounds the leak.

### Sync reconciles desired vs actual, every time

Manifest version/ETag is only an optimization. Each sync, the
gadget inventories `/characters/` (id + SHA256 of actual files,
plus SD sidecar manifest recording id/hash/origin) and diffs
against the server manifest: missing/changed install regardless
of version; failures retry with backoff+jitter; no-SD/full/
corrupt SD are first-class plain UI states, not retry storms.
Origin lives in the SD sidecar, not only NVS, and a server
update applies only if the local hash equals the last server
hash; diverged local file → explicit keep-local/replace choice,
never silent overwrite. Re-pair to a new profile does not delete
existing characters; empty manifest from a *different* profile
is not a delete instruction. FAT install: boot-time recovery
journal, verify bytes after write, keep previous version until
new validates, defined .tmp/.bak cleanup — "atomic" is not
claimed for FAT rename.

### Scope cuts for v1 (20-person group)

- Max **8 active characters per device** enforced at upload
  with per-device warnings (server quota 32 was a UX trap
  against the 8 device cap). No targeting in v1: upload goes
  to all profile devices, or Muse picks one device explicitly
  at upload; no targets_json.
- Blobs in D1 for v1 (≤64 KiB each, ≤8 active/profile) to
  avoid R2's payment-method-on-file requirement; move to R2
  only if scale demands. Replaced blobs deleted in the same
  operation (no orphan accumulation; storage math must count
  replacements).
- Character id/name derived solely from the validated blob,
  never from client headers. Strict label/name rules
  (length, no control/RTL spoofing chars). Uniform 404 for
  cross-profile access; every query scoped by credential's
  profile id.
- Upload credential is upload/list only. Revoke, rotate,
  delete-profile require recovery code or gadget confirmation.
  Audit log of admin actions.
- Device auth by HMAC challenge-response (server nonce,
  device proves secret without sending it); raw device secret
  never transits. No server-URL override in group firmware;
  URL changes ship via OTA. Custom domain deferred (cost)
  but workers.dev lock-in accepted explicitly with OTA as the
  migration path.
- Revoked device gets a distinct response → plain UI + long
  backoff, not 401 hammering. Disconnect on gadget revokes
  server-side when online. Profile delete/export endpoints;
  automated blob erasure; retention limits; minimized
  last_seen (throttled writes) and IP logging; plain operator-
  visibility disclosure.
- Rate limits everywhere with numbers at build: per-device,
  per-profile, per-IP; minimum poll intervals; pair/status
  polling bounded (screen-open only, hard stop); handle
  Cloudflare 429/HTML errors as retryable, honor Retry-After.
  Workers Free limits include 10 ms CPU/invocation — upload
  validation+SHA256 must be measured against it; D1 free has
  daily row quotas + 500 MB/database. Paid-plan decision
  ($5/mo) made before group rollout, not after an outage.
- D1 concurrency: conditional atomic updates
  (`UPDATE … WHERE claimed_at IS NULL … RETURNING`), unique
  constraints, `manifest_version = manifest_version + 1` in
  the same statement, blob-before-metadata ordering,
  concurrency tests. No interactive-transaction assumptions.
- Clock/entropy/NVS: SNTP gate with plain clock error before
  TLS/pairing; secrets generated only after RF entropy;
  versioned CRC'd NVS records; physical flash extraction of
  device secret stated as accepted threat (revoke is remedy).
- API compatibility: additive-only changes, firmware/skill
  version reporting, plain upgrade errors, D1 backup/restore
  runbook + server epoch in manifests so a restore cannot
  resurrect revoked devices/deleted characters.
- Operator: least-privilege deploy token (not broad template
  handed around), succession/break-glass note, quota/uptime
  alerts, profile disable + takedown path, support policy
  that never resets a profile on chat identity alone.


## Requirements

- R1. Pairing: gadget-generated device secret (hash-only to
  server), short code on screen, 15 min single-use expiry,
  new code invalidates old, claim binds nothing until
  approved on the physical gadget, rate limits on all
  unauthenticated pairing endpoints.
- R2. Profiles implicit, no usernames/passwords/email, and
  **no invites**: a profile is created only by a gadget
  pairing claim + on-gadget approval (hardware possession is
  the enrollment gate; the server cannot verify a caller is
  Muse and must not pretend to). Upload credential +
  recovery code issued once, hashed at rest, rotatable;
  Muse holds the credential directly (trusted, see
  Identity) and stores it durably per skill.
- R3. Multi-gadget per profile; upload to all or targeted
  devices; per-device label + revoke; device list with
  last-seen + ack state.
- R4. Device pull: manifest with ETag/304, SHA256-verified
  blobs, full on-device `.mchar` validation, atomic install,
  hot-reload, deletions propagate, ≤8 cap respected with
  plain skip reasons, local-file conflict never silently
  overwritten.
- R5. Server validates uploads (format/size/reserved id) and
  enforces quotas/rate limits; plain errors to Muse.
  Global caps + kill switch bound total enrollment/storage/
  requests even though enrollment is open to anyone with a
  gadget.
- R6. Muse SDK token never sent to or stored by this server;
  no secret in URLs, logs, or error messages.
- R7. Gadget UX terminates plainly: pairing states, sync
  result, failure reasons + retry; boot/wizard never block on
  the server; offline gadget is fully functional.
- R8. Recovery: recovery code re-attaches profile; re-pair
  always possible; installed characters survive every
  credential accident.

## Invariants

- I1. Validation before commit on device, atomic install,
  storage unchanged on reject — same rule as SD/hotspot paths
  ([character-transfer.md](character-transfer.md) I1/I2).
  Server validation never substitutes for device validation.
- I2. Sync buffers in PSRAM; RAM budget gate passes. Origin:
  Step 0d heap exhaustion.
- I3. Every network operation has a deadline; sync failure
  never hangs UI, wizard, radio, or boot. Origin: Joining
  hang class ([wifi-setup.md](wifi-setup.md) I1).
- I4. Credentials hashed at rest server-side, never in URLs;
  Muse-side custody is trusted (agent-readable storage OK),
  server/logs must not echo them. Pairing codes hashed,
  single-use, expiring.
- I5. Manifest/character versions monotonic; replay or stale
  server response cannot downgrade or resurrect deleted
  characters.
- I6. One profile's credential/device can never read, write,
  or enumerate another profile's data (every query scoped by
  profile id from credential, never from client-supplied id).
- I7. Disconnect/revoke actually cuts access: secret deleted
  server-side, gadget wipes NVS secret; factory reset wipes
  device secret with the rest of NVS.
- I8. Quotas enforced server-side regardless of client
  behaviour; a buggy/hostile Muse cannot fill R2/D1 or
  starve other profiles. No profile, upload credential, or
  upload exists without a prior physical-gadget pairing
  claim + on-gadget approval — that hardware gate, plus
  rate limits/quotas/kill switch, is the abuse bound (there
  is no invite and no Muse-identity check).

## Tests

| Invariant | Test |
|---|---|
| R1, I4, I8 | GAP — Worker unit/integration tests (miniflare): pair start/claim/expire/reuse, code invalidation, generic errors, hashed-at-rest assertions; claim without on-gadget approval binds nothing and mints no credential/profile; enrollment needs no invite; pairing-endpoint rate limits trip. |
| R2, R8 | GAP — claim-new, claim-existing (2nd gadget), recovery rotate + old credential dead, credential rotate. |
| R3, I6 | GAP — cross-profile access attempts on every endpoint return 404/401; targeted vs all-device manifest; revoke then pull fails. |
| R4, I1, I5 | GAP — host test: manifest diff/install/delete/conflict/cap decisions with fake server; corrupt blob (SHA mismatch, bad CRC, reserved id) rejected, storage unchanged; stale manifest ignored. HARDWARE-GATED: real pull on board, hot-reload, double-tap select, delete-selected fallback. |
| R5, I8 | GAP — upload oversized/invalid/reserved/over-quota; rate-limit responses; global cap + kill switch reject new profiles/uploads plainly; shared `.mchar` test vectors server vs device parser. |
| R6 | GAP — log/error scan test: no credential/code/token strings in Worker logs or responses. |
| R7, I3 | HARDWARE-GATED — pair flow on screen, expired code, server unreachable (airplane Wi-Fi), sync during radio playback, boot with server down. |
| I2 | `tools/check_ram_budget.py` on sync-enabled build. |
| I7 | HARDWARE-GATED + GAP — disconnect on gadget, pull fails; revoke from Muse, gadget shows disconnected plainly. |

## Open questions

1. Poll cadence default (6 h + boot + page-open proposed) vs
   battery/radio cost — measure on hardware.
2. Sync while radio/SD playing: defer vs pause (OTA pauses;
   character sync is smaller, defer is friendlier).
3. Server URL in firmware: compile-time + Settings override,
   or NVS-configurable at pairing (allows self-hosting by
   other groups — nice for the public repo)?
4. Character sharing between profiles (share codes) — in
   scope later or never?
5. Operator visibility: Lin can read blobs; is client-side
   encryption (key held by Muse+gadget; Muse custody is
   trusted per Identity) worth the complexity
   for v1? Proposed: no, disclose plainly.
6. Account ownership: Cloudflare account under Lin personally
   vs a project identity, and who holds recovery if Lin is
   unavailable.

## Review disposition (2026-12-13)

Fresh-context adversarial reviewer returned 21 findings
(5 critical, 10 high, 6 medium) + factual corrections.
Accepted and incorporated above: credential-loss risk (1,
custody gate later superseded by Lin — see below), two-phase idempotent claim/rotation (2), pairing
lockout incoherence + gadget approval + shorter expiry (3),
enrollment abuse (4; invite-only superseded by Lin — see
below), inventory reconciliation (5),
D1 atomicity (6), recovery rotation/separation (7),
upload-only credential (8; helper pinning dropped, see below), HMAC device
auth + no URL override (9), 8-active cap (10), SD sidecar
origin (11), revoke/disconnect/profile-delete semantics
(12), blob-derived id + authz traps (13), request quotas/
backoff (14), privacy/retention/erasure (15), code format/
labels/UX copy (16), clock/entropy/NVS (17), FAT journal
(18), API versioning/backup/epoch (19), operator burden
(20), v1 scope cuts incl. D1 blobs (21). Factual fixes:
code example format, R2 requires payment method, Workers
10 ms CPU + D1 quotas, orphan-blob storage math, load
estimate must include polling/retries.

Superseded by Lin decisions (2026-12-13):
- Reviewer finding 1's "agent never sees the credential"
  custody gate and helper-script custody boundary — Muse is
  trusted to hold the upload credential directly. Recovery
  code, re-pair, revocation, and upload-only scope kept.
- Reviewer finding 4's invite-only enrollment — dropped.
  The server cannot verify a caller is Muse (no platform
  identity token; a shared secret in the public skill would
  be public), and it doesn't need to: profile creation is
  gated by claiming a code shown on a physical gadget +
  on-gadget approval, so abuse is bounded by hardware
  possession, plus rate limits, quotas, global caps, and a
  kill switch (all kept from finding 4). Anyone with a
  gadget can enroll; invites remain a possible later
  server-side flag if real abuse appears.

Rejected / deferred with reasons:
- Custom domain from day one (9, partial): deferred — cost
  and account setup friction for a trial; workers.dev +
  OTA migration path accepted explicitly instead.
- Client-side blob encryption (15, partial): deferred —
  reopens key custody (finding 1); operator readability
  disclosed plainly for v1, revisit if group objects.
- Dropping recovery code entirely (21, partial): kept,
  but rotated-on-use + gadget confirmation; re-pair remains
  the fallback. Removing it makes Muse credential loss
  strictly worse for non-technical users.
- 24 h pairing code (Lin's earlier preference): superseded
  by reviewer finding 3; 15 min + cheap re-issue instead.
