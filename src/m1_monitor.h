#ifndef A1_SOUND_M1_MONITOR_H
#define A1_SOUND_M1_MONITOR_H

#include <stddef.h>
#include <stdint.h>

#define M1_PREFIX "A1SND/2 "
#define M1_WINDOW_MS 120000
#define M1_MAX_PAIRS 12
#define M1_START_POLL_MS 20

/* The loader writes the drive before dlopen, then the receipt AFTER it returns. */
int m1_drive(const char *marker, size_t size, const char *line, size_t length);
int m1_receipt(const char *text, size_t size);

struct m1_props {
    uint32_t off, suspending, save, mode, ee, usb0, usb1, jack;
};

struct m1_state {
    uint32_t ready_ticks, wake_ticks;
    uint32_t ready, usb_seen_unplugged, paused_reason;
    uint32_t pairs;
};

enum m1_event { M1_INVALID = -1, M1_NONE = 0, M1_READY = 1,
                M1_PAUSE, M1_RESUME };

/* On pause and resume, reason is the original V1.69 TERM_* value. */
int m1_tick(struct m1_state *state, const struct m1_props *sample, uint32_t *reason);

#endif
