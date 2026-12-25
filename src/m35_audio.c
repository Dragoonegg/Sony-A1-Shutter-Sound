#include "m35_audio.h"

#include <string.h>

struct m35_shape_def {
    uint32_t kind;
    uint32_t fixed_length;
    uint32_t continuous;
    uint32_t loop;
    uint32_t first_length;
};

static const struct m35_shape_def m35_custom_shapes[M35_AUDIO_KIND_COUNT] = {
    { A1_SND_KIND_KASHA, 0u, 0u, 0u, 0u },
    { A1_SND_KIND_KASHA_CONTINUOUS, 0u, 0u, 0u, 0u },
    { A1_SND_KIND_SPOT_KASHA, A1_SND_LOOP_20FPS, 1u, A1_SND_LOOP_20FPS, 0u },
    { A1_SND_KIND_KASHA_CONTINUOUS_2, A1_SND_LOOP_20FPS, 1u, A1_SND_LOOP_20FPS, 0u },
    { A1_SND_KIND_KASHA_CONTINUOUS_3, A1_SND_LOOP_60FPS, 1u, A1_SND_LOOP_60FPS, 0u },
    { A1_SND_KIND_KASHA_CONTINUOUS_4, A1_SND_LOOP_120FPS, 1u, A1_SND_LOOP_120FPS, 0u },
};

const struct m35_stock_spec m35_stock_specs[M35_AUDIO_KIND_COUNT] = {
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

static uint8_t m35_stock_payload[M35_AUDIO_STOCK_BYTES];

static uint32_t disable_all(const struct m2_sound_ops *ops) {
    uint32_t first_error = 0u;
    for (uint32_t i = 0; i < M35_AUDIO_KIND_COUNT; ++i) {
        uint32_t status = m2_sound_disable((struct m2_sound_ops *)ops, NULL, m35_stock_specs[i].kind);
        if (status != 0u && first_error == 0u) first_error = status;
    }
    return first_error;
}

static int register_custom_all(struct m2_sound_state *state,
                               const struct m2_sound_ops *ops, uint32_t payload_bytes,
                               uint32_t *detail) {
    for (uint32_t i = 0; i < M35_AUDIO_KIND_COUNT; ++i) {
        const struct m35_shape_def *def = &m35_custom_shapes[i];
        struct m2_sound_shape shape;
        memset(&shape, 0, sizeof(shape));
        shape.kind = def->kind;
        shape.length = def->fixed_length ? def->fixed_length : payload_bytes;
        shape.priority = A1_SND_KASHA_PRIORITY;
        shape.format = A1_SND_FORMAT_F0;
        shape.continuous = def->continuous;
        shape.loop = def->loop;
        shape.first_length = def->first_length;
        int rc = m2_sound_register_shape(state, ops, &shape, 1u, detail);
        if (rc != M2_SND_OK) return rc;
    }
    return M2_SND_OK;
}

static int register_shape_at(struct m2_sound_state *state,
                             const struct m2_sound_ops *ops,
                             const struct m2_sound_shape *shape, uint64_t address_offset,
                             uint32_t enable, uint32_t *detail) {
    if (detail) *detail = 0xffffffffu;
    if (!state || !ops || !shape || !ops->register_kind || !state->cp_valid ||
        !shape->kind || !shape->length) return M2_SND_ERR_ARG;
    if (address_offset > state->cp.size ||
        shape->length > state->cp.size - address_offset) return M2_SND_ERR_CP_SIZE;

    a1_reg_t reg;
    memset(&reg, 0, sizeof(reg));
    reg.enable = enable ? 1u : 0u;
    reg.kind = shape->kind;
    reg.address = state->cp.address + address_offset;
    reg.length = shape->length;
    reg.priority = shape->priority;
    reg.format = shape->format;
    reg.continuous = shape->continuous;
    reg.loop = shape->loop;
    reg.first_length = shape->first_length;
    uint32_t status = 0xffffffffu;
    ops->register_kind(&reg, &status);
    if (status != 0u && enable != 0u) {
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
    state->kind = shape->kind;
    state->registered = enable ? 1u : 0u;
    state->enabled = enable ? 1u : 0u;
    if (detail) *detail = 0u;
    return M2_SND_OK;
}

static int register_stock_all(struct m2_sound_state *state,
                              const struct m2_sound_ops *ops, uint32_t *detail) {
    if (!state || !state->cp_valid) return M2_SND_ERR_ARG;
    uint64_t offset = 0u;
    for (uint32_t i = 0; i < M35_AUDIO_KIND_COUNT; ++i) {
        const struct m35_stock_spec *spec = &m35_stock_specs[i];
        struct m2_sound_shape shape;
        memset(&shape, 0, sizeof(shape));
        shape.kind = spec->kind;
        shape.length = spec->bytes;
        shape.priority = A1_SND_KASHA_PRIORITY;
        shape.format = A1_SND_FORMAT_F0;
        shape.continuous = spec->continuous;
        shape.loop = spec->loop;
        shape.first_length = spec->first_length;
        int rc = register_shape_at(state, ops, &shape, offset, 1u, detail);
        if (rc != M2_SND_OK) return rc;
        offset += spec->bytes;
    }
    return M2_SND_OK;
}

static int register_active(const struct m35_audio *audio, const struct m2_sound_ops *ops,
                           const struct m35_slots *slots, uint32_t *detail) {
    if (!audio->has_active) return M2_SND_ERR_ARG;
    if (audio->active == 0u) {
        if (!audio->stock.cp_valid) return M2_SND_ERR_ARG;
        return register_stock_all((struct m2_sound_state *)&audio->stock, ops, detail);
    }
    if (!slots || audio->active > 4u ||
        !(slots->valid_mask & (1u << (unsigned)(audio->active - 1u))) ||
        !audio->custom.cp_valid)
        return M2_SND_ERR_ARG;
    return register_custom_all((struct m2_sound_state *)&audio->custom, ops,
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
    uint32_t d = 0xffffffffu;
    int rc = m2_sound_stage(&new_custom, ops, slot->payload, slot->payload_bytes, &d);
    if (rc != M2_SND_OK) {
        if (new_custom.cp_valid) (void)m2_sound_release_cp(&new_custom, ops);
        if (detail) *detail = d;
        return rc;
    }
    rc = register_custom_all(&new_custom, ops, slot->payload_bytes, &d);
    if (rc != M2_SND_OK) {
        uint32_t rb_detail = 0xffffffffu;
        int rb = rollback_active(audio, ops, slots, &rb_detail);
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

    uint8_t file_buf[4096];
    uint32_t length = 0u;
    if (reader(reader_ctx, 0u, file_buf, sizeof(file_buf), &length) != 0)
        return M35_AUDIO_ERR_STOCK_READ;
    if (length != m35_stock_specs[0].bytes || length > sizeof(file_buf))
        return M35_AUDIO_ERR_STOCK_SIZE;
    struct m2_sound_state restore;
    memset(&restore, 0, sizeof(restore));
    uint32_t d = 0xffffffffu;
    int rc = m2_sound_stage(&restore, ops, file_buf, length, &d);
    if (rc != M2_SND_OK) {
        if (restore.cp_valid) (void)m2_sound_release_cp(&restore, ops);
        if (detail) *detail = d;
        return rc;
    }
    struct m2_sound_shape shape;
    memset(&shape, 0, sizeof(shape));
    shape.kind = A1_SND_KIND_KASHA;
    shape.length = length;
    shape.priority = A1_SND_KASHA_PRIORITY;
    shape.format = A1_SND_FORMAT_F0;
    rc = m2_sound_register_shape(&restore, ops, &shape, 1u, &d);
    if (rc != M2_SND_OK) {
        (void)m2_sound_release_cp(&restore, ops);
        if (detail) *detail = d;
        return rc;
    }
    audio->custom = restore;
    audio->active = 0u;
    audio->has_active = 1u;
    for (uint32_t i = 1u; i < M35_AUDIO_KIND_COUNT; ++i) {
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
