#ifndef A1_SOUND_M35_HUD_H
#define A1_SOUND_M35_HUD_H

#include <stdint.h>

/* Returns 0 when the appFw/libObj HUD ABI fingerprints match. */
int m35_hud_bind(uintptr_t appfw_base);

/* Install the drawFramebuffer GOT hook (once per active window). */
int m35_hud_install(void);

void m35_hud_show(uint8_t candidate, uint8_t valid_count);
void m35_hud_hide(void);
#ifdef M35_DIAG
/* Sticky read-only focal readout (raw model value, displayed as value/10 mm). */
void m35_hud_show_diag(int32_t current_focal_x10);
#endif
int m35_hud_teardown(void);

/* Select the first C1..C4 assigned to "not set" (0x506). Returns 1 on
 * success, 0 when no unassigned C key is available. */
int m35_hud_select_key(void);

/* Read the selected key; returns 0 and sets *pressed to 0/1. */
int m35_hud_read_key(int *pressed);

/* Read an arbitrary physical key code (e.g. S1/S2) through the same cache. */
int m35_hud_read_code(uint32_t code, int *pressed);

#endif
