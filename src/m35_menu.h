#ifndef A1_SOUND_M35_MENU_H
#define A1_SOUND_M35_MENU_H

#include <stdint.h>

#define M35_MENU_TIMEOUT_MS 3000u
#define M35_MENU_DEBOUNCE_MS 150u
#define M35_MENU_LONG_MS 1500u
#define M35_MENU_SLOT_COUNT 4u

enum m35_menu_action_kind {
    M35_MENU_ACT_NONE = 0,
    M35_MENU_ACT_SHOW = 1,
    M35_MENU_ACT_SWITCH = 2,
    M35_MENU_ACT_HIDE = 3,
};

struct m35_menu_action {
    uint32_t kind;
    uint8_t from;
    uint8_t to;
};

struct m35_menu {
    uint32_t valid_mask; /* bit n = custom slot n+1 valid */
    uint8_t current;     /* 0 = stock, 1..4 = custom slot */
    uint8_t open;
    uint8_t key_down;
    uint8_t press_long;
    uint8_t have_last_press;
    uint64_t press_start_ms;
    uint64_t last_press_ms;
    uint64_t hide_at_ms;
};

void m35_menu_init(struct m35_menu *menu, uint32_t valid_mask);
uint32_t m35_menu_valid_count(uint32_t valid_mask);
uint8_t m35_menu_first_candidate(uint32_t valid_mask);
uint8_t m35_menu_next_candidate(uint32_t valid_mask, uint8_t current);

/* Feed one poll sample. Short press while closed opens the menu (SHOW, no
 * sound change); short press while open advances to the next candidate
 * (SWITCH) or refreshes (SHOW) when the candidate ring has one entry. A
 * switch is committed by the caller after applying it. */
struct m35_menu_action m35_menu_poll(struct m35_menu *menu, int key_pressed,
                                     int idle_ok, uint64_t now_ms);
void m35_menu_commit(struct m35_menu *menu, uint8_t target, int ok);
void m35_menu_dismiss(struct m35_menu *menu);

#endif
