#include "boot_keys.h"
#include "board_api.h"

#define KEY_SAMPLE_MS        5u
#define KEY_DEBOUNCE_SAMPLES 4u
#define POWER_LONG_MS        2000u
#define EVENT_QUEUE_SIZE     8u

typedef struct {
    bool stable;
    uint8_t count;
} boot_key_state_t;

static boot_key_state_t left_key;
static boot_key_state_t right_key;
static boot_key_state_t middle_key;
static boot_key_state_t power_key;

static uint32_t last_sample_ms;
static bool middle_ignore;
static bool power_ignore;
static bool power_held;
static bool power_long_sent;
static uint32_t power_press_ms;

static boot_key_event_t event_queue[EVENT_QUEUE_SIZE];
static uint8_t event_head;
static uint8_t event_tail;
static uint8_t event_count;

static void push_event(boot_key_event_t event) {
    if (event_count >= EVENT_QUEUE_SIZE) {
        return;
    }
    event_queue[event_tail] = event;
    event_tail = (uint8_t)((event_tail + 1u) % EVENT_QUEUE_SIZE);
    event_count++;
}

static bool key_update(boot_key_state_t *key, bool raw) {
    if (raw != key->stable) {
        if (key->count < KEY_DEBOUNCE_SAMPLES) {
            key->count++;
        }
        if (key->count >= KEY_DEBOUNCE_SAMPLES) {
            key->stable = raw;
            key->count = 0;
            return raw;
        }
    } else {
        key->count = 0;
    }
    return false;
}

void boot_keys_init(void) {
    left_key.stable = board_encoder_left_down();
    right_key.stable = board_encoder_right_down();
    middle_key.stable = board_encoder_key_down();
    power_key.stable = board_power_key_down();
    left_key.count = 0;
    right_key.count = 0;
    middle_key.count = 0;
    power_key.count = 0;

    /* 进 UF2 时中键/电源键可能仍被按着，先忽略到松开，避免立刻确认或关机 */
    middle_ignore = middle_key.stable;
    power_ignore = power_key.stable;
    power_held = false;
    power_long_sent = false;
    power_press_ms = 0;

    event_head = 0;
    event_tail = 0;
    event_count = 0;
    last_sample_ms = board_millis();
}

void boot_keys_poll(void) {
    uint32_t now = board_millis();
    bool left_raw;
    bool right_raw;
    bool middle_raw;
    bool power_raw;
    bool left_edge;
    bool right_edge;
    bool middle_edge;
    bool power_edge;
    bool power_was_stable;

    if ((now - last_sample_ms) < KEY_SAMPLE_MS) {
        return;
    }
    last_sample_ms = now;

    left_raw = board_encoder_left_down();
    right_raw = board_encoder_right_down();
    middle_raw = board_encoder_key_down();
    power_raw = board_power_key_down();

    left_edge = key_update(&left_key, left_raw);
    right_edge = key_update(&right_key, right_raw);
    middle_edge = key_update(&middle_key, middle_raw);
    power_was_stable = power_key.stable;
    power_edge = key_update(&power_key, power_raw);

    if (middle_ignore && !middle_key.stable) {
        middle_ignore = false;
    }
    if (power_ignore && !power_key.stable) {
        power_ignore = false;
    }

    if (middle_ignore) {
        middle_edge = false;
    }

    if (left_edge && !right_key.stable && !right_raw) {
        push_event(BOOT_KEY_LEFT);
    }
    if (right_edge && !left_key.stable && !left_raw) {
        push_event(BOOT_KEY_RIGHT);
    }
    if (middle_edge) {
        push_event(BOOT_KEY_MIDDLE);
    }

    if (power_edge && !power_ignore) {
        power_held = true;
        power_long_sent = false;
        power_press_ms = now;
    }

    if (power_held && !power_long_sent && (now - power_press_ms) >= POWER_LONG_MS) {
        power_long_sent = true;
        push_event(BOOT_KEY_POWER_LONG);
    }

    if (power_was_stable && !power_key.stable) {
        if (power_held && !power_long_sent && !power_ignore) {
            push_event(BOOT_KEY_POWER_CLICK);
        }
        power_held = false;
    }
}

boot_key_event_t boot_keys_get_event(void) {
    boot_key_event_t event;

    if (event_count == 0) {
        return BOOT_KEY_NONE;
    }
    event = event_queue[event_head];
    event_head = (uint8_t)((event_head + 1u) % EVENT_QUEUE_SIZE);
    event_count--;
    return event;
}
