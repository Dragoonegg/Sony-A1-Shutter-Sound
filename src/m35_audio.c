#include "m35_audio.h"

#include <string.h>

enum {
    M35_SHAPE_WHOLE = 0u,
    M35_SHAPE_SILENCE = 1u,
};

struct m35_shape_def {
    uint32_t kind;
    uint32_t mode;
};

/* Burst kinds 7/8/9/11/12 are registered as whole non-continuous WAVs:
 * the camera re-triggers them on every frame (restarting from the start)
 * and the last trigger keeps playing to the end after the burst stops,
 * matching the normal burst behavior.  Continuous looping (continuous=1)
 * stops at the loop-window boundary, leaving only a short ~50 ms click
 * after a 30 fps burst (kind 9). */
static const struct m35_shape_def m35_custom_shapes[M35_AUDIO_KIND_COUNT] = {
    { A1_SND_KIND_KA, M35_SHAPE_WHOLE },
    { A1_SND_KIND_SHA, M35_SHAPE_SILENCE },
    { A1_SND_KIND_KASHA, M35_SHAPE_WHOLE },
    { A1_SND_KIND_KASHA_CONTINUOUS, M35_SHAPE_WHOLE },
    { A1_SND_KIND_SPOT_KASHA, M35_SHAPE_WHOLE },
    { A1_SND_KIND_KASHA_CONTINUOUS_2, M35_SHAPE_WHOLE },
    { A1_SND_KIND_KASHA_CONTINUOUS_3, M35_SHAPE_WHOLE },
    { A1_SND_KIND_KASHA_CONTINUOUS_4, M35_SHAPE_WHOLE },
};

const struct m35_stock_spec m35_stock_specs[M35_AUDIO_KIND_COUNT] = {
    { A1_SND_KIND_KA, 256u, 0u, 0u, 0u,
      "Dslr_Emnt_High_Shutter_Ka.bin" },
    { A1_SND_KIND_SHA, 2944u, 0u, 0u, 0u,
      "Dslr_Emnt_High_Shutter_Sha.bin" },
    { A1_SND_KIND_KASHA, 2944u, 0u, 0u, 0u,
      "Dslr_Emnt_High_10FPS_Kasha.bin" },
    { A1_SND_KIND_KASHA_CONTINUOUS, 2880u, 0u, 0u, 0u,
      "Dslr_Emnt_High_Shutter_Burst.bin" },
    { A1_SND_KIND_SPOT_KASHA, 5568u, 1u, 0x4e0u, 0x720u,
      "20fps_KaSha.bin" },
    { A1_SND_KIND_KASHA_CONTINUOUS_2, 5568u, 1u, 0x4e0u, 0x720u,
      "Dslr_Emnt_High_Shutter_CONTINUOUS.bin" },
    { A1_SND_KIND_KASHA_CONTINUOUS_3, 3968u, 1u, 0x380u, 0x500u,
      "Dslr_Emnt_High_Shutter_CONTINUOUS_60fps.bin" },
    { A1_SND_KIND_KASHA_CONTINUOUS_4, 3392u, 1u, 0x300u, 0x440u,
      "Dslr_Emnt_High_Shutter_CONTINUOUS_120fps.bin" },
};

static const uint8_t m35_silence_payload[64] = {0};
static uint8_t m35_stock_payload[M35_AUDIO_STOCK_BYTES];

static uint32_t disable_all(const struct m2_sound_ops *ops) {
    uint32_t first_error = 0u;
    for (uint32_t i = 0; i < M35_AUDIO_KIND_COUNT; ++i) {
        uint32_t status = m2_sound_disable((struct m2_sound_ops *)ops, NULL, m35_stock_specs[i].kind);
        if (status != 0u && first_error == 0u) first_error = status;
    }
    return first_error;
}

static int register_raw(const struct m2_sound_ops *ops, uint32_t kind, uint64_t address,
                        uint32_t length, uint32_t continuous, uint32_t loop,
                        uint32_t first_length, uint32_t *detail) {
    if (detail) *detail = 0xffffffffu;
    if (!ops || !ops->register_kind || !kind || !address || !length) return M2_SND_ERR_ARG;
    a1_reg_t reg;
    memset(&reg, 0, sizeof(reg));
    reg.enable = 1u;
    reg.kind = kind;
    reg.address = address;
    reg.length = length;
    reg.priority = A1_SND_KASHA_PRIORITY;
    reg.format = A1_SND_FORMAT_F0;
    reg.continuous = continuous;
    reg.loop = loop;
    reg.first_length = first_length;
    uint32_t status = 0xffffffffu;
    ops->register_kind(&reg, &status);
    if (status != 0u) {
        /* A1 stock boot path retries a registered kind with enable=0 first. */
        a1_reg_t disable = reg;
        disable.enable = 0u;
        uint32_t unregister_status = 0xffffffffu;
        ops->register_kind(&disable, &unregister_status);
        if (unregister_status == 0u) {
            status = 0xffffffffu;
            ops->register_kind(&reg, &status);
        }
    }
    if (status != 0u) {
        if (detail) *detail = status;
        return M2_SND_ERR_REG;
    }
    if (detail) *detail = 0u;
    return M2_SND_OK;
}

static int register_at(const struct m2_sound_state *state, const struct m2_sound_ops *ops,
                       uint64_t address_offset, uint32_t kind, uint32_t length,
                       uint32_t continuous, uint32_t loop, uint32_t first_length,
                       uint32_t *detail) {
    if (!state || !state->cp_valid) return M2_SND_ERR_ARG;
    if (address_offset > state->cp.size ||
        length > state->cp.size - address_offset) return M2_SND_ERR_CP_SIZE;
    return register_raw(ops, kind, state->cp.address + address_offset, length, continuous,
                        loop, first_length, detail);
}

static int register_custom_all(const struct m2_sound_state *custom,
                               const struct m2_sound_state *silence,
                               const struct m2_sound_ops *ops, uint32_t payload_bytes,
                               uint32_t *detail) {
    if (!custom || !custom->cp_valid || !silence || !silence->cp_valid)
        return M2_SND_ERR_ARG;
    if (payload_bytes > custom->cp.size) return M2_SND_ERR_CP_SIZE;
    if (sizeof(m35_silence_payload) > silence->cp.size) return M2_SND_ERR_CP_SIZE;
    for (uint32_t i = 0; i < M35_AUDIO_KIND_COUNT; ++i) {
        const struct m35_shape_def *def = &m35_custom_shapes[i];
        int rc;
        if (def->mode == M35_SHAPE_SILENCE) {
            rc = register_at(silence, ops, 0u, def->kind, (uint32_t)sizeof(m35_silence_payload),
                             0u, 0u, 0u, detail);
        } else {
            rc = register_at(custom, ops, 0u, def->kind, payload_bytes, 0u, 0u, 0u, detail);
        }
        if (rc != M2_SND_OK) return rc;
    }
    return M2_SND_OK;
}

static int register_stock_all(const struct m2_sound_state *state,
                              const struct m2_sound_ops *ops, uint32_t *detail) {
    if (!state || !state->cp_valid) return M2_SND_ERR_ARG;
    uint64_t offset = 0u;
    for (uint32_t i = 0; i < M35_AUDIO_KIND_COUNT; ++i) {
        const struct m35_stock_spec *spec = &m35_stock_specs[i];
        int rc = register_at(state, ops, offset, spec->kind, spec->bytes, spec->continuous,
                             spec->loop, spec->first_length, detail);
        if (rc != M2_SND_OK) return rc;
        offset += spec->bytes;
    }
    return M2_SND_OK;
}

static int register_active(const struct m35_audio *audio, const struct m2_sound_ops *ops,
                           const struct m35_slots *slots, uint32_t *detail) {
    if (!audio->has_active) return M2_SND_ERR_ARG;
    if (audio->active == 0u) {
        return register_stock_all(&audio->stock, ops, detail);
    }
    if (!slots || audio->active > 4u ||
        !(slots->valid_mask & (1u << (unsigned)(audio->active - 1u))))
        return M2_SND_ERR_ARG;
    return register_custom_all(&audio->custom, &audio->silence, ops,
                               slots->slot[audio->active - 1u].payload_bytes, detail);
}

static int rollback_active(const struct m35_audio *audio, const struct m2_sound_ops *ops,
                           const struct m35_slots *slots, uint32_t *detail) {
    if (!audio->has_active) {
        (void)disable_all(ops);
        return M2_SND_OK;
    }
    return register_active(audio, ops, slots, detail);
}

static void release_all_buffers(struct m35_audio *audio, const struct m2_sound_ops *ops) {
    if (audio->custom.cp_valid) (void)m2_sound_release_cp(&audio->custom, ops);
    if (audio->stock.cp_valid) (void)m2_sound_release_cp(&audio->stock, ops);
    if (audio->silence.cp_valid) (void)m2_sound_release_cp(&audio->silence, ops);
}

void m35_audio_init(struct m35_audio *audio) {
    if (!audio) return;
    memset(audio, 0, sizeof(*audio));
    audio->active = 0xffu;
}

int m35_audio_apply(struct m35_audio *audio, const struct m2_sound_ops *ops,
                    uint8_t candidate, const struct m35_slots *slots,
                    m35_stock_reader_fn reader, void *reader_ctx, uint32_t *detail) {
    if (detail) *detail = 0xffffffffu;
    if (!audio || !ops || !slots || candidate > 4u) return M2_SND_ERR_ARG;
    if (candidate > 0u &&
        !(slots->valid_mask & (1u << (unsigned)(candidate - 1u)))) return M2_SND_ERR_ARG;

    if (audio->has_active && audio->active == candidate) {
        return register_active(audio, ops, slots, detail);
    }

    if (candidate == 0u) {
        if (!reader) return M35_AUDIO_ERR_READER;
        uint32_t offset = 0u;
        for (uint32_t i = 0; i < M35_AUDIO_KIND_COUNT; ++i) {
            const struct m35_stock_spec *spec = &m35_stock_specs[i];
            if (offset > sizeof(m35_stock_payload) ||
                spec->bytes > sizeof(m35_stock_payload) - offset) {
                if (detail) *detail = i;
                return M35_AUDIO_ERR_STOCK_SIZE;
            }
            uint32_t length = 0u;
            if (reader(reader_ctx, i, m35_stock_payload + offset, spec->bytes, &length) != 0) {
                if (detail) *detail = i;
                return M35_AUDIO_ERR_STOCK_READ;
            }
            if (length != spec->bytes) {
                if (detail) *detail = i;
                return M35_AUDIO_ERR_STOCK_SIZE;
            }
            offset += spec->bytes;
        }
        if (offset != M35_AUDIO_STOCK_BYTES) return M35_AUDIO_ERR_STOCK_SIZE;
        struct m2_sound_state new_stock;
        memset(&new_stock, 0, sizeof(new_stock));
        uint32_t d = 0xffffffffu;
        int rc = m2_sound_stage(&new_stock, ops, m35_stock_payload, M35_AUDIO_STOCK_BYTES, &d);
        if (rc != M2_SND_OK) {
            if (new_stock.cp_valid) (void)m2_sound_release_cp(&new_stock, ops);
            if (detail) *detail = d;
            return rc;
        }
        rc = register_stock_all(&new_stock, ops, &d);
        if (rc != M2_SND_OK) {
            uint32_t rb_detail = 0xffffffffu;
            int rb = rollback_active(audio, ops, slots, &rb_detail);
            if (new_stock.cp_valid) (void)m2_sound_release_cp(&new_stock, ops);
            if (audio->has_active && rb != M2_SND_OK) {
                if (detail) *detail = rb_detail;
                return M35_AUDIO_ERR_ROLLBACK;
            }
            if (detail) *detail = d;
            return rc;
        }
        release_all_buffers(audio, ops);
        audio->stock = new_stock;
        memset(&audio->custom, 0, sizeof(audio->custom));
        memset(&audio->silence, 0, sizeof(audio->silence));
        audio->active = 0u;
        audio->has_active = 1u;
        return M2_SND_OK;
    }

    const struct m35_slot *slot = &slots->slot[candidate - 1u];
    if (!slot->payload_bytes || slot->payload_bytes > sizeof(slot->payload)) {
        return M2_SND_ERR_ARG;
    }
    struct m2_sound_state new_custom;
    memset(&new_custom, 0, sizeof(new_custom));
    struct m2_sound_state new_silence;
    memset(&new_silence, 0, sizeof(new_silence));
    uint32_t d = 0xffffffffu;
    int rc = m2_sound_stage(&new_custom, ops, slot->payload, slot->payload_bytes, &d);
    if (rc != M2_SND_OK) {
        if (new_custom.cp_valid) (void)m2_sound_release_cp(&new_custom, ops);
        if (detail) *detail = d;
        return rc;
    }
    rc = m2_sound_stage(&new_silence, ops, m35_silence_payload,
                        (uint32_t)sizeof(m35_silence_payload), &d);
    if (rc != M2_SND_OK) {
        if (new_silence.cp_valid) (void)m2_sound_release_cp(&new_silence, ops);
        (void)m2_sound_release_cp(&new_custom, ops);
        if (detail) *detail = d;
        return rc;
    }
    rc = register_custom_all(&new_custom, &new_silence, ops, slot->payload_bytes, &d);
    if (rc != M2_SND_OK) {
        uint32_t rb_detail = 0xffffffffu;
        int rb = rollback_active(audio, ops, slots, &rb_detail);
        (void)m2_sound_release_cp(&new_silence, ops);
        (void)m2_sound_release_cp(&new_custom, ops);
        if (audio->has_active && rb != M2_SND_OK) {
            if (detail) *detail = rb_detail;
            return M35_AUDIO_ERR_ROLLBACK;
        }
        if (detail) *detail = d;
        return rc;
    }
    release_all_buffers(audio, ops);
    audio->custom = new_custom;
    audio->silence = new_silence;
    memset(&audio->stock, 0, sizeof(audio->stock));
    audio->active = candidate;
    audio->has_active = 1u;
    return M2_SND_OK;
}

void m35_audio_pause(struct m35_audio *audio, const struct m2_sound_ops *ops) {
    if (!audio) return;
    (void)disable_all(ops);
    release_all_buffers(audio, ops);
    memset(audio, 0, sizeof(*audio));
    audio->active = 0xffu;
}

int m35_audio_shutdown(struct m35_audio *audio, const struct m2_sound_ops *ops,
                       m35_stock_reader_fn reader, void *reader_ctx, uint32_t *detail) {
    if (detail) *detail = 0xffffffffu;
    if (!audio || !ops || !reader) return M35_AUDIO_ERR_READER;
    (void)disable_all(ops);
    release_all_buffers(audio, ops);
    memset(audio, 0, sizeof(*audio));
    audio->active = 0xffu;

    /* Restore stock KA/SHA/KASHA together so mechanical and single e-shutter
     * sounds survive shutdown; burst kinds stay disabled. */
    uint8_t file_buf[6144];
    uint32_t total = 0u;
    for (uint32_t i = 0; i < 3u; ++i) {
        const struct m35_stock_spec *spec = &m35_stock_specs[i];
        if (spec->bytes > sizeof(file_buf) - total) return M35_AUDIO_ERR_STOCK_SIZE;
        uint32_t length = 0u;
        if (reader(reader_ctx, i, file_buf + total, spec->bytes, &length) != 0)
            return M35_AUDIO_ERR_STOCK_READ;
        if (length != spec->bytes) return M35_AUDIO_ERR_STOCK_SIZE;
        total += spec->bytes;
    }
    struct m2_sound_state restore;
    memset(&restore, 0, sizeof(restore));
    uint32_t d = 0xffffffffu;
    int rc = m2_sound_stage(&restore, ops, file_buf, total, &d);
    if (rc != M2_SND_OK) {
        if (restore.cp_valid) (void)m2_sound_release_cp(&restore, ops);
        if (detail) *detail = d;
        return rc;
    }
    uint64_t offset = 0u;
    for (uint32_t i = 0; i < 3u; ++i) {
        const struct m35_stock_spec *spec = &m35_stock_specs[i];
        rc = register_at(&restore, ops, offset, spec->kind, spec->bytes, 0u, 0u, 0u, &d);
        if (rc != M2_SND_OK) {
            (void)m2_sound_release_cp(&restore, ops);
            if (detail) *detail = d;
            return rc;
        }
        offset += spec->bytes;
    }
    audio->custom = restore;
    audio->active = 0u;
    audio->has_active = 1u;
    for (uint32_t i = 3u; i < M35_AUDIO_KIND_COUNT; ++i) {
        (void)m2_sound_disable((struct m2_sound_ops *)ops, NULL, m35_stock_specs[i].kind);
    }
    return M2_SND_OK;
}

const char *m35_audio_stage_name(int rc) {
    switch (rc) {
    case M2_SND_OK: return "OK";
    case M2_SND_ERR_ARG: return "ARG";
    case M2_SND_ERR_ALLOC_AP: return "ALLOC_AP";
    case M2_SND_ERR_ALLOC_CP: return "ALLOC_CP";
    case M2_SND_ERR_CP_SIZE: return "CP_SIZE";
    case M2_SND_ERR_MAP: return "MAP";
    case M2_SND_ERR_XFER: return "XFER";
    case M2_SND_ERR_REG: return "REG";
    case M35_AUDIO_ERR_STOCK_READ: return "STOCK_READ";
    case M35_AUDIO_ERR_STOCK_SIZE: return "STOCK_SIZE";
    case M35_AUDIO_ERR_READER: return "STOCK_API";
    case M35_AUDIO_ERR_ROLLBACK: return "ROLLBACK";
    default: return "SND";
    }
}
