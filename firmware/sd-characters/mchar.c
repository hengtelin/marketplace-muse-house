/* mchar.c — .mchar v1 parser/validator. See mchar.h for the format.
 * Portable C99, no allocation, every read bounds-checked, all
 * multi-byte fields decoded byte-wise (little-endian). */
#include "mchar.h"

#include <string.h>

/* ---- little-endian readers (callers guarantee bounds) ---- */
static uint16_t rd16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}
static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static int32_t rd32s(const uint8_t *p)
{
    uint32_t u = rd32(p);
    int32_t v;
    memcpy(&v, &u, sizeof v); /* implementation-defined-free sign reinterpret */
    return v;
}

uint32_t mchar_crc32(const uint8_t *data, size_t len)
{
    uint32_t crc = 0xFFFFFFFFu;
    size_t i;
    int k;
    if (!data) return 0;
    for (i = 0; i < len; i++) {
        crc ^= data[i];
        for (k = 0; k < 8; k++)
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)-(int32_t)(crc & 1u));
    }
    return crc ^ 0xFFFFFFFFu;
}

/* CRC over the file with the crc field (offset 56..59) zeroed,
 * computed in three pieces so the input is never modified. */
static uint32_t file_crc(const uint8_t *data, size_t len)
{
    static const uint8_t zeros[4] = {0, 0, 0, 0};
    /* Re-run the bitwise loop with a running state. */
    uint32_t crc = 0xFFFFFFFFu;
    size_t i;
    int k, part;
    for (part = 0; part < 3; part++) {
        const uint8_t *p;
        size_t n;
        if (part == 0)      { p = data;       n = 56; }
        else if (part == 1) { p = zeros;      n = 4; }
        else                { p = data + 60;  n = len - 60; }
        for (i = 0; i < n; i++) {
            crc ^= p[i];
            for (k = 0; k < 8; k++)
                crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)-(int32_t)(crc & 1u));
        }
    }
    return crc ^ 0xFFFFFFFFu;
}

const char *mchar_err_str(mchar_err_t err)
{
    switch (err) {
    case MCHAR_OK:                  return "ok";
    case MCHAR_ERR_ARG:             return "bad argument";
    case MCHAR_ERR_TOO_LARGE:       return "file too large";
    case MCHAR_ERR_TRUNCATED:       return "truncated";
    case MCHAR_ERR_MAGIC:           return "bad magic";
    case MCHAR_ERR_VERSION:         return "bad version";
    case MCHAR_ERR_HEADER_LEN:      return "bad header length";
    case MCHAR_ERR_TOTAL_LEN:       return "total_len mismatch";
    case MCHAR_ERR_FLAGS:           return "bad flags";
    case MCHAR_ERR_FRAME:           return "bad frame_id";
    case MCHAR_ERR_PALETTE_COUNT:   return "bad palette_count";
    case MCHAR_ERR_RESERVED:        return "reserved field nonzero";
    case MCHAR_ERR_CRC:             return "crc mismatch";
    case MCHAR_ERR_ID:              return "bad id";
    case MCHAR_ERR_DISPLAY:         return "bad display name";
    case MCHAR_ERR_REST_DIMS:       return "bad rest dimensions";
    case MCHAR_ERR_BUFFER:          return "caller buffer too small";
    case MCHAR_ERR_SECTION:         return "section out of bounds / trailing bytes";
    case MCHAR_ERR_SECTION_LEN:     return "bad section length";
    case MCHAR_ERR_SECTION_DUP:     return "duplicate section";
    case MCHAR_ERR_SECTION_UNKNOWN: return "unknown critical section";
    case MCHAR_ERR_SECTION_MISSING: return "required section missing";
    case MCHAR_ERR_PALETTE:         return "bad palette";
    case MCHAR_ERR_META:            return "bad meta";
    case MCHAR_ERR_LANDMARK:        return "landmark out of range";
    case MCHAR_ERR_RLE:             return "bad RLE stream";
    case MCHAR_ERR_PIXEL:           return "bad rest pixel";
    case MCHAR_ERR_PROP:            return "bad prop byte";
    case MCHAR_ERR_CYCLE:           return "bad cycle sprite";
    case MCHAR_ERR_SECTION_COUNT:   return "too many sections";
    }
    return "unknown error";
}

/* ---- string validation ---- */
static int valid_id(const uint8_t *p, size_t n)
{
    size_t i;
    if (n < 1 || n > MCHAR_ID_MAX) return 0;
    for (i = 0; i < n; i++) {
        uint8_t c = p[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
              c == '_' || c == '-'))
            return 0;
    }
    return 1;
}

/* Printable ASCII or well-formed UTF-8; no C0/C1 controls, no DEL,
 * no overlong forms, no surrogates, nothing above U+10FFFF. */
static int valid_display(const uint8_t *p, size_t n)
{
    size_t i = 0;
    if (n < 1 || n > MCHAR_DISPLAY_MAX) return 0;
    while (i < n) {
        uint8_t c = p[i];
        uint32_t cp;
        size_t extra, j;
        if (c < 0x80) {
            if (c < 0x20 || c == 0x7F) return 0;
            i++;
            continue;
        }
        if (c >= 0xC2 && c <= 0xDF)      { extra = 1; cp = c & 0x1F; }
        else if (c >= 0xE0 && c <= 0xEF) { extra = 2; cp = c & 0x0F; }
        else if (c >= 0xF0 && c <= 0xF4) { extra = 3; cp = c & 0x07; }
        else return 0; /* stray continuation, 0xC0/0xC1 overlong, 0xF5+ */
        if (i + extra >= n) return 0;
        for (j = 1; j <= extra; j++) {
            uint8_t cc = p[i + j];
            if ((cc & 0xC0) != 0x80) return 0;
            cp = (cp << 6) | (cc & 0x3F);
        }
        if (extra == 2 && cp < 0x800) return 0;          /* overlong */
        if (extra == 3 && cp < 0x10000) return 0;        /* overlong */
        if (cp >= 0xD800 && cp <= 0xDFFF) return 0;      /* surrogate */
        if (cp > 0x10FFFF) return 0;
        if (cp >= 0x80 && cp <= 0x9F) return 0;          /* C1 control */
        i += extra + 1;
    }
    return 1;
}

/* ---- RLE ---- */
/* Decode src[0..src_len) into dst[0..dst_len). The stream must be
 * consumed exactly and produce exactly dst_len bytes. */
static mchar_err_t rle_decode(const uint8_t *src, size_t src_len,
                              uint8_t *dst, size_t dst_len)
{
    size_t si = 0, di = 0;
    while (di < dst_len) {
        uint8_t ctrl;
        if (si >= src_len) return MCHAR_ERR_RLE; /* underrun */
        ctrl = src[si++];
        if (ctrl < 128) {
            size_t run = (size_t)ctrl + 1;
            if (run > dst_len - di) return MCHAR_ERR_RLE;  /* output overrun */
            if (run > src_len - si) return MCHAR_ERR_RLE;  /* input overrun */
            memcpy(dst + di, src + si, run);
            si += run;
            di += run;
        } else {
            size_t run = (size_t)(ctrl - 128) + 3;
            if (run > dst_len - di) return MCHAR_ERR_RLE;
            if (si >= src_len) return MCHAR_ERR_RLE;
            memset(dst + di, src[si++], run);
            di += run;
        }
    }
    if (si != src_len) return MCHAR_ERR_RLE; /* trailing input */
    return MCHAR_OK;
}

/* ---- section payload validators ---- */
static mchar_err_t parse_palette(const uint8_t *p, uint32_t out[32])
{
    int i;
    for (i = 0; i < MCHAR_PALETTE_COUNT; i++) {
        uint32_t v = rd32(p + 4 * i);
        if (v >> 24) return MCHAR_ERR_PALETTE; /* top byte must be zero */
        out[i] = v;
    }
    if (out[0] != 0) return MCHAR_ERR_PALETTE; /* C_BG must be 0 */
    return MCHAR_OK;
}

static int in_range(int32_t v, int32_t lo, int32_t hi)
{
    return v >= lo && v <= hi;
}

static mchar_err_t parse_meta(const uint8_t *p, uint16_t rest_w, uint16_t rest_h,
                              mchar_character_t *out)
{
    int i;
    /* Which milliunit fields are x vs y coordinates (for range checks).
     * rest_ox/oy, floor_y and the bands are checked separately. */
    static const int8_t is_x[MCHAR_FIELD_COUNT] = {
        -1, -1, -1,          /* rest_ox, rest_oy, floor_y */
         1,  0,  1,  0,  1,  0,  1,  0,  1,  0,  1,  0, /* pivots */
         1,  0,  1,  0,      /* nubs */
         1,  0,  1,  0,      /* eyes */
         1,  0,              /* mouth */
        -1, -1, -1, -1, -1, -1 /* bands */
    };

    out->accent = rd32(p);
    if (out->accent >> 24) return MCHAR_ERR_META;
    for (i = 0; i < MCHAR_FIELD_COUNT; i++)
        out->field[i] = rd32s(p + 4 + 4 * i);

    out->big_happy_eyes = p[128];
    out->head_style     = p[129];
    out->cycle_flags    = rd16(p + 130);
    out->floor_item_kind = p[132];
    if (p[133] || p[134] || p[135]) return MCHAR_ERR_RESERVED;
    if (out->big_happy_eyes > 1) return MCHAR_ERR_META;
    if (out->head_style > MCHAR_HEAD_BOB) return MCHAR_ERR_META;
    if (out->cycle_flags & (uint16_t)~0x3Fu) return MCHAR_ERR_META;
    if (out->floor_item_kind > MCHAR_FLOOR_MARKER) return MCHAR_ERR_META;

    /* Rest bbox inside the 256x160 stage. */
    if (!in_range(out->field[MCHAR_F_REST_OX], 0,
                  (MCHAR_STAGE_W - rest_w) * 1000))
        return MCHAR_ERR_LANDMARK;
    if (!in_range(out->field[MCHAR_F_REST_OY], 0,
                  (MCHAR_STAGE_H - rest_h) * 1000))
        return MCHAR_ERR_LANDMARK;
    if (!in_range(out->field[MCHAR_F_FLOOR_Y], 120000, 160000))
        return MCHAR_ERR_LANDMARK;
    for (i = 0; i < MCHAR_FIELD_COUNT; i++) {
        if (is_x[i] == 1 && !in_range(out->field[i], -32000, 288000))
            return MCHAR_ERR_LANDMARK;
        if (is_x[i] == 0 && !in_range(out->field[i], -32000, 192000))
            return MCHAR_ERR_LANDMARK;
    }
    /* Skin bands: nondecreasing, within [0,160]. */
    for (i = MCHAR_F_BAND_HEAD_END; i <= MCHAR_F_BAND_ROOT_BLEND_END; i++) {
        if (!in_range(out->field[i], 0, 160000)) return MCHAR_ERR_LANDMARK;
        if (i > MCHAR_F_BAND_HEAD_END && out->field[i] < out->field[i - 1])
            return MCHAR_ERR_LANDMARK;
    }
    /* Blend denominators strictly positive by >= 1 stage unit
     * (1000 milliunits): the skinning blend divides by these.
     * Other adjacencies may be equal (Sketchy's
     * band_pelvis_blend_end == band_pelvis_end must pass). */
    if (out->field[MCHAR_F_BAND_CHEST_HEAD_END] -
        out->field[MCHAR_F_BAND_HEAD_END] < 1000)
        return MCHAR_ERR_LANDMARK;
    if (out->field[MCHAR_F_BAND_PELVIS_BLEND_END] -
        out->field[MCHAR_F_BAND_CHEST_END] < 1000)
        return MCHAR_ERR_LANDMARK;
    if (out->field[MCHAR_F_BAND_ROOT_BLEND_END] -
        out->field[MCHAR_F_BAND_PELVIS_END] < 1000)
        return MCHAR_ERR_LANDMARK;
    /* Relational landmarks: left/right pairs ordered, pivots
     * strictly descending neck -> chest -> pelvis -> ground. */
    if (!(out->field[MCHAR_F_EYE_L_X] < out->field[MCHAR_F_EYE_R_X]))
        return MCHAR_ERR_LANDMARK;
    if (!(out->field[MCHAR_F_PIV_SHL_X] < out->field[MCHAR_F_PIV_SHR_X]))
        return MCHAR_ERR_LANDMARK;
    if (!(out->field[MCHAR_F_NUB_L_X] < out->field[MCHAR_F_NUB_R_X]))
        return MCHAR_ERR_LANDMARK;
    if (!(out->field[MCHAR_F_PIV_NECK_Y] < out->field[MCHAR_F_PIV_CHEST_Y] &&
          out->field[MCHAR_F_PIV_CHEST_Y] < out->field[MCHAR_F_PIV_PELVIS_Y] &&
          out->field[MCHAR_F_PIV_PELVIS_Y] < out->field[MCHAR_F_PIV_GROUND_Y]))
        return MCHAR_ERR_LANDMARK;
    /* Floor at (nearly) the rest capture's bottom:
     * floor_y >= rest_oy + rest_h - 8 stage units. */
    if (out->field[MCHAR_F_FLOOR_Y] <
        out->field[MCHAR_F_REST_OY] + (int32_t)rest_h * 1000 - 8000)
        return MCHAR_ERR_LANDMARK;
    return MCHAR_OK;
}

/* ---- main entry ---- */
mchar_err_t mchar_parse(const uint8_t *data, size_t len,
                        uint8_t *idx_buf, size_t idx_cap,
                        uint8_t *msk_buf, size_t msk_cap,
                        mchar_character_t *out)
{
    static const uint8_t magic[8] = {'M','C','H','A','R','1',0,0};
    uint32_t flags, total_len;
    uint16_t rest_w, rest_h;
    size_t pixels, pos;
    uint8_t id_len, display_len;
    /* Section payload locations, filled during the TLV walk. */
    const uint8_t *sec[8];
    uint32_t sec_len[8];
    int seen[8];
    int i;

    /* Parse order (frozen spec): file-size cap -> magic -> header
     * fields -> total_len == actual -> CRC -> strings -> TLV walk.
     * The truncated check only bounds the header reads. */
    if (!data || !idx_buf || !msk_buf || !out) return MCHAR_ERR_ARG;
    if (len > MCHAR_MAX_FILE) return MCHAR_ERR_TOO_LARGE;
    if (len >= 8 && memcmp(data, magic, 8) != 0) return MCHAR_ERR_MAGIC;
    if (len < MCHAR_HEADER_LEN) return MCHAR_ERR_TRUNCATED;
    if (memcmp(data, magic, 8) != 0) return MCHAR_ERR_MAGIC;
    /* Header fields. */
    if (rd16(data + 8) != MCHAR_VERSION) return MCHAR_ERR_VERSION;
    if (rd16(data + 10) != MCHAR_HEADER_LEN) return MCHAR_ERR_HEADER_LEN;
    flags = rd32(data + 16);
    if (flags & ~MCHAR_FLAG_CYCLE) return MCHAR_ERR_FLAGS;
    if (data[20] > MCHAR_FRAME_GIRL_ANA) return MCHAR_ERR_FRAME;
    if (data[21] != MCHAR_PALETTE_COUNT) return MCHAR_ERR_PALETTE_COUNT;
    rest_w = rd16(data + 22);
    rest_h = rd16(data + 24);
    display_len = data[26];
    id_len = data[27];
    for (i = 28; i < 56; i++)
        if (data[i]) return MCHAR_ERR_RESERVED;
    if (rd32(data + 60) != 0) return MCHAR_ERR_RESERVED;
    /* Rest dims range-checked before the pixel product. */
    if (rest_w < 16 || rest_w > 192 || rest_h < 16 || rest_h > 160)
        return MCHAR_ERR_REST_DIMS;
    pixels = (size_t)rest_w * (size_t)rest_h;
    if (pixels > MCHAR_MAX_PIXELS) return MCHAR_ERR_REST_DIMS;
    /* total_len, then CRC -- before any string/TLV parsing, so a
     * corrupt file reports CRC even if its TLVs are also bad. */
    total_len = rd32(data + 12);
    if ((size_t)total_len != len) return MCHAR_ERR_TOTAL_LEN;
    if (file_crc(data, len) != rd32(data + 56)) return MCHAR_ERR_CRC;
    if (idx_cap < pixels || msk_cap < pixels) return MCHAR_ERR_BUFFER;

    pos = MCHAR_HEADER_LEN;
    if ((size_t)id_len > len - pos) return MCHAR_ERR_TRUNCATED;
    if (!valid_id(data + pos, id_len)) return MCHAR_ERR_ID;
    pos += id_len;
    if ((size_t)display_len > len - pos) return MCHAR_ERR_TRUNCATED;
    if (!valid_display(data + pos, display_len)) return MCHAR_ERR_DISPLAY;
    pos += display_len;

    memset(out, 0, sizeof *out);
    memcpy(out->id, data + MCHAR_HEADER_LEN, id_len);
    out->id[id_len] = '\0';
    memcpy(out->display_name, data + MCHAR_HEADER_LEN + id_len, display_len);
    out->display_name[display_len] = '\0';
    out->frame_id = data[20];
    out->flags = flags;
    out->has_cycle = (flags & MCHAR_FLAG_CYCLE) != 0;
    out->rest_w = rest_w;
    out->rest_h = rest_h;

    /* TLV walk: sequential, in-bounds, no trailing bytes. Payload
     * validation happens after the walk so structural errors
     * (dup/unknown/overrun) win over content errors. */
    memset(sec, 0, sizeof sec);
    memset(sec_len, 0, sizeof sec_len);
    memset(seen, 0, sizeof seen);
    {
        uint16_t seen_skip[MCHAR_MAX_SECTIONS];
        int n_sections = 0, n_skip = 0, k;
        while (pos < len) {
            uint16_t type;
            uint32_t slen;
            if (len - pos < 6) return MCHAR_ERR_SECTION; /* trailing bytes */
            type = rd16(data + pos);
            slen = rd32(data + pos + 2);
            pos += 6;
            if ((size_t)slen > len - pos) return MCHAR_ERR_SECTION;
            /* At most 16 sections total, including skippable. */
            if (n_sections >= MCHAR_MAX_SECTIONS)
                return MCHAR_ERR_SECTION_COUNT;
            n_sections++;
            if (type >= 1 && type <= 7) {
                if (seen[type]) return MCHAR_ERR_SECTION_DUP;
                seen[type] = 1;
                sec[type] = data + pos;
                sec_len[type] = slen;
            } else if (type & MCHAR_SEC_SKIPPABLE) {
                /* Skippable unknown section: ignore payload, but
                 * duplicates of a skippable type reject like any
                 * other duplicate. */
                for (k = 0; k < n_skip; k++)
                    if (seen_skip[k] == type)
                        return MCHAR_ERR_SECTION_DUP;
                seen_skip[n_skip++] = type;
            } else {
                return MCHAR_ERR_SECTION_UNKNOWN;
            }
            pos += slen;
        }
    }

    if (!seen[MCHAR_SEC_META] || !seen[MCHAR_SEC_RIG_PALETTE] ||
        !seen[MCHAR_SEC_REST_IDX_RLE] || !seen[MCHAR_SEC_REST_MSK_RLE] ||
        !seen[MCHAR_SEC_PROP])
        return MCHAR_ERR_SECTION_MISSING;
    if (out->has_cycle) {
        if (!seen[MCHAR_SEC_CYCLE_PALETTE] || !seen[MCHAR_SEC_CYCLE])
            return MCHAR_ERR_FLAGS;
    } else {
        if (seen[MCHAR_SEC_CYCLE_PALETTE] || seen[MCHAR_SEC_CYCLE])
            return MCHAR_ERR_FLAGS;
    }

    if (sec_len[MCHAR_SEC_META] != MCHAR_META_LEN)
        return MCHAR_ERR_SECTION_LEN;
    if (sec_len[MCHAR_SEC_RIG_PALETTE] != 4u * MCHAR_PALETTE_COUNT)
        return MCHAR_ERR_SECTION_LEN;
    if (out->has_cycle &&
        sec_len[MCHAR_SEC_CYCLE_PALETTE] != 4u * MCHAR_PALETTE_COUNT)
        return MCHAR_ERR_SECTION_LEN;
    if (sec_len[MCHAR_SEC_PROP] != MCHAR_PROP_LEN)
        return MCHAR_ERR_SECTION_LEN;
    if (out->has_cycle && sec_len[MCHAR_SEC_CYCLE] != MCHAR_CYCLE_LEN)
        return MCHAR_ERR_SECTION_LEN;

    {
        mchar_err_t e = parse_meta(sec[MCHAR_SEC_META], rest_w, rest_h, out);
        if (e != MCHAR_OK) return e;
        e = parse_palette(sec[MCHAR_SEC_RIG_PALETTE], out->rig_palette);
        if (e != MCHAR_OK) return e;
        if (out->has_cycle) {
            e = parse_palette(sec[MCHAR_SEC_CYCLE_PALETTE], out->cycle_palette);
            if (e != MCHAR_OK) return e;
        }
    }

    memcpy(out->prop, sec[MCHAR_SEC_PROP], MCHAR_PROP_LEN);
    for (i = 0; i < MCHAR_PROP_LEN; i++)
        if (out->prop[i] != 255 && out->prop[i] >= MCHAR_PALETTE_COUNT)
            return MCHAR_ERR_PROP;

    if (out->has_cycle) {
        const uint8_t *c = sec[MCHAR_SEC_CYCLE];
        int j;
        for (j = 0; j < MCHAR_CYCLE_LEN; j++)
            if (c[j] == 0 || !strchr(MCHAR_CYCLE_ALPHABET, c[j]))
                return MCHAR_ERR_CYCLE;
        memcpy(out->mini_a, c, 168);
        out->mini_a[168] = '\0';
        memcpy(out->mini_b, c + 168, 168);
        out->mini_b[168] = '\0';
        memcpy(out->floor_item, c + 336, 36);
        out->floor_item[36] = '\0';
    }

    {
        mchar_err_t e = rle_decode(sec[MCHAR_SEC_REST_IDX_RLE],
                                   sec_len[MCHAR_SEC_REST_IDX_RLE],
                                   idx_buf, pixels);
        if (e != MCHAR_OK) return e;
        e = rle_decode(sec[MCHAR_SEC_REST_MSK_RLE],
                       sec_len[MCHAR_SEC_REST_MSK_RLE],
                       msk_buf, pixels);
        if (e != MCHAR_OK) return e;
    }
    {
        size_t j;
        size_t n_nonzero = 0, n_body = 0, n_face = 0;
        for (j = 0; j < pixels; j++) {
            if (idx_buf[j] >= MCHAR_PALETTE_COUNT) return MCHAR_ERR_PIXEL;
            if (msk_buf[j] > 5) return MCHAR_ERR_PIXEL;
            if (msk_buf[j] != 0 && idx_buf[j] == 0) return MCHAR_ERR_PIXEL;
            if (msk_buf[j] != 0) n_nonzero++;
            if (msk_buf[j] == MCHAR_MASK_BODY) n_body++;
            if (msk_buf[j] == MCHAR_MASK_FACE) n_face++;
        }
        /* Figure minima: an all-zero mask is an invisible
         * character; no M_FACE makes face geometry nonsense. */
        if (n_nonzero < MCHAR_MIN_MASK_NONZERO ||
            n_body < MCHAR_MIN_BODY_PIXELS ||
            n_face < MCHAR_MIN_FACE_PIXELS)
            return MCHAR_ERR_PIXEL;
    }
    out->rest_idx = idx_buf;
    out->rest_msk = msk_buf;
    return MCHAR_OK;
}
