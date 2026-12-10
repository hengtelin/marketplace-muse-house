#pragma once
/*
 * cycle_pixel_* -- entry points of the template renderer
 * (muse_pixel_template.c). Named cycle_* (not muse_pixel_*) so the
 * dispatcher in muse_pixel.c can own the muse_pixel.h API.
 */
#include <stdint.h>

#include "muse_state.h"

uint32_t cycle_pixel_accent(muse_mode_t mode);
void cycle_pixel_render(const muse_pose_t *pose);
void cycle_pixel_set_size(int px);
void cycle_pixel_scale(uint16_t *dst, int stride_px, int x0, int x1, int y0, int y1);

/* Character-page preview support (the owner 2026-12-07): pure readers over the
 * last rendered frame -- the figure's bounding box in the 128x80 grid
 * (from s_mask), one grid cell's palette index, and the RGB565 colour
 * behind an index. They do not write anything, so they cannot change
 * the render. */
void cycle_pixel_figure_bbox(int *x0, int *y0, int *x1, int *y1);
uint8_t cycle_pixel_fb_index(int x, int y);
uint16_t cycle_pixel_pal_rgb565(uint8_t idx);
