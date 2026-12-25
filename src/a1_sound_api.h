/* ILCE-1 4.00 appFw.so sound entry points, verified offline against
 * SHA-256 3363623b38b6b90432ca21ba11278a8fde21023c634a9ac19058986037683323.
 * See docs/A1-Sound-API.md. No A9M3 address is reused. */
#ifndef A1_SOUND_API_H
#define A1_SOUND_API_H

#include <stdint.h>

enum {
    /* Internal wrapper functions called by the stock beep registration path. */
    A1_SND_ALLOC_RVA     = 0x2ea85e0u,
    A1_SND_RELEASE_RVA   = 0x2ea86e0u,
    A1_SND_TRANSFER_RVA  = 0x2ea0c60u,
    A1_SND_REGISTER_RVA  = 0x2e9d840u,
    A1_SND_PLAY_RVA      = 0x2e9e080u,

    /* Instruction fingerprints: prologue word, then the two distinct constants. */
    A1_SND_FP_PROLOGUE   = 0xa9be7bfdu,
    A1_SND_FP_ALLOC_CMD  = 0x528001e0u,
    A1_SND_FP_ALLOC_IDX  = 0x528000c1u,
    A1_SND_FP_RELEASE_CMD = 0x528001e0u,
    A1_SND_FP_RELEASE_IDX = 0x52800141u,
    A1_SND_FP_XFER_CMD   = 0x52800120u,
    A1_SND_FP_XFER_IDX   = 0x52800081u,
    A1_SND_FP_REG_CMD    = 0x52800000u,
    A1_SND_FP_REG_IDX    = 0x52800da1u,
    A1_SND_FP_PLAY_CMD   = 0x52800000u,
    A1_SND_FP_PLAY_IDX   = 0x528011c1u,

    A1_SND_ALLOC_TYPE    = 0x70817u,
    A1_SND_REMOTE_AP     = 0u,
    A1_SND_REMOTE_CP     = 1u,
    A1_SND_KIND_KA       = 1u,
    A1_SND_KIND_SHA      = 2u,
    A1_SND_KIND_KASHA    = 3u,
    A1_SND_KIND_KASHA_CONTINUOUS = 7u,
    A1_SND_KIND_SPOT_KASHA       = 8u,
    A1_SND_KIND_KASHA_CONTINUOUS_2 = 9u,
    A1_SND_KIND_KASHA_CONTINUOUS_3 = 11u,
    A1_SND_KIND_KASHA_CONTINUOUS_4 = 12u,
    A1_SND_KIND_PREVIEW  = 0x0au,
    A1_SND_KASHA_PRIORITY = 6u,
    A1_SND_FORMAT_F0     = 0u,
    /* beeplist.txt contLength (loop bytes) for continuous shutter kinds. */
    A1_SND_LOOP_20FPS    = 0x4e0u,
    A1_SND_LOOP_60FPS    = 0x380u,
    A1_SND_LOOP_120FPS   = 0x300u,

    /* libObj.so InfraInput exports used for read-only S2 key sampling. */
    A1_LIBOBJ_GET_INSTANCE_RVA = 0xc9b00u,
    A1_LIBOBJ_GET_KEY_RVA      = 0xcab54u,
    A1_LIBOBJ_INFRA_SINGLETON_RVA = 0x2d0eb0u, /* read-only pointer slot */
    A1_LIBOBJ_FP_INSTANCE      = 0xa9bd7bfdu,
    A1_LIBOBJ_FP_KEY           = 0xa9be7bfdu,
    A1_KEY_CODE_S2             = 0x0a7u,

    /* appFw property getters (shared with V1.69 precap evidence). */
    A1_PROP_SILENT_MODE_RVA = 0x2441948u,
    A1_PROP_AUDIO_SIG_RVA   = 0x24463a4u,
};

/* Written into CP memory by the stock loader; KASHA is kind 3, priority 6. */
#define A1_STOCK_KASHA_PATH "/usr/share/avsystemsound/Dslr_Emnt_High_10FPS_Kasha.bin"
#define A1_STOCK_KASHA_BYTES 2944u

typedef struct {
    uint32_t type;
    uint32_t remote;
} a1_alloc_req_t;

typedef struct {
    uint32_t type;
    uint32_t handle;
    uint64_t address;
    uint32_t size;
    uint32_t rsv0;
    uint32_t status; /* +0x18 */
    uint32_t rsv2;
} a1_alloc_t;

typedef struct {
    uint32_t ap_handle;
    uint32_t ap_offset;
    uint32_t cp_handle;
    uint32_t cp_offset;
    uint32_t length;
} a1_xfer_t;

typedef struct {
    uint32_t enable;
    uint32_t kind;
    uint64_t address;
    uint64_t length;
    uint32_t priority;
    uint32_t format;
    uint32_t continuous;
    uint32_t loop;         /* beeplist contLength: loop window in bytes */
    uint32_t first_length; /* beeplist contFirstLength: lead-in bytes */
    uint32_t rsv0;
} a1_reg_t;

typedef struct {
    uint32_t kind;
    uint32_t count;
    uint8_t enable;
    uint8_t pad[3];
} a1_play_t;

typedef void (*a1_snd_alloc_fn)(const a1_alloc_req_t *, a1_alloc_t *);
typedef void (*a1_snd_release_fn)(const uint32_t *, uint32_t *);
typedef void (*a1_snd_transfer_fn)(const a1_xfer_t *, uint32_t *);
typedef void (*a1_snd_register_fn)(const a1_reg_t *, uint32_t *);
typedef void (*a1_snd_play_fn)(const a1_play_t *, uint32_t *);

#endif
