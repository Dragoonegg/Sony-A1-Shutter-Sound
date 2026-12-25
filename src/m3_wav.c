#include "m3_wav.h"

#include "snd_codec.h"
#include "wav.h"

#include <string.h>

static uint32_t fnv1a32(const uint8_t *bytes, size_t size) {
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < size; ++i) {
        hash ^= bytes[i];
        hash *= 16777619u;
    }
    return hash;
}

const char *m3_wav_stage_name(int status) {
    switch (status) {
    case M3_WAV_OK: return "OK";
    case M3_WAV_ERR_MEDIA: return "MEDIA";
    case M3_WAV_ERR_API: return "API";
    case M3_WAV_ERR_OPEN: return "OPEN";
    case M3_WAV_ERR_READ: return "READ";
    case M3_WAV_ERR_SIZE: return "SIZE";
    case M3_WAV_ERR_PARSE: return "PARSE";
    case M3_WAV_ERR_FORMAT: return "FORMAT";
    case M3_WAV_ERR_EMPTY: return "EMPTY";
    case M3_WAV_ERR_ENC: return "ENC";
    default: return "UNKNOWN";
    }
}

int m3_wav_load_named(char drive, const char *filename, const struct m3_fsys_ops *ops,
                      uint8_t *file_buf, size_t file_cap,
                      int16_t *pcm_buf, size_t pcm_cap_frames,
                      uint8_t *payload_buf, size_t payload_cap,
                      struct m3_wav_result *result) {
    if (!result) return M3_WAV_ERR_API;
    memset(result, 0, sizeof(*result));
    result->status = M3_WAV_ERR_API;
    if (!filename || !*filename || !file_buf || !file_cap || !pcm_buf || !pcm_cap_frames ||
        !payload_buf || !payload_cap || drive < 'A' || drive > 'Z') {
        result->status = (drive < 'A' || drive > 'Z') ? M3_WAV_ERR_MEDIA : M3_WAV_ERR_API;
        return result->status;
    }
    if (!ops || !ops->open || !ops->read || !ops->close) return result->status;

    const size_t name_len = strlen(filename);
    if (name_len > 32u) {
        result->status = M3_WAV_ERR_API;
        return result->status;
    }
    for (size_t i = 0; i < name_len; ++i) {
        if (filename[i] == '/' || filename[i] == '\\') {
            result->status = M3_WAV_ERR_API;
            return result->status;
        }
    }
    size_t limit = file_cap < A1_M3_WAV_MAX_BYTES ? file_cap : A1_M3_WAV_MAX_BYTES;
    char path[64];
    memcpy(path, "A:/SHUTTER_SFX/", 15u);
    memcpy(path + 15u, filename, name_len + 1u);
    path[0] = drive;
    void *handle = NULL;
    int32_t rc = ops->open(path, &handle, 1u);
    if (rc != 0 || !handle) {
        result->status = M3_WAV_ERR_OPEN;
        result->rc = (uint32_t)rc;
        return result->status;
    }

    size_t total = 0;
    int failed = 0;
    for (;;) {
        uint8_t probe = 0;
        uint8_t *dst;
        int32_t ask;
        if (total < limit) {
            size_t remaining = limit - total;
            ask = remaining > 32768u ? 32768 : (int32_t)remaining;
            dst = file_buf + total;
        } else {
            ask = 1;
            dst = &probe;
        }
        int32_t got = ops->read(handle, dst, ask);
        if (got < 0) {
            result->status = M3_WAV_ERR_READ;
            result->rc = (uint32_t)got;
            failed = 1;
            break;
        }
        if (got == 0) break;
        if (got > ask) {
            result->status = M3_WAV_ERR_READ;
            result->rc = (uint32_t)got;
            failed = 1;
            break;
        }
        if (dst == &probe) {
            result->status = M3_WAV_ERR_SIZE;
            result->rc = (uint32_t)(total + (size_t)got);
            failed = 1;
            break;
        }
        total += (size_t)got;
    }
    (void)ops->close(handle);
    if (failed) return result->status;

    result->wav_bytes = (uint32_t)total;
    result->hash32 = fnv1a32(file_buf, total);
    if (total == 0) {
        result->status = M3_WAV_ERR_EMPTY;
        return result->status;
    }

    struct wav_view view;
    enum wav_status wav = a1_wav_parse(file_buf, total, &view);
    if (wav == WAV_EMPTY) {
        result->status = M3_WAV_ERR_EMPTY;
        return result->status;
    }
    if (wav == WAV_UNSUPPORTED) {
        result->status = M3_WAV_ERR_FORMAT;
        return result->status;
    }
    if (wav != WAV_OK) {
        result->status = M3_WAV_ERR_PARSE;
        return result->status;
    }
    if (!view.pcm || !view.pcm_bytes || (view.pcm_bytes & 1u)) {
        result->status = view.pcm_bytes ? M3_WAV_ERR_PARSE : M3_WAV_ERR_EMPTY;
        return result->status;
    }
    size_t frames = view.pcm_bytes / 2u;
    if (frames > pcm_cap_frames || frames > A1_M3_MAX_FRAMES) {
        result->status = M3_WAV_ERR_SIZE;
        result->rc = (uint32_t)frames;
        return result->status;
    }
    for (size_t i = 0; i < frames; ++i) {
        pcm_buf[i] = (int16_t)(uint16_t)(view.pcm[2u * i] |
                                         ((uint16_t)view.pcm[2u * i + 1u] << 8));
    }

    struct a1_f0_info info;
    if (a1_f0_encode(pcm_buf, frames, payload_buf, payload_cap, &info) != 0 ||
        !info.bytes || info.bytes > payload_cap) {
        result->status = M3_WAV_ERR_ENC;
        return result->status;
    }
    result->pcm_frames = (uint32_t)frames;
    result->payload_bytes = info.bytes;
    result->status = M3_WAV_OK;
    result->rc = 0;
    return M3_WAV_OK;
}

int m3_wav_load(char drive, const struct m3_fsys_ops *ops,
                uint8_t *file_buf, size_t file_cap,
                int16_t *pcm_buf, size_t pcm_cap_frames,
                uint8_t *payload_buf, size_t payload_cap,
                struct m3_wav_result *result) {
    return m3_wav_load_named(drive, "SHUTTER.WAV", ops, file_buf, file_cap, pcm_buf,
                             pcm_cap_frames, payload_buf, payload_cap, result);
}
