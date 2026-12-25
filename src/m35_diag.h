#ifndef A1_SOUND_M35_DIAG_H
#define A1_SOUND_M35_DIAG_H

#include <stdint.h>

#define M35_DIAG_FIELD_COUNT 11u
#define M35_DIAG_SAMPLE_MS 50

/* Read-only appFw model_data int32 slots; field 0 drives the focal HUD. */
extern const uint32_t m35_diag_rva[M35_DIAG_FIELD_COUNT];

void m35_diag_read(uintptr_t appfw_base, int32_t *out);

#endif
