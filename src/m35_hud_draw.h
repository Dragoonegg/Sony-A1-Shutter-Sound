#ifndef A1_SOUND_M35_HUD_DRAW_H
#define A1_SOUND_M35_HUD_DRAW_H

#include <stdint.h>

#define M35_HUD_SPRITE_CAP 64u

struct m35_hud_color {
    uint8_t r, g, b, a;
};

struct m35_hud_rect {
    uint16_t x, y, w, h;
    struct m35_hud_color col;
};

/* Render the SND banner into out[] within the verified bottom safe zone.
 * candidate 0 = stock ("SND STOCK"); candidate 1..4 = "SND k/N". */
uint32_t m35_hud_render(uint8_t candidate, uint8_t valid_count, uint16_t ox, uint16_t oy,
                        struct m35_hud_rect *out, uint32_t cap);

#ifdef M35_DIAG
/* Small white numeric focal-length readout (raw/10 mm) at the bottom-right edge. */
uint32_t m35_hud_render_diag(int32_t current_focal_x10, uint16_t canvas_w, uint16_t canvas_h,
                             struct m35_hud_rect *out, uint32_t cap);
#endif

#endif
