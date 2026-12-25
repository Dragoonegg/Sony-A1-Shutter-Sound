#ifndef A1_SOUND_M35_WAV_H
#define A1_SOUND_M35_WAV_H

#include <stddef.h>
#include <stdint.h>

#include "m3_wav.h"
#include "snd_codec.h"

#define A1_M35_SLOT_COUNT 4u

struct m35_slot {
    int status;
    uint32_t rc;
    uint32_t wav_bytes;
    uint32_t pcm_frames;
    uint32_t payload_bytes;
    uint32_t hash32;
    uint8_t payload[A1_F0_MAX_BYTES];
};

struct m35_slots {
    struct m35_slot slot[A1_M35_SLOT_COUNT];
    uint32_t valid_mask; /* bit n = slot n+1 valid */
};

/* Load SHUTTER_1.WAV..SHUTTER_4.WAV before READY. Slot 1 falls back to the
 * legacy SHUTTER.WAV when SHUTTER_1.WAV cannot be opened. Invalid/missing
 * slots are recorded and skipped; the function itself always succeeds once
 * its buffers are valid. */
void m35_wav_load_slots(char drive, const struct m3_fsys_ops *ops,
                        uint8_t *file_buf, size_t file_cap,
                        int16_t *pcm_buf, size_t pcm_cap_frames,
                        struct m35_slots *slots);

#endif
