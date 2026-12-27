# Multi-layer character rest (0x8006 LAYERS v1) — beta.31 prepare

Status: **prepared, NOT published.** The unconfirmed-OTA-chain cap
blocks beta.31 until beta.30's OTA-sticks board check is confirmed
(beta.17–30 unconfirmed = 14, +beta.31 = 15 > 1, no waiver).
Design origin: `multilayer-rest-20261225/DESIGN.md` prototype
(census legacy 51 vs layered 0 on the prototype timeline).

## Problem

Authoring is layered (tail behind body, gloves in front of cheek,
ears under crown) but export flattened to one rest capture, so
occluded pixels do not exist in the file. When bones move parts
apart, revealed regions are background (armpit notch, ear-root
wedge, tail/body merge, cheek clipped by glove), patched by
authoring hacks (pads, sep bands) that distort the rest pose.

## Format

Skippable TLV `0x8006` LAYERS v1 carries complete-shape layers.
The flattened sections stay **mandatory and byte-identical to a
no-layers export**, so old firmware (skipping `0x8000`-bit TLVs)
renders exactly today's figure. Whole file stays ≤ 65,536 B.

The framework is **flexible**: the author chooses the layer
count (1..12), each layer's bone, and each layer's z-order.
There is no fixed layer scheme. Examples that all fit:

- 3 records: tail (behind) / body including cheek and ears
  baked in (skin-bands) / hands merged (front, one bone).
- 4 records / 3 z-bands: hands split per hand so each keeps an
  independent rigid/arm bone.
- Many per-part records (tail/ears/feet/body/cheeks/face/gloves).

Wire (little-endian, byte-wise reads): `ver u8=1, count u8,
flags u16 (bit0 authoritative, other bits 0), reserved u32=0`,
then `count` × 24-byte records `{bone u8, z i8, flags u8=0,
reserved u8=0, ox i16, oy i16, w u16, h u16, idx_rle_len u32,
msk_rle_len u32, reserved u32=0}`, then per record idx RLE,
msk RLE (same codec as REST_*_RLE, decoded exactly `w*h`).

Bone: 0 root, 1 pelvis, 2 chest, 3 head, 4 armL, 5 armR,
6 footL, 7 footR, 8 skin-bands (body blend), `16+k` rigid bone
k from `0x8004` (pivot/gain/max/parent reused; layer z wins).
z −4..4, painter order back-to-front, stable within z.
Caps: layers ≤ 12, sum `w*h` ≤ 49,152, `w` 1..192, `h` 1..160,
origin within stage ±32, sections ≤ 16 total (unchanged).
Pixel invariants: `idx < 32`, `msk ≤ 5`, `msk==0 <=> idx==0`;
mask values keep legacy meaning.

Authoring contract: each part drawn complete with its own
silhouette outline. The body layer's own outline is the
tail/body separation line; the complete body fills the armpit;
the complete cheek survives under the glove (hands z in front
of body/cheek). Flattened rest = painter composite of the
layers in z order. Exporter: `tools/muse/mchar_layers.py`
(`append_layers` keeps the flattened body a strict prefix,
enforces ≤ 65,536; `bake` composites parts into one record).

## Parser

A bad LAYERS TLV **never rejects the character**: unknown
version, unknown flag/reserved bits, flags bit0 clear, count
0 or >12, any record out of range (bone, z, dims, origin),
sum `w*h` > 49,152, RLE overrun or decode ≠ `w*h`, pixel
invariant violated, rigid reference `16+k` with `k` beyond the
declared rigid records, trailing bytes — all ignore the TLV
whole and render the flattened figure. Duplicate `0x8006`
still rejects (generic rule for all types).

Rigid-index rule: layer bone `16+k` indexes the *declared*
`0x8004` records. If any rigid bone was dropped by validation
the kept list no longer lines up, so layers referencing rigid
bones are ignored whole rather than moving with the wrong bone.

No-allocation contract preserved: `mchar_parse_ex` takes a
caller decode buffer (≤ 98,304 B); descriptors store byte
offsets. `mchar_parse` (no buffer) ignores layers. Load paths
allocate the cap-sized buffer in PSRAM at character load only,
free it immediately when the character has no valid layers,
shrink to the exact decoded size when it does, and degrade to
the flattened figure if the allocation fails. Registry entries
are boot-lifetime (character switch does not free; replaced
art loads at restart), so the layer buffer follows the same
ownership as rest idx/msk; every failure path frees it.

## Renderer

Branch at figure splat only (`splat_layers` in
`rig_cycle_engine.c`): stable-sort by z; per layer, dest bbox
from forward-transformed corners (skin layer: union over
head/chest/pelvis/root), expanded 2 px, clipped to stage;
inverse-map each dest pixel, nearest-sample, opaque writes
overwrite back-to-front. Affine bones invert directly; the
skin-bands layer inverts by 3-iteration fixed point (blend
weights depend only on source y). No per-frame allocation;
dest visits are counted (`rig2_layer_dest_visits`) and bounded
by the parser caps (sum layer px ≤ 49,152, rotated bboxes
inflate ~1.4×).

Skipped for layered characters: body-underlay double-draw (the
complete body layer is the underlay) and the legacy rigid z
passes. Unchanged: gapfill stages (safety net for inter-layer
seams; dropping `gapfill_figure` for layered chars is a
follow-up A/B), face overlays (still sample flattened rest for
baked-eye geometry; flattened buffers retained), props, floor.
Characters without layers take the untouched legacy path.

Note: `rig_cycle_engine.c` is normally generated; the generator
is not in this tree, so `splat_layers` was hand-ported from the
prototype harness. Re-running the generator must preserve it.

## Memory / perf (gate summary)

Per layered character retained: decoded layers
`2 × sum(w*h)` ≤ 98,304 B PSRAM (cheeked-mascot 3-record sample
50,460 B) plus 12 descriptors/slot static PSRAM. Worst case
8 registry slots all maximal: 8 × (49,152 rest + 98,304
layers) = 1,179,648 B vs last measured PSRAM free 3,916,700 /
largest 3,473,408 (beta.16, 2026-12-25). Internal heap: no new
allocation. CPU: cheeked-mascot dest visits mean ~31–34k/frame,
max ~47k (host census); device frame time is board-pending.

## Board checks owed before any publish

1. beta.30 OTA-sticks confirmation first (chain cap).
2. Layered cheeked mascot on device: lean/grab/wave visual, census
   behaviour, frame time, PSRAM health after load + dance.
3. Ana/Bangboo (no layers) regression on device.
4. Old-firmware fallback: previous beta renders the same
   `.mchar` flattened; invalid-layers file renders flattened.
5. OTA check after exercising a layered character at cap.
