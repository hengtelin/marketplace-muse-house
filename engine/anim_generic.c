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

/* Host animation dump: plays each Muse animation through the real renderer at the
 * device frame rate and writes the frames as PPMs (<dir>/<name>/NNN.ppm).
 * tools/muse/make_gifs.py builds this, against your own avatar's renderer if
 * you have one (components/muse/avatar/muse_pixel.c), and turns the frames into GIFs.
 */
#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <sys/stat.h>
#include <string.h>
#include "rig.h"

#define S 2
#define NW (MUSE_PX_W * S)
#define NH (MUSE_PX_H * S)
#define DT 0.04f        /* 40 ms, same as muse_ui */
#define WARMUP 1.5f     /* let palette blending and eyes settle before recording */

static uint16_t buf[NW * NH];

typedef struct {
    const char *name;
    muse_mode_t mode;
    float secs;
    float start_mode_t;     /* mode_t at the first recorded frame */
    bool talky;             /* drive `level` like live speech */
    bool pet;               /* play a happy reaction partway through */
} anim_t;

static const anim_t ANIMS[] = {
    { "idle", MUSE_MODE_IDLE, 14.0f, 0 },
};

/* Bursty syllable-like envelope in 0..1. */
static float speech_level(float t)
{
    float syl = fabsf(sinf(t * 6.3f)) * (0.55f + 0.45f * sinf(t * 1.7f + 1.0f));
    float gap = sinf(t * 0.9f) > -0.6f ? 1.0f : 0.15f;
    float v = syl * gap;
    return v < 0 ? 0 : (v > 1 ? 1 : v);
}

/* Matches muse_state_happiness(): full for HAPPY_SECS - 0.4, then eases out. */
static float happiness(float since_pet)
{
    float left = 1.6f - since_pet;
    if (since_pet < 0 || left <= 0) {
        return 0;
    }
    return left > 0.4f ? 1.0f : left / 0.4f;
}

static void save(const char *path)
{
    FILE *f = fopen(path, "wb");
    fprintf(f, "P6 %d %d 255\n", NW, NH);
    for (int i = 0; i < NW * NH; i++) {
        uint16_t c = buf[i];
        uint8_t rgb[3] = { (uint8_t)(((c >> 11) & 31) * 255 / 31), (uint8_t)(((c >> 5) & 63) * 255 / 63), (uint8_t)((c & 31) * 255 / 31) };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
}

int main(int argc, char **argv)
{
    const char *name = argc > 1 ? argv[1] : "mapupu";
    const char *dir = argc > 2 ? argv[2] : ".";
    rig_set_character(!strcmp(name, "sketchy") ? &CHAR_SKETCHY : !strcmp(name, "ana") ? &CHAR_ANA : !strcmp(name, "girl") ? &CHAR_GIRL : &CHAR_MAPUPU);
    float base = 0.0f;
    muse_pixel_set_size(NW);

    for (size_t a = 0; a < sizeof(ANIMS) / sizeof(ANIMS[0]); a++) {
        const anim_t *an = &ANIMS[a];
        char path[512];
        snprintf(path, sizeof(path), "%s/%s", dir, an->name);
        mkdir(path, 0755);

        int frames = (int)(an->secs / DT + 0.5f);
        int warm = (int)(WARMUP / DT + 0.5f);
        for (int i = -warm; i < frames; i++) {
            float rt = i * DT;      /* seconds into the recording */
            muse_pose_t p = {
                .mode = an->mode,
                .t = base + rt,
                .mode_t = an->start_mode_t + rt,
                .level = an->talky ? speech_level(rt) : 0,
                .happy = an->pet ? happiness(rt - 0.5f) : 0,
            };
            /* Modes that start at 0 hold their first frame during warm-up. */
            if (p.mode_t < 0) {
                p.mode_t = 0;
            }
            muse_pixel_render(&p);
            if (i >= 0) {
                muse_pixel_scale(buf, NW, 0, NW - 1, 0, NH - 1);
                snprintf(path, sizeof(path), "%s/%s/%03d.ppm", dir, an->name, i);
                save(path);
            }
        }
        base += 100.0f;
    }
    return 0;
}
