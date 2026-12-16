/* XQZ-IV01 KL27, R2 ABI only. Optional USB HID digitizer.
 * No interrupt pin, pin direction or rail assumptions. The normal display
 * startup brings up the I2C1 pins and engine. Never initialize or reset it. */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
#define FN(a,r,...) ((r(*)(__VA_ARGS__))((uintptr_t)(a)|1u))
#define U8(a)  (*(volatile u8 *)(uintptr_t)(a))
#define U32(a) (*(volatile u32 *)(uintptr_t)(a))
#define TICK U32(0x20000474)
#define BUS 0x40067000u
#define C1 U8(BUS+2)
#define BS U8(BUS+3)
#define USB_CONFIGURED U8(0x200001c0)
#define FNSEC(x) __attribute__((used,section(x)))
struct setup { u8 type, req; u16 value, index, length; };
typedef int (*dispatch_t)(uintptr_t,struct setup *,const void **,u32 *);
struct operation {
    u32 flags; u8 addr, dir; u16 pad; u32 reg,nreg; u8 *ptr; u32 n;
};
struct state {
    u32 poll, sent;
    u8 tx[8], ctl[8];
    u8 status[18], frame[9], failures, late, down, contact, release;
    volatile u8 present;
    volatile u8 idle, ready;
};
_Static_assert(sizeof(struct operation)==24 && sizeof(struct state)<=84,"R2 ABI");
#define ST ((struct state *)0x200004bc)
#define CONFIG ((u8 *)0x20000798)
#define REPORT (CONFIG+60)
static const u8 config[] = {
    9,2,57,0,2,1,0,0x80,50,
    9,4,0,0,2,0xff,1,1,0,7,5,0x81,2,16,0,0,7,5,2,2,16,0,0,
    9,4,1,0,1,3,0,0,0,
    9,0x21,0x11,1,0,1,0x22,0,0,
    7,5,0x83,3,8,0,10
};
static const u8 report[] = {
    5,0x0d,9,4,0xa1,1,9,0x22,0xa1,2,0x15,0,0x25,1,
    0x75,1,0x95,2,9,0x42,9,0x32,0x81,2,
    0x75,6,0x95,1,0x81,3,5,1,0x75,16,
    9,0x30,0x26,0xff,4,0x81,2,
    9,0x31,0x26,0xcf,2,0x81,2,0xc0,0xc0
};
_Static_assert(sizeof config==57 && sizeof report<64,"descriptors");
static unsigned read_reg(u8 addr,u8 reg,u8 *dst,unsigned len) {
    if ((C1&0xe5)!=0x80 || (BS&0xb0)!=0x80) return 0xfe;
    struct operation op={0,addr,1,0,reg,1,dst,len};
    unsigned err=FN(0xb320,unsigned,uintptr_t,struct operation *)(BUS,&op);
    if ((C1&0x20) && err!=0x44f && err!=0x44c) {
        FN(0xb088,unsigned,uintptr_t)(BUS);
        return 0xfd;
    }
    return err;
}
static bool detect(unsigned late) {
    struct state *s=ST;
    u8 ref=0,id=0,id2=0;
    unsigned err=0xff;
    unsigned mark='U';
    if ((U32(0x40048038)&0x800) && (U32(0x40048034)&0x80) &&
        (U32(0x4004b004)&0x700)==0x200 && (U32(0x4004b008)&0x700)==0x200) {
        /* PTN3460 register 84h is the known positive control. */
        err=read_reg(0x20,0x84,&ref,1);
        mark=err?'N':'P';
        if (!err || err==0x451) {
            err=read_reg(0x38,0xa3,&id,1);
            if (!err && id==0x54) {
                err=read_reg(0x38,0xa3,&id2,1);
                if (!err && id==id2) err=read_reg(0x38,0,s->frame,9);
            }
        }
    }
    /* String index 4, diagnostics only. Product and serial are unchanged. */
    u8 *p=s->status;
    const char *digits="0123456789ABCDEF";
    p[0]=18;p[1]=3;p[2]='T';p[4]='3';p[6]=mark;p[8]=late?'L':'B';
    p[10]=digits[(err>>4)&15];p[12]=digits[err&15];
    p[14]=digits[id>>4];p[16]=digits[id&15];
    return !err && id==0x54 && id2==id && !(s->frame[0]&0x70) && s->frame[2]<=10;
}
static __attribute__((noinline)) void enable_panel(void) {
    for (unsigned i=0;i<sizeof config;i++) CONFIG[i]=config[i];
    CONFIG[48]=sizeof report;
    for (unsigned i=0;i<sizeof report;i++) REPORT[i]=report[i];
    ST->present=1;
}
FNSEC(".init3") void touch_init(void) {
    FN(0x76b4,void,void)();
    if (detect(0)) enable_panel();
}
static int done(uintptr_t h,void *msg,void *arg) {
    (void)h;(void)msg;(void)arg;
    return 0;
}
static const u16 endpoint[]={8,0x0383,0};
static const uintptr_t callback[]={ (uintptr_t)done,0 };
static int configure(uintptr_t h,struct setup *q,const void **out,u32 *len) {
    struct state *s=ST;
    s->ready=0;
    if (U32(h+96)) FN(0xdb3a,int,uintptr_t,unsigned)(h,0x83);
    s->down=s->release=s->idle=0;
    for (unsigned i=0;i<5;i++) s->tx[i]=0;
    int rc=FN(0xdd7a,int,uintptr_t,struct setup *,const void **,u32 *)(h,q,out,len);
    if (!rc && q->value==1) {
        rc=FN(0xdaf6,int,uintptr_t,const u16 *,const uintptr_t *)(h,endpoint,callback);
        s->ready=rc==0;
    }
    return rc;
}
FNSEC(".dispatch") int dispatch(uintptr_t h,struct setup *q,const void **out,u32 *len) {
    struct state *s=ST;
    unsigned type=q->type, req=q->req, val=q->value;
    if (type==0x80 && req==6 && val==0x304 && q->index==0x409) {
        *out=s->status; *len=18; return 0;
    }
    if (s->present) {
        if (type==0x80 && req==6 && val==0x0200) {
            *out=CONFIG; *len=sizeof config; return 0;
        }
        if (type==0 && req==9 && val<=1 && !q->index && !q->length)
            return configure(h,q,out,len);
        if ((type&31)==1 && q->index) {
            if (q->index!=1) return 5;
            if (type==0x81 && req==6) {
                if (val==0x2100) { *out=CONFIG+41; *len=9; return 0; }
                if (val==0x2200) { *out=REPORT; *len=sizeof report; return 0; }
                return 5;
            }
            if (!s->ready || !USB_CONFIGURED) return 5;
            if (type==1 && req==11 && !val && !q->length) return 0;
            if (type==0x21 && req==10 && !(val&255) && !q->length) {
                s->idle=val>>8;return 0;
            }
            *out=s->ctl;
            if (type==0xa1 && req==1 && val==0x100) {
                for (unsigned i=0;i<5;i++) s->ctl[i]=s->tx[i];
                *len=5;return 0;
            }
            if (!val && ((type==0x81 && req==10)||(type==0xa1 && req==2))) {
                s->ctl[0]=type==0x81?0:s->idle;*len=1;return 0;
            }
            return 5;
        }
    }
    if ((type&0x60) || req>12) return 5;
    dispatch_t original=((dispatch_t const *)0xed5c)[req];
    return original?original(h,q,out,len):5;
}
FNSEC(".poll") void touch_poll(void) {
    struct state *s=ST;
    u32 now=TICK;
    if ((u32)(now-s->poll)<16) return;
    s->poll=now;
    bool on=U8(0x20000658) && U8(0x2000065a) && U8(0x2000065c);
    uintptr_t h=U32(0x200001bc);
    if (!s->present) {
        if (s->late==2) {
            if (now-s->sent<60) return;
            enable_panel();
            FN(0xda9c,int,uintptr_t)(h);
        } else if (!s->late && on && now>=6800 && h) {
            s->late=1;
            /* One soft re-enumeration only if identification succeeded late.
             * R2 controller commands 1/0 operate the USB device pull-up. */
            if (detect(1) && !FN(0xd952,int,uintptr_t,unsigned,void *)(h,1,NULL)) {
                s->late=2;
                s->sent=now;
            }
        }
        return;
    }
    if (!s->ready || !USB_CONFIGURED || !h || !U32(h+96)) return;
    u8 *f=s->frame;
    bool down=on && !s->release && s->failures<3;
    if (down) {
        down=!read_reg(0x38,0,f,9);
        s->failures=down?0:s->failures+1;
    }
    unsigned id=f[5]>>4, x=((f[3]&15)<<8)|f[4], y=((f[5]&15)<<8)|f[6];
    down=down && !(f[0]&0x70) && f[2]==1 && !(f[3]&0x70) &&
        id!=15 && x<1280 && y<720 && (!s->down || s->contact==id);
    if (s->down && !down) s->release=1;
    if (!down && !s->down && (!s->idle || now-s->sent<(unsigned)s->idle*4)) return;
    if (U8(h+104)) return;
    u8 *p=s->tx;
    p[0]=down?3:0;
    if (down) {p[1]=x;p[2]=x>>8;p[3]=y;p[4]=y>>8;}
    if (!FN(0xdada,int,uintptr_t,unsigned,u8 *,unsigned)(h,3,p,5)) {
        s->down=down; s->contact=id; s->release=0; s->sent=now;
    }
}
