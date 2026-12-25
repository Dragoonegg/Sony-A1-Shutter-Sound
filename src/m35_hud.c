/* M3.5 HUD adapter derived from Sony-A1-Plugin ap_precap_live.c M4 Sprite
 * HUD (GPL-3.0-only upstream, commit 9727a9f3f0). Only the read-only
 * drawFramebuffer GOT hook, AAA private Sprite banner and InfraInput key
 * cache access are adapted; no precapture control logic is used. */
#define _GNU_SOURCE
#include "m35_hud.h"

#include "m35_hud_draw.h"

#include <dlfcn.h>
#include <link.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

enum {
    APPFW_GOT_DRAW_FB_RVA = 0x50a02d0u,
    LIBOBJ_DRAW_FB_RVA = 0x170968u,
    LIBOBJ_WGTSYS_INST_RVA = 0x1724a4u,
    LIBOBJ_GFXENG_INST_RVA = 0x172460u,
    LIBOBJ_GET_LAYER_RVA = 0x1776b8u,
    LIBOBJ_ROOT_OF_RVA = 0x168828u,
    LIBOBJ_ROOT_VPTR_RVA = 0x260f30u,
    LIBOBJ_SPRITE_C1_RVA = 0x169c7cu,
    LIBOBJ_SPRITE_INIT_PAR_RVA = 0x16a8acu,
    LIBOBJ_SPRITE_SET_CNT_RVA = 0x169ce0u,
    LIBOBJ_SPRITE_SET_POS_RVA = 0x169e40u,
    LIBOBJ_SPRITE_SET_SIZE_RVA = 0x16a1d4u,
    LIBOBJ_SPRITE_SET_COL_RVA = 0x16a450u,
    LIBOBJ_ELEM_VISIBLE_RVA = 0x163ab0u,
    LIBOBJ_ELEM_DETACH_RVA = 0x1639fcu,
    LIBOBJ_SPRITE_D1_RVA = 0x169be8u,
    LIBOBJ_GFX_INVALIDATE_RVA = 0x16f8c4u,
    LIBOBJ_GFX_CANVAS_W_RVA = 0x16f60cu,
    LIBOBJ_GFX_CANVAS_H_RVA = 0x16f610u,
    LIBOBJ_AAA_LAYER_ID = 0x8001653fu,
    LIBOBJ_INFRA_SINGLETON_RVA = 0x2d0eb0u,
    LIBOBJ_GET_INSTANCE_RVA = 0xc9b00u,
    LIBOBJ_GET_KEY_RVA = 0xcab54u,
    LIBOBJ_FP_INSTANCE = 0xa9bd7bfdu,
    LIBOBJ_FP_KEY = 0xa9be7bfdu,
    PROP_DISPLAY_OUTPUT_RVA = 0x24568d0u,
    PROP_HDMI_CONNECT_RVA = 0x243d2a8u,
    PROP_EVF_SWITCH_RVA = 0x2470df4u,
    PROP_PANEL_TILT_RVA = 0x243d410u,
    PROP_C1_ASSIGN_RVA = 0x2444f58u,
    PROP_C2_ASSIGN_RVA = 0x2444f80u,
    PROP_C3_ASSIGN_RVA = 0x2444fa8u,
    PROP_C4_ASSIGN_RVA = 0x2444fd0u,
    KEY_CODE_C1 = 0x0066u,
    KEY_CODE_C2 = 0x70e7u,
    KEY_CODE_C3 = 0x70ecu,
    KEY_CODE_C4 = 0x01f8u,
    HUD_KEY_NOT_SET = 0x506u,
    HUD_KEY_COUNT = 4u,
};

struct hud_v2 {
    float x, y;
};

struct hud_color4 {
    uint8_t r, g, b, a;
};

typedef void (*obj_draw_fb_fn)(void *gfx_engine);
typedef void *(*obj_singleton_fn)(void);
typedef void *(*obj_get_layer_fn)(void *ws, const uint32_t *id);
typedef void *(*obj_root_of_fn)(void *gfx_layer);
typedef void (*obj_sprite_c1_fn)(void *sprite);
typedef void (*obj_sprite_init_par_fn)(void *sprite, uint16_t count, void *parent);
typedef void (*obj_sprite_set_cnt_fn)(void *sprite, uint16_t count);
typedef void (*obj_sprite_set_pos_fn)(void *sprite, uint16_t idx, const struct hud_v2 *pos);
typedef void (*obj_sprite_set_size_fn)(void *sprite, uint16_t idx, float w, float h);
typedef void (*obj_sprite_set_col_fn)(void *sprite, uint16_t idx, const struct hud_color4 *col);
typedef void (*obj_elem_visible_fn)(void *elem, uint8_t show);
typedef void (*obj_elem_detach_fn)(void *elem);
typedef void (*obj_sprite_d1_fn)(void *sprite);
typedef void (*obj_gfx_invalidate_fn)(void);
typedef uint16_t (*obj_gfx_dim_fn)(void *gfx_engine);
typedef uint32_t (*infra_key_cache_fn)(void *instance, int key_code, void *out);

static uintptr_t hud_appfw;
static uintptr_t hud_libobj;
static uint32_t hud_capable;
static obj_draw_fb_fn hud_orig_draw;
static obj_draw_fb_fn hud_draw_fb;
static obj_singleton_fn hud_wgtsys;
static obj_get_layer_fn hud_get_layer;
static obj_root_of_fn hud_root_of;
static obj_sprite_c1_fn hud_sprite_c1;
static obj_sprite_init_par_fn hud_init_parent;
static obj_sprite_set_cnt_fn hud_set_count;
static obj_sprite_set_pos_fn hud_set_pos;
static obj_sprite_set_size_fn hud_set_size;
static obj_sprite_set_col_fn hud_set_color;
static obj_elem_visible_fn hud_visible;
static obj_elem_detach_fn hud_detach;
static obj_sprite_d1_fn hud_sprite_d1;
static obj_gfx_invalidate_fn hud_invalidate;
static obj_gfx_dim_fn hud_canvas_w;
static obj_gfx_dim_fn hud_canvas_h;

static infra_key_cache_fn hud_key_fn;
static void *hud_key_instance;
static uint32_t hud_key_code;
static uint32_t hud_key_ok;

static uint8_t hud_sprite_mem[0x100] __attribute__((aligned(16)));
static uint64_t hud_req;
#ifdef M35_DIAG
static int32_t hud_diag_value;
#define HUD_REQ_DIAG_BIT 39u
#define HUD_REQ_DIAG_MASK (1ull << HUD_REQ_DIAG_BIT)
#endif
static uint32_t hud_got_hooked;
static uint32_t hud_hook_checked;
static uint32_t hud_teardown_done;
static uint32_t hud_constructed;
static uint32_t hud_attached;
static uint32_t hud_visible_state;
static uint32_t hud_drawn_seq;
static uint32_t hud_drawn_canvas;
static uint32_t hud_swaps_rem;
static uint32_t hud_req_seq;
static uint64_t hud_ui_hide_at_ns;
static void *hud_root;

static void hook_draw_framebuffer(void *gfx_engine);

static uint64_t hud_clock_ns(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) return 0ull;
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

static inline uint32_t load_u32(const void *p) {
    uint32_t v;
    memcpy(&v, p, sizeof(v));
    return v;
}

static inline uint64_t load_u64(const void *p) {
    uint64_t v;
    memcpy(&v, p, sizeof(v));
    return v;
}

static uint32_t hud_rd_prop(uint32_t rva) {
    if (!hud_appfw) return 0xffffffffu;
    typedef const void *(*prop_ptr_fn)(void);
    prop_ptr_fn fn = (prop_ptr_fn)(hud_appfw + rva);
    const void *p = fn();
    return p ? load_u32(p) : 0xffffffffu;
}

static uint64_t pack_req(uint32_t seq, uint8_t candidate, uint8_t valid_count,
                         uint32_t want_show, uint32_t teardown) {
    return ((uint64_t)(teardown & 1u) << 63) |
           ((uint64_t)(want_show & 1u) << 62) |
           ((uint64_t)(candidate & 7u) << 32) |
           ((uint64_t)(valid_count & 0xfu) << 35) |
           (uint64_t)seq;
}

static int check_hud_fingerprints(void) {
    if (!hud_appfw || !hud_libobj) return 0;
    const uintptr_t ob = hud_libobj;
    if (load_u32((const void *)(ob + LIBOBJ_DRAW_FB_RVA)) != 0xa9bc7bfdu) return 0;
    if (load_u32((const void *)(ob + LIBOBJ_WGTSYS_INST_RVA)) != 0x17fb951bu) return 0;
    if (load_u32((const void *)(ob + LIBOBJ_GFXENG_INST_RVA)) != 0x17fb9710u) return 0;
    if (load_u32((const void *)(ob + LIBOBJ_GET_LAYER_RVA)) != 0xa9be7bfdu) return 0;
    if (load_u32((const void *)(ob + LIBOBJ_ROOT_OF_RVA)) != 0x9100a000u) return 0;
    if (load_u32((const void *)(ob + LIBOBJ_SPRITE_C1_RVA)) != 0xa9be7bfdu) return 0;
    if (load_u32((const void *)(ob + LIBOBJ_SPRITE_INIT_PAR_RVA)) != 0xa9bd7bfdu) return 0;
    if (load_u32((const void *)(ob + LIBOBJ_SPRITE_SET_CNT_RVA)) != 0xa9be7bfdu) return 0;
    if (load_u32((const void *)(ob + LIBOBJ_SPRITE_SET_POS_RVA)) != 0xa9bd7bfdu) return 0;
    if (load_u32((const void *)(ob + LIBOBJ_SPRITE_SET_SIZE_RVA)) != 0xa9bd7bfdu) return 0;
    if (load_u32((const void *)(ob + LIBOBJ_SPRITE_SET_COL_RVA)) != 0xa9bd7bfdu) return 0;
    if (load_u32((const void *)(ob + LIBOBJ_ELEM_VISIBLE_RVA)) != 0xa9be7bfdu) return 0;
    if (load_u32((const void *)(ob + LIBOBJ_ELEM_DETACH_RVA)) != 0xa9be7bfdu) return 0;
    if (load_u32((const void *)(ob + LIBOBJ_SPRITE_D1_RVA)) != 0xa9be7bfdu) return 0;
    if (load_u32((const void *)(ob + LIBOBJ_GFX_INVALIDATE_RVA)) != 0xa9be7bfdu) return 0;
    if (load_u32((const void *)(ob + LIBOBJ_GFX_CANVAS_W_RVA)) != 0x17ffbe91u) return 0;
    if (load_u32((const void *)(ob + LIBOBJ_GFX_CANVAS_H_RVA)) != 0x17ffbe9au) return 0;
    const uintptr_t ab = hud_appfw;
    if (load_u32((const void *)(ab + PROP_DISPLAY_OUTPUT_RVA)) != 0x90026ee0u) return 0;
    if (load_u32((const void *)(ab + PROP_HDMI_CONNECT_RVA)) != 0xb0026fa0u) return 0;
    if (load_u32((const void *)(ab + PROP_EVF_SWITCH_RVA)) != 0xd0026e00u) return 0;
    if (load_u32((const void *)(ab + PROP_PANEL_TILT_RVA)) != 0xb0026fa0u) return 0;
    return 1;
}

int m35_hud_bind(uintptr_t appfw_base) {
    hud_capable = 0u;
    hud_got_hooked = 0u;
    hud_hook_checked = 0u;
    hud_teardown_done = 0u;
    hud_constructed = 0u;
    hud_attached = 0u;
    hud_visible_state = 0u;
    hud_swaps_rem = 0u;
    hud_ui_hide_at_ns = 0ull;
    hud_root = NULL;
    hud_req = 0ull;
    hud_key_fn = NULL;
    hud_key_instance = NULL;
    hud_key_ok = 0u;
    if (!appfw_base) return 1;
    void *get_sym = dlsym(RTLD_DEFAULT, "_ZN10InfraInput11GetInstanceEv");
    void *key_sym = dlsym(RTLD_DEFAULT,
                          "_ZN10InfraInput20GetPhyKeyStatusCacheEiP21_InfraInputPhyKeyData");
    Dl_info d1 = {0}, d2 = {0};
    if (!get_sym || !key_sym || !dladdr(get_sym, &d1) || !dladdr(key_sym, &d2) ||
        !d1.dli_fbase || d1.dli_fbase != d2.dli_fbase || !d1.dli_fname)
        return 2;
    const char *name = strrchr(d1.dli_fname, '/');
    if (strcmp(name ? name + 1 : d1.dli_fname, "libObj.so")) return 3;
    const uintptr_t lib = (uintptr_t)d1.dli_fbase;
    if ((uintptr_t)get_sym - lib != LIBOBJ_GET_INSTANCE_RVA ||
        (uintptr_t)key_sym - lib != LIBOBJ_GET_KEY_RVA) return 4;
    if (load_u32(get_sym) != LIBOBJ_FP_INSTANCE || load_u32(key_sym) != LIBOBJ_FP_KEY) return 5;
    hud_appfw = appfw_base;
    hud_libobj = lib;
    if (!check_hud_fingerprints()) return 6;
    hud_draw_fb = (obj_draw_fb_fn)(lib + LIBOBJ_DRAW_FB_RVA);
    hud_orig_draw = hud_draw_fb;
    hud_wgtsys = (obj_singleton_fn)(lib + LIBOBJ_WGTSYS_INST_RVA);
    hud_get_layer = (obj_get_layer_fn)(lib + LIBOBJ_GET_LAYER_RVA);
    hud_root_of = (obj_root_of_fn)(lib + LIBOBJ_ROOT_OF_RVA);
    hud_sprite_c1 = (obj_sprite_c1_fn)(lib + LIBOBJ_SPRITE_C1_RVA);
    hud_init_parent = (obj_sprite_init_par_fn)(lib + LIBOBJ_SPRITE_INIT_PAR_RVA);
    hud_set_count = (obj_sprite_set_cnt_fn)(lib + LIBOBJ_SPRITE_SET_CNT_RVA);
    hud_set_pos = (obj_sprite_set_pos_fn)(lib + LIBOBJ_SPRITE_SET_POS_RVA);
    hud_set_size = (obj_sprite_set_size_fn)(lib + LIBOBJ_SPRITE_SET_SIZE_RVA);
    hud_set_color = (obj_sprite_set_col_fn)(lib + LIBOBJ_SPRITE_SET_COL_RVA);
    hud_visible = (obj_elem_visible_fn)(lib + LIBOBJ_ELEM_VISIBLE_RVA);
    hud_detach = (obj_elem_detach_fn)(lib + LIBOBJ_ELEM_DETACH_RVA);
    hud_sprite_d1 = (obj_sprite_d1_fn)(lib + LIBOBJ_SPRITE_D1_RVA);
    hud_invalidate = (obj_gfx_invalidate_fn)(lib + LIBOBJ_GFX_INVALIDATE_RVA);
    hud_canvas_w = (obj_gfx_dim_fn)(lib + LIBOBJ_GFX_CANVAS_W_RVA);
    hud_canvas_h = (obj_gfx_dim_fn)(lib + LIBOBJ_GFX_CANVAS_H_RVA);
    hud_key_fn = (infra_key_cache_fn)key_sym;
    hud_capable = 1u;
    return 0;
}

int m35_hud_install(void) {
    if (!hud_capable) return 0;
    if (__atomic_load_n(&hud_got_hooked, __ATOMIC_ACQUIRE)) return 1;
    if (hud_hook_checked) return 0;
    hud_hook_checked = 1u;
    uint64_t *got = (uint64_t *)(hud_appfw + APPFW_GOT_DRAW_FB_RVA);
    uint64_t cur = __atomic_load_n(got, __ATOMIC_ACQUIRE);
    if (cur != (uint64_t)(uintptr_t)hud_orig_draw) return 0;
    __atomic_store_n(got, (uint64_t)(uintptr_t)hook_draw_framebuffer, __ATOMIC_RELEASE);
    __atomic_store_n(&hud_got_hooked, 1u, __ATOMIC_RELEASE);
    return 1;
}

void m35_hud_show(uint8_t candidate, uint8_t valid_count) {
    if (!__atomic_load_n(&hud_got_hooked, __ATOMIC_ACQUIRE)) return;
    ++hud_req_seq;
    __atomic_store_n(&hud_req, pack_req(hud_req_seq, candidate, valid_count, 1u, 0u),
                     __ATOMIC_RELEASE);
}

void m35_hud_hide(void) {
    if (!__atomic_load_n(&hud_got_hooked, __ATOMIC_ACQUIRE)) return;
    __atomic_store_n(&hud_req, pack_req(hud_req_seq, 0u, 0u, 0u, 0u), __ATOMIC_RELEASE);
}

#ifdef M35_DIAG
void m35_hud_show_diag(int32_t current_focal_x10) {
    if (!__atomic_load_n(&hud_got_hooked, __ATOMIC_ACQUIRE)) return;
    __atomic_store_n(&hud_diag_value, current_focal_x10, __ATOMIC_RELAXED);
    ++hud_req_seq;
    __atomic_store_n(&hud_req,
                     pack_req(hud_req_seq, 0u, 0u, 1u, 0u) | HUD_REQ_DIAG_MASK,
                     __ATOMIC_RELEASE);
}
#endif

int m35_hud_teardown(void) {
    if (!__atomic_load_n(&hud_got_hooked, __ATOMIC_ACQUIRE)) return 0;
    __atomic_store_n(&hud_req, pack_req(hud_req_seq, 0u, 0u, 0u, 1u), __ATOMIC_RELEASE);
    if (!__atomic_load_n(&hud_teardown_done, __ATOMIC_ACQUIRE)) {
        struct timespec delay = {0, 10000000L};
        for (int i = 0; i < 40; ++i) {
            if (__atomic_load_n(&hud_teardown_done, __ATOMIC_ACQUIRE)) break;
            nanosleep(&delay, NULL);
        }
    }
    if (!__atomic_load_n(&hud_teardown_done, __ATOMIC_ACQUIRE)) {
        if (!hud_constructed && !hud_attached) {
            uint64_t *got = (uint64_t *)(hud_appfw + APPFW_GOT_DRAW_FB_RVA);
            __atomic_store_n(got, (uint64_t)(uintptr_t)hud_orig_draw, __ATOMIC_RELEASE);
            __atomic_store_n(&hud_got_hooked, 0u, __ATOMIC_RELEASE);
        } else {
            /* UI did not finish teardown in time; cancel teardown and keep
             * the existing hook/sprite state usable after resume. */
            __atomic_store_n(&hud_req, pack_req(hud_req_seq, 0u, 0u, 0u, 0u),
                             __ATOMIC_RELEASE);
            return -1;
        }
    }
    hud_hook_checked = 0u;
    hud_teardown_done = 0u;
    hud_constructed = 0u;
    hud_attached = 0u;
    hud_visible_state = 0u;
    hud_swaps_rem = 0u;
    hud_drawn_seq = 0u;
    hud_drawn_canvas = 0u;
    hud_ui_hide_at_ns = 0ull;
    hud_root = NULL;
    hud_orig_draw = hud_draw_fb;
    __atomic_store_n(&hud_req, 0ull, __ATOMIC_RELEASE);
    return 0;
}

int m35_hud_select_key(void) {
    hud_key_ok = 0u;
    if (!hud_capable) return 0;
    static const uint32_t rvas[HUD_KEY_COUNT] = {
        PROP_C1_ASSIGN_RVA, PROP_C2_ASSIGN_RVA, PROP_C3_ASSIGN_RVA, PROP_C4_ASSIGN_RVA
    };
    static const uint32_t codes[HUD_KEY_COUNT] = {
        KEY_CODE_C1, KEY_CODE_C2, KEY_CODE_C3, KEY_CODE_C4
    };
    for (uint32_t i = 0; i < HUD_KEY_COUNT; ++i) {
        if (hud_rd_prop(rvas[i]) == HUD_KEY_NOT_SET) {
            hud_key_code = codes[i];
            hud_key_ok = 1u;
            return 1;
        }
    }
    return 0;
}

static int hud_read_code(uint32_t code, int *pressed) {
    if (!pressed) return -1;
    *pressed = 0;
    if (!hud_key_fn || !hud_libobj) return -1;
    if (!hud_key_instance) {
        uint64_t inst = 0ull;
        memcpy(&inst, (const void *)(hud_libobj + LIBOBJ_INFRA_SINGLETON_RVA), sizeof(inst));
        if (!inst) return -1;
        hud_key_instance = (void *)(uintptr_t)inst;
    }
    uint32_t st = hud_key_fn(hud_key_instance, (int)code, NULL);
    *pressed = st == 1u ? 1 : 0;
    return 0;
}

int m35_hud_read_key(int *pressed) {
    if (!hud_key_ok) {
        if (pressed) *pressed = 0;
        return -1;
    }
    return hud_read_code(hud_key_code, pressed);
}

int m35_hud_read_code(uint32_t code, int *pressed) {
    return hud_read_code(code, pressed);
}

static void hud_render_to_sprite(void *sprite, uint8_t candidate, uint8_t valid_count,
                                 uint32_t ox, uint32_t oy) {
    struct m35_hud_rect rects[M35_HUD_SPRITE_CAP];
    uint32_t count = m35_hud_render(candidate, valid_count, (uint16_t)ox, (uint16_t)oy,
                                    rects, M35_HUD_SPRITE_CAP);
    hud_set_count(sprite, (uint16_t)count);
    for (uint32_t i = 0; i < count; ++i) {
        struct hud_v2 pos = {(float)rects[i].x, (float)rects[i].y};
        struct hud_color4 col = {rects[i].col.r, rects[i].col.g, rects[i].col.b, rects[i].col.a};
        hud_set_pos(sprite, (uint16_t)i, &pos);
        hud_set_size(sprite, (uint16_t)i, (float)rects[i].w, (float)rects[i].h);
        hud_set_color(sprite, (uint16_t)i, &col);
    }
}

#ifdef M35_DIAG
static void hud_render_diag_to_sprite(void *sprite, uint32_t canvas_w, uint32_t canvas_h) {
    const int32_t value = __atomic_load_n(&hud_diag_value, __ATOMIC_RELAXED);
    struct m35_hud_rect rects[M35_HUD_SPRITE_CAP];
    uint32_t count = m35_hud_render_diag(value, (uint16_t)canvas_w, (uint16_t)canvas_h,
                                         rects, M35_HUD_SPRITE_CAP);
    hud_set_count(sprite, (uint16_t)count);
    for (uint32_t i = 0; i < count; ++i) {
        struct hud_v2 pos = {(float)rects[i].x, (float)rects[i].y};
        struct hud_color4 col = {rects[i].col.r, rects[i].col.g, rects[i].col.b, rects[i].col.a};
        hud_set_pos(sprite, (uint16_t)i, &pos);
        hud_set_size(sprite, (uint16_t)i, (float)rects[i].w, (float)rects[i].h);
        hud_set_color(sprite, (uint16_t)i, &col);
    }
}
#endif

static void hook_draw_framebuffer(void *gfx_engine) {
    obj_draw_fb_fn orig = hud_orig_draw;
    uint64_t req = __atomic_load_n(&hud_req, __ATOMIC_ACQUIRE);
    const uint32_t teardown = (uint32_t)((req >> 63) & 1ull);
    uint32_t want_show = (uint32_t)((req >> 62) & 1ull);
    const uint8_t candidate = (uint8_t)((req >> 32) & 7ull);
    const uint8_t valid_count = (uint8_t)((req >> 35) & 0xfull);
    const uint32_t req_seq = (uint32_t)(req & 0xffffffffull);
#ifdef M35_DIAG
    const uint32_t want_diag = (uint32_t)((req >> HUD_REQ_DIAG_BIT) & 1ull);
#else
    const uint32_t want_diag = 0u;
#endif

    /* UI-side safety net: hide even if the observe thread is delayed. A new
     * show request (new seq) restarts the 3 s window on render. The diagnostic
     * banner is sticky until the menu, pause or teardown replaces it. */
    if (want_show && !want_diag && req_seq == hud_drawn_seq && hud_ui_hide_at_ns != 0ull) {
        const uint64_t now_ns = hud_clock_ns();
        if (now_ns && now_ns >= hud_ui_hide_at_ns) want_show = 0u;
    }

    if (!teardown && !want_show && !hud_visible_state && hud_swaps_rem == 0u) {
        if (orig) orig(gfx_engine);
        return;
    }

    void *aaa_root = NULL;
    uint32_t canvas_wh = 0u;
    if (hud_capable && gfx_engine) {
        void *ws = hud_wgtsys();
        if (ws) {
            uint32_t aaa_id = (uint32_t)LIBOBJ_AAA_LAYER_ID;
            void *layer = hud_get_layer(ws, &aaa_id);
            if (layer) {
                void *gfx_layer = (void *)load_u64((const uint8_t *)layer + 0x68u);
                if (gfx_layer) {
                    void *r = hud_root_of(gfx_layer);
                    if (r && load_u64(r) == hud_libobj + LIBOBJ_ROOT_VPTR_RVA) aaa_root = r;
                }
            }
        }
        uint16_t cw = hud_canvas_w(gfx_engine);
        uint16_t ch = hud_canvas_h(gfx_engine);
        canvas_wh = ((uint32_t)cw << 16) | (uint32_t)ch;
    }

    if (hud_attached && (!aaa_root || aaa_root != hud_root)) {
        hud_attached = 0u;
        hud_visible_state = 0u;
        hud_swaps_rem = 0u;
        hud_root = NULL;
    }

    if (teardown) {
        if (hud_visible_state && hud_attached) {
            hud_visible(hud_sprite_mem, 0u);
            hud_visible_state = 0u;
            hud_invalidate();
            hud_swaps_rem = 1u;
            if (orig) orig(gfx_engine);
            return;
        }
        if (hud_swaps_rem > 0u) {
            hud_invalidate();
            --hud_swaps_rem;
            if (orig) orig(gfx_engine);
            return;
        }
        if (hud_attached) {
            hud_detach(hud_sprite_mem);
            hud_attached = 0u;
            hud_root = NULL;
            hud_invalidate();
            hud_swaps_rem = 1u;
            if (orig) orig(gfx_engine);
            return;
        }
        if (hud_constructed) {
            hud_sprite_d1(hud_sprite_mem);
            hud_constructed = 0u;
        }
        uint64_t *got = (uint64_t *)(hud_appfw + APPFW_GOT_DRAW_FB_RVA);
        __atomic_store_n(got, (uint64_t)(uintptr_t)hud_draw_fb, __ATOMIC_RELEASE);
        __atomic_store_n(&hud_got_hooked, 0u, __ATOMIC_RELEASE);
        __atomic_store_n(&hud_teardown_done, 1u, __ATOMIC_RELEASE);
        if (orig) orig(gfx_engine);
        return;
    }

    if (want_show) {
        const int is_land = canvas_wh == ((640u << 16) | 480u);
        const int is_port = canvas_wh == ((480u << 16) | 640u);
        if (!aaa_root || (!is_land && !is_port)) {
            if (hud_visible_state && hud_attached) {
                hud_visible(hud_sprite_mem, 0u);
                hud_visible_state = 0u;
                hud_invalidate();
                hud_swaps_rem = 1u;
            }
            if (orig) orig(gfx_engine);
            return;
        }
        if (!hud_constructed) {
            memset(hud_sprite_mem, 0, sizeof(hud_sprite_mem));
            hud_sprite_c1(hud_sprite_mem);
            hud_visible(hud_sprite_mem, 0u);
            hud_init_parent(hud_sprite_mem, (uint16_t)M35_HUD_SPRITE_CAP, aaa_root);
            hud_visible(hud_sprite_mem, 0u);
            hud_constructed = 1u;
            hud_attached = 1u;
            hud_root = aaa_root;
        } else if (!hud_attached) {
            if (orig) orig(gfx_engine);
            return;
        }
        if (req_seq != hud_drawn_seq || !hud_visible_state || canvas_wh != hud_drawn_canvas) {
            uint32_t ox = is_port ? 110u : 190u;
            uint32_t oy = is_port ? 510u : 374u;
#ifdef M35_DIAG
            if (want_diag) hud_render_diag_to_sprite(hud_sprite_mem, canvas_wh >> 16,
                                                     canvas_wh & 0xffffu);
            else
#endif
            hud_render_to_sprite(hud_sprite_mem, candidate, valid_count, ox, oy);
            hud_visible(hud_sprite_mem, 1u);
            hud_invalidate();
            hud_visible_state = 1u;
            hud_drawn_seq = req_seq;
            hud_drawn_canvas = canvas_wh;
            hud_swaps_rem = 1u;
            {
                const uint64_t now_ns = hud_clock_ns();
                hud_ui_hide_at_ns = (now_ns && !want_diag) ? now_ns + 3000000000ull : 0ull;
            }
        } else if (hud_swaps_rem > 0u) {
            hud_invalidate();
            --hud_swaps_rem;
        }
        if (orig) orig(gfx_engine);
        return;
    }

    if (hud_visible_state && hud_attached) {
        hud_visible(hud_sprite_mem, 0u);
        hud_visible_state = 0u;
        hud_invalidate();
        hud_swaps_rem = 1u;
    } else if (hud_swaps_rem > 0u) {
        hud_invalidate();
        --hud_swaps_rem;
    }
    if (orig) orig(gfx_engine);
}
