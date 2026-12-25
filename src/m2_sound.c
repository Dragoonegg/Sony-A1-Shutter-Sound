#include "m2_sound.h"

#include <string.h>

int m2_alloc_ok(const a1_alloc_t *alloc, uint32_t need) {
    if (!alloc || !need) return 0;
    /* The stock loader only relies on status/handle/address/size; keep the
     * reply type out of the validity predicate. */
    return alloc->status == 0u && alloc->handle != 0xffffffffu &&
           alloc->address != 0u && alloc->size >= need;
}

static void release_handle(const struct m2_sound_ops *ops, uint32_t handle) {
    if (!ops->release || handle == 0xffffffffu) return;
    uint32_t status = 0xffffffffu;
    ops->release(&handle, &status);
}

int m2_sound_stage(struct m2_sound_state *state, const struct m2_sound_ops *ops,
                   const uint8_t *payload, uint32_t length, uint32_t *detail) {
    if (detail) *detail = 0xffffffffu;
    if (!state || !ops || !payload || !length || !ops->alloc || !ops->release ||
        !ops->transfer || !ops->copy_to_ap) {
        return M2_SND_ERR_ARG;
    }
    if (state->cp_valid && state->cp.size < length) return M2_SND_ERR_CP_SIZE;

    a1_alloc_t ap;
    memset(&ap, 0, sizeof(ap));
    ap.status = 0xffffffffu;
    const a1_alloc_req_t ap_req = { A1_SND_ALLOC_TYPE, A1_SND_REMOTE_AP };
    ops->alloc(&ap_req, &ap);
    if (!m2_alloc_ok(&ap, length)) {
        if (detail) *detail = ap.status;
        if (ap.status == 0u && ap.handle != 0xffffffffu) release_handle(ops, ap.handle);
        return M2_SND_ERR_ALLOC_AP;
    }

    if (!state->cp_valid) {
        memset(&state->cp, 0, sizeof(state->cp));
        state->cp.status = 0xffffffffu;
        const a1_alloc_req_t cp_req = { A1_SND_ALLOC_TYPE, A1_SND_REMOTE_CP };
        ops->alloc(&cp_req, &state->cp);
        if (!m2_alloc_ok(&state->cp, length)) {
            if (detail) *detail = state->cp.status;
            if (state->cp.status == 0u && state->cp.handle != 0xffffffffu)
                release_handle(ops, state->cp.handle);
            memset(&state->cp, 0, sizeof(state->cp));
            state->cp_valid = 0u;
            release_handle(ops, ap.handle);
            return M2_SND_ERR_ALLOC_CP;
        }
        state->cp_valid = 1u;
    }

    if (ops->copy_to_ap(ops->copy_context, ap.address, payload, length) != 0) {
        release_handle(ops, ap.handle);
        return M2_SND_ERR_MAP;
    }

    a1_xfer_t xfer;
    memset(&xfer, 0, sizeof(xfer));
    xfer.ap_handle = ap.handle;
    xfer.cp_handle = state->cp.handle;
    xfer.length = length;
    uint32_t status = 0xffffffffu;
    ops->transfer(&xfer, &status);
    release_handle(ops, ap.handle);
    if (status != 0u) {
        if (detail) *detail = status;
        return M2_SND_ERR_XFER;
    }
    if (detail) *detail = 0u;
    return M2_SND_OK;
}

int m2_sound_register_shape(struct m2_sound_state *state, const struct m2_sound_ops *ops,
                            const struct m2_sound_shape *shape, uint32_t enable,
                            uint32_t *detail) {
    if (detail) *detail = 0xffffffffu;
    if (!state || !ops || !shape || !ops->register_kind || !state->cp_valid ||
        !shape->kind || !shape->length) {
        return M2_SND_ERR_ARG;
    }
    if (state->cp.size < shape->length) return M2_SND_ERR_CP_SIZE;

    a1_reg_t reg;
    memset(&reg, 0, sizeof(reg));
    reg.enable = enable ? 1u : 0u;
    reg.kind = shape->kind;
    reg.address = state->cp.address;
    reg.length = shape->length;
    reg.priority = shape->priority;
    reg.format = shape->format;
    reg.continuous = shape->continuous;
    reg.loop = shape->loop;
    reg.first_length = shape->first_length;
    uint32_t status = 0xffffffffu;
    ops->register_kind(&reg, &status);
    if (status != 0u && enable != 0u) {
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
    state->kind = shape->kind;
    state->registered = enable ? 1u : 0u;
    state->enabled = enable ? 1u : 0u;
    if (detail) *detail = 0u;
    return M2_SND_OK;
}

int m2_sound_upload(struct m2_sound_state *state, const struct m2_sound_ops *ops,
                    const uint8_t *payload, uint32_t length, uint32_t kind,
                    uint32_t enable, uint32_t *detail) {
    if (detail) *detail = 0xffffffffu;
    if (!state || !ops || !payload || !length || !ops->register_kind) {
        return M2_SND_ERR_ARG;
    }
    int rc = m2_sound_stage(state, ops, payload, length, detail);
    if (rc != M2_SND_OK) return rc;
    struct m2_sound_shape shape;
    memset(&shape, 0, sizeof(shape));
    shape.kind = kind;
    shape.length = length;
    shape.priority = A1_SND_KASHA_PRIORITY;
    shape.format = A1_SND_FORMAT_F0;
    return m2_sound_register_shape(state, ops, &shape, enable, detail);
}

uint32_t m2_sound_play(const struct m2_sound_ops *ops, uint32_t kind, uint32_t count,
                       uint32_t enable) {
    if (!ops || !ops->play) return 0xffffffffu;
    a1_play_t play;
    memset(&play, 0, sizeof(play));
    play.kind = kind;
    play.count = count;
    play.enable = enable ? 1u : 0u;
    uint32_t status = 0xffffffffu;
    ops->play(&play, &status);
    return status;
}

uint32_t m2_sound_disable(struct m2_sound_ops *ops, struct m2_sound_state *state,
                          uint32_t kind) {
    if (!ops || !ops->register_kind) return 0xffffffffu;
    a1_reg_t reg;
    memset(&reg, 0, sizeof(reg));
    reg.enable = 0u;
    reg.kind = kind;
    uint32_t status = 0xffffffffu;
    ops->register_kind(&reg, &status);
    if (status == 0u && state) {
        if (state->kind == kind) state->registered = 0u;
        state->enabled = 0u;
    }
    return status;
}

uint32_t m2_sound_release_cp(struct m2_sound_state *state, const struct m2_sound_ops *ops) {
    if (!state || !ops || !ops->release) return 0xffffffffu;
    if (!state->cp_valid) {
        m2_sound_forget_cp(state);
        return 0u;
    }
    uint32_t handle = state->cp.handle;
    uint32_t status = 0xffffffffu;
    ops->release(&handle, &status);
    m2_sound_forget_cp(state);
    return status;
}

void m2_sound_forget_cp(struct m2_sound_state *state) {
    if (!state) return;
    memset(&state->cp, 0, sizeof(state->cp));
    state->cp_valid = 0u;
    state->kind = 0u;
    state->registered = 0u;
    state->enabled = 0u;
}
