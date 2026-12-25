#ifndef A1_SOUND_M3_WAV_H
#define A1_SOUND_M3_WAV_H

#include <stddef.h>
#include <stdint.h>

#define A1_M3_WAV_MAX_BYTES 131072u
#define A1_M3_MAX_FRAMES 49600u

enum m3_wav_status {
    M3_WAV_OK = 0,
    M3_WAV_ERR_MEDIA = -1,
    M3_WAV_ERR_API = -2,
    M3_WAV_ERR_OPEN = -3,
    M3_WAV_ERR_READ = -4,
    M3_WAV_ERR_SIZE = -5,
    M3_WAV_ERR_PARSE = -6,
    M3_WAV_ERR_FORMAT = -7,
    M3_WAV_ERR_EMPTY = -8,
    M3_WAV_ERR_ENC = -9,
};

typedef int32_t (*m3_fsys_open_fn)(const char *path, void **handle, uint32_t flags);
typedef int32_t (*m3_fsys_read_fn)(void *handle, void *buf, int32_t size);
typedef int32_t (*m3_fsys_close_fn)(void *handle);

struct m3_fsys_ops {
    m3_fsys_open_fn open;
    m3_fsys_read_fn read;
    m3_fsys_close_fn close;
};

struct m3_wav_result {
    int status;
    uint32_t rc;
    uint32_t wav_bytes;
    uint32_t pcm_frames;
    uint32_t payload_bytes;
    uint32_t hash32;
};

/* drive is the loader's source drive letter ('A'..'Z'). */
int m3_wav_load(char drive, const struct m3_fsys_ops *ops,
                uint8_t *file_buf, size_t file_cap,
                int16_t *pcm_buf, size_t pcm_cap_frames,
                uint8_t *payload_buf, size_t payload_cap,
                struct m3_wav_result *result);

/* Load SHUTTER_SFX/<filename>; filename must be a plain ASCII file name. */
int m3_wav_load_named(char drive, const char *filename, const struct m3_fsys_ops *ops,
                      uint8_t *file_buf, size_t file_cap,
                      int16_t *pcm_buf, size_t pcm_cap_frames,
                      uint8_t *payload_buf, size_t payload_cap,
                      struct m3_wav_result *result);

const char *m3_wav_stage_name(int status);

#endif
