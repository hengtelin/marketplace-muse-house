/* mchar.h — .mchar v1: data-only SD-card character package for the
 * Muse gadget (host-side prototype; no ESP-IDF dependencies).
 *
 * Format (little-endian throughout; all multi-byte fields are read
 * byte-wise, never by casting structs onto the file bytes):
 *
 *   Header, 64 bytes:
 *     0   magic "MCHAR1\0\0" (8 bytes)
 *     8   version u16 = 1
 *     10  header_len u16 = 64
 *     12  total_len u32 (must equal the file length)
 *     16  flags u32 (bit0: cycle sections present; other bits reject)
 *     20  frame_id u8 (0 custom, 1 chubby, 2 girl_ana)
 *     21  palette_count u8 = 32
 *     22  rest_w u16, 24 rest_h u16
 *     26  display_name_len u8 (1..31), 27 id_len u8 (1..31)
 *     28..55 reserved, zero
 *     56  crc32_ieee u32 over the whole file with this field zeroed
 *     60  reserved u32, zero
 *   Then id bytes (slug [a-z0-9_-], no NUL), then display-name bytes
 *   (printable ASCII / valid UTF-8, no controls, no NUL).
 *   Then TLV sections to EOF: type u16 + len u32 + data.
 *     1 META, 2 RIG_PALETTE, 3 CYCLE_PALETTE, 4 REST_IDX_RLE,
 *     5 REST_MSK_RLE, 6 PROP, 7 CYCLE.
 *   Unknown types with the 0x8000 bit set are skipped; unknown
 *   critical types reject. Duplicates of ANY type reject,
 *   including skippable types. At most 16 sections total
 *   (including skippable). Sections must be sequential,
 *   in-bounds, with no trailing bytes.
 *   Parse order: file-size cap -> magic -> header fields ->
 *   total_len == actual length -> CRC -> id/display strings ->
 *   TLV walk. (A file too short to hold the 64-byte header is
 *   MCHAR_ERR_TRUNCATED; that bound is what makes the magic and
 *   header reads safe.) CRC is therefore verified before any
 *   string or TLV parsing.
 *
 *   META is a fixed 136 bytes: accent u32; 31 i32 milliunits (see
 *   mchar_field_t order); big_happy_eyes u8; head_style u8;
 *   cycle_flags u16; floor_item_kind u8; 3 reserved zero bytes.
 *   (4 + 31*4 + 1 + 1 + 2 + 1 + 3 = 136.)
 *
 *   Palettes are 32 x u32 RGB888 (top byte zero, entry 0 == 0).
 *   PROP is 84 bytes (14x6 palette indices, 255 = empty).
 *   CYCLE is 372 bytes: mini_a 14 rows x 12, mini_b 14x12,
 *   floor_item 4 rows x 9, no separators. Every byte must be in
 *   the spr_ch() alphabet of firmware-cycle-template
 *   (muse_pixel_template.c) plus '.' (transparent):
 *     '.' B D E F G H K N O T W Y
 *   (B=C_BM D/F=C_OUT E=C_IRIS G=C_LEAF H=C_BH K=C_SKIN
 *    N=C_NOSE O=C_HEART T=C_SKIND W=C_WHITE Y=C_TONGUE.)
 *   Any other byte, including other printable ASCII, rejects
 *   with MCHAR_ERR_CYCLE: in the template an unknown char falls
 *   through spr_ch() to C_BG and is drawn as a background
 *   rectangle erasing art.
 *   REST_*_RLE is PackBits-like: control 0..127 = literal run of
 *   control+1 bytes; 128..255 = repeat next byte (control-128+3)
 *   times. Decoded length is exactly rest_w*rest_h.
 *
 * Limits: file <= 65536; rest_w 16..192, rest_h 16..160,
 * pixels <= 24576; rest bbox inside the 256x160 stage; landmark
 * x in [-32,288], y in [-32,192] (stage units); skin bands
 * nondecreasing within [0,160]; floor_y in [120,160];
 * idx < 32; mask <= 5; mask != 0 implies idx != 0;
 * prop bytes < 32 or 255.
 *
 * Semantic validation (all milliunits where applicable):
 *   - Blend denominators >= 1000 (1 stage unit), strictly:
 *     band_chest_head_end - band_head_end >= 1000,
 *     band_pelvis_blend_end - band_chest_end >= 1000,
 *     band_root_blend_end - band_pelvis_end >= 1000.
 *     Other band adjacencies may be equal (Sketchy's
 *     band_pelvis_blend_end == band_pelvis_end is legal).
 *   - Figure minima: >= 500 mask-nonzero pixels, >= 100
 *     M_BODY (mask 1), >= 50 M_FACE (mask 4) pixels.
 *   - Relational landmarks: eye_l_x < eye_r_x,
 *     piv_shl_x < piv_shr_x, nub_l_x < nub_r_x, and pivot
 *     vertical order piv_neck_y < piv_chest_y < piv_pelvis_y
 *     < piv_ground_y.
 *   - floor_y >= rest_oy + rest_h - 8 (stage units).
 *
 * The parser allocates nothing. The caller supplies the decoded
 * idx/mask buffers; everything else lands in fixed arrays inside
 * mchar_character_t. On error the output struct contents are
 * unspecified (but never written out of bounds).
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MCHAR_VERSION        1
#define MCHAR_HEADER_LEN     64
#define MCHAR_MAX_FILE       65536
#define MCHAR_PALETTE_COUNT  32
#define MCHAR_META_LEN       136
#define MCHAR_PROP_LEN       84   /* 14x6 */
#define MCHAR_CYCLE_LEN      372  /* 168 + 168 + 36 */
#define MCHAR_MAX_PIXELS     24576
#define MCHAR_STAGE_W        256
#define MCHAR_STAGE_H        160
#define MCHAR_ID_MAX         31
#define MCHAR_DISPLAY_MAX    31
#define MCHAR_MAX_SECTIONS   16  /* total, including skippable */
/* Figure minima (mask values from rig.h: M_BODY=1, M_FACE=4). */
#define MCHAR_MASK_BODY      1
#define MCHAR_MASK_FACE      4
#define MCHAR_MIN_MASK_NONZERO 500
#define MCHAR_MIN_BODY_PIXELS  100
#define MCHAR_MIN_FACE_PIXELS  50
/* Allowed CYCLE sprite bytes: spr_ch() alphabet plus '.'. */
#define MCHAR_CYCLE_ALPHABET ".BDEFGHKNOTWY"

#define MCHAR_FLAG_CYCLE     0x1u

/* Section types. */
enum {
    MCHAR_SEC_META          = 1,
    MCHAR_SEC_RIG_PALETTE   = 2,
    MCHAR_SEC_CYCLE_PALETTE = 3,
    MCHAR_SEC_REST_IDX_RLE  = 4,
    MCHAR_SEC_REST_MSK_RLE  = 5,
    MCHAR_SEC_PROP          = 6,
    MCHAR_SEC_CYCLE         = 7,
    MCHAR_SEC_SKIPPABLE     = 0x8000
};

/* Frame ids (header byte 20). */
enum {
    MCHAR_FRAME_CUSTOM   = 0,
    MCHAR_FRAME_CHUBBY   = 1,
    MCHAR_FRAME_GIRL_ANA = 2
};

/* META milliunit fields, in wire order. Values are stage units x1000. */
typedef enum {
    MCHAR_F_REST_OX = 0,
    MCHAR_F_REST_OY,
    MCHAR_F_FLOOR_Y,
    MCHAR_F_PIV_GROUND_X, MCHAR_F_PIV_GROUND_Y,
    MCHAR_F_PIV_PELVIS_X, MCHAR_F_PIV_PELVIS_Y,
    MCHAR_F_PIV_CHEST_X,  MCHAR_F_PIV_CHEST_Y,
    MCHAR_F_PIV_NECK_X,   MCHAR_F_PIV_NECK_Y,
    MCHAR_F_PIV_SHL_X,    MCHAR_F_PIV_SHL_Y,
    MCHAR_F_PIV_SHR_X,    MCHAR_F_PIV_SHR_Y,
    MCHAR_F_NUB_L_X,      MCHAR_F_NUB_L_Y,
    MCHAR_F_NUB_R_X,      MCHAR_F_NUB_R_Y,
    MCHAR_F_EYE_L_X,      MCHAR_F_EYE_L_Y,
    MCHAR_F_EYE_R_X,      MCHAR_F_EYE_R_Y,
    MCHAR_F_MOUTH_X,      MCHAR_F_MOUTH_Y,
    MCHAR_F_BAND_HEAD_END,
    MCHAR_F_BAND_CHEST_HEAD_END,
    MCHAR_F_BAND_CHEST_END,
    MCHAR_F_BAND_PELVIS_BLEND_END,
    MCHAR_F_BAND_PELVIS_END,
    MCHAR_F_BAND_ROOT_BLEND_END,
    MCHAR_FIELD_COUNT   /* 31 */
} mchar_field_t;

/* cycle_flags bits (META). */
enum {
    MCHAR_CYCLE_BADGE        = 1u << 0,
    MCHAR_CYCLE_SPROUT       = 1u << 1,
    MCHAR_CYCLE_NOSE         = 1u << 2,
    MCHAR_CYCLE_AFRO         = 1u << 3,
    MCHAR_CYCLE_HAT_SKIP_EAR = 1u << 4,
    MCHAR_CYCLE_SCENE_FLAT   = 1u << 5
};

/* head_style / floor_item_kind values (META). */
enum { MCHAR_HEAD_EARS = 0, MCHAR_HEAD_BOB = 1 };
enum {
    MCHAR_FLOOR_GENERIC = 0,
    MCHAR_FLOOR_FLOWER  = 1,
    MCHAR_FLOOR_HONEY   = 2,
    MCHAR_FLOOR_MARKER  = 3
};

typedef enum {
    MCHAR_OK = 0,
    MCHAR_ERR_ARG,            /* NULL pointer / zero capacity argument */
    MCHAR_ERR_TOO_LARGE,      /* file > MCHAR_MAX_FILE */
    MCHAR_ERR_TRUNCATED,      /* file shorter than header/strings/sections claim */
    MCHAR_ERR_MAGIC,
    MCHAR_ERR_VERSION,
    MCHAR_ERR_HEADER_LEN,
    MCHAR_ERR_TOTAL_LEN,      /* total_len != actual length */
    MCHAR_ERR_FLAGS,          /* unknown flag bits, or cycle flag/section mismatch */
    MCHAR_ERR_FRAME,          /* frame_id > 2 */
    MCHAR_ERR_PALETTE_COUNT,  /* palette_count != 32 */
    MCHAR_ERR_RESERVED,       /* a reserved field is nonzero */
    MCHAR_ERR_CRC,
    MCHAR_ERR_ID,             /* id length or slug charset */
    MCHAR_ERR_DISPLAY,        /* display length / controls / invalid UTF-8 */
    MCHAR_ERR_REST_DIMS,      /* rest_w/rest_h/pixel-count limits */
    MCHAR_ERR_BUFFER,         /* caller idx/mask buffer too small */
    MCHAR_ERR_SECTION,        /* section header/data out of bounds, trailing bytes */
    MCHAR_ERR_SECTION_LEN,    /* fixed-size section with wrong length */
    MCHAR_ERR_SECTION_DUP,
    MCHAR_ERR_SECTION_UNKNOWN,/* unknown critical section type */
    MCHAR_ERR_SECTION_MISSING,/* a required section is absent */
    MCHAR_ERR_PALETTE,        /* top byte nonzero, or C_BG != 0 */
    MCHAR_ERR_META,           /* accent/big_happy/head_style/cycle_flags/floor kind */
    MCHAR_ERR_LANDMARK,       /* landmark/band/floor/bbox range or relation */
    MCHAR_ERR_RLE,            /* RLE overrun/underrun/trailing input */
    MCHAR_ERR_PIXEL,          /* idx/mask range, mask w/o idx, figure minima */
    MCHAR_ERR_PROP,           /* prop byte not <32 and not 255 */
    MCHAR_ERR_CYCLE,          /* cycle byte outside spr_ch alphabet + '.' */
    MCHAR_ERR_SECTION_COUNT   /* more than MCHAR_MAX_SECTIONS sections */
} mchar_err_t;

typedef struct {
    char     id[MCHAR_ID_MAX + 1];            /* NUL-terminated copy */
    char     display_name[MCHAR_DISPLAY_MAX + 1];
    uint8_t  frame_id;
    uint32_t flags;
    int      has_cycle;                       /* flags & MCHAR_FLAG_CYCLE */
    uint16_t rest_w, rest_h;
    /* META */
    uint32_t accent;                          /* RGB888 */
    int32_t  field[MCHAR_FIELD_COUNT];        /* milliunits, mchar_field_t order */
    uint8_t  big_happy_eyes;                  /* 0/1 */
    uint8_t  head_style;                      /* MCHAR_HEAD_* */
    uint16_t cycle_flags;                     /* MCHAR_CYCLE_* bits */
    uint8_t  floor_item_kind;                 /* MCHAR_FLOOR_* */
    /* Palettes (RGB888). cycle_palette valid only when has_cycle. */
    uint32_t rig_palette[MCHAR_PALETTE_COUNT];
    uint32_t cycle_palette[MCHAR_PALETTE_COUNT];
    /* Prop: 14x6 row-major palette indices, 255 = empty. */
    uint8_t  prop[MCHAR_PROP_LEN];
    /* Cycle sprites, NUL-terminated for convenience; valid only
     * when has_cycle. Rows are packed with no separators:
     * mini_* row r is bytes [r*12, r*12+12), floor_item row r is
     * [r*9, r*9+9). */
    char     mini_a[14 * 12 + 1];
    char     mini_b[14 * 12 + 1];
    char     floor_item[4 * 9 + 1];
    /* Decoded rest capture lives in the caller's buffers. */
    const uint8_t *rest_idx;
    const uint8_t *rest_msk;
} mchar_character_t;

/* Parse and validate a complete .mchar file held in memory.
 * idx_buf/msk_buf must each hold at least rest_w*rest_h bytes
 * (MCHAR_MAX_PIXELS always suffices). No allocation. */
mchar_err_t mchar_parse(const uint8_t *data, size_t len,
                        uint8_t *idx_buf, size_t idx_cap,
                        uint8_t *msk_buf, size_t msk_cap,
                        mchar_character_t *out);

/* CRC-32 (IEEE 802.3, reflected, poly 0xEDB88320) as stored in the
 * header. Exposed for exporters/tests. */
uint32_t mchar_crc32(const uint8_t *data, size_t len);

/* Human-readable error name, for logs. Never NULL. */
const char *mchar_err_str(mchar_err_t err);

#ifdef __cplusplus
}
#endif
