#include "wav.h"

static uint16_t le16(const uint8_t *p) {
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t le32(const uint8_t *p) {
    return (uint32_t)le16(p) | ((uint32_t)le16(p + 2) << 16);
}

static int tag(const uint8_t *p, const char id[4]) {
    return p[0] == id[0] && p[1] == id[1] && p[2] == id[2] && p[3] == id[3];
}

/* This is the M0 input profile, not a claim about the camera's native codec. */
static enum wav_status check_fmt(const uint8_t *fmt, size_t size) {
    if (size < 16) return WAV_TRUNCATED;
    if (le16(fmt) != 1 || le16(fmt + 2) != 1 || le32(fmt + 4) != 24000 ||
        le16(fmt + 14) != 16) {
        return WAV_UNSUPPORTED;
    }
    if (le32(fmt + 8) != 48000 || le16(fmt + 12) != 2) return WAV_INVALID;
    /* Accept plain PCM or WAVEFORMATEX PCM with cbSize == 0. */
    if (size != 16 && (size != 18 || le16(fmt + 16) != 0)) return WAV_INVALID;
    return WAV_OK;
}

enum wav_status a1_wav_parse(const uint8_t *bytes, size_t size, struct wav_view *view) {
    if (!view) return WAV_INVALID;
    view->pcm = NULL;
    view->pcm_bytes = 0;
    if (!bytes) return WAV_INVALID;
    if (size < 12) return WAV_TRUNCATED;
    if (!tag(bytes, "RIFF") || !tag(bytes + 8, "WAVE")) return WAV_INVALID;
    if (le32(bytes + 4) > size - 8) return WAV_TRUNCATED;
    if (le32(bytes + 4) != size - 8) return WAV_INVALID;

    int have_fmt = 0;
    const uint8_t *pcm = NULL;
    size_t pcm_bytes = 0;
    size_t pos = 12;
    while (pos < size) {
        if (size - pos < 8) return WAV_TRUNCATED;
        const uint8_t *chunk = bytes + pos;
        const size_t length = le32(chunk + 4);
        pos += 8;
        /* Check against remaining bytes BEFORE computing the padded end. */
        const size_t pad = length & 1u;
        if (length > size - pos || pad > size - pos - length) return WAV_TRUNCATED;

        if (tag(chunk, "fmt ")) {
            if (have_fmt) return WAV_INVALID;
            enum wav_status status = check_fmt(bytes + pos, length);
            if (status != WAV_OK) return status;
            have_fmt = 1;
        } else if (tag(chunk, "data")) {
            if (!have_fmt || pcm) return WAV_INVALID;
            if (!length) return WAV_EMPTY;
            if (length & 1u) return WAV_INVALID;
            pcm = bytes + pos;
            pcm_bytes = length;
        }
        pos += length + pad;
    }
    /* Validate the whole RIFF, including metadata after data, before publishing. */
    if (!pcm) return WAV_INVALID;
    view->pcm = pcm;
    view->pcm_bytes = pcm_bytes;
    return WAV_OK;
}
