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
 * Internet radio (the owner). Two tasks split the work around a 512 KB PSRAM
 * ring buffer, because network delivery is bursty (Wi-Fi power save,
 * distant servers) while the speaker drains at a fixed real-time rate:
 *
 * - The reader task owns the HTTPS connection. It strips the ICY
 *   metadata blocks out of the byte stream (they must never reach the
 *   decoder), parses StreamTitle out of them, and writes pure MP3
 *   bytes into the ring, waiting when the ring is full. It never
 *   touches the decoder or the speaker, so a slow network can only
 *   delay the ring filling, never block playback.
 * - The player task owns the decoder and the speaker. It pre-rolls:
 *   playback starts only once the ring holds ~192 KB (about 12 s of
 *   128 kbps audio), and if the ring ever drains to empty it goes back
 *   to BUFFERING and re-pre-rolls ~128 KB before resuming, so a stall
 *   costs one clean pause instead of a stutter cycle. It decodes with
 *   minimp3, downmixes/resamples to the speaker's 16 kHz mono and
 *   writes to muse_audio, whose blocking paces it in real time.
 *
 * A generation counter tags each play/stop/switch: both tasks check it
 * constantly, so a superseded reader stops writing into the ring
 * immediately and the player abandons the old session without waiting
 * for the reader's current network read to finish.
 *
 * Wi-Fi power save: muse_link rests the radio at WIFI_PS_MAX_MODEM,
 * which delivers stream data in bursts, so play() switches to
 * WIFI_PS_NONE for the life of the session and stop() restores
 * WIFI_PS_MAX_MODEM. muse_link re-applies its own mode whenever the
 * link state changes, which may override either setting; that is
 * acceptable -- the ring absorbs the result either way.
 *
 * Speaker ownership: the voice pipeline wins. muse_voice.c stops the
 * radio just before the "recording" chirp, and the radio never starts
 * playback by itself -- only muse_radio_play() (the radio tile) does.
 */

#include "muse_radio.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"   /* xTaskCreateWithCaps */
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "minimp3.h"

#include "muse_audio.h"
#include "muse_board.h"
#include "muse_sdplay.h"
#include "muse_settings.h"
#include "muse_text.h"

static const char *TAG = "muse_radio";

typedef struct {
    const char *name;
    const char *genre;
    const char *url;
} station_t;

/* All verified live as direct MP3 streams (2026-10-14); the decoder is
 * MP3-only, so AAC/HLS stations cannot be added here. */
static const station_t STATIONS[] = {
    { "Groove Salad", "ambient", "https://ice5.somafm.com/groovesalad-128-mp3" },
    { "Lush", "chill", "https://ice5.somafm.com/lush-128-mp3" },
    { "Sonic Universe", "jazz", "https://ice5.somafm.com/sonicuniverse-128-mp3" },
    { "FIP", "eclectic", "https://icecast.radiofrance.fr/fip-midfi.mp3" },
    { "Nightride FM", "synthwave", "https://stream.nightride.fm/nightride.mp3" },
};
#define STATION_COUNT (int)(sizeof(STATIONS) / sizeof(STATIONS[0]))

#define HTTP_CHUNK 2048
#define INBUF_CAP 8192        /* the decoder's staging queue (from the ring) */
#define META_CAP (255 * 16)   /* largest possible ICY metadata block */
#define TRACK_CAP 160

/* Jitter buffer between the reader and the decoder. At 128 kbps
 * (16 KB/s) the ring holds about 32 s of audio; playback starts after
 * a ~12 s pre-roll and re-buffers ~8 s after an underrun. */
#define RING_CAP (512 * 1024)
#define PREROLL_BYTES (192 * 1024)
#define REBUFFER_BYTES (128 * 1024)

/* Set by the API (any task), read by the player task. Single words, so
 * volatile is enough; the track string is guarded by s_track_lock. */
static volatile int s_want = -1;   /* station to play, -1 = stopped */
static volatile muse_radio_state_t s_state = MUSE_RADIO_STOPPED;
static volatile int s_index = -1;
static char s_track[TRACK_CAP];
static SemaphoreHandle_t s_track_lock;
static TaskHandle_t s_task;      /* the player (decoder) task */
static TaskHandle_t s_rx_task;   /* the reader (network) task */

/* Bumped on every play/stop/switch. Both tasks tag their session with
 * the generation they started under and bail out the moment it moves. */
static volatile int s_gen;

/* The jitter ring: written only by the reader task, read only by the
 * player task, indices guarded by s_ring_lock. Allocated lazily in
 * PSRAM by radio_ensure(). */
static uint8_t *s_ring_buf;
static size_t s_ring_head;   /* next write position */
static size_t s_ring_tail;   /* next read position */
static size_t s_ring_level;  /* bytes currently buffered */
static SemaphoreHandle_t s_ring_lock;

/* The session the reader should be serving (published by the player
 * task via start_session()) and how the reader's last session ended. */
typedef enum {
    READER_IDLE,
    READER_RUNNING,
    READER_EOF,    /* server closed the stream */
    READER_FAIL,   /* connect or read error */
} reader_status_t;
static volatile int s_cmd_gen;
static volatile int s_cmd_index = -1;
static volatile reader_status_t s_reader_status = READER_IDLE;

/* Diagnostics (the owner): audio bytes the reader has written to the ring in
 * the current session (reset by start_session()), and the last
 * watermark log time. The byte counter is written only by the reader
 * task and read by the player for logging; a single word, so volatile
 * is enough like the other cross-task state above. */
static volatile size_t s_rx_bytes;
static int64_t s_last_wm_us;

int muse_radio_station_count(void)
{
    return STATION_COUNT;
}

const char *muse_radio_station_name(int index)
{
    return index >= 0 && index < STATION_COUNT ? STATIONS[index].name : "";
}

const char *muse_radio_station_genre(int index)
{
    return index >= 0 && index < STATION_COUNT ? STATIONS[index].genre : "";
}

muse_radio_state_t muse_radio_state(void)
{
    return s_state;
}

int muse_radio_index(void)
{
    return s_index;
}

void muse_radio_track(char *out, int cap)
{
    if (cap <= 0) {
        return;
    }
    if (s_track_lock) {
        xSemaphoreTake(s_track_lock, portMAX_DELAY);
    }
    strlcpy(out, s_track, cap);
    if (s_track_lock) {
        xSemaphoreGive(s_track_lock);
    }
}

static void set_track(const char *title)
{
    if (s_track_lock) {
        xSemaphoreTake(s_track_lock, portMAX_DELAY);
    }
    if (strcmp(s_track, title) != 0) {
        strlcpy(s_track, title, sizeof(s_track));
        ESP_LOGI(TAG, "now playing: %s", s_track);
    }
    if (s_track_lock) {
        xSemaphoreGive(s_track_lock);
    }
}

/* ---------- the jitter ring ---------- */

static void ring_reset(void)
{
    xSemaphoreTake(s_ring_lock, portMAX_DELAY);
    s_ring_head = s_ring_tail = s_ring_level = 0;
    xSemaphoreGive(s_ring_lock);
}

static size_t ring_level(void)
{
    xSemaphoreTake(s_ring_lock, portMAX_DELAY);
    size_t n = s_ring_level;
    xSemaphoreGive(s_ring_lock);
    return n;
}

/* Writes as much of src as fits; returns the count written. */
static size_t ring_write(const uint8_t *src, size_t n)
{
    xSemaphoreTake(s_ring_lock, portMAX_DELAY);
    size_t space = RING_CAP - s_ring_level;
    if (n > space) {
        n = space;
    }
    size_t first = RING_CAP - s_ring_head;
    if (first > n) {
        first = n;
    }
    memcpy(s_ring_buf + s_ring_head, src, first);
    if (n > first) {
        memcpy(s_ring_buf, src + first, n - first);
    }
    s_ring_head = (s_ring_head + n) % RING_CAP;
    s_ring_level += n;
    xSemaphoreGive(s_ring_lock);
    return n;
}

/* Reads up to n bytes; returns the count read. */
static size_t ring_read(uint8_t *dst, size_t n)
{
    xSemaphoreTake(s_ring_lock, portMAX_DELAY);
    if (n > s_ring_level) {
        n = s_ring_level;
    }
    size_t first = RING_CAP - s_ring_tail;
    if (first > n) {
        first = n;
    }
    memcpy(dst, s_ring_buf + s_ring_tail, first);
    if (n > first) {
        memcpy(dst + first, s_ring_buf, n - first);
    }
    s_ring_tail = (s_ring_tail + n) % RING_CAP;
    s_ring_level -= n;
    xSemaphoreGive(s_ring_lock);
    return n;
}

/* Lazy allocation of the locks and the ring (PSRAM). Called from
 * muse_radio_play(); the tasks only run once this has succeeded. */
static bool radio_ensure(void)
{
    if (!s_track_lock) {
        s_track_lock = xSemaphoreCreateMutex();
    }
    if (!s_ring_lock) {
        s_ring_lock = xSemaphoreCreateMutex();
    }
    if (!s_ring_buf) {
        s_ring_buf = heap_caps_malloc(RING_CAP, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!s_ring_buf) {
            ESP_LOGE(TAG, "could not allocate the %d KB ring", RING_CAP / 1024);
        }
    }
    return s_track_lock && s_ring_lock && s_ring_buf;
}

/* ---------- Wi-Fi power save ---------- */

/* Streaming wants the radio awake: at rest muse_link parks Wi-Fi in
 * WIFI_PS_MAX_MODEM and data lands in ~1 s bursts, which is exactly
 * the jitter the ring exists to absorb -- but there is no reason to
 * manufacture more of it while playing. muse_link re-applies its own
 * mode on link state changes and may override either call; fine. */
static void wifi_ps_streaming(void)
{
    esp_wifi_set_ps(WIFI_PS_NONE);
}

static void wifi_ps_rest(void)
{
    esp_wifi_set_ps(WIFI_PS_MAX_MODEM);   /* muse_link's resting mode */
}

/* ---------- resampler: linear interpolation to MUSE_AUDIO_RATE ---------- */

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

/* ---------- ICY de-interleaving ---------- */

/*
 * Icecast/Shoutcast insert a metadata block every `metaint` audio bytes:
 * one length byte L, then L*16 bytes of text like
 * "StreamTitle='Artist - Title';". This filter consumes the raw stream
 * and emits pure MP3 bytes, parsing titles out as they pass. The
 * interval is fixed for the life of a stream.
 */
typedef struct {
    long metaint;      /* audio bytes between blocks; <=0: no metadata */
    long audio_left;   /* audio bytes until the next block */
    int meta_left;     /* bytes of the current block still to come */
    bool want_len;     /* next byte is the block length byte */
    char meta[META_CAP + 1];
    int meta_have;
} icy_t;

static void icy_init(icy_t *f, long metaint)
{
    memset(f, 0, sizeof(*f));
    f->metaint = metaint;
    f->audio_left = metaint;
}

static void icy_parse_title(icy_t *f)
{
    const char *key = "StreamTitle='";
    char *p = strstr(f->meta, key);
    if (!p) {
        return;
    }
    p += strlen(key);
    char *end = strstr(p, "';");
    char title[TRACK_CAP];
    size_t len = end ? (size_t)(end - p) : strlen(p);
    if (len >= sizeof(title)) {
        len = sizeof(title) - 1;
    }
    memcpy(title, p, len);
    title[len] = '\0';
    set_track(title);
}

/* Feed raw bytes; writes the pure audio bytes to `out` (capacity >= n)
 * and returns their count. State carries across chunk boundaries. */
static size_t icy_feed(icy_t *f, const uint8_t *in, size_t n, uint8_t *out)
{
    if (f->metaint <= 0) {
        memcpy(out, in, n);
        return n;
    }
    size_t written = 0;
    size_t i = 0;
    while (i < n) {
        if (f->meta_left > 0) {   /* inside a metadata block */
            size_t take = n - i < (size_t)f->meta_left ? n - i : (size_t)f->meta_left;
            size_t room = (size_t)(META_CAP - f->meta_have);
            size_t keep = take < room ? take : room;
            memcpy(f->meta + f->meta_have, in + i, keep);
            f->meta_have += (int)keep;
            f->meta_left -= (int)take;
            i += take;
            if (f->meta_left == 0) {
                f->meta[f->meta_have] = '\0';
                icy_parse_title(f);
                f->audio_left = f->metaint;
            }
            continue;
        }
        if (f->want_len) {   /* the block's length byte */
            f->want_len = false;
            f->meta_left = in[i++] * 16;
            f->meta_have = 0;
            if (f->meta_left == 0) {   /* empty block: nothing follows */
                f->audio_left = f->metaint;
            }
            continue;
        }
        size_t take = n - i < (size_t)f->audio_left ? n - i : (size_t)f->audio_left;
        memcpy(out + written, in + i, take);
        written += take;
        i += take;
        f->audio_left -= (long)take;
        if (f->audio_left == 0) {
            f->want_len = true;
        }
    }
    return written;
}

/* ---------- the player task (decoder + speaker) ---------- */

/* The player's side: a small staging queue fed from the ring, the
 * decoder and its scratch. The reader's side has the mirror-image
 * struct (reader_t) further down. */
typedef struct {
    uint8_t *inbuf;   /* decoder staging, topped up from the ring */
    size_t in_len;
    int16_t *pcm;     /* one decoded frame (interleaved if stereo) */
    int16_t *mono;
    int16_t *out;     /* resampled 16 kHz */
    mp3dec_t *dec;
    rs_t rs;
    int rate;
} player_t;

/* Decode everything decodable in the input queue, playing as we go.
 * Returns false when the station changed under us. */
static bool pump_frames(player_t *p, int want)
{
    while (s_want == want) {
        mp3dec_frame_info_t info;
        int samples = mp3dec_decode_frame(p->dec, p->inbuf, (int)p->in_len, p->pcm, &info);
        if (!info.frame_bytes) {
            if (p->in_len > INBUF_CAP * 3 / 4) {
                /* A full queue and no frame: we lost sync. Drop a chunk
                 * and let the decoder hunt for the next header. */
                memmove(p->inbuf, p->inbuf + 1024, p->in_len - 1024);
                p->in_len -= 1024;
                continue;
            }
            return true;   /* just needs more bytes */
        }
        memmove(p->inbuf, p->inbuf + info.frame_bytes, p->in_len - info.frame_bytes);
        p->in_len -= info.frame_bytes;
        if (!samples || info.hz <= 0) {
            continue;
        }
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
            ESP_LOGI(TAG, "stream format: %d Hz, %d ch, %d kbps", info.hz, info.channels, info.bitrate_kbps);
        }
        size_t cap = (size_t)samples * MUSE_AUDIO_RATE / (size_t)p->rate + 4;
        if (cap > 2600) {
            cap = 2600;   /* p->out capacity; only a nonsense rate gets here */
        }
        size_t n = rs_run(&p->rs, mono_in, (size_t)samples, p->out, cap);
        if (n) {
            if (s_state != MUSE_RADIO_PLAYING) {
                s_state = MUSE_RADIO_PLAYING;
            }
            if (muse_audio_write(p->out, n) != ESP_OK) {
                /* The codecs are powered down (device resting) or the
                 * write failed; don't spin on it. */
                vTaskDelay(pdMS_TO_TICKS(50));
            }
        }
    }
    return false;
}

/* ---------- the reader task (network + ICY) ---------- */

typedef struct {
    uint8_t *raw;     /* one HTTP read */
    uint8_t *audio;   /* the same read, ICY-stripped */
    icy_t icy;
} reader_t;

/* Record how this session ended -- but only if it is still the wanted
 * session. A superseded reader leaves s_reader_status alone: it
 * belongs to the newer session (or was preset by start_session()). */
static void reader_set_status(int index, int gen, reader_status_t status)
{
    if (s_gen == gen && s_want == index) {
        s_reader_status = status;
    }
}

/* One connection for session `gen` of station `index`: stream pure
 * audio into the ring until the stream ends, errors, or the session
 * is superseded. When the ring is full this task waits -- the server
 * is throttled by TCP, never the other way round. */
static void reader_session(reader_t *r, int index, int gen)
{
    const station_t *st = &STATIONS[index];
    esp_http_client_config_t cfg = {
        .url = st->url,
        .timeout_ms = 3000,
        .buffer_size = HTTP_CHUNK,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) {
        reader_set_status(index, gen, READER_FAIL);
        return;
    }
    esp_http_client_set_header(client, "Icy-MetaData", "1");
    esp_http_client_set_header(client, "User-Agent", "MuseGadget/1.0");
    if (esp_http_client_open(client, 0) != ESP_OK) {
        ESP_LOGW(TAG, "open failed: %s", st->name);
        reader_set_status(index, gen, READER_FAIL);
        goto out;
    }
    esp_http_client_fetch_headers(client);
    int status = esp_http_client_get_status_code(client);
    if (status != 200) {
        ESP_LOGW(TAG, "%s: HTTP %d", st->name, status);
        reader_set_status(index, gen, READER_FAIL);
        goto out;
    }
    long metaint = 0;
    char *v = NULL;
    if (esp_http_client_get_header(client, "icy-metaint", &v) == ESP_OK && v) {
        metaint = strtol(v, NULL, 10);
    }
    icy_init(&r->icy, metaint);
    ESP_LOGI(TAG, "streaming %s (icy-metaint %ld)", st->name, metaint);

    while (s_gen == gen && s_want == index) {
        int64_t read_t0 = esp_timer_get_time();
        int n = esp_http_client_read(client, (char *)r->raw, HTTP_CHUNK);
        int64_t read_ms = (esp_timer_get_time() - read_t0) / 1000;
        if (read_ms > 2000) {
            ESP_LOGW(TAG, "read stalled %lld ms", (long long)read_ms);
        }
        if (n < 0) {
            ESP_LOGW(TAG, "%s: read error", st->name);
            reader_set_status(index, gen, READER_FAIL);
            goto out;
        }
        if (n == 0) {   /* server closed the stream */
            ESP_LOGW(TAG, "%s: stream ended", st->name);
            reader_set_status(index, gen, READER_EOF);
            goto out;
        }
        if (s_gen != gen || s_want != index) {
            break;   /* superseded while reading: drop this chunk */
        }
        size_t audio_n = icy_feed(&r->icy, r->raw, (size_t)n, r->audio);
        size_t off = 0;
        while (off < audio_n) {
            if (s_gen != gen || s_want != index) {
                goto out;   /* superseded mid-write: the ring belongs
                             * to the newer session now */
            }
            size_t wrote = ring_write(r->audio + off, audio_n - off);
            off += wrote;
            s_rx_bytes += wrote;
            if (off < audio_n) {
                vTaskDelay(pdMS_TO_TICKS(10));   /* ring full: wait */
            }
        }
    }
out:
    esp_http_client_close(client);
    esp_http_client_cleanup(client);
}

/* Serves the session the player task publishes in s_cmd_*. One
 * persistent task, so there is no per-session allocation to race
 * with; a superseded session is abandoned at its next check (its
 * current network read may take up to the read timeout to notice,
 * in the background, where it harms nothing). */
static void reader_task(void *arg)
{
    (void)arg;
    reader_t *r = heap_caps_calloc(1, sizeof(reader_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (r) {
        r->raw = heap_caps_malloc(HTTP_CHUNK, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        r->audio = heap_caps_malloc(HTTP_CHUNK, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!r->raw || !r->audio) {
            ESP_LOGE(TAG, "out of memory (reader)");
            r = NULL;
        }
    }
    if (!r) {
        s_rx_task = NULL;
        vTaskDelete(NULL);
        return;
    }
    int served = 0;
    for (;;) {
        int gen = s_cmd_gen;
        if (gen == served || gen == 0) {
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }
        served = gen;
        int index = s_cmd_index;
        if (index < 0 || index >= STATION_COUNT) {
            continue;
        }
        reader_session(r, index, gen);
    }
}

/* Publish a fresh session for `want` to the reader task: bump the
 * generation (any reader still streaming an older session stops
 * writing at its next check), clear the ring, then hand over. The
 * command generation is written last so the reader never sees a
 * half-published session. Returns the new generation. */
static int start_session(int want)
{
    int gen = ++s_gen;
    ring_reset();
    s_rx_bytes = 0;
    s_reader_status = READER_RUNNING;
    s_cmd_index = want;
    s_cmd_gen = gen;
    return gen;
}

/* Diagnostics (the owner): while a session runs, log the ring level and
 * the reader's session byte total at most every 5 s, so a serial
 * capture shows exactly how the buffer drains (or doesn't) in the
 * seconds before a gap. Called from the player task only. */
static const char *state_name(muse_radio_state_t s)
{
    return s == MUSE_RADIO_PLAYING ? "PLAYING"
         : s == MUSE_RADIO_BUFFERING ? "BUFFERING" : "STOPPED";
}

static void log_watermark(void)
{
    int64_t now = esp_timer_get_time();
    if (now - s_last_wm_us < 5000000) {
        return;
    }
    s_last_wm_us = now;
    ESP_LOGI(TAG, "ring %u KB, rx %u KB, state %s",
             (unsigned)(ring_level() / 1024), (unsigned)(s_rx_bytes / 1024),
             state_name(s_state));
}

/* Wait until the ring holds `target` bytes. Returns false when the
 * session was superseded or the reader ended with nothing buffered;
 * the caller tells those apart by rechecking want/gen. */
static bool wait_preroll(int want, int gen, size_t target)
{
    while (s_want == want && s_gen == gen) {
        if (ring_level() >= target) {
            return true;
        }
        if (s_reader_status != READER_RUNNING) {
            return ring_level() > 0;   /* play out the tail, if any */
        }
        log_watermark();
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    return false;
}

/* Play session `gen` of station `want` from the ring. Returns true
 * when the session ended cleanly (stopped or switched) and false
 * when the stream failed (the caller may retry once). */
static bool decode_session(player_t *p, int want, int gen)
{
    size_t target = PREROLL_BYTES;
    p->in_len = 0;
    p->rate = 0;
    mp3dec_init(p->dec);
    int64_t session_t0 = esp_timer_get_time();
    for (;;) {
        /* (Re)buffer: the first pass is the pre-roll; after an
         * underrun, ask for less before resuming. */
        s_state = MUSE_RADIO_BUFFERING;
        if (!wait_preroll(want, gen, target)) {
            return !(s_want == want && s_gen == gen);
        }
        target = REBUFFER_BYTES;
        /* Decode until the ring starves or the session is superseded.
         * pump_frames() flips the state to PLAYING on the first
         * frame it actually writes to the speaker. */
        while (s_want == want && s_gen == gen) {
            log_watermark();
            size_t before = p->in_len;
            if (p->in_len < INBUF_CAP) {
                p->in_len += ring_read(p->inbuf + p->in_len, INBUF_CAP - p->in_len);
            }
            if (p->in_len == 0) {
                /* Staging empty means the ring is empty too. */
                if (s_reader_status != READER_RUNNING) {
                    return false;   /* drained the tail of a dead stream */
                }
                ESP_LOGW(TAG, "UNDERRUN ring empty after %lld s, rx %u KB",
                         (long long)((esp_timer_get_time() - session_t0) / 1000000),
                         (unsigned)(s_rx_bytes / 1024));
                break;   /* underrun: go rebuffer */
            }
            if (!pump_frames(p, want)) {
                return true;   /* stopped or switched mid-pump */
            }
            if (p->in_len == before) {
                /* A partial frame and no new bytes: don't spin. */
                vTaskDelay(pdMS_TO_TICKS(10));
            }
        }
        if (s_want != want || s_gen != gen) {
            return true;
        }
    }
}

static void radio_task(void *arg)
{
    (void)arg;
    player_t *p = heap_caps_calloc(1, sizeof(player_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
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
        s_want = -1;
        s_state = MUSE_RADIO_STOPPED;
        wifi_ps_rest();
        s_task = NULL;
        vTaskDelete(NULL);
        return;
    }
    for (;;) {
        int want = s_want;
        if (want < 0) {
            s_index = -1;
            s_state = MUSE_RADIO_STOPPED;
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }
        s_index = want;
        s_state = MUSE_RADIO_BUFFERING;
        set_track("");
        /* One retry on failure, then give up to stopped (no loop). */
        for (int attempt = 0; attempt < 2 && s_want == want; attempt++) {
            int gen = start_session(want);
            if (decode_session(p, want, gen)) {
                break;   /* stopped or switched */
            }
            if (s_want == want) {
                vTaskDelay(pdMS_TO_TICKS(1500));
            }
        }
        if (s_want == want) {   /* both attempts failed */
            ESP_LOGW(TAG, "giving up on %s", STATIONS[want].name);
            s_want = -1;
            wifi_ps_rest();   /* playback fully stopped */
        }
    }
}

/* ---------- public API ---------- */

void muse_radio_play(int index)
{
    if (index < 0 || index >= STATION_COUNT) {
        return;
    }
    muse_sdplay_stop();   /* one speaker, two players: SD yields */
    if (!radio_ensure()) {
        s_state = MUSE_RADIO_STOPPED;
        ESP_LOGE(TAG, "could not start the radio");
        return;
    }
    s_want = index;
    s_state = MUSE_RADIO_BUFFERING;
    wifi_ps_streaming();
    if (!s_rx_task) {
        /* The reader runs a little above the player: keeping the ring
         * filled matters more than starting the next frame. */
        if (xTaskCreateWithCaps(reader_task, "radio_rx", 24 * 1024, NULL, 6, &s_rx_task,
                                MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
            s_rx_task = NULL;
            ESP_LOGE(TAG, "could not start the radio reader task");
        }
    }
    if (!s_task) {
        /* minimp3 wants ~16 KB of stack; give it room, in PSRAM like
         * the mp3 selftest task does. */
        if (xTaskCreateWithCaps(radio_task, "radio", 32 * 1024, NULL, 5, &s_task,
                                MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
            s_task = NULL;
            ESP_LOGE(TAG, "could not start the radio task");
        }
    }
    if (!s_task || !s_rx_task) {
        muse_radio_stop();
    }
}

void muse_radio_stop(void)
{
    s_want = -1;
    s_gen++;   /* invalidate any in-flight session in both tasks */
    s_index = -1;
    s_state = MUSE_RADIO_STOPPED;
    set_track("");
    wifi_ps_rest();
}

void muse_radio_next(void)
{
    int cur = s_index >= 0 ? s_index : s_want;
    muse_radio_play(cur < 0 ? 0 : (cur + 1) % STATION_COUNT);
}

void muse_radio_prev(void)
{
    int cur = s_index >= 0 ? s_index : s_want;
    muse_radio_play(cur < 0 ? STATION_COUNT - 1 : (cur + STATION_COUNT - 1) % STATION_COUNT);
}

void muse_radio_volume_up(void)
{
    int v = muse_settings_volume() + 5;
    if (v > 100) {
        v = 100;
    }
    muse_settings_set_volume(v);
    muse_audio_set_volume(v);
}

void muse_radio_volume_down(void)
{
    int v = muse_settings_volume() - 5;
    if (v < 0) {
        v = 0;
    }
    muse_settings_set_volume(v);
    muse_audio_set_volume(v);
}


/* ---------- the radio tile (LVGL task only) ---------- */

/* Same palette as muse_settings_ui.c. */
#define COLOR_TEXT 0xf2efff
#define COLOR_DIM 0x8b84a8
#define COLOR_CARD 0x1a1530
#define COLOR_CARD_PRESSED 0x2e2552
#define COLOR_ACCENT 0xa77dff

#define UI_SHOWN_MAX 128

static lv_obj_t *s_ui_station, *s_ui_track, *s_ui_state;
static lv_obj_t *s_ui_rows[STATION_COUNT];
static lv_obj_t *s_ui_marks[STATION_COUNT];
static char s_shown_station[64];
static char s_shown_track[TRACK_CAP];
static int s_shown_sel = -2;
static muse_radio_state_t s_shown_state = MUSE_RADIO_STOPPED;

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

static void on_station_row(lv_event_t *e)
{
    int index = (int)(intptr_t)lv_event_get_user_data(e);
    if (muse_radio_index() == index && muse_radio_state() != MUSE_RADIO_STOPPED) {
        muse_radio_stop();   /* tapping the playing station stops it */
    } else {
        muse_radio_play(index);
    }
}

static void on_prev(lv_event_t *e)
{
    (void)e;
    muse_radio_prev();
}

static void on_stop(lv_event_t *e)
{
    (void)e;
    muse_radio_stop();
}

static void on_next(lv_event_t *e)
{
    (void)e;
    muse_radio_next();
}

static void on_vol_down(lv_event_t *e)
{
    (void)e;
    muse_radio_volume_down();
}

static void on_vol_up(lv_event_t *e)
{
    (void)e;
    muse_radio_volume_up();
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
    lv_obj_t *l = ui_label(b, &lv_font_montserrat_16, COLOR_TEXT, text);
    lv_obj_center(l);
    return b;
}

void muse_radio_ui_build(lv_obj_t *tile)
{
    const bool compact = !muse_board->round && muse_board->height <= 240;
    const int w = muse_board->width;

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

    lv_obj_t *title = ui_label(p, compact ? &lv_font_montserrat_14 : &lv_font_unscii_16, COLOR_ACCENT, "RADIO");
    lv_obj_set_style_text_letter_space(title, compact ? 0 : 2, 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, compact ? 4 : 44);

    /* Now playing: state line, station, scrolling track title. the owner:
     * the compact header is squeezed -- montserrat_14 (the smallest
     * font this build enables) for the title/state/track lines and
     * tighter spacing -- so on a 240 px screen the station list below
     * shows two full 44 px rows at once. */
    const int np_top = compact ? 22 : 76;
    s_ui_state = ui_label(p, compact ? &lv_font_montserrat_14 : &lv_font_montserrat_16, COLOR_DIM, "NOW PLAYING");
    lv_obj_align(s_ui_state, LV_ALIGN_TOP_MID, 0, np_top);
    s_ui_station = ui_label(p, compact ? &lv_font_montserrat_16 : &lv_font_montserrat_20, COLOR_TEXT, "Not playing");
    lv_obj_align(s_ui_station, LV_ALIGN_TOP_MID, 0, np_top + (compact ? 16 : 22));
    s_ui_track = ui_label(p, compact ? &lv_font_montserrat_14 : &lv_font_montserrat_16, COLOR_ACCENT, "");
    lv_obj_set_width(s_ui_track, w - 24);
    lv_label_set_long_mode(s_ui_track, LV_LABEL_LONG_MODE_SCROLL_CIRCULAR);
    lv_obj_set_style_text_align(s_ui_track, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(s_ui_track, LV_ALIGN_TOP_MID, 0, np_top + (compact ? 38 : 48));

    /* Station rows. The list scrolls vertically so the tileview keeps
     * horizontal swipes. */
    const int list_top = np_top + (compact ? 58 : 76);
    const int list_h = muse_board->height - list_top - 64;
    lv_obj_t *list = lv_obj_create(p);
    lv_obj_remove_style_all(list);
    lv_obj_set_size(list, w - 16, list_h > 60 ? list_h : 60);
    lv_obj_align(list, LV_ALIGN_TOP_MID, 0, list_top);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(list, 6, 0);
    lv_obj_set_style_pad_bottom(list, 8, 0);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);

    for (int i = 0; i < STATION_COUNT; i++) {
        lv_obj_t *c = lv_button_create(list);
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
        lv_obj_add_event_cb(c, on_station_row, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        s_ui_marks[i] = ui_label(c, &lv_font_montserrat_16, COLOR_ACCENT, "");
        lv_obj_set_width(s_ui_marks[i], 14);
        lv_obj_t *name = ui_label(c, &lv_font_montserrat_16, COLOR_TEXT, STATIONS[i].name);
        lv_obj_set_flex_grow(name, 1);
        ui_label(c, &lv_font_montserrat_16, COLOR_DIM, STATIONS[i].genre);
        s_ui_rows[i] = c;
    }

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

    s_shown_sel = -2;   /* force a full refresh on the first tick */
}

void muse_radio_ui_tick(bool visible)
{
    (void)visible;   /* updates are strcmp-guarded; cheap on any tile */
    if (!s_ui_station) {
        return;
    }
    muse_radio_state_t state = muse_radio_state();
    int index = muse_radio_index();

    if (state != s_shown_state || index != s_shown_sel) {
        s_shown_state = state;
        s_shown_sel = index;
        ui_set_text(s_ui_state, state == MUSE_RADIO_PLAYING ? "NOW PLAYING"
                                : state == MUSE_RADIO_BUFFERING ? "CONNECTING"
                                                                : "RADIO");
        const char *name = index >= 0 ? STATIONS[index].name : "Not playing";
        if (strcmp(s_shown_station, name) != 0) {
            strlcpy(s_shown_station, name, sizeof(s_shown_station));
            ui_set_text(s_ui_station, name);
        }
        for (int i = 0; i < STATION_COUNT; i++) {
            bool sel = i == index && state != MUSE_RADIO_STOPPED;
            lv_obj_set_style_bg_color(s_ui_rows[i], lv_color_hex(sel ? COLOR_CARD_PRESSED : COLOR_CARD), 0);
            ui_set_text(s_ui_marks[i], sel ? LV_SYMBOL_PLAY : "");
        }
    }

    char track[TRACK_CAP];
    muse_radio_track(track, sizeof(track));
    if (strcmp(track, s_shown_track) != 0) {
        strlcpy(s_shown_track, track, sizeof(s_shown_track));
        ui_set_text(s_ui_track, track);   /* truncates to the showable buffer */
    }
}
