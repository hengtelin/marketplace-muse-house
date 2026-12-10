/*
 * Copyright (c) Meta Platforms, Inc. and affiliates.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

/*
 * microSD MP3 player (the owner). The ES3C28P's card slot is wired to the
 * SDMMC host (CLK 38, CMD 40, D0 39, D1 41, D2 48, D3 47 -- see the
 * board file's pin map); those pins are fixed for this board, so the
 * mount lives here rather than in a board hook. The card mounts
 * lazily, the first time the SD tile is opened, and a failed mount is
 * just the NO_CARD state: opening the tile again retries.
 *
 * A single worker task owns the card and the decoder. It scans
 * /sdcard, /sdcard/music and each /music subfolder for .mp3 files
 * when asked (tile opened, nothing playing). The scan publishes one
 * flat list grouped by folder -- card root, loose /music files, then
 * one group per subfolder -- and plays the wanted track: fread into a staging
 * buffer, minimp3 decode, downmix + resample to the speaker's 16 kHz
 * mono, muse_audio_write() -- the same decode path as the radio,
 * minus the network (a file needs no jitter ring; the staging buffer
 * and the blocking write pace everything). At EOF it advances to the
 * next track, wrapping to the first track of the same folder group;
 * tracks that fail to open or decode are skipped, and if every track
 * in the group fails in one pass it stops instead of spinning.
 *
 * Speaker etiquette mirrors the radio: muse_sdplay_play() stops the
 * radio, muse_radio_play() stops this player, and muse_voice.c stops
 * both when a talk turn starts.
 */

#include "muse_sdplay.h"

#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#include "driver/sdmmc_host.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"   /* xTaskCreateWithCaps */
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "minimp3.h"
#include "sdmmc_cmd.h"

#include "muse_audio.h"
#include "muse_board.h"
#include "muse_radio.h"
#include "muse_settings.h"
#include "muse_text.h"

static const char *TAG = "muse_sdplay";

/* ES3C28P microSD slot (SDMMC, 4-bit). Fixed for this board. */
#define SD_PIN_CLK 38
#define SD_PIN_CMD 40
#define SD_PIN_D0 39
#define SD_PIN_D1 41
#define SD_PIN_D2 48
#define SD_PIN_D3 47
#define SD_MOUNT "/sdcard"

#define MAX_TRACKS 256
#define MAX_GROUPS 16
#define NAME_CAP 96
#define PATH_CAP 288
#define INBUF_CAP 8192   /* decoder staging, same size as the radio's */

typedef struct {
    char name[NAME_CAP];   /* basename without the .mp3 extension */
    char path[PATH_CAP];
} track_t;

/* A named run of the flat track list: one folder's tracks, in the
 * order they are published (and played). */
typedef struct {
    char name[NAME_CAP];   /* "CARD ROOT", "MUSIC", or a folder name */
    int first;             /* index of the group's first track */
    int count;
} group_t;

/* The published list: written by the worker (under s_list_lock) on a
 * scan, read by the API and the tile. */
static track_t *s_tracks;
static track_t *s_scan;   /* the worker's collection buffer */
static group_t *s_groups;
static group_t *s_scan_groups;   /* the worker's collection buffer */
static volatile int s_count;
static volatile int s_group_count;
static volatile int s_list_gen;
static SemaphoreHandle_t s_list_lock;

/* Set by the API (any task), read by the worker. Single words, so
 * volatile is enough; the now-playing string has its own lock. */
static volatile int s_want = -1;   /* track to play, -1 = stopped */
static volatile muse_sdplay_state_t s_state = MUSE_SDPLAY_NO_CARD;
static volatile int s_index = -1;
static volatile bool s_mounted;
static volatile bool s_scan_req;
static sdmmc_card_t *s_card;
static TaskHandle_t s_task;
static char s_now[NAME_CAP];
static SemaphoreHandle_t s_now_lock;

/* ---------- small helpers ---------- */

static void set_now(const char *name)
{
    if (s_now_lock) {
        xSemaphoreTake(s_now_lock, portMAX_DELAY);
    }
    strlcpy(s_now, name, sizeof(s_now));
    if (s_now_lock) {
        xSemaphoreGive(s_now_lock);
    }
}

int muse_sdplay_count(void)
{
    return s_count;
}

int muse_sdplay_list_gen(void)
{
    return s_list_gen;
}

int muse_sdplay_group_count(void)
{
    return s_group_count;
}

/* The group's display name (small rotation of buffers, as in
 * muse_sdplay_name: callers use the text immediately) plus its first
 * track index and track count. NULL when there is no such group. */
const char *muse_sdplay_group(int index, int *first, int *count)
{
    static char bufs[2][NAME_CAP];
    static unsigned rot;
    char *out = bufs[rot++ % 2];
    out[0] = '\0';
    if (first) {
        *first = 0;
    }
    if (count) {
        *count = 0;
    }
    bool ok = false;
    if (s_list_lock) {
        xSemaphoreTake(s_list_lock, portMAX_DELAY);
    }
    if (index >= 0 && index < s_group_count && s_groups) {
        strlcpy(out, s_groups[index].name, NAME_CAP);
        if (first) {
            *first = s_groups[index].first;
        }
        if (count) {
            *count = s_groups[index].count;
        }
        ok = true;
    }
    if (s_list_lock) {
        xSemaphoreGive(s_list_lock);
    }
    return ok ? out : NULL;
}

/* The [first, last] track range that next/prev/auto-advance wrap
 * inside: the group containing `track`. Groups tile the published
 * list contiguously from 0, so a track past the last group (more
 * folders than MAX_GROUPS) belongs to the ungrouped tail that runs
 * from the last group's end to the end of the list; with no groups
 * at all the range is the whole list. */
static void group_range(int track, int *first, int *last)
{
    int f = 0, l = s_count - 1;
    if (s_list_lock) {
        xSemaphoreTake(s_list_lock, portMAX_DELAY);
    }
    if (s_groups && s_count > 0) {
        int covered = 0;
        bool found = false;
        for (int g = 0; g < s_group_count; g++) {
            int gf = s_groups[g].first, gc = s_groups[g].count;
            if (gf + gc > covered) {
                covered = gf + gc;
            }
            if (!found && track >= gf && track < gf + gc) {
                f = gf;
                l = gf + gc - 1;
                found = true;
            }
        }
        if (!found) {
            f = covered;   /* ungrouped tail (or no groups at all) */
        }
    }
    if (s_list_lock) {
        xSemaphoreGive(s_list_lock);
    }
    *first = f;
    *last = l;
}

/* Copies into a small rotation of buffers: callers (the tile, while
 * building rows) use the text immediately, and the list can be
 * rescanned underneath them. */
const char *muse_sdplay_name(int index)
{
    static char bufs[4][NAME_CAP];
    static unsigned rot;
    char *out = bufs[rot++ % 4];
    out[0] = '\0';
    if (s_list_lock) {
        xSemaphoreTake(s_list_lock, portMAX_DELAY);
    }
    if (index >= 0 && index < s_count && s_tracks) {
        strlcpy(out, s_tracks[index].name, NAME_CAP);
    }
    if (s_list_lock) {
        xSemaphoreGive(s_list_lock);
    }
    return out;
}

muse_sdplay_state_t muse_sdplay_state(void)
{
    return s_state;
}

int muse_sdplay_index(void)
{
    return s_index;
}

void muse_sdplay_track(char *out, int cap)
{
    if (cap <= 0) {
        return;
    }
    if (s_now_lock) {
        xSemaphoreTake(s_now_lock, portMAX_DELAY);
    }
    strlcpy(out, s_now, cap);
    if (s_now_lock) {
        xSemaphoreGive(s_now_lock);
    }
}

/* ---------- resampler: linear interpolation to MUSE_AUDIO_RATE ----------
 * (Copied from muse_radio.c; the radio keeps its own.) */

typedef struct {
    float step;   /* input samples per output sample */
    float pos;    /* fractional read position in the current buffer;
                     -1..0 reads `last`, the previous buffer's tail */
    int16_t last;
} rs_t;

static void rs_init(rs_t *r, int in_rate)
{
    r->step = (float)in_rate / MUSE_AUDIO_RATE;
    r->pos = 0;
    r->last = 0;
}

/* `in` is mono. Returns samples written to `out` (capacity out_cap). */
static size_t rs_run(rs_t *r, const int16_t *in, size_t n, int16_t *out, size_t out_cap)
{
    size_t produced = 0;
    while (produced < out_cap) {
        long i = (long)floorf(r->pos);
        if (i + 1 >= (long)n) {
            break;   /* need one sample past the position */
        }
        float frac = r->pos - (float)i;
        int32_t a = i < 0 ? r->last : in[i];
        int32_t b = in[i + 1];
        out[produced++] = (int16_t)(a + (int32_t)((b - a) * frac));
        r->pos += r->step;
    }
    if (n) {
        r->last = in[n - 1];
        r->pos -= (float)n;
    }
    return produced;
}

/* ---------- mounting and scanning (worker task only) ---------- */

static bool has_mp3_ext(const char *name)
{
    size_t len = strlen(name);
    return len > 4 && strcasecmp(name + len - 4, ".mp3") == 0;
}

/* Collects one directory's .mp3 files into s_scan. Returns false when
 * the directory itself would not open (card gone or never mounted). */
static bool scan_dir(const char *dir, int *n)
{
    DIR *d = opendir(dir);
    if (!d) {
        return false;
    }
    struct dirent *ent;
    int seen = 0, kept = 0;
    while (*n < MAX_TRACKS && (ent = readdir(d)) != NULL) {
        seen++;
        const char *base = ent->d_name;
        if (base[0] == '.' || !has_mp3_ext(base)) {
            continue;   /* also skips macOS "._" sidecar files */
        }
        kept++;
        track_t *t = &s_scan[*n];
        strlcpy(t->path, dir, sizeof(t->path));
        strlcat(t->path, "/", sizeof(t->path));
        if (strlcat(t->path, base, sizeof(t->path)) >= sizeof(t->path)) {
            continue;   /* path too long to ever open: skip the track */
        }
        strlcpy(t->name, base, sizeof(t->name));
        t->name[strlen(t->name) - 4] = '\0';
        (*n)++;
    }
    closedir(d);
    ESP_LOGI(TAG, "scan %s: %d entries, %d mp3 kept", dir, seen, kept);
    return true;
}

static int track_cmp(const void *a, const void *b)
{
    int c = strcasecmp(((const track_t *)a)->name, ((const track_t *)b)->name);
    return c ? c : strcmp(((const track_t *)a)->path, ((const track_t *)b)->path);
}

static void publish_list(int n, int ng)
{
    if (s_list_lock) {
        xSemaphoreTake(s_list_lock, portMAX_DELAY);
    }
    if (n > 0) {
        memcpy(s_tracks, s_scan, (size_t)n * sizeof(track_t));
    }
    if (ng > 0) {
        memcpy(s_groups, s_scan_groups, (size_t)ng * sizeof(group_t));
    }
    s_count = n;
    s_group_count = ng;
    s_list_gen++;
    if (s_list_lock) {
        xSemaphoreGive(s_list_lock);
    }
}

/* Sorts the tracks just collected into s_scan[start..n) by display
 * name and, when any were found, records them as the next group.
 * Tracks past the group cap stay in the list, just without a group. */
static void finish_group(const char *name, int start, int n, int *ng)
{
    int count = n - start;
    if (count <= 0) {
        return;
    }
    if (count > 1) {
        qsort(&s_scan[start], (size_t)count, sizeof(track_t), track_cmp);
    }
    if (*ng >= MAX_GROUPS) {
        return;
    }
    group_t *g = &s_scan_groups[*ng];
    strlcpy(g->name, name, sizeof(g->name));
    g->first = start;
    g->count = count;
    (*ng)++;
}

static int subdir_cmp(const void *a, const void *b)
{
    return strcasecmp((const char *)a, (const char *)b);
}

/* One group per subdirectory of /music: one level only (folders
 * inside a folder are not entered), alphabetical by folder name. */
static void scan_subdir_groups(int *n, int *ng)
{
    char names[MAX_GROUPS][256];
    int ndirs = 0;
    DIR *d = opendir(SD_MOUNT "/music");
    if (!d) {
        return;
    }
    struct dirent *ent;
    while (ndirs < MAX_GROUPS && (ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') {
            continue;
        }
        bool is_dir = ent->d_type == DT_DIR;
        if (!is_dir && ent->d_type == DT_UNKNOWN) {
            char path[PATH_CAP];
            struct stat st;
            snprintf(path, sizeof(path), "%s/%s", SD_MOUNT "/music", ent->d_name);
            is_dir = stat(path, &st) == 0 && S_ISDIR(st.st_mode);
        }
        if (is_dir) {
            strlcpy(names[ndirs++], ent->d_name, sizeof(names[0]));
        }
    }
    closedir(d);
    if (ndirs > 1) {
        qsort(names, (size_t)ndirs, sizeof(names[0]), subdir_cmp);
    }
    for (int i = 0; i < ndirs && *n < MAX_TRACKS; i++) {
        char path[PATH_CAP];
        if (snprintf(path, sizeof(path), "%s/%s", SD_MOUNT "/music", names[i]) >= (int)sizeof(path)) {
            continue;   /* path too long to ever open: skip the folder */
        }
        int start = *n;
        if (scan_dir(path, n)) {
            finish_group(names[i], start, *n, ng);
        }
    }
}

static void do_unmount(void)
{
    if (s_mounted) {
        esp_vfs_fat_sdcard_unmount(SD_MOUNT, s_card);
        s_card = NULL;
        s_mounted = false;
    }
}

/* Mount (if needed) and rescan. Worker task only, and only while
 * stopped: the list must not move under a playing track. */
static void do_mount_scan(void)
{
    if (!s_mounted) {
        sdmmc_host_t host = SDMMC_HOST_DEFAULT();
        sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
        slot.width = 4;
        slot.clk = SD_PIN_CLK;
        slot.cmd = SD_PIN_CMD;
        slot.d0 = SD_PIN_D0;
        slot.d1 = SD_PIN_D1;
        slot.d2 = SD_PIN_D2;
        slot.d3 = SD_PIN_D3;
        slot.flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
        esp_vfs_fat_mount_config_t cfg = {
            .format_if_mount_failed = false,
            .max_files = 4,
            .allocation_unit_size = 16 * 1024,
        };
        esp_err_t err = esp_vfs_fat_sdmmc_mount(SD_MOUNT, &host, &slot, &cfg, &s_card);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "mount failed: %s", esp_err_to_name(err));
            publish_list(0, 0);
            s_state = MUSE_SDPLAY_NO_CARD;
            return;
        }
        s_mounted = true;
        ESP_LOGI(TAG, "SD card mounted");
    }
    /* Groups in fixed order: the card root, loose files in /music,
     * then one group per /music subfolder. The published list stays
     * flat in this order; the tile shows one group at a time and
     * playback wraps inside a group. */
    int n = 0, ng = 0;
    int start = 0;
    bool root_ok = scan_dir(SD_MOUNT, &n);
    if (!root_ok) {
        /* Mounted once, but the root no longer opens: the card was
         * pulled. Drop the mount so the next attempt starts clean. */
        ESP_LOGW(TAG, "card went away");
        do_unmount();
        publish_list(0, 0);
        s_state = MUSE_SDPLAY_NO_CARD;
        return;
    }
    finish_group("CARD ROOT", start, n, &ng);
    start = n;
    if (scan_dir(SD_MOUNT "/music", &n)) {
        finish_group("MUSIC", start, n, &ng);
    }
    scan_subdir_groups(&n, &ng);
    publish_list(n, ng);
    ESP_LOGI(TAG, "%d MP3 track(s) in %d group(s) on the card", n, ng);
    if (s_want < 0) {
        s_state = MUSE_SDPLAY_STOPPED;
    }
}

/* ---------- the worker task (card + decoder + speaker) ---------- */

typedef struct {
    uint8_t *inbuf;   /* decoder staging, topped up by fread */
    size_t in_len;
    int16_t *pcm;     /* one decoded frame (interleaved if stereo) */
    int16_t *mono;
    int16_t *out;     /* resampled 16 kHz */
    mp3dec_t *dec;
    rs_t rs;
    int rate;
} fplayer_t;

/* Plays one track. Returns 1 when it played to EOF, 0 when it failed
 * (cannot open, or nothing decodable), -1 when s_want moved on
 * (stopped or switched) underneath it. */
static int play_file(fplayer_t *p, int index, const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        ESP_LOGW(TAG, "cannot open %s", path);
        return 0;
    }
    p->in_len = 0;
    p->rate = 0;
    mp3dec_init(p->dec);
    bool any = false, eof = false;
    while (s_want == index) {
        if (!eof && p->in_len < INBUF_CAP) {
            size_t n = fread(p->inbuf + p->in_len, 1, INBUF_CAP - p->in_len, f);
            if (n == 0) {
                eof = true;
            } else {
                p->in_len += n;
            }
        }
        mp3dec_frame_info_t info;
        int samples = mp3dec_decode_frame(p->dec, p->inbuf, (int)p->in_len, p->pcm, &info);
        if (!info.frame_bytes) {
            if (eof) {
                break;   /* drained: the track is over */
            }
            if (p->in_len > INBUF_CAP * 3 / 4) {
                /* A full queue and no frame: lost sync. Drop a chunk
                 * and let the decoder hunt for the next header. */
                memmove(p->inbuf, p->inbuf + 1024, p->in_len - 1024);
                p->in_len -= 1024;
                continue;
            }
            if (p->in_len >= INBUF_CAP) {
                break;   /* a full buffer of undecodable bytes */
            }
            continue;   /* just needs more bytes */
        }
        memmove(p->inbuf, p->inbuf + info.frame_bytes, p->in_len - info.frame_bytes);
        p->in_len -= info.frame_bytes;
        if (!samples || info.hz <= 0) {
            continue;
        }
        any = true;
        /* Downmix to mono. */
        const int16_t *mono_in = p->pcm;
        if (info.channels == 2) {
            for (int k = 0; k < samples; k++) {
                p->mono[k] = (int16_t)(((int32_t)p->pcm[2 * k] + p->pcm[2 * k + 1]) / 2);
            }
            mono_in = p->mono;
        }
        if (info.hz != p->rate) {
            p->rate = info.hz;
            rs_init(&p->rs, info.hz);
            ESP_LOGI(TAG, "track format: %d Hz, %d ch, %d kbps", info.hz, info.channels, info.bitrate_kbps);
        }
        size_t cap = (size_t)samples * MUSE_AUDIO_RATE / (size_t)p->rate + 4;
        if (cap > 2600) {
            cap = 2600;   /* p->out capacity; only a nonsense rate gets here */
        }
        size_t n = rs_run(&p->rs, mono_in, (size_t)samples, p->out, cap);
        if (n && muse_audio_write(p->out, n) != ESP_OK) {
            /* The codecs are powered down (device resting) or the
             * write failed; don't spin on it. */
            vTaskDelay(pdMS_TO_TICKS(50));
        }
    }
    fclose(f);
    if (s_want != index) {
        return -1;
    }
    return any ? 1 : 0;
}

static void sd_task(void *arg)
{
    (void)arg;
    fplayer_t *p = heap_caps_calloc(1, sizeof(fplayer_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p) {
        p->inbuf = heap_caps_malloc(INBUF_CAP, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        p->pcm = heap_caps_malloc(MINIMP3_MAX_SAMPLES_PER_FRAME * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        p->mono = heap_caps_malloc(MINIMP3_MAX_SAMPLES_PER_FRAME * sizeof(int16_t) / 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        p->out = heap_caps_malloc(2600 * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        p->dec = heap_caps_malloc(sizeof(mp3dec_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!p->inbuf || !p->pcm || !p->mono || !p->out || !p->dec) {
            ESP_LOGE(TAG, "out of memory");
            p = NULL;
        }
    }
    if (!p) {
        s_task = NULL;
        vTaskDelete(NULL);
        return;
    }
    int fails = 0;   /* consecutive failed tracks in this pass */
    for (;;) {
        if (s_scan_req) {
            s_scan_req = false;
            if (s_want < 0) {
                do_mount_scan();
            }
        }
        int want = s_want;
        if (want < 0 || want >= s_count) {
            if (want < 0) {
                s_index = -1;
            }
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        /* Copy the path out under the lock: a rescan must not move
         * the list under a playing track (scans only run while
         * stopped, but belt and braces). */
        char path[PATH_CAP], name[NAME_CAP];
        if (s_list_lock) {
            xSemaphoreTake(s_list_lock, portMAX_DELAY);
        }
        strlcpy(path, s_tracks[want].path, sizeof(path));
        strlcpy(name, s_tracks[want].name, sizeof(name));
        if (s_list_lock) {
            xSemaphoreGive(s_list_lock);
        }
        s_index = want;
        s_state = MUSE_SDPLAY_PLAYING;
        set_now(name);
        ESP_LOGI(TAG, "playing %s", path);
        int rc = play_file(p, want, path);
        if (s_want != want) {
            fails = 0;   /* stopped or switched by the user */
            continue;
        }
        if (rc == 1) {
            fails = 0;
        } else {
            fails++;
            ESP_LOGW(TAG, "track %d failed (%d in a row)", want, fails);
        }
        int gfirst, glast;
        group_range(want, &gfirst, &glast);
        if (s_count <= 0 || fails >= glast - gfirst + 1) {
            /* Every track in the group failed in one pass (or the
             * list vanished): stop instead of looping forever. */
            s_want = -1;
            s_index = -1;
            set_now("");
            s_state = s_mounted ? MUSE_SDPLAY_STOPPED : MUSE_SDPLAY_NO_CARD;
            continue;
        }
        s_want = want >= glast ? gfirst : want + 1;   /* advance, wrapping in the group */
    }
}

/* Lazy allocation of the locks, the track buffers and the worker. */
static bool sd_ensure(void)
{
    if (!s_list_lock) {
        s_list_lock = xSemaphoreCreateMutex();
    }
    if (!s_now_lock) {
        s_now_lock = xSemaphoreCreateMutex();
    }
    if (!s_tracks) {
        s_tracks = heap_caps_malloc(MAX_TRACKS * sizeof(track_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (!s_scan) {
        s_scan = heap_caps_malloc(MAX_TRACKS * sizeof(track_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (!s_groups) {
        s_groups = heap_caps_malloc(MAX_GROUPS * sizeof(group_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (!s_scan_groups) {
        s_scan_groups = heap_caps_malloc(MAX_GROUPS * sizeof(group_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    if (!s_list_lock || !s_now_lock || !s_tracks || !s_scan || !s_groups || !s_scan_groups) {
        ESP_LOGE(TAG, "out of memory");
        return false;
    }
    if (!s_task) {
        /* minimp3 wants ~16 KB of stack; give it room, in PSRAM like
         * the radio tasks. */
        if (xTaskCreateWithCaps(sd_task, "sdplay", 32 * 1024, NULL, 5, &s_task,
                                MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
            s_task = NULL;
            ESP_LOGE(TAG, "could not start the sdplay task");
            return false;
        }
    }
    return true;
}

/* ---------- public API ---------- */

void muse_sdplay_activate(void)
{
    if (sd_ensure()) {
        s_scan_req = true;
    }
}

void muse_sdplay_play(int index)
{
    if (index < 0 || index >= s_count) {
        muse_sdplay_activate();   /* not scanned yet: go look */
        return;
    }
    if (!sd_ensure()) {
        return;
    }
    muse_radio_stop();   /* one speaker, two players: radio yields */
    s_want = index;
    s_state = MUSE_SDPLAY_PLAYING;
}

void muse_sdplay_stop(void)
{
    s_want = -1;
    s_index = -1;
    set_now("");
    s_state = s_mounted ? MUSE_SDPLAY_STOPPED : MUSE_SDPLAY_NO_CARD;
}

void muse_sdplay_next(void)
{
    if (s_count <= 0) {
        return;
    }
    int cur = s_index >= 0 ? s_index : s_want;
    if (cur < 0) {
        muse_sdplay_play(0);
        return;
    }
    int first, last;
    group_range(cur, &first, &last);
    muse_sdplay_play(cur >= last ? first : cur + 1);
}

void muse_sdplay_prev(void)
{
    if (s_count <= 0) {
        return;
    }
    int cur = s_index >= 0 ? s_index : s_want;
    if (cur < 0) {
        muse_sdplay_play(s_count - 1);
        return;
    }
    int first, last;
    group_range(cur, &first, &last);
    muse_sdplay_play(cur <= first ? last : cur - 1);
}

void muse_sdplay_volume_up(void)
{
    int v = muse_settings_volume() + 5;
    if (v > 100) {
        v = 100;
    }
    muse_settings_set_volume(v);
    muse_audio_set_volume(v);
}

void muse_sdplay_volume_down(void)
{
    int v = muse_settings_volume() - 5;
    if (v < 0) {
        v = 0;
    }
    muse_settings_set_volume(v);
    muse_audio_set_volume(v);
}

/* ---------- the SD tile (LVGL task only) ---------- */

/* Same palette as muse_settings_ui.c / muse_radio.c. */
#define COLOR_TEXT 0xf2efff
#define COLOR_DIM 0x8b84a8
#define COLOR_CARD 0x1a1530
#define COLOR_CARD_PRESSED 0x2e2552
#define COLOR_ACCENT 0xa77dff

#define UI_SHOWN_MAX 128

/* CJK fallback fonts for this tile only (the owner). Montserrat has no
 * CJK glyphs, so Chinese track and folder names would render as
 * blanks; these mutable copies chain the matching Source Han Sans
 * SC font as .fallback -- Latin still renders in Montserrat, CJK
 * glyphs fall through to Han. Initialised once in
 * muse_sdplay_ui_build, before any label is created. */
LV_FONT_DECLARE(lv_font_source_han_sans_sc_14_cjk);
LV_FONT_DECLARE(lv_font_source_han_sans_sc_16_cjk);
static lv_font_t s_font_14;   /* montserrat_14 + Han SC 14 fallback */
static lv_font_t s_font_16;   /* montserrat_16 + Han SC 16 fallback */
static bool s_fonts_ready;

static void sd_fonts_init(void)
{
    if (s_fonts_ready) {
        return;
    }
    s_font_14 = lv_font_montserrat_14;
    s_font_14.fallback = &lv_font_source_han_sans_sc_14_cjk;
    s_font_16 = lv_font_montserrat_16;
    s_font_16.fallback = &lv_font_source_han_sans_sc_16_cjk;
    s_fonts_ready = true;
}

static lv_obj_t *s_ui_now, *s_ui_state, *s_ui_list;
static lv_obj_t *s_ui_back;   /* corner back button, playlist view only */
static lv_obj_t *s_ui_rows[MAX_TRACKS];
static lv_obj_t *s_ui_marks[MAX_TRACKS];
static int s_ui_row_count;   /* track rows in the playlist view */
static int s_row_first;      /* first track index of those rows */
/* Menu view: one row per group (plus one for the ungrouped tail),
 * with the per-row play marks and the ranges the tick refreshes
 * them from. */
static lv_obj_t *s_ui_gmarks[MAX_GROUPS + 1];
static int s_ui_gfirst[MAX_GROUPS + 1];
static int s_ui_gcount[MAX_GROUPS + 1];
static int s_ui_group_rows;
/* Two-level navigation (the owner): the tile opens on the group menu;
 * tapping a group opens its songs; Back (top-left) returns. The
 * view persists across tile visits. */
static bool s_view_playlist;
static int s_view_group;   /* group index, or -1: the ungrouped tail */
static char s_shown_now[NAME_CAP];
static int s_shown_gen = -1;
static int s_shown_sel = -2;
static muse_sdplay_state_t s_shown_state = MUSE_SDPLAY_NO_CARD;
static bool s_ui_kicked;   /* activation already requested for this visit */

static void ui_rebuild_rows(void);

static lv_obj_t *ui_label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *text)
{
    char shown[UI_SHOWN_MAX];
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_label_set_text(l, muse_text_showable(text, shown, sizeof(shown)));
    return l;
}

static void ui_set_text(lv_obj_t *l, const char *text)
{
    char shown[UI_SHOWN_MAX];
    text = muse_text_showable(text, shown, sizeof(shown));
    if (strcmp(lv_label_get_text(l), text) != 0) {
        lv_label_set_text(l, text);
    }
}

static void on_track_row(lv_event_t *e)
{
    int index = (int)(intptr_t)lv_event_get_user_data(e);
    if (muse_sdplay_index() == index && muse_sdplay_state() == MUSE_SDPLAY_PLAYING) {
        muse_sdplay_stop();   /* tapping the playing track stops it */
    } else {
        muse_sdplay_play(index);
    }
}

/* Menu row tapped: open that group's songs. Playback (if any) keeps
 * going; it only follows the user when they tap a track. */
static void on_group_row(lv_event_t *e)
{
    int g = (int)(intptr_t)lv_event_get_user_data(e);
    s_view_playlist = true;
    s_view_group = g;
    if (s_ui_back) {
        lv_obj_clear_flag(s_ui_back, LV_OBJ_FLAG_HIDDEN);
    }
    ui_rebuild_rows();
}

static void on_back(lv_event_t *e)
{
    (void)e;
    s_view_playlist = false;
    if (s_ui_back) {
        lv_obj_add_flag(s_ui_back, LV_OBJ_FLAG_HIDDEN);
    }
    ui_rebuild_rows();
}

static void on_prev(lv_event_t *e)
{
    (void)e;
    muse_sdplay_prev();
}

static void on_stop(lv_event_t *e)
{
    (void)e;
    muse_sdplay_stop();
}

static void on_next(lv_event_t *e)
{
    (void)e;
    muse_sdplay_next();
}

static void on_vol_down(lv_event_t *e)
{
    (void)e;
    muse_sdplay_volume_down();
}

static void on_vol_up(lv_event_t *e)
{
    (void)e;
    muse_sdplay_volume_up();
}

static lv_obj_t *ui_footer_button(lv_obj_t *parent, const char *text, lv_event_cb_t cb)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_remove_style_all(b);
    lv_obj_set_height(b, 44);
    lv_obj_set_flex_grow(b, 1);
    lv_obj_set_style_radius(b, 14, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(COLOR_CARD), 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(COLOR_CARD_PRESSED), LV_STATE_PRESSED);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *l = ui_label(b, &s_font_16, COLOR_TEXT, text);
    lv_obj_center(l);
    return b;
}

/* One track row: a 44 px card button. The name scrolls circularly
 * when it is too long for the row (the owner): one line, moving window,
 * instead of wrapping or dots; short names sit still. */
static void ui_add_track_row(int i)
{
    lv_obj_t *c = lv_button_create(s_ui_list);
    lv_obj_remove_style_all(c);
    lv_obj_set_size(c, lv_pct(100), 44);
    lv_obj_set_style_radius(c, 14, 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(c, lv_color_hex(COLOR_CARD), 0);
    lv_obj_set_style_bg_color(c, lv_color_hex(COLOR_CARD_PRESSED), LV_STATE_PRESSED);
    lv_obj_set_style_pad_hor(c, 14, 0);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(c, 10, 0);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(c, on_track_row, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    s_ui_marks[i] = ui_label(c, &s_font_16, COLOR_ACCENT, "");
    lv_obj_set_width(s_ui_marks[i], 14);
    lv_obj_t *name = ui_label(c, &s_font_16, COLOR_TEXT, muse_sdplay_name(i));
    lv_obj_set_flex_grow(name, 1);
    lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
    s_ui_rows[i] = c;
    s_ui_row_count++;
}

/* One group (folder) row in the menu view: a 44 px card button.
 * Folder icon, then the group name (marquee when long), then the
 * play mark of the group holding the playing track, its song count
 * and a chevron. `slot` indexes the s_ui_g* arrays the tick uses to
 * refresh the marks without rebuilding the rows. */
static void ui_add_group_row(int slot, int g, const char *gname, int gfirst, int gcount)
{
    lv_obj_t *c = lv_button_create(s_ui_list);
    lv_obj_remove_style_all(c);
    lv_obj_set_size(c, lv_pct(100), 44);
    lv_obj_set_style_radius(c, 14, 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(c, lv_color_hex(COLOR_CARD), 0);
    lv_obj_set_style_bg_color(c, lv_color_hex(COLOR_CARD_PRESSED), LV_STATE_PRESSED);
    lv_obj_set_style_pad_hor(c, 14, 0);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(c, 10, 0);
    lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(c, on_group_row, LV_EVENT_CLICKED, (void *)(intptr_t)g);
    lv_obj_t *icon = ui_label(c, &s_font_16, COLOR_ACCENT, LV_SYMBOL_DIRECTORY);
    lv_obj_set_width(icon, 18);
    lv_obj_t *name = ui_label(c, &s_font_16, COLOR_TEXT, gname);
    lv_obj_set_flex_grow(name, 1);
    lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
    s_ui_gmarks[slot] = ui_label(c, &s_font_16, COLOR_ACCENT, "");
    lv_obj_set_width(s_ui_gmarks[slot], 14);
    char cnt[28];
    snprintf(cnt, sizeof(cnt), gcount == 1 ? "1 song " LV_SYMBOL_RIGHT : "%d songs " LV_SYMBOL_RIGHT, gcount);
    ui_label(c, &s_font_14, COLOR_DIM, cnt);
    s_ui_gfirst[slot] = gfirst;
    s_ui_gcount[slot] = gcount;
    s_ui_group_rows++;
}

/* A plain dim line inside the list (the empty-card message, now
 * that the header no longer has a sub-line). Not clickable. */
static void ui_add_message_row(const char *text)
{
    lv_obj_t *h = lv_obj_create(s_ui_list);
    lv_obj_remove_style_all(h);
    lv_obj_set_size(h, lv_pct(100), 24);
    lv_obj_set_flex_flow(h, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(h, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(h, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    ui_label(h, &s_font_14, COLOR_DIM, text);
}

/* (Re)builds the list rows for the current view: in the menu, one
 * row per group (plus the ungrouped tail as "OTHER"); in a playlist,
 * that group's track rows. Only runs when the list generation or
 * the view moved, so the per-tick cost is a few compares. */
static void ui_rebuild_rows(void)
{
    if (!s_ui_list) {
        return;
    }
    lv_obj_clean(s_ui_list);
    s_ui_row_count = 0;
    s_ui_group_rows = 0;
    s_row_first = 0;
    int n = muse_sdplay_count();
    if (!s_view_playlist) {
        int covered = 0;   /* groups tile the list from 0 */
        int ngroups = muse_sdplay_group_count();
        for (int g = 0; g < ngroups; g++) {
            int first, count;
            const char *gname = muse_sdplay_group(g, &first, &count);
            if (!gname) {
                break;
            }
            ui_add_group_row(s_ui_group_rows, g, gname, first, count);
            if (first + count > covered) {
                covered = first + count;
            }
        }
        if (covered < n) {
            /* Tracks past the group cap stay reachable as one
             * trailing playlist (the view's group -1). */
            ui_add_group_row(s_ui_group_rows, -1, "OTHER", covered, n - covered);
        }
        if (n == 0 && muse_sdplay_state() != MUSE_SDPLAY_NO_CARD) {
            ui_add_message_row("No MP3 files on card");
        }
    } else {
        int first = 0, count = 0;
        if (s_view_group >= 0) {
            muse_sdplay_group(s_view_group, &first, &count);
        } else {
            /* The ungrouped tail: everything past the last group. */
            int ngroups = muse_sdplay_group_count();
            for (int g = 0; g < ngroups; g++) {
                int f, c;
                if (muse_sdplay_group(g, &f, &c) && f + c > first) {
                    first = f + c;
                }
            }
            count = n - first;
        }
        s_row_first = first;
        for (int i = first; i < first + count && i < n; i++) {
            ui_add_track_row(i);
        }
    }
    s_shown_sel = -2;   /* force a highlight refresh */
}

void muse_sdplay_ui_build(lv_obj_t *tile)
{
    const bool compact = !muse_board->round && muse_board->height <= 240;
    const int w = muse_board->width;

    sd_fonts_init();   /* before any label below uses the font copies */

    lv_obj_t *p = lv_obj_create(tile);
    lv_obj_remove_style_all(p);
    /* Opaque black page bg, like the settings pages: nothing under
     * it can show through as a rectangle (2026-12-09). */
    lv_obj_set_style_bg_color(p, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(p, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(p, 0, 0);
    lv_obj_set_style_shadow_width(p, 0, 0);
    lv_obj_set_style_shadow_opa(p, LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(p, 0, 0);
    lv_obj_set_style_pad_all(p, 0, 0);
    lv_obj_set_size(p, lv_pct(100), lv_pct(100));
    lv_obj_remove_flag(p, LV_OBJ_FLAG_SCROLLABLE);

    /* Compressed corner header (the owner): everything fixed-length
     * shares one row -- the back button top-left (playlist view
     * only, hidden in the menu), the state centred, MUSIC at the
     * top-right -- and the now-playing name gets the full width of
     * the row under it. No sub-line: the owner does not want "Track x
     * of y" text anywhere on the tile. */
    const int row1_y = compact ? 7 : 44;
    s_ui_back = lv_button_create(p);
    lv_obj_remove_style_all(s_ui_back);
    lv_obj_set_size(s_ui_back, 76, compact ? 24 : 28);
    lv_obj_set_style_radius(s_ui_back, 10, 0);
    lv_obj_set_style_bg_opa(s_ui_back, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_opa(s_ui_back, LV_OPA_COVER, LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(s_ui_back, lv_color_hex(COLOR_CARD_PRESSED), LV_STATE_PRESSED);
    lv_obj_add_event_cb(s_ui_back, on_back, LV_EVENT_CLICKED, NULL);
    lv_obj_align(s_ui_back, LV_ALIGN_TOP_LEFT, 8, compact ? 2 : 40);
    lv_obj_t *back_label = ui_label(s_ui_back, &s_font_16, COLOR_ACCENT, LV_SYMBOL_LEFT " Back");
    lv_obj_center(back_label);
    lv_obj_add_flag(s_ui_back, LV_OBJ_FLAG_HIDDEN);   /* the menu is the home view */

    lv_obj_t *title = ui_label(p, compact ? &s_font_14 : &lv_font_unscii_16, COLOR_ACCENT, "MUSIC");
    lv_obj_set_style_text_letter_space(title, compact ? 0 : 2, 0);
    lv_obj_align(title, LV_ALIGN_TOP_RIGHT, -12, row1_y);

    s_ui_state = ui_label(p, compact ? &s_font_14 : &s_font_16, COLOR_DIM, "NO SD CARD");
    lv_obj_align(s_ui_state, LV_ALIGN_TOP_MID, 0, row1_y);
    s_ui_now = ui_label(p, compact ? &s_font_16 : &lv_font_montserrat_20, COLOR_TEXT, "Not playing");
    lv_obj_set_width(s_ui_now, w - 24);
    lv_label_set_long_mode(s_ui_now, LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
    lv_obj_set_style_text_align(s_ui_now, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_ui_now, LV_ALIGN_TOP_MID, 0, compact ? 26 : 98);

    /* Rows for the current view. The list scrolls vertically so
     * the tileview keeps horizontal swipes. Rows appear on the
     * first tick, once the worker has scanned the card. */
    const int list_top = compact ? 56 : 152;
    const int list_h = muse_board->height - list_top - 64;
    s_ui_list = lv_obj_create(p);
    lv_obj_remove_style_all(s_ui_list);
    lv_obj_set_size(s_ui_list, w - 16, list_h > 60 ? list_h : 60);
    lv_obj_align(s_ui_list, LV_ALIGN_TOP_MID, 0, list_top);
    lv_obj_set_flex_flow(s_ui_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_ui_list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(s_ui_list, 6, 0);
    lv_obj_set_style_pad_bottom(s_ui_list, 8, 0);
    lv_obj_set_scroll_dir(s_ui_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(s_ui_list, LV_SCROLLBAR_MODE_OFF);

    /* Transport + volume footer. */
    lv_obj_t *foot = lv_obj_create(p);
    lv_obj_remove_style_all(foot);
    lv_obj_set_size(foot, w - 16, 48);
    lv_obj_align(foot, LV_ALIGN_BOTTOM_MID, 0, -22);
    lv_obj_set_flex_flow(foot, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(foot, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(foot, 8, 0);
    lv_obj_remove_flag(foot, LV_OBJ_FLAG_SCROLLABLE);
    ui_footer_button(foot, LV_SYMBOL_PREV, on_prev);
    ui_footer_button(foot, LV_SYMBOL_STOP, on_stop);
    ui_footer_button(foot, LV_SYMBOL_NEXT, on_next);
    ui_footer_button(foot, "VOL-", on_vol_down);
    ui_footer_button(foot, "VOL+", on_vol_up);

    s_shown_gen = -1;   /* force a row build on the first tick */
    s_shown_sel = -2;
}

void muse_sdplay_ui_tick(bool visible)
{
    if (!s_ui_now) {
        return;
    }
    if (visible) {
        if (!s_ui_kicked) {
            s_ui_kicked = true;
            muse_sdplay_activate();   /* mount + scan (retries per visit) */
        }
    } else {
        s_ui_kicked = false;
    }

    int gen = muse_sdplay_list_gen();
    if (gen != s_shown_gen) {
        s_shown_gen = gen;
        if (s_view_playlist && s_view_group >= muse_sdplay_group_count()) {
            /* The open group vanished in a rescan: back to the menu. */
            s_view_playlist = false;
            if (s_ui_back) {
                lv_obj_add_flag(s_ui_back, LV_OBJ_FLAG_HIDDEN);
            }
        }
        ui_rebuild_rows();
    }

    muse_sdplay_state_t state = muse_sdplay_state();
    int index = muse_sdplay_index();
    if (state != s_shown_state || index != s_shown_sel) {
        s_shown_state = state;
        s_shown_sel = index;
        ui_set_text(s_ui_state, state == MUSE_SDPLAY_PLAYING ? "NOW PLAYING"
                                : state == MUSE_SDPLAY_NO_CARD ? "NO SD CARD"
                                                               : "MUSIC");
        if (!s_view_playlist) {
            /* Mark the group that holds the playing track. */
            for (int r = 0; r < s_ui_group_rows; r++) {
                bool sel = state == MUSE_SDPLAY_PLAYING && index >= s_ui_gfirst[r] &&
                           index < s_ui_gfirst[r] + s_ui_gcount[r];
                ui_set_text(s_ui_gmarks[r], sel ? LV_SYMBOL_PLAY : "");
            }
        } else {
            for (int k = 0; k < s_ui_row_count; k++) {
                int i = s_row_first + k;
                bool sel = i == index && state == MUSE_SDPLAY_PLAYING;
                lv_obj_set_style_bg_color(s_ui_rows[i], lv_color_hex(sel ? COLOR_CARD_PRESSED : COLOR_CARD), 0);
                ui_set_text(s_ui_marks[i], sel ? LV_SYMBOL_PLAY : "");
            }
        }
    }

    char now[NAME_CAP];
    muse_sdplay_track(now, sizeof(now));
    const char *shown = now[0] ? now : "Not playing";
    if (strcmp(shown, s_shown_now) != 0) {
        strlcpy(s_shown_now, shown, sizeof(s_shown_now));
        ui_set_text(s_ui_now, shown);
    }
}
