#include "m35_menu.h"

#include <string.h>

static int slot_valid(uint32_t mask, uint8_t candidate) {
    return candidate >= 1u && candidate <= M35_MENU_SLOT_COUNT &&
           (mask & (1u << (unsigned)(candidate - 1u)));
}

uint32_t m35_menu_valid_count(uint32_t valid_mask) {
    uint32_t count = 0u;
    for (uint8_t i = 0; i < M35_MENU_SLOT_COUNT; ++i) {
        if (valid_mask & (1u << i)) ++count;
    }
    return count;
}

uint8_t m35_menu_first_candidate(uint32_t valid_mask) {
    for (uint8_t i = 0; i < M35_MENU_SLOT_COUNT; ++i) {
        if (valid_mask & (1u << i)) return (uint8_t)(i + 1u);
    }
    return 0u;
}

uint8_t m35_menu_next_candidate(uint32_t valid_mask, uint8_t current) {
    if ((valid_mask & 0x0fu) == 0u) return 0u;
    if (slot_valid(valid_mask, current)) {
        for (uint8_t step = 1u; step <= M35_MENU_SLOT_COUNT; ++step) {
            uint8_t candidate = current + step;
            if (candidate <= M35_MENU_SLOT_COUNT) {
                if (slot_valid(valid_mask, candidate)) return candidate;
            } else if (candidate == M35_MENU_SLOT_COUNT + 1u) {
                return 0u;
            } else {
                uint8_t wrapped = (uint8_t)(candidate - M35_MENU_SLOT_COUNT - 1u);
                if (slot_valid(valid_mask, wrapped)) return wrapped;
            }
        }
        return 0u;
    }
    if (current == 0u) return m35_menu_first_candidate(valid_mask);
    for (uint8_t i = 0; i < M35_MENU_SLOT_COUNT; ++i) {
        if (valid_mask & (1u << i)) return (uint8_t)(i + 1u);
    }
    return 0u;
}

void m35_menu_init(struct m35_menu *menu, uint32_t valid_mask) {
    if (!menu) return;
    memset(menu, 0, sizeof(*menu));
    menu->valid_mask = valid_mask & 0x0fu;
    menu->current = m35_menu_first_candidate(menu->valid_mask);
}

void m35_menu_commit(struct m35_menu *menu, uint8_t target, int ok) {
    if (!menu || !ok) return;
    if (target == 0u || slot_valid(menu->valid_mask, target)) menu->current = target;
}

void m35_menu_dismiss(struct m35_menu *menu) {
    if (!menu) return;
    menu->open = 0u;
    menu->key_down = 0u;
    menu->press_long = 0u;
    menu->have_last_press = 0u;
    menu->hide_at_ms = 0u;
}

struct m35_menu_action m35_menu_poll(struct m35_menu *menu, int key_pressed,
                                     int idle_ok, uint64_t now_ms) {
    struct m35_menu_action action = { M35_MENU_ACT_NONE, 0u, 0u };
    if (!menu) return action;

    if (!idle_ok) {
        menu->key_down = 0u;
        menu->press_long = 0u;
        menu->have_last_press = 0u;
        if (menu->open) {
            menu->open = 0u;
            action.kind = M35_MENU_ACT_HIDE;
        }
        return action;
    }

    if (key_pressed) {
        if (!menu->key_down) {
            menu->key_down = 1u;
            menu->press_long = 0u;
            menu->press_start_ms = now_ms;
        } else if (!menu->press_long &&
                   now_ms >= menu->press_start_ms &&
                   now_ms - menu->press_start_ms >= M35_MENU_LONG_MS) {
            menu->press_long = 1u;
        }
    } else if (menu->key_down) {
        const uint64_t held = now_ms >= menu->press_start_ms
                                  ? now_ms - menu->press_start_ms
                                  : 0u;
        const int long_press = menu->press_long || held > M35_MENU_LONG_MS;
        menu->key_down = 0u;
        menu->press_long = 0u;
        if (!long_press &&
            (!menu->have_last_press ||
             now_ms >= menu->last_press_ms + M35_MENU_DEBOUNCE_MS)) {
            menu->have_last_press = 1u;
            menu->last_press_ms = now_ms;
            menu->hide_at_ms = now_ms + M35_MENU_TIMEOUT_MS;
            action.from = menu->current;
            action.to = menu->current;
            if (!menu->open) {
                menu->open = 1u;
                action.kind = M35_MENU_ACT_SHOW;
            } else {
                const uint8_t next = m35_menu_next_candidate(menu->valid_mask, menu->current);
                if (next != menu->current) {
                    action.kind = M35_MENU_ACT_SWITCH;
                    action.to = next;
                } else {
                    action.kind = M35_MENU_ACT_SHOW;
                }
            }
            return action;
        }
    }

    if (menu->open && now_ms >= menu->hide_at_ms) {
        menu->open = 0u;
        action.kind = M35_MENU_ACT_HIDE;
    }
    return action;
}
