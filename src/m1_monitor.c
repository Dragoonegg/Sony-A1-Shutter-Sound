#include "m1_monitor.h"
#include "v169_props.h"

int m1_drive(const char *marker, size_t size, const char *line, size_t length) {
    static const char prefix[] = "CARDLOAD_DRIVE ";
    const size_t n = sizeof(prefix) - 1;
    if (!marker || size != 2 || marker[0] < 'A' || marker[0] > 'Z' || marker[1] != '\n')
        return 0;
    if (!line || length != n + 3 || memcmp(line, prefix, n) ||
        line[n] != marker[0] || line[n + 1] != ':' || line[n + 2] != '\n')
        return 0;
    return marker[0];
}

int m1_receipt(const char *text, size_t size) {
    static const char ok[] = "CARDLOAD_RESULT OK_LOADED\n";
    size_t p = sizeof(ok) - 1;
    if (!text || size < p + 4 + 1 + 65 || memcmp(text, ok, p)) return 0;
    unsigned bytes = 0;
    while (p < size && text[p] >= '0' && text[p] <= '9') {
        bytes = bytes * 10u + (unsigned)(text[p++] - '0');
        if (bytes > 1024u * 1024u) return 0;
    }
    if (bytes < 4096u || size - p != 66 || text[p++] != '\n') return 0;
    for (unsigned i = 0; i < 64; ++i) {
        const char c = text[p++];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return 0;
    }
    return text[p] == '\n';
}

/* Power decisions adapted from Dragoonegg/Sony-A1-Plugin V1.69 (GPL-3.0).
 * Keep upstream predicates, but consume one read-only sample per tick.
 * No capture, HUD, CP or audio actions are part of this observer. */
static int initial_ready(struct m1_state *s, const struct m1_props *p) {
    u32 sm = p->mode, ee = p->ee, u0 = p->usb0, u1 = p->usb1, po = p->off;
    // monitor_thread_fn, L3503-3513 (20 ms polling).
    if (po == 0u && (sm == 2u || sm == 3u) && ee == 1u && u0 == 0u && u1 == 0u) {
        if (++s->ready_ticks >= 15u) {
            s->ready = 1u;
            return M1_READY;
        }
    } else {
        s->ready_ticks = 0u;
    }
    return M1_NONE;
}

static void standby_power(const struct m1_props *p, int *out_usb_active, u32 *out_power_exit) {
    // check_standby_guards, L2428-2433. Only the two read-only outputs.
    u32 usb0 = p->usb0, usb1 = p->usb1;
    if (out_usb_active) *out_usb_active = (usb0 != 0u || usb1 != 0u) ? 1 : 0;
    u32 p_off = p->off, p_sus = p->suspending;
    if (out_power_exit) *out_power_exit = (p_off != 0u) ? TERM_POWER_OFF : ((p_sus != 0u) ? TERM_SUSPEND : 0u);
}

int m1_tick(struct m1_state *s, const struct m1_props *p, u32 *reason) {
    *reason = 0;
    // A getter returning NULL yields UINT32_MAX, not a power transition.
    if (p->off == UINT32_MAX || p->usb0 == UINT32_MAX || p->usb1 == UINT32_MAX ||
        p->mode == UINT32_MAX || p->ee == UINT32_MAX) return M1_INVALID;
    if (!s->ready) return initial_ready(s, p);
    if (p->suspending == UINT32_MAX || p->save == UINT32_MAX || p->jack == UINT32_MAX)
        return M1_INVALID;

    int usb_now = 0;
    u32 pexit = 0;
    standby_power(p, &usb_now, &pexit);
    if (s->paused_reason) {
        // ST_SUSPENDED, L2773-2783 and L2855-2858. Use production count even in tests.
        u32 psave = p->save, smode = p->mode, eesta = p->ee;
        if (pexit == 0u && psave == 0u && (smode == 2u || smode == 3u) && eesta == 1u && !usb_now) {
            if (++s->wake_ticks >= AP_WAKE_SETTLE_TICKS) {
                s->wake_ticks = 0u;
                *reason = s->paused_reason;
                s->paused_reason = 0u;
                ++s->pairs;
                return M1_RESUME;
            }
        } else {
            s->wake_ticks = 0u;
        }
        return M1_NONE;
    }

    // Card mode only: L2865-2873 and L2889-2902. Power takes priority over USB.
    u32 usb_jack = p->jack, sm_cur = p->mode;
    if (!usb_now && usb_jack != 0u && (sm_cur == 2u || sm_cur == 3u) &&
        p->ee == 1u) {
        s->usb_seen_unplugged = 1u;
    }
    if (pexit != 0u) {
        s->paused_reason = pexit;
    } else if (usb_now && s->usb_seen_unplugged) {
        s->paused_reason = TERM_USB_REPLUG;
    } else {
        return M1_NONE;
    }
    s->wake_ticks = 0u;
    *reason = s->paused_reason;
    return M1_PAUSE;
}
