#ifndef A1_SOUND_M35_AUDIO_H
#define A1_SOUND_M35_AUDIO_H

#include <stdint.h>

#include "m2_sound.h"
#include "m35_wav.h"

#define M35_AUDIO_KIND_COUNT 8u
#define M35_AUDIO_STOCK_BYTES 27520u /* sum of the eight stock shutter files */
#define M35_AUDIO_ERR_STOCK_READ (-10)
#define M35_AUDIO_ERR_STOCK_SIZE (-11)
#define M35_AUDIO_ERR_READER (-12)
#define M35_AUDIO_ERR_ROLLBACK (-13)

struct m35_stock_spec {
    uint32_t kind;
    uint32_t bytes;
    uint32_t continuous;
    uint32_t loop;
    uint32_t first_length;
    const char *filename;
};

extern const struct m35_stock_spec m35_stock_specs[M35_AUDIO_KIND_COUNT];

/* Read one stock shutter file (index matches m35_stock_specs) into buf. */
typedef int (*m35_stock_reader_fn)(void *context, uint32_t index, uint8_t *buf,
                                   uint32_t cap, uint32_t *length);

struct m35_audio {
    struct m2_sound_state custom;  /* active custom buffer or exit stock buffer */
    struct m2_sound_state stock;   /* one CP buffer with stock shutter files */
    struct m2_sound_state silence; /* 64 zero bytes for the mechanical SHA tail */
    uint8_t active; /* 0 = stock, 1..4 = custom slot, 0xff = none */
    uint8_t has_active;
};

void m35_audio_init(struct m35_audio *audio);

/* Apply/refresh one candidate transactionally. If registration of the new
 * candidate fails, the previous candidate is re-registered and retained. */
int m35_audio_apply(struct m35_audio *audio, const struct m2_sound_ops *ops,
                    uint8_t candidate, const struct m35_slots *slots,
                    m35_stock_reader_fn reader, void *reader_ctx, uint32_t *detail);

/* Disable all shutter kinds and release every M35-owned CP buffer. */
void m35_audio_pause(struct m35_audio *audio, const struct m2_sound_ops *ops);

/* Window end: disable all, release M35 buffers, then restore stock kind 3 in
 * a fresh retained CP buffer and leave burst kinds disabled. */
int m35_audio_shutdown(struct m35_audio *audio, const struct m2_sound_ops *ops,
                       m35_stock_reader_fn reader, void *reader_ctx, uint32_t *detail);

const char *m35_audio_stage_name(int rc);

#endif
