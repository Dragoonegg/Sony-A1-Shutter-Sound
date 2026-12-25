#include "snd_codec.h"

#include <string.h>

static uint32_t abs_sample(int16_t value) {
    int32_t v = value;
    return (uint32_t)(v < 0 ? -v : v);
}

int a1_f0_encode(const int16_t *pcm, size_t frames, uint8_t *out, size_t capacity,
                 struct a1_f0_info *info) {
    if (!pcm || !out || !info || frames == 0u) return -1;
    const size_t blocks = (frames + A1_F0_BLOCK_SAMPLES - 1u) / A1_F0_BLOCK_SAMPLES;
    if (blocks > A1_F0_MAX_BYTES / A1_F0_BLOCK_BYTES) return -1;
    const size_t bytes = blocks * A1_F0_BLOCK_BYTES;
    if (bytes > capacity || bytes > A1_F0_MAX_BYTES) return -1;

    struct a1_f0_info result;
    memset(&result, 0, sizeof(result));
    result.frames = (uint32_t)frames;
    result.blocks = (uint32_t)blocks;
    result.bytes = (uint32_t)bytes;
    result.padded_samples = result.blocks * A1_F0_BLOCK_SAMPLES - result.frames;

    for (size_t block = 0; block < blocks; ++block) {
        const size_t base = block * A1_F0_BLOCK_SAMPLES;
        const size_t count = frames - base < A1_F0_BLOCK_SAMPLES ? frames - base : A1_F0_BLOCK_SAMPLES;
        uint32_t peak = 0;
        for (size_t i = 0; i < count; ++i) {
            uint32_t a = abs_sample(pcm[base + i]);
            if (a > peak) peak = a;
        }
        if (peak > result.peak) result.peak = peak;
        uint32_t shift = 0;
        while (shift < A1_F0_MAX_SHIFT && peak > (127u << shift)) ++shift;
        if (shift > result.max_shift) result.max_shift = shift;
        uint8_t *dst = out + block * A1_F0_BLOCK_BYTES;
        dst[0] = (uint8_t)shift;
        for (size_t i = 0; i < A1_F0_BLOCK_SAMPLES; ++i) {
            int32_t value = i < count ? pcm[base + i] : 0;
            uint32_t magnitude = (uint32_t)(value < 0 ? -value : value);
            uint32_t q = (magnitude + (shift ? (1u << (shift - 1u)) : 0u)) >> shift;
            if (value >= 0) {
                if (q > 127u) q = 127u;
                dst[1 + i] = (uint8_t)q;
            } else {
                if (q > 128u) q = 128u;
                dst[1 + i] = (uint8_t)(0u - q);
            }
        }
    }
    *info = result;
    return 0;
}

int a1_f0_decode(const uint8_t *blocks, size_t bytes, int16_t *out, size_t frame_capacity,
                 size_t *out_frames) {
    if (!blocks || !out || !out_frames || bytes == 0u || bytes % A1_F0_BLOCK_BYTES) return -1;
    const size_t count = bytes / A1_F0_BLOCK_BYTES;
    if (count > (size_t)-1 / A1_F0_BLOCK_SAMPLES) return -1;
    const size_t frames = count * A1_F0_BLOCK_SAMPLES;
    if (frames > frame_capacity) return -1;
    size_t at = 0;
    for (size_t block = 0; block < count; ++block) {
        const uint8_t *src = blocks + block * A1_F0_BLOCK_BYTES;
        const unsigned shift = src[0] & 7u;
        for (size_t i = 0; i < A1_F0_BLOCK_SAMPLES; ++i) {
            int32_t sample = (int32_t)(int8_t)src[1 + i];
            out[at++] = (int16_t)(sample << shift);
        }
    }
    *out_frames = frames;
    return 0;
}
