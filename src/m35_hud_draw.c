#include "m35_hud_draw.h"

#include <string.h>

static void add_rect(struct m35_hud_rect *out, uint32_t *count, uint32_t cap,
                     uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                     struct m35_hud_color col) {
    if (*count >= cap || *count >= M35_HUD_SPRITE_CAP || !w || !h) return;
    const int land = x >= 190u && y >= 374u && x + w <= 450u && y + h <= 428u;
    const int port = x >= 110u && y >= 510u && x + w <= 370u && y + h <= 564u;
    if (!land && !port) return;
    struct m35_hud_rect *r = &out[(*count)++];
    r->x = (uint16_t)x;
    r->y = (uint16_t)y;
    r->w = (uint16_t)w;
    r->h = (uint16_t)h;
    r->col = col;
}

static void draw_glyph(struct m35_hud_rect *out, uint32_t *count, uint32_t cap,
                       char ch, uint32_t x, uint32_t y, struct m35_hud_color c) {
    const uint32_t w = 16u, h = 22u, t = 4u;
    const uint32_t ym = y + 9u, yb = y + h - t;
    switch (ch) {
    case 'S':
    case '5':
        add_rect(out, count, cap, x, y, w, t, c);
        add_rect(out, count, cap, x, y + t, t, ym - y - t, c);
        add_rect(out, count, cap, x, ym, w, t, c);
        add_rect(out, count, cap, x + w - t, ym + t, t, yb - ym - t, c);
        add_rect(out, count, cap, x, yb, w, t, c);
        break;
    case 'N':
        add_rect(out, count, cap, x, y, t, h, c);
        add_rect(out, count, cap, x + w - t, y, t, h, c);
        add_rect(out, count, cap, x + t, y + t, 4u, 4u, c);
        add_rect(out, count, cap, x + 6u, y + 8u, 4u, 4u, c);
        add_rect(out, count, cap, x + 9u, y + 13u, 4u, 4u, c);
        break;
    case 'D':
        add_rect(out, count, cap, x, y, t, h, c);
        add_rect(out, count, cap, x + t, y, w - t, t, c);
        add_rect(out, count, cap, x + t, yb, w - t, t, c);
        add_rect(out, count, cap, x + w - t, y + t, t, h - 2u * t, c);
        break;
    case 'T':
        add_rect(out, count, cap, x, y, w, t, c);
        add_rect(out, count, cap, x + 6u, y + t, t, h - t, c);
        break;
    case 'O':
    case '0':
        add_rect(out, count, cap, x, y, t, h, c);
        add_rect(out, count, cap, x + w - t, y, t, h, c);
        add_rect(out, count, cap, x + t, y, w - 2u * t, t, c);
        add_rect(out, count, cap, x + t, yb, w - 2u * t, t, c);
        break;
    case 'C':
        add_rect(out, count, cap, x, y, t, h, c);
        add_rect(out, count, cap, x + t, y, w - t, t, c);
        add_rect(out, count, cap, x + t, yb, w - t, t, c);
        break;
    case 'K':
        add_rect(out, count, cap, x, y, t, h, c);
        add_rect(out, count, cap, x + t, ym, w - 2u * t, t, c);
        add_rect(out, count, cap, x + w - t, y + t, t, ym - y - t, c);
        add_rect(out, count, cap, x + w - t, ym + t, t, yb - ym, c);
        break;
    case '1':
        add_rect(out, count, cap, x + 6u, y, t, h, c);
        add_rect(out, count, cap, x + 2u, y + 2u, 4u, t, c);
        add_rect(out, count, cap, x + 2u, yb, 12u, t, c);
        break;
    case '2':
        add_rect(out, count, cap, x, y, w, t, c);
        add_rect(out, count, cap, x + w - t, y + t, t, ym - y - t, c);
        add_rect(out, count, cap, x, ym, w, t, c);
        add_rect(out, count, cap, x, ym + t, t, yb - ym - t, c);
        add_rect(out, count, cap, x, yb, w, t, c);
        break;
    case '3':
        add_rect(out, count, cap, x, y, w, t, c);
        add_rect(out, count, cap, x + 2u, ym, w - 2u, t, c);
        add_rect(out, count, cap, x, yb, w, t, c);
        add_rect(out, count, cap, x + w - t, y + t, t, h - 2u * t, c);
        break;
    case '4':
        add_rect(out, count, cap, x, y, t, ym - y + 4u, c);
        add_rect(out, count, cap, x, ym, w, t, c);
        add_rect(out, count, cap, x + w - t, y, t, h, c);
        break;
    case '/':
        add_rect(out, count, cap, x + 10u, y + 2u, 4u, 5u, c);
        add_rect(out, count, cap, x + 7u, y + 8u, 4u, 5u, c);
        add_rect(out, count, cap, x + 3u, y + 14u, 4u, 5u, c);
        break;
    default:
        break;
    }
}

uint32_t m35_hud_render(uint8_t candidate, uint8_t valid_count, uint16_t ox, uint16_t oy,
                        struct m35_hud_rect *out, uint32_t cap) {
    if (!out || !cap) return 0u;
    if (candidate > 4u || (candidate != 0u && valid_count == 0u)) candidate = 0u;
    if (valid_count > 4u) valid_count = 4u;
    uint32_t count = 0u;
    const struct m35_hud_color border = {255u, 153u, 0u, 255u};
    const struct m35_hud_color bg = {20u, 20u, 20u, 255u};
    const struct m35_hud_color white = {245u, 245u, 245u, 255u};
    const struct m35_hud_color value = {255u, 160u, 0u, 255u};

    add_rect(out, &count, cap, ox + 0u, oy + 0u, 260u, 54u, border);
    add_rect(out, &count, cap, ox + 2u, oy + 2u, 256u, 50u, bg);
    add_rect(out, &count, cap, ox + 8u, oy + 8u, 6u, 38u, border);

    draw_glyph(out, &count, cap, 'S', ox + 24u, oy + 9u, white);
    draw_glyph(out, &count, cap, 'N', ox + 44u, oy + 9u, white);
    draw_glyph(out, &count, cap, 'D', ox + 64u, oy + 9u, white);

    if (candidate == 0u) {
        static const char stock[] = "STOCK";
        for (uint32_t i = 0; i < 5u; ++i)
            draw_glyph(out, &count, cap, stock[i], ox + 108u + i * 20u, oy + 9u, value);
    } else {
        char chars[3] = {
            (char)('0' + candidate),
            '/',
            (char)('0' + (valid_count ? valid_count : 1u)),
        };
        for (uint32_t i = 0; i < 3u; ++i)
            draw_glyph(out, &count, cap, chars[i], ox + 140u + i * 20u, oy + 9u, value);
    }
    return count;
}

#ifdef M35_DIAG
#define M35_DIAG_MARGIN 6u
#define M35_DIAG_GLYPH_W 10u
#define M35_DIAG_GLYPH_H 16u
#define M35_DIAG_GLYPH_T 3u
#define M35_DIAG_GLYPH_GAP 3u

static void add_diag_rect(struct m35_hud_rect *out, uint32_t *count, uint32_t cap,
                          uint32_t cw, uint32_t ch,
                          uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                          struct m35_hud_color col) {
    if (*count >= cap || *count >= M35_HUD_SPRITE_CAP || !w || !h) return;
    if (x > cw || y > ch || w > cw - x || h > ch - y) return;
    struct m35_hud_rect *r = &out[(*count)++];
    r->x = (uint16_t)x;
    r->y = (uint16_t)y;
    r->w = (uint16_t)w;
    r->h = (uint16_t)h;
    r->col = col;
}

static void draw_small_glyph(struct m35_hud_rect *out, uint32_t *count, uint32_t cap,
                             uint32_t cw, uint32_t ch, char key, uint32_t x, uint32_t y,
                             struct m35_hud_color c) {
    const uint32_t w = M35_DIAG_GLYPH_W;
    const uint32_t h = M35_DIAG_GLYPH_H;
    const uint32_t t = M35_DIAG_GLYPH_T;
    const uint32_t ym = y + 6u;
    const uint32_t yb = y + h - t;
    switch (key) {
    case '0':
        add_diag_rect(out, count, cap, cw, ch, x, y, t, h, c);
        add_diag_rect(out, count, cap, cw, ch, x + w - t, y, t, h, c);
        add_diag_rect(out, count, cap, cw, ch, x + t, y, w - 2u * t, t, c);
        add_diag_rect(out, count, cap, cw, ch, x + t, yb, w - 2u * t, t, c);
        break;
    case '1':
        add_diag_rect(out, count, cap, cw, ch, x + 4u, y, t, h, c);
        add_diag_rect(out, count, cap, cw, ch, x + 1u, y + 2u, t, t, c);
        add_diag_rect(out, count, cap, cw, ch, x + 1u, yb, 8u, t, c);
        break;
    case '2':
        add_diag_rect(out, count, cap, cw, ch, x, y, w, t, c);
        add_diag_rect(out, count, cap, cw, ch, x + w - t, y + t, t, ym - y - t, c);
        add_diag_rect(out, count, cap, cw, ch, x, ym, w, t, c);
        add_diag_rect(out, count, cap, cw, ch, x, ym + t, t, yb - ym - t, c);
        add_diag_rect(out, count, cap, cw, ch, x, yb, w, t, c);
        break;
    case '3':
        add_diag_rect(out, count, cap, cw, ch, x, y, w, t, c);
        add_diag_rect(out, count, cap, cw, ch, x + 2u, ym, w - 2u, t, c);
        add_diag_rect(out, count, cap, cw, ch, x, yb, w, t, c);
        add_diag_rect(out, count, cap, cw, ch, x + w - t, y + t, t, h - 2u * t, c);
        break;
    case '4':
        add_diag_rect(out, count, cap, cw, ch, x, y, t, ym - y + t, c);
        add_diag_rect(out, count, cap, cw, ch, x, ym, w, t, c);
        add_diag_rect(out, count, cap, cw, ch, x + w - t, y, t, h, c);
        break;
    case '5':
        add_diag_rect(out, count, cap, cw, ch, x, y, w, t, c);
        add_diag_rect(out, count, cap, cw, ch, x, y + t, t, ym - y - t, c);
        add_diag_rect(out, count, cap, cw, ch, x, ym, w, t, c);
        add_diag_rect(out, count, cap, cw, ch, x + w - t, ym + t, t, yb - ym - t, c);
        add_diag_rect(out, count, cap, cw, ch, x, yb, w, t, c);
        break;
    case '6':
        add_diag_rect(out, count, cap, cw, ch, x, y, t, h, c);
        add_diag_rect(out, count, cap, cw, ch, x + t, y, w - t, t, c);
        add_diag_rect(out, count, cap, cw, ch, x, ym, w, t, c);
        add_diag_rect(out, count, cap, cw, ch, x + w - t, ym + t, t, yb - ym - t, c);
        add_diag_rect(out, count, cap, cw, ch, x + t, yb, w - 2u * t, t, c);
        break;
    case '7':
        add_diag_rect(out, count, cap, cw, ch, x, y, w, t, c);
        add_diag_rect(out, count, cap, cw, ch, x + w - t, y + t, t, h - t, c);
        break;
    case '8':
        add_diag_rect(out, count, cap, cw, ch, x, y, t, h, c);
        add_diag_rect(out, count, cap, cw, ch, x + w - t, y, t, h, c);
        add_diag_rect(out, count, cap, cw, ch, x + t, y, w - 2u * t, t, c);
        add_diag_rect(out, count, cap, cw, ch, x + t, ym, w - 2u * t, t, c);
        add_diag_rect(out, count, cap, cw, ch, x + t, yb, w - 2u * t, t, c);
        break;
    case '9':
        add_diag_rect(out, count, cap, cw, ch, x, y, t, ym - y + t, c);
        add_diag_rect(out, count, cap, cw, ch, x + w - t, y, t, h, c);
        add_diag_rect(out, count, cap, cw, ch, x + t, y, w - 2u * t, t, c);
        add_diag_rect(out, count, cap, cw, ch, x + t, ym, w - 2u * t, t, c);
        add_diag_rect(out, count, cap, cw, ch, x + t, yb, w - 2u * t, t, c);
        break;
    case '.':
        add_diag_rect(out, count, cap, cw, ch, x, yb, t, t, c);
        break;
    default:
        break;
    }
}

static uint32_t diag_focal_text(int32_t raw, char *buf, uint32_t cap) {
    if (raw < 0) raw = 0;
    if (raw > 99999) raw = 99999;
    uint32_t whole = (uint32_t)raw / 10u;
    const uint32_t frac = (uint32_t)raw % 10u;
    char tmp[12];
    uint32_t n = 0u;
    do {
        tmp[n++] = (char)('0' + (whole % 10u));
        whole /= 10u;
    } while (whole && n < sizeof(tmp));
    uint32_t len = 0u;
    while (n && len < cap) buf[len++] = tmp[--n];
    if (frac && len + 2u <= cap) {
        buf[len++] = '.';
        buf[len++] = (char)('0' + frac);
    }
    return len;
}

uint32_t m35_hud_render_diag(int32_t current_focal_x10, uint16_t canvas_w, uint16_t canvas_h,
                             struct m35_hud_rect *out, uint32_t cap) {
    if (!out || !cap || !canvas_w || !canvas_h) return 0u;
    char text[12];
    const uint32_t len = diag_focal_text(current_focal_x10, text, (uint32_t)sizeof(text));
    if (!len) return 0u;
    const uint32_t text_w = len * M35_DIAG_GLYPH_W + (len - 1u) * M35_DIAG_GLYPH_GAP;
    if (text_w + M35_DIAG_MARGIN > canvas_w) return 0u;
    if (M35_DIAG_GLYPH_H + M35_DIAG_MARGIN > canvas_h) return 0u;
    const uint32_t x = canvas_w - M35_DIAG_MARGIN - text_w;
    const uint32_t y = canvas_h - M35_DIAG_MARGIN - M35_DIAG_GLYPH_H;
    const struct m35_hud_color white = {255u, 255u, 255u, 255u};
    uint32_t count = 0u;
    uint32_t px = x;
    for (uint32_t i = 0u; i < len; ++i) {
        draw_small_glyph(out, &count, cap, canvas_w, canvas_h, text[i], px, y, white);
        px += M35_DIAG_GLYPH_W + M35_DIAG_GLYPH_GAP;
    }
    return count;
}
#endif
