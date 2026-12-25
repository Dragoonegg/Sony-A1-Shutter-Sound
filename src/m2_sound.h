#ifndef A1_SOUND_M2_SOUND_H
#define A1_SOUND_M2_SOUND_H

#include <stdint.h>

#include "a1_sound_api.h"

enum m2_sound_result {
    M2_SND_OK = 0,
    M2_SND_ERR_ARG = -1,
    M2_SND_ERR_ALLOC_AP = -2,
    M2_SND_ERR_ALLOC_CP = -3,
    M2_SND_ERR_CP_SIZE = -4,
    M2_SND_ERR_MAP = -5,
    M2_SND_ERR_XFER = -6,
    M2_SND_ERR_REG = -7,
};

/* Copy payload into the mapped AP buffer at the physical address from alloc. */
typedef int (*m2_copy_to_ap_fn)(void *context, uint64_t address, const uint8_t *payload,
                                uint32_t length);

struct m2_sound_ops {
    a1_snd_alloc_fn alloc;
    a1_snd_release_fn release;
    a1_snd_transfer_fn transfer;
    a1_snd_register_fn register_kind;
    a1_snd_play_fn play;
    m2_copy_to_ap_fn copy_to_ap;
    void *copy_context;
};

struct m2_sound_state {
    a1_alloc_t cp;
    uint32_t cp_valid;
    uint32_t kind;
    uint32_t registered;
    uint32_t enabled;
};

struct m2_sound_shape {
    uint32_t kind;
    uint32_t length;
    uint32_t priority;
    uint32_t format;
    uint32_t continuous;
    uint32_t loop;
    uint32_t first_length;
};

int m2_alloc_ok(const a1_alloc_t *alloc, uint32_t need);

/* Allocate/reuse the CP buffer and transfer one payload into it without
 * registering a kind yet (allows several kinds to point at the same buffer). */
int m2_sound_stage(struct m2_sound_state *state, const struct m2_sound_ops *ops,
                   const uint8_t *payload, uint32_t length, uint32_t *detail);

/* Register a kind against the staged CP buffer with explicit beeplist geometry. */
int m2_sound_register_shape(struct m2_sound_state *state, const struct m2_sound_ops *ops,
                            const struct m2_sound_shape *shape, uint32_t enable,
                            uint32_t *detail);

int m2_sound_upload(struct m2_sound_state *state, const struct m2_sound_ops *ops,
                    const uint8_t *payload, uint32_t length, uint32_t kind,
                    uint32_t enable, uint32_t *detail);

uint32_t m2_sound_play(const struct m2_sound_ops *ops, uint32_t kind, uint32_t count,
                       uint32_t enable);

uint32_t m2_sound_disable(struct m2_sound_ops *ops, struct m2_sound_state *state,
                          uint32_t kind);

uint32_t m2_sound_release_cp(struct m2_sound_state *state, const struct m2_sound_ops *ops);

void m2_sound_forget_cp(struct m2_sound_state *state);

#endif
