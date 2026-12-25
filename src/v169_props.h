/* SPDX-License-Identifier: GPL-3.0-only
 * Read-only excerpts from Dragoonegg/Sony-A1-Plugin 9727a9f3f0,
 * src/precap/ap_precap_live.c. See UPSTREAM.md for provenance. */
#ifndef A1_V169_PROPS_H
#define A1_V169_PROPS_H

#include <stdint.h>
#include <string.h>
typedef uint8_t u8;
typedef uint32_t u32;
typedef uint64_t u64;

enum {
    AP_POLL_MS         = 10u,
    AP_WAKE_SETTLE_TICKS = 50u,       /* 500 ms live-view settle after Suspend-to-RAM wake before CP check/reinstall */
    APPFW_ANCHOR_RVA          = 0x14fdbe4u,
    APPFW_FREE_PAYLOAD_RVA    = 0x28e57b0u,
    APPFW_SET_CAP_START_RVA   = 0x2ea6600u,
    APPFW_SET_CAP_END_RVA     = 0x2ea6640u,
    APPFW_BB_OUT_RVA          = 0x2ea0f80u,
    PROP_SCREEN_TYPE_RVA      = 0x2435abcu,
    PROP_MOVIE_REC_STAT_RVA   = 0x2435da8u,
    PROP_STILL_SHOOT_STAT_RVA = 0x2437c48u,
    PROP_BULB_STATE_RVA       = 0x24386bcu,
    PROP_PLAYBACK_STAT_RVA    = 0x2438874u,
    PROP_SYSTEM_MODE_RVA      = 0x2438c0cu,
    PROP_SYSTEM_MODE_OPT_RVA  = 0x2438c5cu,
    PROP_SUSPENDING_RVA       = 0x2439b30u,
    PROP_AUTO_REV_STAT_RVA    = 0x2439c70u,
    PROP_WAIT_AUTO_REV_RVA    = 0x2439d38u,
    PROP_FOCUS_MAG_RVA        = 0x243a260u,
    PROP_PLAYBACK_TRANS_RVA   = 0x243bdb8u,
    PROP_EE_STATUS_RVA        = 0x243bf48u,
    PROP_USB_JACK_RVA         = 0x243c560u,
    PROP_HDMI_CONNECT_RVA     = 0x243d2a8u,
    PROP_PANEL_TILT_RVA       = 0x243d410u,
    PROP_POWER_OFF_RVA        = 0x243e4f0u,
    PROP_SILENT_MODE_RVA      = 0x2441948u,
    PROP_AUDIO_SIG_RVA        = 0x24463a4u,
    PROP_MOVIE_REC_STATE_RVA  = 0x2451424u,
    PROP_POWER_SAVE_RVA       = 0x2455b60u,
    PROP_DISPLAY_OUTPUT_RVA   = 0x24568d0u,
    PROP_TOP_SCREEN_ID_RVA    = 0x245cfc0u,
    PROP_USB_ACTIVE_FN_RVA    = 0x246d270u,
    PROP_SCREEN_ENLARGE_RVA   = 0x246d744u,
    PROP_EVF_SWITCH_RVA       = 0x2470df4u,
    HUD_ACT_SUSPEND_PAUSE      = 11u,
    HUD_ACT_SUSPEND_RESUME     = 12u,
    TERM_POWER_OFF     = 1u,
    TERM_SUSPEND       = 2u,
    TERM_USB_REPLUG    = 3u,
};

/* Only the firmware-facing compilation unit needs the raw getters. Test
 * builds substitute property values, never function addresses. */
#if defined(M1_AP_READER) && !defined(M1_HOST_SIM)
static struct { u64 appfw_base; } g_env;
typedef const void *(*prop_ptr_fn)(void);
static inline u32 load_u32(const void *p) { u32 v; memcpy(&v, p, 4); return v; }
static inline u32 rd_prop_u32(u64 rva) {
    prop_ptr_fn fn = (prop_ptr_fn)(g_env.appfw_base + rva);
    const void *p = fn();
    return p ? load_u32(p) : 0xffffffffu;
}
static inline u32 rd_prop_u32_idx(u64 rva, u32 idx) {
    prop_ptr_fn fn = (prop_ptr_fn)(g_env.appfw_base + rva);
    const u8 *p = (const u8 *)fn();
    return p ? load_u32(p + (u64)idx * 4u) : 0xffffffffu;
}
#endif
#endif
