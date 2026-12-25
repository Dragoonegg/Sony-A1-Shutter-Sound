#include "m35_diag.h"

#include <string.h>

const uint32_t m35_diag_rva[M35_DIAG_FIELD_COUNT] = {
    0x728df30u, /* zoom_focal_length_current */
    0x728df50u, /* zoom_focal_length_current_35mm */
    0x728df70u, /* zoom_focal_length_min */
    0x728df90u, /* zoom_focal_length_max */
    0x72d9080u, /* current_zoom_focal_length */
    0x72d90a0u, /* current_zoom_focal_length_denominator */
    0x72d90c0u, /* current_zoom_focal_length_numerator */
    0x72dc438u, /* zoom_position */
    0x72dc468u, /* zoom_position_16bit */
    0x728dfb0u, /* zoom_magnification_current */
    0x728e050u, /* zoom_exe_state */
};

void m35_diag_read(uintptr_t appfw_base, int32_t *out) {
    if (!out) return;
    for (uint32_t i = 0; i < M35_DIAG_FIELD_COUNT; ++i) {
        uint32_t raw = 0xffffffffu;
        if (appfw_base) memcpy(&raw, (const void *)(appfw_base + m35_diag_rva[i]), sizeof(raw));
        out[i] = (int32_t)raw;
    }
}
