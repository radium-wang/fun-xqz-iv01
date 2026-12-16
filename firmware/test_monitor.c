#include "monitor.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct mock {
    bool responding;
    unsigned transitions, samples, reports;
    enum xqz_request last;
    uint8_t tip;
};

static void display(void *ctx, enum xqz_request target)
{
    struct mock *board = ctx;
    assert(target != board->last);
    board->last = target;
    ++board->transitions;
}

static size_t read_reg(void *ctx, uint8_t reg, uint8_t *dst, size_t count)
{
    struct mock *board = ctx;
    ++board->samples;
    if (!board->responding) return 0;
    if (reg == 0xa3 && count == 1) {
        *dst = 0x5b; /* synthetic controller ID */
        return 1;
    }
    const uint8_t point[] = {0, 0, 1, 0, 13, 0, 32, 1, 0};
    assert(reg == 0 && count == sizeof point);
    memcpy(dst, point, count);
    return count;
}

static bool enqueue(void *ctx, const uint8_t report[XQZ_TOUCH_BYTES])
{
    struct mock *board = ctx;
    board->tip = report[0];
    ++board->reports;
    return true;
}

int main(void)
{
    for (unsigned present = 0; present < 2; ++present) {
        struct mock hw = {.responding = present};
        struct xqz_touch_panel panel = {
            .bus = &hw, .read = read_reg, .expected_id = 0x5b,
            .max_x = 800, .max_y = 600
        };
        struct xqz_board board = {&hw, display, &panel, enqueue};
        struct xqz_monitor m = {0};
        struct xqz_inputs in = {.input_attached = true, .power_good = true,
                                .switch_on = true};
        assert(xqz_usb_start(&m, &board) == (present ? sizeof xqz_touch_descriptor : 0));
        xqz_tick(&m, &board, in, false);
        assert(!hw.transitions && hw.samples == 1);
        in.dp_configured = true;
        xqz_tick(&m, &board, in, false);
        assert(hw.last == XQZ_PATH_ONLY);
        in.video_valid = true;
        xqz_tick(&m, &board, in, false);
        assert(hw.last == XQZ_DISPLAY && !hw.reports);
        for (int i = 0; i < 6000; ++i) xqz_tick(&m, &board, in, true);
        assert(hw.transitions == 2 && hw.reports == present);
        assert(hw.tip == 3 * present);
        hw.responding = false;
        xqz_tick(&m, &board, in, true);
        assert(hw.last == XQZ_DISPLAY && !hw.tip && hw.reports == 2 * present);
        if (!present) assert(hw.samples == 1);
        in.switch_on = false;
        xqz_tick(&m, &board, in, true);
        assert(hw.last == XQZ_OFF);
        in.switch_on = true;
        xqz_tick(&m, &board, in, false);
        assert(hw.last == XQZ_PATH_ONLY);
        xqz_tick(&m, &board, in, true);
        assert(hw.last == XQZ_DISPLAY);
        in.input_attached = false;
        xqz_tick(&m, &board, in, true);
        assert(hw.last == XQZ_OFF && !m.detected && !m.finger.down);
        hw.responding = true;
        assert(xqz_usb_start(&m, &board) == sizeof xqz_touch_descriptor);
        in.input_attached = true;
        in.fault = true;
        xqz_tick(&m, &board, in, true);
        assert(hw.last == XQZ_OFF);
    }
    puts("PASS  monitor loop: auto display, panel readiness, touch loss, switch, unplug, fault");
    return 0;
}
