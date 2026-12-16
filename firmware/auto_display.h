#ifndef XQZ_AUTO_DISPLAY_H
#define XQZ_AUTO_DISPLAY_H

#include <stdbool.h>

/* Desired behavior only. The board driver owns PD, HPD and panel sequencing. */
enum xqz_request {
    XQZ_OFF = 0,
    XQZ_PATH_ONLY,  /* Keep the receiver available while the source trains. */
    XQZ_DISPLAY     /* Allow the board to present valid video. */
};

struct xqz_inputs {
    bool input_attached;  /* INPUT cable, independent of POWER */
    bool dp_configured;   /* Type-C route available, before HPD or video */
    bool switch_on;
    bool power_good;      /* local display supply, independent of charge role */
    bool fault;
    bool video_valid;     /* confirmed for the current path activation only */
};

/* Start at XQZ_OFF. Sample again on route, switch, power or stream changes. */
static inline enum xqz_request xqz_next(enum xqz_request previous,
                                       struct xqz_inputs in)
{
    if (!in.input_attached || !in.dp_configured || !in.switch_on ||
        !in.power_good || in.fault)
        return XQZ_OFF;

    /* Always start the path first, even if a stale video flag is still set. */
    if (previous == XQZ_OFF || !in.video_valid)
        return XQZ_PATH_ONLY;

    return XQZ_DISPLAY;
}

#endif
