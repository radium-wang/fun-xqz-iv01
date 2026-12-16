#include "auto_display.h"
#include <assert.h>
#include <stdio.h>

static void check_all_inputs(void)
{
    const enum xqz_request states[] = { XQZ_OFF, XQZ_PATH_ONLY, XQZ_DISPLAY };
    for (unsigned s = 0; s < sizeof states / sizeof states[0]; ++s) {
        for (unsigned mask = 0; mask < 64; ++mask) {
            const struct xqz_inputs in = {
                .input_attached = mask & 1, .dp_configured = mask & 2,
                .switch_on = mask & 4, .power_good = mask & 8,
                .fault = mask & 16, .video_valid = mask & 32
            };
            const enum xqz_request next = xqz_next(states[s], in);
            switch (mask) {
            case 15: /* All enables, no fault, no video yet */
                assert(next == XQZ_PATH_ONLY);
                break;
            case 47: /* All enables and valid video */
                assert(next == (states[s] == XQZ_OFF ? XQZ_PATH_ONLY : XQZ_DISPLAY));
                break;
            default:
                assert(next == XQZ_OFF);
            }
        }
    }
}

int main(void)
{
    check_all_inputs();
    puts("PASS  3 previous states x 64 input combinations");

    enum xqz_request state = XQZ_OFF;
    struct xqz_inputs in = { .switch_on = true, .power_good = true };
    state = xqz_next(state, in);
    assert(state == XQZ_OFF);  /* POWER alone */
    in.input_attached = true;
    state = xqz_next(state, in);
    assert(state == XQZ_OFF);  /* USB without a DP route */
    in.dp_configured = true;
    state = xqz_next(state, in);
    assert(state == XQZ_PATH_ONLY);
    in.video_valid = true;
    for (unsigned tick = 0; tick < 6000; ++tick) {
        state = xqz_next(state, in);
        assert(state == XQZ_DISPLAY);
    }
    puts("PASS  power only, USB only, DP startup, 6000 samples without show");

    in.video_valid = false;
    state = xqz_next(state, in);
    assert(state == XQZ_PATH_ONLY);
    in.video_valid = true;
    state = xqz_next(state, in);
    assert(state == XQZ_DISPLAY);
    in.input_attached = false;
    state = xqz_next(state, in);
    assert(state == XQZ_OFF);  /* POWER remains present */
    in.input_attached = true;
    state = xqz_next(state, in);
    assert(state == XQZ_PATH_ONLY);  /* stale indication at reconnect */
    puts("PASS  video loss, recovery, unplug with POWER, reconnect");

    in.video_valid = false;
    for (unsigned retry = 0; retry < 5; ++retry) {
        in.power_good = false;
        state = xqz_next(state, in);
        assert(state == XQZ_OFF);
        in.power_good = true;
        state = xqz_next(state, in);
        assert(state == XQZ_PATH_ONLY);
    }
    in.video_valid = true;
    state = xqz_next(state, in);
    assert(state == XQZ_DISPLAY);
    in.switch_on = false;
    state = xqz_next(state, in);
    assert(state == XQZ_OFF);
    puts("PASS  five simulated supply interruptions, recovery, physical OFF");
    return 0;
}
