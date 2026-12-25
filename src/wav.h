#ifndef A1_SOUND_WAV_H
#define A1_SOUND_WAV_H

#include <stddef.h>
#include <stdint.h>

enum wav_status {
    WAV_OK = 0,
    WAV_INVALID,
    WAV_TRUNCATED,
    WAV_UNSUPPORTED,
    WAV_EMPTY
};

/* On success the PCM16 LE bytes are borrowed from the caller's input.
 * No alignment is required. On failure a non-null view is cleared. */
struct wav_view {
    const uint8_t *pcm;
    size_t pcm_bytes;
};

enum wav_status a1_wav_parse(const uint8_t *bytes, size_t size, struct wav_view *view);

#endif
