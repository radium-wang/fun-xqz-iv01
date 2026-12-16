#ifndef XQZ_MONITOR_H
#define XQZ_MONITOR_H

#include "touch.h"

/* Owned by the platform. Run the existing PD, audio, panel timing, switch
 * and protection tasks before each tick. No USB show timer drives this path. */
struct xqz_board {
    void *context;
    void (*request)(void *context, enum xqz_request target);
    const struct xqz_touch_panel *panel;
    xqz_touch_enqueue send;
};

/* Zero-initialize when the board is powered up. */
struct xqz_monitor {
    enum xqz_request target;
    struct xqz_touch_state finger;
    const struct xqz_touch_panel *detected;
};

/* Call before enumeration, once per USB session. Return the length of the
 * touch report descriptor, or zero to keep the ordinary display interface. */
static inline size_t xqz_usb_start(struct xqz_monitor *m, const struct xqz_board *b)
{
    m->finger = (struct xqz_touch_state){0};
    m->detected = b->send && xqz_touch_available(b->panel) ? b->panel : NULL;
    return m->detected ? sizeof xqz_touch_descriptor : 0;
}

/* Step from a fresh board snapshot. The existing display driver implements
 * requests asynchronously and invalidates stale video on each path change.
 * The board samples panel_ready independently of the requested target. */
static inline void xqz_tick(struct xqz_monitor *m, const struct xqz_board *b,
                            struct xqz_inputs in, bool panel_ready)
{
    const enum xqz_request next = xqz_next(m->target, in);
    if (m->target != next) {
        m->target = next;
        b->request(b->context, next);
    }
    xqz_touch_poll(&m->finger, m->detected,
                   panel_ready ? next : XQZ_OFF, b->send, b->context);
    if (!in.input_attached) {
        m->detected = NULL;
        m->finger = (struct xqz_touch_state){0};
    }
}

#endif
