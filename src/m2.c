/* ILCE-1 4.00, M2: built-in Ciallo shutter sound preview (M2a) or
 * single-shot/burst shutter sound replacement (M2b). Two-file card package
 * only: no card writes, no persistent camera changes, no firmware flashing. */
#define _GNU_SOURCE
#include "m1_monitor.h"
#define M1_AP_READER
#include "v169_props.h"
#include "a1_sound_api.h"
#include "m2_sound.h"
#include "m3_wav.h"
#ifdef M3_5_MENU
#include "m35_audio.h"
#include "m35_hud.h"
#include "m35_menu.h"
#include "m35_wav.h"
#endif
#ifdef M35_DIAG
#include "m35_diag.h"
#endif
#include "snd_codec.h"
#include "wav.h"

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include <time.h>
#include <unistd.h>
#ifndef M1_HOST_SIM
#include <dlfcn.h>
#include <link.h>
#include <pthread.h>
#endif

#ifdef M3_5_MENU
#define M2_PREFIX "A1SND/5 "
#elif defined(M3_SD_WAV)
#define M2_PREFIX "A1SND/4 "
#else
#define M2_PREFIX "A1SND/3 "
#endif
#define M2_WINDOW_MS 120000
#define M2_LOG_LIMIT 2048
#define M2_LOG_RESERVE 64
#define M2_PLAY_MS 900
#define M2_MAX_S2_EVENTS 16u
#define M2_MAX_CFG_EVENTS 8u
#define M2_S2_DEBOUNCE_MS 120
#define M2_RETRY_MS 2000
#define TMPFS_TYPE 0x01021994

__attribute__((visibility("default")))
#if defined(M3_5_MENU) && defined(M35_DIAG)
const char a1_sound_build[] = "Sony-A1-Shutter-Sound/M3.5-diag;ILCE-1/4.00;sd-wav-menu-diag";
#elif defined(M3_5_MENU) && defined(M3_5_BETA)
const char a1_sound_build[] = "Sony-A1-Shutter-Sound/M3.5-beta;ILCE-1/4.00;sd-wav-menu";
#elif defined(M3_5_MENU)
const char a1_sound_build[] = "Sony-A1-Shutter-Sound/M3.5;ILCE-1/4.00;sd-wav-menu";
#elif defined(M3_SD_WAV)
const char a1_sound_build[] = "Sony-A1-Shutter-Sound/M3;ILCE-1/4.00;sd-wav";
#elif defined(M2_REPLACE_BUILD)
const char a1_sound_build[] = "Sony-A1-Shutter-Sound/M2b;ILCE-1/4.00;replace-ciallo";
#else
const char a1_sound_build[] = "Sony-A1-Shutter-Sound/M2a;ILCE-1/4.00;preview-ciallo";
#endif

#ifndef M3_SD_WAV
extern const unsigned char a1_m2_wav[];
extern const unsigned int a1_m2_wav_size;
#endif

struct session {
    int fd;
    int drive;
    off_t receipt_at;
};
static struct session current;

struct m2_runtime {
    struct m1_state life;
    uint32_t registered;
    uint32_t replace_touched;
    uint32_t play_active;
    long play_stop_at;
    uint32_t prev_s2;
    long last_s2_ms;
    uint32_t s2_logged;
    uint32_t cfg_valid;
    uint32_t cfg_sil, cfg_sig;
    uint32_t cfg_last_sil, cfg_last_sig;
    uint32_t cfg_logged;
    uint32_t wav_logged;
#ifdef M3_5_MENU
    uint32_t m35_status_logged;
#endif
#ifdef M35_DIAG
    long diag_last_ms;
    int32_t diag_focal;
    uint32_t diag_seen;
    uint32_t diag_hud_dirty;
#endif
    long retry_at;
    uint32_t err_logged;
};

static struct m2_sound_ops snd_ops;
static struct m2_sound_state snd_state;

#ifndef M2_REPLACE_BUILD
typedef uint32_t (*infra_key_cache_fn)(void *, int, void *);
static infra_key_cache_fn key_cache_fn;
static void *key_instance;
static uintptr_t libobj_base;
#endif

static uint8_t payload[A1_F0_MAX_BYTES];
static uint32_t payload_len;
static const char *payload_error;
static int16_t pcm_buffer[A1_F0_MAX_BYTES / A1_F0_BLOCK_BYTES * A1_F0_BLOCK_SAMPLES];
#if defined(M3_SD_WAV) && !defined(M3_5_MENU)
static uint8_t wav_file[A1_M3_WAV_MAX_BYTES];
static struct m3_wav_result wav_result;
#endif

#ifdef M3_5_MENU
static struct m35_slots m35_slots;
static struct m35_audio m35_audio_state;
static struct m35_menu m35_menu_state;
static uint8_t m35_wav_file[A1_M3_WAV_MAX_BYTES];
static uint32_t m35_hud_bound;
static uint32_t m35_menu_available;
static uint32_t m35_hud_bind_error;
static uint32_t m35_route_valid;
static uint32_t m35_route_out, m35_route_hdmi, m35_route_evf, m35_route_tilt;
#endif

#if defined(M2_REPLACE_BUILD) && !defined(M3_5_MENU)
static uint8_t stock_buffer[A1_STOCK_KASHA_BYTES];
static uint32_t stock_len;

struct m2_replace_kind {
    uint32_t kind;
    uint32_t length;       /* 0 = full payload length */
    uint32_t continuous;
    uint32_t loop;
    uint32_t first_length;
};

/* Kind 3 is the single-shot KASHA sound verified on hardware. Burst drive
 * modes use kinds 7/8/9/11/12; continuous kinds keep their stock loop byte
 * length and start looping at offset 0 (A9M3-established geometry). */
static const struct m2_replace_kind replace_kinds[] = {
    { A1_SND_KIND_KASHA, 0u, 0u, 0u, 0u },
    { A1_SND_KIND_KASHA_CONTINUOUS, 0u, 0u, 0u, 0u },
    { A1_SND_KIND_SPOT_KASHA, A1_SND_LOOP_20FPS, 1u, A1_SND_LOOP_20FPS, 0u },
    { A1_SND_KIND_KASHA_CONTINUOUS_2, A1_SND_LOOP_20FPS, 1u, A1_SND_LOOP_20FPS, 0u },
    { A1_SND_KIND_KASHA_CONTINUOUS_3, A1_SND_LOOP_60FPS, 1u, A1_SND_LOOP_60FPS, 0u },
    { A1_SND_KIND_KASHA_CONTINUOUS_4, A1_SND_LOOP_120FPS, 1u, A1_SND_LOOP_120FPS, 0u },
};
#define M2_REPLACE_KIND_COUNT (sizeof(replace_kinds) / sizeof(replace_kinds[0]))
#define M2_REPLACE_BURST_KINDS (M2_REPLACE_KIND_COUNT - 1u)

static uint32_t replace_disable_range(size_t first) {
    uint32_t status = 0u;
    for (size_t i = first; i < M2_REPLACE_KIND_COUNT; ++i) {
        uint32_t st = m2_sound_disable(&snd_ops, NULL, replace_kinds[i].kind);
        if (st != 0u && status == 0u) status = st;
    }
    return status;
}
#endif

static const char log_path[] = "/tmp_wbshd/a1cardload.log";
static const char marker_path[] = "/tmp_wbshd/a1-cardload.flag";

static int expected_process(void) {
    static const char name[] = "/usr/bin/im.elf";
    char cmd[sizeof(name)];
    int fd = open("/proc/self/cmdline", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return 0;
    ssize_t n = read(fd, cmd, sizeof(cmd));
    close(fd);
    return n == (ssize_t)sizeof(name) && !memcmp(cmd, name, sizeof(name));
}

static int ram_file(const char *path, int flags, off_t *size) {
    int fd = open(path, flags | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0) return -1;
    struct statfs fs;
    struct stat st;
    if (fstatfs(fd, &fs) || fs.f_type != TMPFS_TYPE || fstat(fd, &st) ||
        !S_ISREG(st.st_mode) || st.st_nlink != 1 || st.st_size < 0) {
        close(fd);
        return -1;
    }
    *size = st.st_size;
    return fd;
}

static int emit_reserved(int fd, const char *line, size_t reserve) {
    const size_t n = strlen(line);
    struct stat st;
    if (!line || reserve >= M2_LOG_LIMIT || n >= M2_LOG_LIMIT - reserve) return 0;
    if (fstat(fd, &st) || st.st_size < 0) return 0;
    if ((uint64_t)st.st_size + n + reserve > M2_LOG_LIMIT) return 0;
    return write(fd, line, n) == (ssize_t)n;
}

static int emit_event(int fd, const char *fmt, ...) {
    char line[192];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    if (n <= 0 || (size_t)n >= sizeof(line)) return 0;
#ifdef M3_5_BETA
    /* Persistent beta: keep running when the 2 KiB RAM log is full. */
    (void)emit_reserved(fd, line, M2_LOG_RESERVE);
    return 1;
#else
    return emit_reserved(fd, line, M2_LOG_RESERVE);
#endif
}

static void finish(int fd, const char *reason, long elapsed) {
    char line[96];
    int n = snprintf(line, sizeof(line), M2_PREFIX "EXIT %ld %s\n", elapsed, reason);
    if (n > 0 && (size_t)n < sizeof(line)) {
        struct stat st;
        if (!fstat(fd, &st) && st.st_size >= 0 &&
            (uint64_t)st.st_size + (size_t)n <= M2_LOG_LIMIT)
            (void)write(fd, line, (size_t)n);
    }
    close(fd);
}

static int wait_ns(long ns) {
    struct timespec delay = {0, ns};
    for (int i = 0; i < 4; ++i) {
        struct timespec remaining;
        if (!nanosleep(&delay, &remaining)) return 1;
        if (errno != EINTR) break;
        delay = remaining;
    }
    return 0;
}

static int wait_for_loader(const struct session *s) {
    char receipt[128];
    for (int i = 0; i < 100; ++i) {
        ssize_t n = pread(s->fd, receipt, sizeof(receipt), s->receipt_at);
        if (n < 0 || n == (ssize_t)sizeof(receipt)) return 0;
        if (m1_receipt(receipt, (size_t)n)) return 1;
        if (!wait_ns(20000000L)) return 0;
    }
    return 0;
}

static int copy_to_ap(void *context, uint64_t address, const uint8_t *src, uint32_t length) {
    (void)context;
    if (!address || !src || !length) return -1;
    int fd = open("/dev/mem", O_RDWR | O_SYNC | O_CLOEXEC);
    if (fd < 0) return -1;
    long pagesize = sysconf(_SC_PAGESIZE);
    if (pagesize <= 0) pagesize = 4096;
    const uint64_t page = (uint64_t)pagesize;
    const uint64_t base = address & ~(page - 1u);
    const uint64_t offset = address - base;
    if (offset + length < offset || offset + length > (uint64_t)-1 - (page - 1u)) {
        close(fd);
        return -1;
    }
    const uint64_t map_len = (offset + length + (page - 1u)) & ~(page - 1u);
    void *map = mmap(NULL, (size_t)map_len, PROT_READ | PROT_WRITE, MAP_SHARED,
                     fd, (off_t)base);
    close(fd);
    if (map == MAP_FAILED) return -1;
    memcpy((uint8_t *)map + offset, src, length);
    __asm__ volatile("dsb sy" ::: "memory");
    if (munmap(map, (size_t)map_len) != 0) return -1;
    return 0;
}

static int bind_sound_api(uintptr_t base) {
    static const struct { uint32_t rva, cmd, idx; } table[] = {
        { A1_SND_ALLOC_RVA, A1_SND_FP_ALLOC_CMD, A1_SND_FP_ALLOC_IDX },
        { A1_SND_RELEASE_RVA, A1_SND_FP_RELEASE_CMD, A1_SND_FP_RELEASE_IDX },
        { A1_SND_TRANSFER_RVA, A1_SND_FP_XFER_CMD, A1_SND_FP_XFER_IDX },
        { A1_SND_REGISTER_RVA, A1_SND_FP_REG_CMD, A1_SND_FP_REG_IDX },
        { A1_SND_PLAY_RVA, A1_SND_FP_PLAY_CMD, A1_SND_FP_PLAY_IDX },
    };
    for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); ++i) {
        const uintptr_t p = base + table[i].rva;
        if (load_u32((const void *)p) != A1_SND_FP_PROLOGUE ||
            load_u32((const void *)(p + 0x14u)) != table[i].cmd ||
            load_u32((const void *)(p + 0x18u)) != table[i].idx)
            return 0;
    }
    snd_ops.alloc = (a1_snd_alloc_fn)(base + A1_SND_ALLOC_RVA);
    snd_ops.release = (a1_snd_release_fn)(base + A1_SND_RELEASE_RVA);
    snd_ops.transfer = (a1_snd_transfer_fn)(base + A1_SND_TRANSFER_RVA);
    snd_ops.register_kind = (a1_snd_register_fn)(base + A1_SND_REGISTER_RVA);
    snd_ops.play = (a1_snd_play_fn)(base + A1_SND_PLAY_RVA);
    snd_ops.copy_to_ap = copy_to_ap;
    snd_ops.copy_context = NULL;
    return 1;
}

static int covers_reader(struct dl_phdr_info *info, size_t size, void *context) {
    (void)size;
    if (info->dlpi_addr != *(const uintptr_t *)context) return 0;
    static const u32 offsets[] = {
        APPFW_ANCHOR_RVA, APPFW_SET_CAP_START_RVA, APPFW_SET_CAP_END_RVA,
        APPFW_FREE_PAYLOAD_RVA, APPFW_BB_OUT_RVA, PROP_SYSTEM_MODE_RVA,
        PROP_EE_STATUS_RVA, PROP_USB_ACTIVE_FN_RVA, PROP_USB_JACK_RVA,
        PROP_POWER_OFF_RVA, PROP_SUSPENDING_RVA, PROP_POWER_SAVE_RVA,
        A1_SND_ALLOC_RVA, A1_SND_RELEASE_RVA, A1_SND_TRANSFER_RVA,
        A1_SND_REGISTER_RVA, A1_SND_PLAY_RVA,
        A1_PROP_SILENT_MODE_RVA, A1_PROP_AUDIO_SIG_RVA
    };
    for (size_t i = 0; i < sizeof(offsets) / sizeof(offsets[0]); ++i) {
        int covered = 0;
        for (unsigned j = 0; j < info->dlpi_phnum; ++j) {
            const ElfW(Phdr) *ph = &info->dlpi_phdr[j];
            if (ph->p_type != PT_LOAD || (ph->p_flags & (PF_R | PF_X)) != (PF_R | PF_X))
                continue;
            if (ph->p_vaddr <= offsets[i] && ph->p_filesz >= 4 &&
                offsets[i] - ph->p_vaddr <= ph->p_filesz - 4) {
                covered = 1;
                break;
            }
        }
        if (!covered) return -1;
    }
    return 1;
}

static const char *bind_app(void) {
    void *s_app = dlsym(RTLD_DEFAULT, "Application_System_Init");
    void *s_obj = dlsym(RTLD_DEFAULT, "_ZN10InfraInput11GetInstanceEv");
    Dl_info d1 = {0}, d2 = {0};
    if (!s_app || !s_obj || !dladdr(s_app, &d1) || !dladdr(s_obj, &d2) ||
        !d1.dli_fbase || !d2.dli_fbase || !d1.dli_fname) return "ABI";
    const char *base = strrchr(d1.dli_fname, '/');
    uintptr_t appfw_base = (uintptr_t)d1.dli_fbase;
    if (strcmp(base ? base + 1 : d1.dli_fname, "appFw.so") ||
        (uintptr_t)s_app - appfw_base != APPFW_ANCHOR_RVA) return "ABI";
    if (dl_iterate_phdr(covers_reader, &appfw_base) != 1) return "MAPPING";
    if (load_u32((const void *)(appfw_base + APPFW_SET_CAP_START_RVA)) != 0xa9be7bfdu ||
        load_u32((const void *)(appfw_base + APPFW_SET_CAP_END_RVA))   != 0xa9be7bfdu ||
        load_u32((const void *)(appfw_base + APPFW_FREE_PAYLOAD_RVA))  != 0xaa0003e1u ||
        load_u32((const void *)(appfw_base + APPFW_BB_OUT_RVA))        != 0xa9be7bfdu)
        return "FINGERPRINT";
    if (!bind_sound_api(appfw_base)) return "SOUND_FP";
    g_env.appfw_base = appfw_base;
    return NULL;
}

#ifndef M2_REPLACE_BUILD
static int bind_keys(void) {
    void *get_sym = dlsym(RTLD_DEFAULT, "_ZN10InfraInput11GetInstanceEv");
    void *key_sym = dlsym(RTLD_DEFAULT,
                          "_ZN10InfraInput20GetPhyKeyStatusCacheEiP21_InfraInputPhyKeyData");
    Dl_info di1 = {0}, di2 = {0};
    if (!get_sym || !key_sym || !dladdr(get_sym, &di1) || !dladdr(key_sym, &di2) ||
        !di1.dli_fbase || di1.dli_fbase != di2.dli_fbase || !di1.dli_fname) return 0;
    const char *base = strrchr(di1.dli_fname, '/');
    if (strcmp(base ? base + 1 : di1.dli_fname, "libObj.so")) return 0;
    const uintptr_t lib = (uintptr_t)di1.dli_fbase;
    if ((uintptr_t)get_sym - lib != A1_LIBOBJ_GET_INSTANCE_RVA ||
        (uintptr_t)key_sym - lib != A1_LIBOBJ_GET_KEY_RVA) return 0;
    if (load_u32(get_sym) != A1_LIBOBJ_FP_INSTANCE ||
        load_u32(key_sym) != A1_LIBOBJ_FP_KEY) return 0;
    libobj_base = lib;
    key_instance = NULL;
    key_cache_fn = (infra_key_cache_fn)key_sym;
    return 1;
}

static uint32_t read_s2(void) {
    if (!key_cache_fn || !libobj_base) return 0xffffffffu;
    if (!key_instance) {
        uint64_t inst = 0;
        memcpy(&inst, (const void *)(libobj_base + A1_LIBOBJ_INFRA_SINGLETON_RVA),
               sizeof(inst));
        if (!inst) return 0xffffffffu;
        key_instance = (void *)(uintptr_t)inst;
    }
    return key_cache_fn(key_instance, (int)A1_KEY_CODE_S2, NULL);
}
#endif

#ifndef M3_SD_WAV
static const char *prepare_payload(void) {
    struct wav_view view;
    if (a1_wav_parse(a1_m2_wav, (size_t)a1_m2_wav_size, &view) != WAV_OK ||
        !view.pcm || !view.pcm_bytes || (view.pcm_bytes & 1u)) return "PARSE";
    const size_t frames = view.pcm_bytes / 2u;
    if (!frames || frames > sizeof(pcm_buffer) / sizeof(pcm_buffer[0])) return "ENC";
    for (size_t i = 0; i < frames; ++i)
        pcm_buffer[i] = (int16_t)(uint16_t)(view.pcm[2 * i] |
                                            ((uint16_t)view.pcm[2 * i + 1] << 8));
    struct a1_f0_info info;
    if (a1_f0_encode(pcm_buffer, frames, payload, sizeof(payload), &info) != 0)
        return "ENC";
    payload_len = info.bytes;
    return NULL;
}
#else
#ifndef M1_HOST_SIM
static int bind_fsys(struct m3_fsys_ops *ops) {
    memset(ops, 0, sizeof(*ops));
    ops->open = (m3_fsys_open_fn)dlsym(RTLD_DEFAULT, "Fsys_Open");
    ops->read = (m3_fsys_read_fn)dlsym(RTLD_DEFAULT, "Fsys_Read");
    ops->close = (m3_fsys_close_fn)dlsym(RTLD_DEFAULT, "Fsys_Close");
    return ops->open != NULL && ops->read != NULL && ops->close != NULL;
}
#endif

#ifdef M3_5_MENU
static const char *prepare_payload(int drive, uint32_t mounted_mask) {
    (void)payload;
    payload_len = 0u;
    (void)payload_len;
    memset(&m35_slots, 0, sizeof(m35_slots));
    m35_audio_init(&m35_audio_state);
    m35_menu_init(&m35_menu_state, 0u);
    if (drive < 'A' || drive > 'Z' ||
        !(mounted_mask & (1u << (unsigned)(drive - 'A')))) {
        for (uint32_t i = 0; i < A1_M35_SLOT_COUNT; ++i)
            m35_slots.slot[i].status = M3_WAV_ERR_MEDIA;
        return "MEDIA";
    }
    struct m3_fsys_ops ops;
    if (!bind_fsys(&ops)) {
        for (uint32_t i = 0; i < A1_M35_SLOT_COUNT; ++i)
            m35_slots.slot[i].status = M3_WAV_ERR_API;
        return "API";
    }
    m35_wav_load_slots((char)drive, &ops, m35_wav_file, sizeof(m35_wav_file),
                       pcm_buffer, sizeof(pcm_buffer) / sizeof(pcm_buffer[0]), &m35_slots);
    m35_audio_init(&m35_audio_state);
    m35_menu_init(&m35_menu_state, m35_slots.valid_mask);
    return NULL;
}
#else
static const char *prepare_payload(int drive, uint32_t mounted_mask) {
    memset(&wav_result, 0, sizeof(wav_result));
    wav_result.status = M3_WAV_ERR_MEDIA;
    if (drive < 'A' || drive > 'Z' ||
        !(mounted_mask & (1u << (unsigned)(drive - 'A')))) return "MEDIA";
    struct m3_fsys_ops ops;
    if (!bind_fsys(&ops)) {
        wav_result.status = M3_WAV_ERR_API;
        return "API";
    }
    int status = m3_wav_load((char)drive, &ops, wav_file, sizeof(wav_file),
                             pcm_buffer, sizeof(pcm_buffer) / sizeof(pcm_buffer[0]),
                             payload, sizeof(payload), &wav_result);
    if (status != M3_WAV_OK) return m3_wav_stage_name(status);
    payload_len = wav_result.payload_bytes;
    return NULL;
}
#endif
#endif

#if defined(M2_REPLACE_BUILD) && !defined(M3_5_MENU)
static int load_stock(void) {
    if (stock_len) return 1;
    int fd = open(A1_STOCK_KASHA_PATH, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return 0;
    size_t got = 0;
    while (got < sizeof(stock_buffer)) {
        ssize_t n = read(fd, stock_buffer + got, sizeof(stock_buffer) - got);
        if (n < 0) {
            if (errno == EINTR) continue;
            close(fd);
            return 0;
        }
        if (n == 0) break;
        got += (size_t)n;
    }
    close(fd);
    if (got != A1_STOCK_KASHA_BYTES) return 0;
    stock_len = (uint32_t)got;
    return 1;
}
#endif

#ifdef M3_5_MENU
static int m35_read_stock(void *context, uint32_t index, uint8_t *buf, uint32_t cap,
                          uint32_t *length) {
    (void)context;
    if (!buf || !length || index >= M35_AUDIO_KIND_COUNT) return -1;
    const struct m35_stock_spec *spec = &m35_stock_specs[index];
    if (!spec->bytes || spec->bytes > cap) return -1;
    char path[128];
    int n = snprintf(path, sizeof(path), "/usr/share/avsystemsound/%s", spec->filename);
    if (n <= 0 || (size_t)n >= sizeof(path)) return -1;
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    uint32_t got = 0u;
    while (got < spec->bytes) {
        ssize_t got_now = read(fd, buf + got, spec->bytes - got);
        if (got_now < 0) {
            if (errno == EINTR) continue;
            close(fd);
            return -1;
        }
        if (got_now == 0) break;
        got += (uint32_t)got_now;
    }
    close(fd);
    if (got != spec->bytes) return -1;
    *length = got;
    return 0;
}
#endif

#ifndef M3_5_MENU
static const char *result_stage(int rc) {
    switch (rc) {
    case M2_SND_ERR_ARG: return "ARG";
    case M2_SND_ERR_ALLOC_AP: return "ALLOC_AP";
    case M2_SND_ERR_ALLOC_CP: return "ALLOC_CP";
    case M2_SND_ERR_CP_SIZE: return "CP_SIZE";
    case M2_SND_ERR_MAP: return "MAP";
    case M2_SND_ERR_XFER: return "XFER";
    case M2_SND_ERR_REG: return "REG";
    default: return "SND";
    }
}
#endif

static void sample_props(struct m1_props *p, int ready) {
    p->mode = rd_prop_u32(PROP_SYSTEM_MODE_RVA);
    p->ee = rd_prop_u32(PROP_EE_STATUS_RVA);
    p->usb0 = rd_prop_u32_idx(PROP_USB_ACTIVE_FN_RVA, 0u);
    p->usb1 = rd_prop_u32_idx(PROP_USB_ACTIVE_FN_RVA, 1u);
    p->off = rd_prop_u32(PROP_POWER_OFF_RVA);
    if (ready) {
        p->suspending = rd_prop_u32(PROP_SUSPENDING_RVA);
        p->save = rd_prop_u32(PROP_POWER_SAVE_RVA);
        p->jack = rd_prop_u32(PROP_USB_JACK_RVA);
    }
}

static int record_transition(int fd, int event, long elapsed, u32 reason,
                             const struct m1_props *p) {
    char line[160];
    int n = snprintf(line, sizeof(line), M2_PREFIX "%s %ld %u %u %u %u %u %u %u %u %u\n",
                     event == M1_PAUSE ? "SUSPEND_PAUSE" : "SUSPEND_RESUME",
                     elapsed, reason, p->off, p->suspending, p->save, p->mode, p->ee,
                     p->usb0, p->usb1, p->jack);
    if (n <= 0 || (size_t)n >= sizeof(line)) return 0;
#ifdef M3_5_BETA
    (void)emit_reserved(fd, line, M2_LOG_RESERVE);
    return 1;
#else
    return emit_reserved(fd, line, M2_LOG_RESERVE);
#endif
}

static int64_t millis(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) return -1;
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

#ifndef M2_REPLACE_BUILD
static int preview_start(int fd, long elapsed, struct m2_runtime *rt) {
    rt->registered = 0;
    if (payload_error) return emit_event(fd, M2_PREFIX "SND_ERR %ld %s 0\n",
                                         elapsed, payload_error);
    uint32_t detail = 0xffffffffu;
    int rc = m2_sound_upload(&snd_state, &snd_ops, payload, payload_len,
                             A1_SND_KIND_PREVIEW, 1, &detail);
    if (rc != M2_SND_OK)
        return emit_event(fd, M2_PREFIX "SND_ERR %ld %s %u\n", elapsed,
                          result_stage(rc), detail);
    rt->registered = 1;
    return emit_event(fd, M2_PREFIX "SND_UP %ld %u %u 0\n", elapsed,
                      payload_len, A1_SND_KIND_PREVIEW);
}

static int preview_trigger(int fd, long elapsed, struct m2_runtime *rt) {
    if (rt->play_active)
        (void)m2_sound_play(&snd_ops, A1_SND_KIND_PREVIEW, 0, 0);
    uint32_t status = m2_sound_play(&snd_ops, A1_SND_KIND_PREVIEW, 1, 1);
    rt->play_active = 1;
    rt->play_stop_at = elapsed + M2_PLAY_MS;
    ++rt->s2_logged;
    return emit_event(fd, M2_PREFIX "S2 %ld %u\n", elapsed, status);
}
#else
#ifndef M3_5_MENU
static int replace_start(int fd, long elapsed, struct m2_runtime *rt, int ready_start) {
#ifdef M3_SD_WAV
    if (!rt->wav_logged) {
        rt->wav_logged = 1;
        int logged;
        if (wav_result.status == M3_WAV_OK) {
            logged = emit_event(fd, M2_PREFIX "WAV_OK %ld %u %u %u %08x\n", elapsed,
                                wav_result.wav_bytes, wav_result.pcm_frames,
                                wav_result.payload_bytes, wav_result.hash32);
        } else {
            logged = emit_event(fd, M2_PREFIX "WAV_ERR %ld %s %u\n", elapsed,
                                m3_wav_stage_name(wav_result.status), wav_result.rc);
        }
        if (!logged) return 0;
    }
#endif
    const uint32_t sil = rd_prop_u32(A1_PROP_SILENT_MODE_RVA);
    const uint32_t sig = rd_prop_u32(A1_PROP_AUDIO_SIG_RVA);
    const uint32_t changed = !rt->cfg_valid ||
                             sil != rt->cfg_last_sil || sig != rt->cfg_last_sig;
    rt->cfg_sil = sil;
    rt->cfg_sig = sig;
    rt->cfg_valid = 1;
    if (changed) {
        if (rt->cfg_logged < M2_MAX_CFG_EVENTS) {
            if (!emit_event(fd, M2_PREFIX "CFG %ld %u %u\n", elapsed, sil, sig)) return 0;
            ++rt->cfg_logged;
        }
        rt->cfg_last_sil = sil;
        rt->cfg_last_sig = sig;
    } else if (ready_start && rt->cfg_logged == 0) {
        if (!emit_event(fd, M2_PREFIX "CFG %ld %u %u\n", elapsed, sil, sig)) return 0;
        ++rt->cfg_logged;
    }

#ifdef M3_SD_WAV
    if (wav_result.status != M3_WAV_OK) {
        rt->registered = 0;
        return 1;
    }
#endif

    /* Keep kind 3 registered for the whole active window: the camera itself
     * decides whether a shutter sound plays (audio signal / silent settings)
     * and re-registers the beep table when those settings change. CFG is
     * diagnostic only; never let a property guess suppress the replacement. */
    if (!rt->registered || changed || ready_start) {
        if (elapsed < rt->retry_at) return 1;
        if (payload_error) {
            if (!rt->err_logged) {
                rt->err_logged = 1;
                return emit_event(fd, M2_PREFIX "SND_ERR %ld %s 0\n",
                                  elapsed, payload_error);
            }
            return 1;
        }
        uint32_t detail = 0xffffffffu;
        int rc = m2_sound_stage(&snd_state, &snd_ops, payload, payload_len, &detail);
        for (size_t i = 0; rc == M2_SND_OK && i < M2_REPLACE_KIND_COUNT; ++i) {
            struct m2_sound_shape shape;
            memset(&shape, 0, sizeof(shape));
            shape.kind = replace_kinds[i].kind;
            shape.length = replace_kinds[i].length ? replace_kinds[i].length : payload_len;
            shape.priority = A1_SND_KASHA_PRIORITY;
            shape.format = A1_SND_FORMAT_F0;
            shape.continuous = replace_kinds[i].continuous;
            shape.loop = replace_kinds[i].loop;
            shape.first_length = replace_kinds[i].first_length;
            rc = m2_sound_register_shape(&snd_state, &snd_ops, &shape, 1u, &detail);
            if (rc == M2_SND_OK) rt->replace_touched = 1;
        }
        if (rc != M2_SND_OK) {
            rt->registered = 0;
            rt->retry_at = elapsed + M2_RETRY_MS;
            if (!rt->err_logged || changed) {
                rt->err_logged = 1;
                return emit_event(fd, M2_PREFIX "SND_ERR %ld %s %u\n", elapsed,
                                  result_stage(rc), detail);
            }
            return 1;
        }
        rt->err_logged = 0;
        rt->registered = 1;
        if (!emit_event(fd, M2_PREFIX "SND_UP %ld %u %u 0\n", elapsed,
                        payload_len, A1_SND_KIND_KASHA))
            return 0;
        return emit_event(fd, M2_PREFIX "SND_BURST %ld %u 0\n", elapsed,
                          (unsigned)M2_REPLACE_BURST_KINDS);
    }
    return 1;
}
#else /* M3_5_MENU */
static const char *m35_stage_name(int rc) {
    return m35_audio_stage_name(rc);
}

static int m35_prepare_menu(void) {
    m35_menu_available = 0u;
    if (!m35_hud_bound) return m35_hud_bind_error ? (int)m35_hud_bind_error : 1;
    if (!m35_hud_install()) {
        m35_hud_bind_error = 0x20u;
        return 0x20;
    }
    if (!m35_hud_select_key()) {
        m35_hud_bind_error = 0x30u;
        return 0x30;
    }
    m35_hud_bind_error = 0u;
    m35_menu_available = 1u;
    return 0;
}

static int m35_log_hud_status(int fd, long elapsed, struct m2_runtime *rt) {
    if (rt->m35_status_logged) return 1;
    rt->m35_status_logged = 1u;
    if (m35_hud_bind_error == 0x30u)
        return emit_event(fd, M2_PREFIX "KEY_ERR %ld 0\n", elapsed);
    if (m35_hud_bind_error) {
        const char *stage = m35_hud_bind_error == 0x20u ? "HOOK" : "BIND";
        return emit_event(fd, M2_PREFIX "HUD_ERR %ld %s %u\n", elapsed, stage,
                          m35_hud_bind_error);
    }
    return 1;
}

static int m35_idle_ok(void) {
    if (rd_prop_u32(PROP_SYSTEM_MODE_RVA) != 2u ||
        rd_prop_u32(PROP_SYSTEM_MODE_OPT_RVA) != 0u ||
        rd_prop_u32(PROP_EE_STATUS_RVA) != 1u) return 0;
    if (rd_prop_u32(PROP_PLAYBACK_STAT_RVA) || rd_prop_u32(PROP_PLAYBACK_TRANS_RVA) ||
        rd_prop_u32(PROP_AUTO_REV_STAT_RVA) || rd_prop_u32(PROP_WAIT_AUTO_REV_RVA))
        return 0;
    if (rd_prop_u32(PROP_SCREEN_TYPE_RVA) != 1u ||
        rd_prop_u32(PROP_SCREEN_ENLARGE_RVA) || rd_prop_u32(PROP_FOCUS_MAG_RVA))
        return 0;
    const uint32_t top = rd_prop_u32(PROP_TOP_SCREEN_ID_RVA);
    if (!(top == 0u || top == 1u || top == 2u || top == 8u || top == 9u || top == 0xau))
        return 0;
    if (rd_prop_u32_idx(PROP_USB_ACTIVE_FN_RVA, 0u) ||
        rd_prop_u32_idx(PROP_USB_ACTIVE_FN_RVA, 1u)) return 0;
    if (rd_prop_u32(PROP_STILL_SHOOT_STAT_RVA) != 0u) return 0;
    const uint32_t mstat = rd_prop_u32(PROP_MOVIE_REC_STAT_RVA);
    if (mstat != 0u && mstat != 4u) return 0;
    const uint32_t mstate = rd_prop_u32(PROP_MOVIE_REC_STATE_RVA);
    if (mstate != 0u && mstate != 2u) return 0;
    if (rd_prop_u32(PROP_BULB_STATE_RVA) != 0u) return 0;
    return 1;
}

static int m35_log_slots(int fd, long elapsed, struct m2_runtime *rt) {
    if (rt->wav_logged) return 1;
    rt->wav_logged = 1u;
    for (uint32_t i = 0; i < A1_M35_SLOT_COUNT; ++i) {
        const struct m35_slot *slot = &m35_slots.slot[i];
        int ok;
        if (slot->status == M3_WAV_OK) {
            ok = emit_event(fd, M2_PREFIX "SLOT_OK %ld %u %u %u %u %08x\n", elapsed,
                            i + 1u, slot->wav_bytes, slot->pcm_frames,
                            slot->payload_bytes, slot->hash32);
        } else {
            ok = emit_event(fd, M2_PREFIX "SLOT_ERR %ld %u %s %u\n", elapsed, i + 1u,
                            m3_wav_stage_name(slot->status), slot->rc);
        }
        if (!ok) return 0;
    }
    return 1;
}

static int m35_log_cfg(int fd, long elapsed, struct m2_runtime *rt, int ready_start) {
    const uint32_t sil = rd_prop_u32(A1_PROP_SILENT_MODE_RVA);
    const uint32_t sig = rd_prop_u32(A1_PROP_AUDIO_SIG_RVA);
    const uint32_t changed = !rt->cfg_valid ||
                             sil != rt->cfg_last_sil || sig != rt->cfg_last_sig;
    rt->cfg_sil = sil;
    rt->cfg_sig = sig;
    rt->cfg_valid = 1u;
    if (changed) {
        if (rt->cfg_logged < M2_MAX_CFG_EVENTS) {
            if (!emit_event(fd, M2_PREFIX "CFG %ld %u %u\n", elapsed, sil, sig)) return 0;
            ++rt->cfg_logged;
        }
        rt->cfg_last_sil = sil;
        rt->cfg_last_sig = sig;
    } else if (ready_start && rt->cfg_logged == 0) {
        if (!emit_event(fd, M2_PREFIX "CFG %ld %u %u\n", elapsed, sil, sig)) return 0;
        ++rt->cfg_logged;
    }
    return changed ? 2 : 1;
}

static int m35_replace_start(int fd, long elapsed, struct m2_runtime *rt,
                             int ready_start) {
    if (!m35_log_slots(fd, elapsed, rt)) return 0;
    if (!m35_log_hud_status(fd, elapsed, rt)) return 0;
    int cfg = m35_log_cfg(fd, elapsed, rt, ready_start);
    if (!cfg) return 0;
    const int changed = cfg == 2;
    if (!rt->registered || changed || ready_start) {
        if (elapsed < rt->retry_at) return 1;
        uint32_t detail = 0xffffffffu;
        int rc = m35_audio_apply(&m35_audio_state, &snd_ops, m35_menu_state.current,
                                 &m35_slots, m35_read_stock, NULL, &detail);
        if (rc != M2_SND_OK) {
            rt->registered = 0u;
            rt->retry_at = elapsed + M2_RETRY_MS;
            if (!rt->err_logged || changed) {
                rt->err_logged = 1u;
                return emit_event(fd, M2_PREFIX "SND_ERR %ld %s %u\n", elapsed,
                                  m35_stage_name(rc), detail);
            }
            return 1;
        }
        rt->err_logged = 0u;
        rt->registered = 1u;
        rt->replace_touched = 1u;
        if (m35_menu_state.current == 0u) {
            if (!emit_event(fd, M2_PREFIX "SND_STOCK %ld %u 0\n", elapsed,
                            (unsigned)M35_AUDIO_KIND_COUNT)) return 0;
        } else {
            uint32_t plen = m35_slots.slot[m35_menu_state.current - 1u].payload_bytes;
            if (!emit_event(fd, M2_PREFIX "SND_UP %ld %u %u 0\n", elapsed, plen,
                            A1_SND_KIND_KASHA)) return 0;
        }
        return emit_event(fd, M2_PREFIX "SND_BURST %ld %u 0\n", elapsed,
                          (unsigned)(M35_AUDIO_KIND_COUNT - 1u));
    }
    return 1;
}

static uint8_t m35_menu_ordinal(void) {
    if (m35_menu_state.current == 0u) return 0u;
    uint8_t ordinal = 0u;
    for (uint8_t slot = 1u; slot <= m35_menu_state.current; ++slot) {
        if (m35_menu_state.valid_mask & (1u << (unsigned)(slot - 1u))) ++ordinal;
    }
    return ordinal;
}

static int m35_process_menu(int fd, long elapsed, struct m2_runtime *rt) {
    if (!rt->life.ready || rt->life.paused_reason || !m35_menu_available) return 1;
    int s1 = 0, s2 = 0;
    const int key_ok = m35_hud_read_code(0x1f1u, &s1) == 0 &&
                       m35_hud_read_code(0x0a7u, &s2) == 0;
    int pressed = 0;
    if (m35_hud_read_key(&pressed) != 0) pressed = 0;
    const uint32_t route_out = rd_prop_u32(PROP_DISPLAY_OUTPUT_RVA);
    const uint32_t route_hdmi = rd_prop_u32(PROP_HDMI_CONNECT_RVA);
    const uint32_t route_evf = rd_prop_u32(PROP_EVF_SWITCH_RVA);
    const uint32_t route_tilt = rd_prop_u32(PROP_PANEL_TILT_RVA);
    int idle = key_ok && !s1 && !s2 && m35_idle_ok();
    if (m35_menu_state.open && m35_route_valid &&
        (route_out != m35_route_out || route_hdmi != m35_route_hdmi ||
         route_evf != m35_route_evf || route_tilt != m35_route_tilt)) {
        idle = 0;
    }
    struct m35_menu_action act = m35_menu_poll(&m35_menu_state, pressed, idle,
                                               (uint64_t)(elapsed > 0 ? elapsed : 0));
    if (act.kind == M35_MENU_ACT_SHOW) {
        m35_route_valid = 1u;
        m35_route_out = route_out;
        m35_route_hdmi = route_hdmi;
        m35_route_evf = route_evf;
        m35_route_tilt = route_tilt;
        m35_hud_show(m35_menu_ordinal(),
                     (uint8_t)m35_menu_valid_count(m35_menu_state.valid_mask));
    } else if (act.kind == M35_MENU_ACT_HIDE) {
        m35_route_valid = 0u;
        m35_hud_hide();
    } else if (act.kind == M35_MENU_ACT_SWITCH) {
        m35_route_valid = 1u;
        m35_route_out = route_out;
        m35_route_hdmi = route_hdmi;
        m35_route_evf = route_evf;
        m35_route_tilt = route_tilt;
        uint32_t detail = 0xffffffffu;
        int rc = m35_audio_apply(&m35_audio_state, &snd_ops, act.to, &m35_slots,
                                 m35_read_stock, NULL, &detail);
        if (rc == M2_SND_OK) {
            m35_menu_commit(&m35_menu_state, act.to, 1);
            rt->registered = 1u;
            rt->replace_touched = 1u;
            rt->err_logged = 0u;
            if (!emit_event(fd, M2_PREFIX "SEL %ld %u %u 0\n", elapsed, act.from,
                            act.to)) return 0;
            if (act.to == 0u) {
                if (!emit_event(fd, M2_PREFIX "SND_STOCK %ld %u 0\n", elapsed,
                                (unsigned)M35_AUDIO_KIND_COUNT)) return 0;
            } else {
                uint32_t plen = m35_slots.slot[act.to - 1u].payload_bytes;
                if (!emit_event(fd, M2_PREFIX "SND_UP %ld %u %u 0\n", elapsed, plen,
                                A1_SND_KIND_KASHA)) return 0;
            }
            if (!emit_event(fd, M2_PREFIX "SND_BURST %ld %u 0\n", elapsed,
                            (unsigned)(M35_AUDIO_KIND_COUNT - 1u))) return 0;
        } else {
            if (!emit_event(fd, M2_PREFIX "SEL %ld %u %u 1\n", elapsed, act.from,
                            act.to)) return 0;
            if (!emit_event(fd, M2_PREFIX "SND_ERR %ld %s %u\n", elapsed,
                            m35_stage_name(rc), detail)) return 0;
            if (rc == M35_AUDIO_ERR_ROLLBACK || !m35_audio_state.has_active) {
                rt->registered = 0u;
                rt->retry_at = elapsed + M2_RETRY_MS;
            }
        }
        m35_hud_show(m35_menu_ordinal(),
                     (uint8_t)m35_menu_valid_count(m35_menu_state.valid_mask));
    }
    return 1;
}

#ifdef M35_DIAG
static void m35_diag_tick(long elapsed, struct m2_runtime *rt) {
    if (!rt->life.ready || rt->life.paused_reason) return;
    if (!rt->diag_seen || elapsed < rt->diag_last_ms ||
        elapsed - rt->diag_last_ms >= M35_DIAG_SAMPLE_MS) {
        int32_t cur[M35_DIAG_FIELD_COUNT];
        m35_diag_read(g_env.appfw_base, cur);
        if (!rt->diag_seen || cur[0] != rt->diag_focal) rt->diag_hud_dirty = 1u;
        rt->diag_focal = cur[0];
        rt->diag_seen = 1u;
        rt->diag_last_ms = elapsed;
    }
    if (m35_menu_state.open) {
        rt->diag_hud_dirty = 1u;
    } else if (rt->diag_hud_dirty) {
        m35_hud_show_diag(rt->diag_focal);
        rt->diag_hud_dirty = 0u;
    }
}
#endif
#endif /* M3_5_MENU */
#endif

static int sound_start(int fd, long elapsed, struct m2_runtime *rt, int ready_start) {
#if defined(M3_5_MENU)
    return m35_replace_start(fd, elapsed, rt, ready_start);
#elif defined(M2_REPLACE_BUILD)
    return replace_start(fd, elapsed, rt, ready_start);
#else
    (void)ready_start;
    return preview_start(fd, elapsed, rt);
#endif
}

static void sound_pause(struct m2_runtime *rt) {
    if (rt->play_active) {
#ifndef M2_REPLACE_BUILD
        (void)m2_sound_play(&snd_ops, A1_SND_KIND_PREVIEW, 0, 0);
#endif
        rt->play_active = 0;
    }
#if defined(M3_5_MENU)
    m35_menu_dismiss(&m35_menu_state);
    m35_hud_hide();
    (void)m35_hud_teardown();
    m35_audio_pause(&m35_audio_state, &snd_ops);
    m35_menu_available = 0u;
    rt->registered = 0;
    rt->replace_touched = 0;
#elif defined(M2_REPLACE_BUILD)
    if (rt->registered || rt->replace_touched) {
        (void)replace_disable_range(0);
        rt->registered = 0;
        rt->replace_touched = 0;
    }
#else
    if (rt->registered) {
        (void)m2_sound_disable(&snd_ops, &snd_state, A1_SND_KIND_PREVIEW);
    }
#endif
    (void)m2_sound_release_cp(&snd_state, &snd_ops);
    rt->registered = 0;
}

#ifndef M3_5_BETA
static int sound_cleanup(int fd, long elapsed, struct m2_runtime *rt) {
    if (!rt->life.ready) return 1;
    if (rt->play_active) {
#ifndef M2_REPLACE_BUILD
        (void)m2_sound_play(&snd_ops, A1_SND_KIND_PREVIEW, 0, 0);
#endif
        rt->play_active = 0;
    }
#if defined(M3_5_MENU)
    m35_menu_dismiss(&m35_menu_state);
    m35_hud_hide();
    (void)m35_hud_teardown();
    m35_menu_available = 0u;
    uint32_t detail = 0xffffffffu;
    int rc = m35_audio_shutdown(&m35_audio_state, &snd_ops, m35_read_stock, NULL, &detail);
    uint32_t status = 0u;
    if (rc != M2_SND_OK) {
        if (!emit_event(fd, M2_PREFIX "SND_ERR %ld %s %u\n", elapsed, m35_stage_name(rc),
                        detail)) return 0;
        status = detail ? detail : 1u;
    }
    rt->registered = 0u;
    rt->replace_touched = 0u;
    return emit_event(fd, M2_PREFIX "SND_DOWN %ld %u\n", elapsed, status);
#elif defined(M2_REPLACE_BUILD)
    uint32_t status = 0;
    if (rt->registered) {
        if (!load_stock()) {
            if (!emit_event(fd, M2_PREFIX "SND_ERR %ld STOCK 0\n", elapsed)) return 0;
            status = replace_disable_range(0);
            if (status == 0u) (void)m2_sound_release_cp(&snd_state, &snd_ops);
            else m2_sound_forget_cp(&snd_state);
            rt->registered = 0;
            rt->replace_touched = 0;
            return emit_event(fd, M2_PREFIX "SND_DOWN %ld %u\n", elapsed, status);
        }
        uint32_t detail = 0xffffffffu;
        int rc = m2_sound_upload(&snd_state, &snd_ops, stock_buffer, stock_len,
                                 A1_SND_KIND_KASHA, 1, &detail);
        if (rc != M2_SND_OK) {
            if (!emit_event(fd, M2_PREFIX "SND_ERR %ld %s %u\n", elapsed,
                            result_stage(rc), detail)) return 0;
            status = detail;
            uint32_t ds = replace_disable_range(0);
            if (status == 0u) status = ds;
            if (ds == 0u) (void)m2_sound_release_cp(&snd_state, &snd_ops);
            else m2_sound_forget_cp(&snd_state);
        } else {
            /* Kind 3 is stock again in the retained CP buffer; burst kinds
             * stay disabled until the next cold boot/restart reloads stock. */
            uint32_t ds = replace_disable_range(1);
            if (ds != 0u) status = ds;
        }
        rt->registered = 0;
        rt->replace_touched = 0;
    } else if (rt->replace_touched) {
        status = replace_disable_range(0);
        if (status == 0u) (void)m2_sound_release_cp(&snd_state, &snd_ops);
        else m2_sound_forget_cp(&snd_state);
        rt->replace_touched = 0;
    } else if (snd_state.cp_valid) {
        (void)m2_sound_release_cp(&snd_state, &snd_ops);
    }
    return emit_event(fd, M2_PREFIX "SND_DOWN %ld %u\n", elapsed, status);
#else
    uint32_t status = 0;
    if (rt->registered) {
        status = m2_sound_disable(&snd_ops, &snd_state, A1_SND_KIND_PREVIEW);
        if (status == 0u) (void)m2_sound_release_cp(&snd_state, &snd_ops);
        else m2_sound_forget_cp(&snd_state);
        rt->registered = 0;
    } else if (snd_state.cp_valid) {
        (void)m2_sound_release_cp(&snd_state, &snd_ops);
    }
    return emit_event(fd, M2_PREFIX "SND_DOWN %ld %u\n", elapsed, status);
#endif
}
#endif /* !M3_5_BETA */

static void *observe(void *arg) {
    const struct session *s = arg;
    const int fd = s->fd;
    if (!wait_for_loader(s)) {
        close(fd);
        return NULL;
    }
    const char *failure = bind_app();
    if (failure) {
        finish(fd, failure, 0);
        return NULL;
    }
    typedef uint32_t (*mounts_fn)(void);
    mounts_fn mounted = (mounts_fn)dlsym(RTLD_DEFAULT, "Fsys_GetMountDrives");
    uint32_t mounted_mask = mounted ? mounted() : 0u;
    if (!mounted || !(mounted_mask & (1u << (s->drive - 'A')))) {
        finish(fd, "MEDIA", 0);
        return NULL;
    }
#ifndef M2_REPLACE_BUILD
    if (!bind_keys()) {
        finish(fd, "KEYS", 0);
        return NULL;
    }
#endif
#ifdef M3_SD_WAV
    (void)prepare_payload(s->drive, mounted_mask);
    payload_error = NULL;
#else
    payload_error = prepare_payload();
#endif
#ifdef M3_5_MENU
    (void)payload_error;
    m35_hud_bound = 0u;
    m35_menu_available = 0u;
    m35_hud_bind_error = 0u;
    int hud_rc = m35_hud_bind(g_env.appfw_base);
    if (hud_rc == 0) m35_hud_bound = 1u;
    else m35_hud_bind_error = (uint32_t)hud_rc;
#endif

    struct m2_runtime rt;
    memset(&rt, 0, sizeof(rt));
    rt.retry_at = 0;
    int64_t start = millis();
    long elapsed = 0;
    for (;;) {
        int64_t now = millis();
        if (start < 0 || now < start || now - start < elapsed) {
            finish(fd, "CLOCK", elapsed);
            break;
        }
        elapsed = (long)(now - start);
#ifndef M3_5_BETA
        if (elapsed >= M2_WINDOW_MS) {
            if (rt.life.ready && !sound_cleanup(fd, elapsed, &rt)) {
                finish(fd, "LOG_FULL", elapsed);
                break;
            }
            finish(fd, !rt.life.ready ? "NOT_READY" : "WINDOW", elapsed);
            break;
        }
#endif

        struct m1_props props = {0};
        sample_props(&props, rt.life.ready);
        u32 reason = 0;
        int event = m1_tick(&rt.life, &props, &reason);
        if (event == M1_INVALID) {
            finish(fd, "PROPERTY", elapsed);
            break;
        }
        if (event == M1_READY) {
            start = now;
            elapsed = 0;
            if (!emit_event(fd, M2_PREFIX "READY 0\n")) {
                finish(fd, "LOG_FULL", 0);
                break;
            }
#ifdef M3_5_MENU
            (void)m35_prepare_menu();
#endif
#ifdef M35_DIAG
            rt.diag_seen = 0u;
            rt.diag_hud_dirty = 1u;
#endif
            if (!sound_start(fd, elapsed, &rt, 1)) {
                finish(fd, "LOG_FULL", elapsed);
                break;
            }
#ifndef M2_REPLACE_BUILD
            rt.prev_s2 = read_s2();
#else
            rt.prev_s2 = 0;
#endif
            rt.last_s2_ms = -1000000;
        } else if (event == M1_PAUSE || event == M1_RESUME) {
            if (!record_transition(fd, event, elapsed, reason, &props)) {
                finish(fd, "LOG_FULL", elapsed);
                break;
            }
            if (event == M1_PAUSE) {
                sound_pause(&rt);
            } else {
#ifdef M3_5_MENU
                (void)m35_prepare_menu();
#endif
#ifdef M35_DIAG
                rt.diag_last_ms = elapsed - M35_DIAG_SAMPLE_MS;
                rt.diag_hud_dirty = 1u;
#endif
                if (!sound_start(fd, elapsed, &rt, 0)) {
                    finish(fd, "LOG_FULL", elapsed);
                    break;
                }
#ifndef M2_REPLACE_BUILD
                rt.prev_s2 = read_s2();
#else
                rt.prev_s2 = 0;
#endif
            }
#ifndef M3_5_BETA
            if (event == M1_RESUME && rt.life.pairs >= M1_MAX_PAIRS) {
                if (!sound_cleanup(fd, elapsed, &rt)) {
                    finish(fd, "LOG_FULL", elapsed);
                    break;
                }
                finish(fd, "LIMIT", elapsed);
                break;
            }
#endif
        }
#ifndef M2_REPLACE_BUILD
        if (rt.life.ready && !rt.life.paused_reason) {
            const uint32_t s2 = read_s2();
            const int pressed = s2 == 1u;
            const int was = rt.prev_s2 == 1u;
            if (pressed && !was && rt.s2_logged < M2_MAX_S2_EVENTS &&
                elapsed - rt.last_s2_ms >= M2_S2_DEBOUNCE_MS) {
                rt.last_s2_ms = elapsed;
                if (!preview_trigger(fd, elapsed, &rt)) {
                    finish(fd, "LOG_FULL", elapsed);
                    break;
                }
            }
            rt.prev_s2 = s2;
            if (rt.play_active && elapsed >= rt.play_stop_at) {
                (void)m2_sound_play(&snd_ops, A1_SND_KIND_PREVIEW, 0, 0);
                rt.play_active = 0;
            }
        }
#else
        if (rt.life.ready && !rt.life.paused_reason) {
#if defined(M3_5_MENU)
            if (!m35_replace_start(fd, elapsed, &rt, 0) ||
                !m35_process_menu(fd, elapsed, &rt)) {
                finish(fd, "LOG_FULL", elapsed);
                break;
            }
#ifdef M35_DIAG
            m35_diag_tick(elapsed, &rt);
#endif
#else
            if (!replace_start(fd, elapsed, &rt, 0)) {
                finish(fd, "LOG_FULL", elapsed);
                break;
            }
#endif
        }
#endif
        if (!wait_ns((rt.life.ready ? AP_POLL_MS : M1_START_POLL_MS) * 1000000L)) {
            finish(fd, "INTERRUPTED", elapsed);
            break;
        }
    }
    return NULL;
}

#ifndef M1_HOST_SIM
#define M2_INIT __attribute__((constructor))
M2_INIT
static void m2_start(void) {
    if (!expected_process()) return;
    off_t size;
    int marker = ram_file(marker_path, O_RDONLY, &size);
    if (marker < 0) return;
    char drive[2];
    ssize_t n = read(marker, drive, sizeof(drive));
    close(marker);
    if (size != 2 || n != 2) return;

    int fd = ram_file(log_path, O_RDWR | O_APPEND, &size);
    if (fd < 0) return;
    char tail[sizeof("CARDLOAD_DRIVE A:\n") - 1];
    if (size < (off_t)sizeof(tail) || size > 512 ||
        pread(fd, tail, sizeof(tail), size - (off_t)sizeof(tail)) != (ssize_t)sizeof(tail) ||
        !m1_drive(drive, sizeof(drive), tail, sizeof(tail))) {
        close(fd);
        return;
    }
    char start[] = M2_PREFIX "START A\n";
    start[sizeof(start) - 3] = drive[0];
    if (!emit_reserved(fd, start, M2_LOG_RESERVE)) {
        close(fd);
        return;
    }
    current = (struct session){fd, drive[0], size + (off_t)sizeof(start) - 1};
    pthread_attr_t attr;
    pthread_t tid;
    if (pthread_attr_init(&attr)) {
        finish(fd, "THREAD", 0);
        return;
    }
    int error = pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if (!error) error = pthread_create(&tid, &attr, observe, &current);
    pthread_attr_destroy(&attr);
    if (error) finish(fd, "THREAD", 0);
}
#endif
