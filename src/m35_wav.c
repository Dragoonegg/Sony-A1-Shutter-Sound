#include "m35_wav.h"

#include <string.h>

void m35_wav_load_slots(char drive, const struct m3_fsys_ops *ops,
                        uint8_t *file_buf, size_t file_cap,
                        int16_t *pcm_buf, size_t pcm_cap_frames,
                        struct m35_slots *slots) {
    if (!slots) return;
    memset(slots, 0, sizeof(*slots));
    if (!ops || !ops->open || !ops->read || !ops->close || !file_buf || !file_cap ||
        !pcm_buf || !pcm_cap_frames) {
        for (uint32_t i = 0; i < A1_M35_SLOT_COUNT; ++i) {
            slots->slot[i].status = M3_WAV_ERR_API;
        }
        return;
    }
    static const char *const names[A1_M35_SLOT_COUNT] = {
        "SHUTTER_1.WAV", "SHUTTER_2.WAV", "SHUTTER_3.WAV", "SHUTTER_4.WAV"
    };
    for (uint32_t i = 0; i < A1_M35_SLOT_COUNT; ++i) {
        struct m35_slot *s = &slots->slot[i];
        struct m3_wav_result res;
        memset(&res, 0, sizeof(res));
        int status = m3_wav_load_named(drive, names[i], ops, file_buf, file_cap,
                                       pcm_buf, pcm_cap_frames, s->payload,
                                       sizeof(s->payload), &res);
        if (i == 0u && status == M3_WAV_ERR_OPEN) {
            struct m3_wav_result legacy;
            memset(&legacy, 0, sizeof(legacy));
            int legacy_status = m3_wav_load_named(
                drive, "SHUTTER.WAV", ops, file_buf, file_cap, pcm_buf, pcm_cap_frames,
                s->payload, sizeof(s->payload), &legacy);
            if (legacy_status == M3_WAV_OK) {
                status = legacy_status;
                res = legacy;
            }
        }
        s->status = status;
        s->rc = res.rc;
        s->wav_bytes = res.wav_bytes;
        s->pcm_frames = res.pcm_frames;
        s->payload_bytes = res.payload_bytes;
        s->hash32 = res.hash32;
        if (status == M3_WAV_OK) slots->valid_mask |= 1u << i;
    }
}
