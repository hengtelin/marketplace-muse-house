/* Host animation dump for the firmware-cycle template: plays the full
 * 238.4 s idle cycle through the template renderer at the device frame
 * rate (40 ms) and writes the frames as PPMs (<dir>/idle/NNN.ppm).
 * Derived from mapupu-merged/anim_merged.c; adds a character argument
 * and a figure-solidity census sampled every 0.4 s.
 *
 * usage: anim_template <mapupu|girl|ana|sketchy> <outdir> [rig2]
 *   rig2: render the figure with the Rig2 warp instead of the SDF
 *   avatar (see rig_cycle.h); also writes rig2_poses_<name>.csv with
 *   the synthesized pose per census sample, for the sweep gate.
 */
#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include "muse_pixel.h"
#include "cycle_char.h"
#include "rig_cycle.h"

#define S 4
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
    bool talky;
    bool pet;
} anim_t;

static const anim_t ANIMS[] = {
    { "idle", MUSE_MODE_IDLE, 238.4f, 5 },
};

static float speech_level(float t)
{
    float syl = fabsf(sinf(t * 6.3f)) * (0.55f + 0.45f * sinf(t * 1.7f + 1.0f));
    float gap = sinf(t * 0.9f) > -0.6f ? 1.0f : 0.15f;
    float v = syl * gap;
    return v < 0 ? 0 : (v > 1 ? 1 : v);
}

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
    int rig2 = argc > 3 && !strcmp(argv[3], "rig2");
    const cycle_char_t *ch =                              !strcmp(name, "sketchy") ? &CYCLE_SKETCHY :
                             !strcmp(name, "ana") ? &CYCLE_ANA :
                             !strcmp(name, "girl") ? &CYCLE_GIRL : &CYCLE_MAPUPU;
    cycle_set_character(ch);
    FILE *poses = NULL;
    if (rig2) {
        cycle_set_figure_renderer(1);
        rig2_select_character(ch->name, ch->palette);
        char ppath[512];
        snprintf(ppath, sizeof(ppath), "rig2_poses_%s.csv", name);
        poses = fopen(ppath, "w");
        if (poses) fprintf(poses, "t,tip,dy,waist,chest,head,armL,armR,sink,face,footL,footR\n");
    }
    printf("character: %s figure: %s\n", ch->name, rig2 ? "rig2" : "sdf");
    float base = 0.0f;
    muse_pixel_set_size(NW);

    int worst_enc = 0, worst_ncomp = 0, worst_max = 0;
    float worst_t = -1;
    char worst_detail[256] = "";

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
            if (p.mode_t < 0) {
                p.mode_t = 0;
            }
            muse_pixel_render(&p);
            if (i >= 0) {
                /* census every 0.4 s (every 10th frame) */
                if (i % 10 == 0) {
                    int enc, ncomp, mx;
                    char detail[256];
                    cycle_census(&enc, &ncomp, &mx, detail, sizeof(detail));
                    if (enc > worst_enc) {
                        worst_enc = enc; worst_ncomp = ncomp; worst_max = mx;
                        worst_t = rt;
                        snprintf(worst_detail, sizeof(worst_detail), "%s", detail);
                    }
                    if (poses) {
                        pose2_t rp;
                        rig2_last_pose(&rp);
                        fprintf(poses, "%.2f,%.4f,%.2f,%.4f,%.4f,%.4f,%.4f,%.4f,%.2f,%d,%.2f,%.2f\n",
                                rt, rp.tip, rp.dy, rp.waist, rp.chest, rp.head,
                                rp.armL, rp.armR, rp.sink, rp.face, rp.footL, rp.footR);
                    }
                }
                muse_pixel_scale(buf, NW, 0, NW - 1, 0, NH - 1);
                snprintf(path, sizeof(path), "%s/%s/%03d.ppm", dir, an->name, i);
                save(path);
            }
        }
        base += 100.0f;
    }
    printf("census worst: enclosed=%d ncomp=%d max=%d at t=%.1f detail=%s\n",
           worst_enc, worst_ncomp, worst_max, worst_t, worst_detail);
    if (poses) fclose(poses);
    return 0;
}
