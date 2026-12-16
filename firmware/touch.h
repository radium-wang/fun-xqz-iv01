#ifndef XQZ_TOUCH_H
#define XQZ_TOUCH_H

#include "auto_display.h"
#include <stddef.h>
#include <stdint.h>

/* Automatically detect a verified FocalTech 3-byte header + 6-byte contact panel.
 * The board owns the address, power sequencing and bounded bus transactions.
 * read returns the exact number of bytes received, or zero on failure. */
struct xqz_touch_panel {
    void *bus;
    size_t (*read)(void *bus, uint8_t reg, uint8_t *dst, size_t count);
    uint8_t expected_id;
    uint16_t max_x, max_y; /* Inclusive raw coordinate limits before swapping. */
    bool swap_xy, invert_x, invert_y;
};

struct xqz_touch_state {
    uint16_t x, y;
    uint8_t id;
    bool down, release_pending;
};

/* Dedicated USB HID interface, single finger, no report ID. */
enum { XQZ_TOUCH_BYTES = 5, XQZ_TOUCH_MAX = 32767 };
static const uint8_t xqz_touch_descriptor[] = {
    0x05, 0x0d, 0x09, 0x04, 0xa1, 0x01, /* Digitizers / Touch Screen */
    0x09, 0x22, 0xa1, 0x02,             /* Finger, logical collection */
    0x15, 0x00, 0x25, 0x01,
    0x75, 0x01, 0x95, 0x02,
    0x09, 0x42, 0x09, 0x32, 0x81, 0x02, /* Tip Switch, In Range */
    0x75, 0x06, 0x95, 0x01, 0x81, 0x03, /* Padding */
    0x05, 0x01, 0x09, 0x30, 0x09, 0x31, /* Desktop X, Y */
    0x26, 0xff, 0x7f, 0x75, 0x10, 0x95, 0x02, 0x81, 0x02,
    0xc0, 0xc0
};

static inline bool xqz_touch_available(const struct xqz_touch_panel *panel)
{
    uint8_t id = 0;
    return panel && panel->read && panel->expected_id && panel->expected_id != 0xff &&
           panel->max_x && panel->max_x <= 4095 &&
           panel->max_y && panel->max_y <= 4095 &&
           panel->read(panel->bus, 0xa3, &id, 1) == 1 && id == panel->expected_id;
}

static inline uint16_t xqz_touch_scale(uint16_t raw, uint16_t max)
{
    return (uint16_t)(((uint32_t)raw * XQZ_TOUCH_MAX + max / 2u) / max);
}

static inline bool xqz_touch_sample(const struct xqz_touch_panel *panel,
                                    struct xqz_touch_state *out)
{
    uint8_t frame[9] = {0};
    if (!xqz_touch_available(panel) ||
        panel->read(panel->bus, 0x00, frame, sizeof frame) != sizeof frame)
        return false;

    /* Accept exactly one down/contact point in normal mode. Reject reserved
     * events, invalid IDs and multi-finger frames instead of guessing. */
    const unsigned event = frame[3] >> 6;
    const uint8_t id = frame[5] >> 4;
    if ((frame[0] & 0x70) || frame[2] != 1 || (frame[3] & 0x30) ||
        (event != 0 && event != 2) || id == 0x0f)
        return false;

    const uint16_t x = ((frame[3] & 15u) << 8) | frame[4];
    const uint16_t y = ((frame[5] & 15u) << 8) | frame[6];
    if (x > panel->max_x || y > panel->max_y)
        return false;

    const uint16_t sx = xqz_touch_scale(x, panel->max_x);
    const uint16_t sy = xqz_touch_scale(y, panel->max_y);
    out->x = panel->swap_xy ? sy : sx;
    out->y = panel->swap_xy ? sx : sy;
    if (panel->invert_x) out->x = XQZ_TOUCH_MAX - out->x;
    if (panel->invert_y) out->y = XQZ_TOUCH_MAX - out->y;
    out->id = id;
    out->down = true;
    out->release_pending = false;
    return true;
}

/* Copy the 5-byte input report synchronously into the USB transmit queue.
 * Return false if the queue cannot accept it yet. */
typedef bool (*xqz_touch_enqueue)(void *usb, const uint8_t report[XQZ_TOUCH_BYTES]);

/* Call periodically even without a touch IRQ. Zero-init state per USB session.
 * Touch never changes the display request. A pending up event takes priority. */
static inline void xqz_touch_poll(struct xqz_touch_state *state,
                                  const struct xqz_touch_panel *panel,
                                  enum xqz_request display,
                                  xqz_touch_enqueue enqueue, void *usb)
{
    struct xqz_touch_state next = {0};
    if (state->release_pending || display != XQZ_DISPLAY ||
        !xqz_touch_sample(panel, &next) || (state->down && next.id != state->id)) {
        if (!state->down) return;
        state->release_pending = true;
        next = (struct xqz_touch_state){.x = state->x, .y = state->y};
    } else if (state->down && state->x == next.x && state->y == next.y) {
        return;
    }

    const uint8_t report[XQZ_TOUCH_BYTES] = {
        next.down ? 3 : 0,
        (uint8_t)next.x, (uint8_t)(next.x >> 8),
        (uint8_t)next.y, (uint8_t)(next.y >> 8)
    };
    if (enqueue && enqueue(usb, report))
        *state = next;
}

#endif
