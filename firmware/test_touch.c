#include "touch.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Deliberately synthetic ID and dimensions, not a board profile. */
struct fixture {
    uint8_t id, frame[9], last[XQZ_TOUCH_BYTES];
    bool disconnected, short_read, busy;
    unsigned reads, packets;
};

static size_t read_reg(void *ctx, uint8_t reg, uint8_t *dst, size_t count)
{
    struct fixture *f = ctx;
    ++f->reads;
    if (f->disconnected) return 0;
    if (reg == 0xa3) {
        assert(count == 1);
        dst[0] = f->id;
        return 1;
    }
    assert(reg == 0 && count == sizeof f->frame);
    if (f->short_read) --count;
    memcpy(dst, f->frame, count);
    return count;
}

static bool send_report(void *ctx, const uint8_t report[XQZ_TOUCH_BYTES])
{
    struct fixture *f = ctx;
    if (f->busy) return false;
    ++f->packets;
    memcpy(f->last, report, sizeof f->last);
    return true;
}

static void check_descriptor(void)
{
    unsigned bits = 0, size = 0, count = 0, depth = 0;
    const uint8_t *d = xqz_touch_descriptor;
    for (size_t i = 0; i < sizeof xqz_touch_descriptor;) {
        unsigned tag = d[i++], n = tag & 3u;
        assert(n != 3 && i + n <= sizeof xqz_touch_descriptor);
        if (tag == 0xa1) ++depth;
        if (tag == 0xc0) { assert(depth > 0); --depth; }
        if (tag == 0x75) size = d[i];
        if (tag == 0x95) count = d[i];
        if (tag == 0x81) bits += size * count;
        assert(tag != 0x85); /* No report ID prefix. */
        i += n;
    }
    assert(depth == 0 && bits == XQZ_TOUCH_BYTES * 8);
}

int main(void)
{
    check_descriptor();
    struct fixture f = {.id = 0x5b, .frame = {0, 0, 1, 0x02, 0x00, 0x31, 0, 1, 0}};
    struct xqz_touch_panel panel = {
        .bus = &f, .read = read_reg, .expected_id = 0x5b,
        .max_x = 1024, .max_y = 256
    };
    struct xqz_touch_state s = {0};
    struct xqz_touch_panel invalid = panel;
    invalid.max_y = 0;
    xqz_touch_poll(&s, NULL, XQZ_DISPLAY, send_report, &f);
    xqz_touch_poll(&s, &invalid, XQZ_DISPLAY, send_report, &f);
    xqz_touch_poll(&s, &panel, XQZ_PATH_ONLY, send_report, &f);
    assert(!f.reads);
    f.id = 0x44;
    xqz_touch_poll(&s, &panel, XQZ_DISPLAY, send_report, &f);
    assert(f.reads == 1 && !f.packets && !s.down);
    f.id = panel.expected_id;
    f.disconnected = true;
    xqz_touch_poll(&s, &panel, XQZ_DISPLAY, send_report, &f);
    assert(!f.packets && !s.down);
    f.disconnected = false;
    puts("PASS  HID layout, no panel, invalid configuration, absent or mismatched IC");

    f.busy = true;
    xqz_touch_poll(&s, &panel, XQZ_DISPLAY, send_report, &f);
    assert(!s.down && !f.packets);
    f.busy = false;
    xqz_touch_poll(&s, &panel, XQZ_DISPLAY, send_report, &f);
    const uint8_t down[] = {3, 0, 0x40, 0xff, 0x7f};
    assert(f.packets == 1 && !memcmp(f.last, down, sizeof down) && s.id == 3);
    f.frame[3] = 0x82;
    xqz_touch_poll(&s, &panel, XQZ_DISPLAY, send_report, &f);
    assert(f.packets == 1); /* Same contact, unchanged. */
    f.frame[3] = 0x80;
    xqz_touch_poll(&s, &panel, XQZ_DISPLAY, send_report, &f);
    assert(f.packets == 2 && s.x == 0 && s.y == XQZ_TOUCH_MAX);
    f.frame[2] = 0;
    xqz_touch_poll(&s, &panel, XQZ_DISPLAY, send_report, &f);
    const uint8_t up[] = {0, 0, 0, 0xff, 0x7f};
    assert(f.packets == 3 && !memcmp(f.last, up, sizeof up) && !s.down);
    f.frame[2] = 1;
    for (unsigned flags = 0; flags < 8; ++flags) {
        panel.swap_xy = flags & 1;
        panel.invert_x = flags & 2;
        panel.invert_y = flags & 4;
        xqz_touch_poll(&s, &panel, XQZ_DISPLAY, send_report, &f);
        assert(s.down && s.x == (panel.swap_xy != panel.invert_x ? 32767 : 0));
        assert(s.y == (panel.swap_xy == panel.invert_y ? 32767 : 0));
        unsigned reads = f.reads;
        xqz_touch_poll(&s, &panel, XQZ_OFF, send_report, &f);
        assert(f.reads == reads && !s.down && !f.last[0]);
    }
    puts("PASS  press, drag, release, suppression of duplicates, all eight transforms");

    const uint8_t bad[][2] = {
        {0, 0x40}, {2, 2}, {3, 0xc0}, {3, 0x40}, {3, 0x10},
        {3, 0x85}, {5, 0xf0}, {5, 0x32}
    };
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        xqz_touch_poll(&s, &panel, XQZ_DISPLAY, send_report, &f);
        assert(s.down);
        uint8_t *p = &f.frame[bad[i][0]], saved = *p;
        *p = bad[i][1];
        xqz_touch_poll(&s, &panel, XQZ_DISPLAY, send_report, &f);
        assert(!s.down && !f.last[0]);
        *p = saved;
    }
    xqz_touch_poll(&s, &panel, XQZ_DISPLAY, send_report, &f);
    f.short_read = true;
    xqz_touch_poll(&s, &panel, XQZ_DISPLAY, send_report, &f);
    assert(!s.down && !f.last[0]);
    f.short_read = false;
    xqz_touch_poll(&s, &panel, XQZ_DISPLAY, send_report, &f);
    f.disconnected = true;
    f.busy = true;
    xqz_touch_poll(&s, &panel, XQZ_DISPLAY, send_report, &f);
    assert(s.down && s.release_pending);
    f.busy = f.disconnected = false;
    xqz_touch_poll(&s, &panel, XQZ_DISPLAY, send_report, &f);
    assert(!s.down && !f.last[0] && !s.release_pending);
    xqz_touch_poll(&s, &panel, XQZ_DISPLAY, send_report, &f);
    assert(s.down);
    f.frame[5] = 0x41;
    xqz_touch_poll(&s, &panel, XQZ_DISPLAY, send_report, &f);
    assert(!s.down && !f.last[0]);
    puts("PASS  malformed frames, short reads, ID change, loss and delayed release");
    return 0;
}
