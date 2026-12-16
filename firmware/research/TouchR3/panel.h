#ifndef PANEL_H
#define PANEL_H
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* R2's synchronous I2C_MasterTransferBlocking ABI. No retry/recovery wrapper.
 * Offset 5 is the direction. 1 + a one-byte subaddress requests a combined
 * register read. The driver consumes subaddressSize, so never reuse a request. */
struct read_op {
    uint32_t flags;
    uint8_t address, direction;
    uint16_t reserved;
    uint32_t subaddress;
    uint32_t subaddress_size;
    uint8_t *out;
    size_t count;
};
#if defined(__arm__)
_Static_assert(offsetof(struct read_op,out)==16 && sizeof(struct read_op)==24, "I2C ABI");
#endif
enum { WAIT_DISPLAY=1, WAIT_IDLE, MUX_OFF, CONTROLLER_OFF, BUS_ACTIVE,
       READING_ID, UNRECOGNIZED, CHECK_ID, DIFFERENT_ID, FRAME_READ, FRAME_READY };
struct status {
    uint8_t signature[2], stage, c1, s, id, id2;
    uint8_t frame[9];
};
_Static_assert(sizeof(struct status)==16, "one vendor packet");
struct panel {
    struct status status;
    uint32_t stable_time;
    uint16_t result;
    bool timing, finished;
};
static bool mux_ok(void);
static bool clock_on(void);
static uint8_t control(void);
static uint8_t bus_state(void);
static unsigned transfer(struct read_op *);
static unsigned end_transfer(void);
static unsigned read_register(uint8_t reg, uint8_t *dest, unsigned count) {
    struct read_op op = {0, 0x38, 1, 0, reg, 1, dest, count};
    unsigned err=transfer(&op);
    /* The R2 low level driver already sends STOP for a NACK. If it timed
     * out while still master, explicitly release the bus once. No reset. */
    if ((control() & 0x20) && err!=0x44f && err!=0x44c) {
        unsigned stop=end_transfer();
        if (!err) err=stop ? stop : 0xe001;
    }
    return err;
}
static void identify(struct panel *p) {
    struct status *s=&p->status;
    s->stage=MUX_OFF;
    if (!mux_ok()) return;
    s->stage=CONTROLLER_OFF;
    if (!clock_on()) return;
    s->c1=control();
    s->s=bus_state();
    /* EN set, IRQ/DMA/MST/RSTA clear. No BUSY or arbitration loss.
     * Defer temporarily if the video bridge is using the bus. */
    if ((s->c1&0xe5)!=0x80) return;
    s->stage=BUS_ACTIVE;
    if ((s->s&0xb0)!=0x80) return;
    p->finished=true;
    s->stage=READING_ID;
    p->result=read_register(0xa3,&s->id,1);
    if (p->result) return;
    s->stage=UNRECOGNIZED;
    if (s->id!=0x54) return;
    s->stage=CHECK_ID;
    p->result=read_register(0xa3,&s->id2,1);
    if (p->result) return;
    s->stage=DIFFERENT_ID;
    if (s->id!=s->id2) return;
    s->stage=FRAME_READ;
    p->result=read_register(0,s->frame,sizeof s->frame);
    if (!p->result) s->stage=FRAME_READY;
}
static void panel_step(struct panel *p, uint32_t now, bool on) {
    if (p->finished) return;
    if (!on || !p->timing) {
        p->timing=on;
        p->stable_time=now;
        p->status.stage=WAIT_DISPLAY;
        return;
    }
    const uint32_t stable=now-p->stable_time;
    if (stable<1800 || now<6100) return;
    if (stable>=5000) {p->finished=true;return;}
    identify(p);
}
#endif
