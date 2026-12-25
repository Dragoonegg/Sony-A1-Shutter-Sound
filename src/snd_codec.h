#ifndef A1_SOUND_SND_CODEC_H
#define A1_SOUND_SND_CODEC_H

#include <stddef.h>
#include <stdint.h>

#define A1_F0_BLOCK_SAMPLES 31u
#define A1_F0_BLOCK_BYTES 32u
#define A1_F0_MAX_SHIFT 7u
#define A1_F0_MAX_BYTES 51200u

struct a1_f0_info {
    uint32_t frames;
    uint32_t blocks;
    uint32_t bytes;
    uint32_t padded_samples;
    uint32_t peak;
    uint32_t max_shift;
};

/* Encode 24 kHz mono PCM16 into format-0 blocks: one exponent byte (0..7)
 * followed by 31 signed 8-bit samples left-shifted by that exponent. */
int a1_f0_encode(const int16_t *pcm, size_t frames, uint8_t *out, size_t capacity,
                 struct a1_f0_info *info);

/* Decode blocks back into padded 16-bit samples for host-side verification. */
int a1_f0_decode(const uint8_t *blocks, size_t bytes, int16_t *out, size_t frame_capacity,
                 size_t *out_frames);

#endif
