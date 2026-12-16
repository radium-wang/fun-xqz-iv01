/* XQZ-IV01 KL27, R2 ABI only. R4 auto-detecting USB HID digitizer.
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
    u8 status[26], frame[9], failures, late, down, contact, release, slow;
    volatile u8 present;
    volatile u8 idle, ready;
};
_Static_assert(sizeof(struct operation)==24 && sizeof(struct state)<=84,"R2 ABI");
#define ST ((struct state *)0x200004bc)
#define CONFIG ((u8 *)0x20000798)
#define REPORT (CONFIG+60)
struct descriptors { u8 config[57],pad[3],report[50],tail[2]; };
static const struct descriptors info __attribute__((aligned(4))) = {
 .config={
    9,2,57,0,2,1,0,0x80,50,
    9,4,0,0,2,0xff,1,1,0,7,5,0x81,2,16,0,0,7,5,2,2,16,0,0,
    9,4,1,0,1,3,0,0,0,
    9,0x21,0x11,1,0,1,0x22,50,0,
    7,5,0x83,3,8,0,10
 },
 .report={
    5,0x0d,9,4,0xa1,1,9,0x22,0xa1,2,0x15,0,0x25,1,
    0x75,1,0x95,2,9,0x42,9,0x32,0x81,2,
    0x75,6,0x95,1,0x81,3,5,1,0x75,16,
    9,0x30,0x26,0xff,4,0x81,2,
    9,0x31,0x26,0xcf,2,0x81,2,0xc0,0xc0
 }
};
_Static_assert(offsetof(struct descriptors,report)==60 && sizeof info==112,"descriptors");
/* Stage codes at string index 4. W and R distinguish the two address
 * phases using the driver's remaining subaddress byte count. For a direct
 * read, R indicates a NACK on the only address phase. */
#define ALT 0x40066000u
#define DIRECT 255
static __attribute__((noinline)) unsigned read_reg(uintptr_t base, u8 addr, u8 reg, u8 *dst, unsigned len) {
    volatile u8 *b=(volatile u8 *)base;
    if ((b[2]&0xe5)!=0x80 || (b[3]&0xb0)!=0x80) return 'B';
    struct operation op={0,addr,1,0,reg,reg!=DIRECT,dst,len};
    u8 saved=b[1];
    bool slow=ST->slow && base==BUS && addr==0x38 && saved==0x85;
    if (slow) b[1]=0x27;
    unsigned err=FN(0xb320,unsigned,uintptr_t,struct operation *)(base,&op);
    if ((b[2]&0x20) && err!=0x44f && err!=0x44c) {
        FN(0xb088,unsigned,uintptr_t)(base);
        err=0x450;
    }
    if (slow) b[1]=saved;
    if (!err) return 'A';
    if (err==0x451) return op.nreg?'W':'R';
    if (err==0x44e) return 'D';
    return 'E';
}
/* Check the other controller at most once per boot, only when free.
 * The native 0x1174 SDK table has four 112-byte entries. Use its mutex
 * with timeout=0. No subaddress, no data writes and no pin/clock change. */
static __attribute__((noinline)) u8 other_bus(void) {
    u8 scratch;
    for (uintptr_t row=0x1ffff280; row<0x1ffff440; row+=112) {
        if (!U8(row+108) || U8(row+89)!=0) continue;
        if (FN(0xbb38,unsigned,uintptr_t,int)(row+92,0)) return 'B';
        unsigned rc=read_reg(ALT,0x38,DIRECT,&scratch,1);
        FN(0xeb0c,unsigned,uintptr_t)(row+92);
        return rc;
    }
    return 'U';
}
static bool detect(unsigned step) {
    struct state *s=ST;
    u8 id=0, confirm=0;
    u8 *p=s->status;
    const char *digits="0123456789ABCDEF";
    if (!(U32(0x40048038)&0x800) || !(U32(0x40048034)&0x80) ||
        (U32(0x4004b004)&0x700)!=0x200 || (U32(0x4004b008)&0x700)!=0x200) return false;
    u8 f=U8(BUS+1);
    p[22]=digits[f>>4];p[24]=digits[f&15];
    if (step==1) {
        p[6]=read_reg(BUS,0x20,0x84,&id,1);
        return false;
    }
    if (step==4) {
        p[14]=read_reg(BUS,0x38,DIRECT,&id,1);
        return false;
    }
    if (step==5) {
        if (U32(0x40048034)&0x40) p[16]=other_bus();
        return false;
    }
    s->slow=step==3;
    unsigned rc=read_reg(BUS,0x38,0xa3,&id,1);
    p[step==0 ? 8 : 6+step*2]=rc;
    if (rc!='A') return false;
    p[18]=digits[id>>4];p[20]=digits[id&15];
    return id==0x54 && read_reg(BUS,0x38,0xa3,&confirm,1)=='A' && confirm==id &&
        read_reg(BUS,0x38,0,s->frame,9)=='A' && !(s->frame[0]&0x70) && s->frame[2]<=10;
}
static __attribute__((noinline)) void enable_panel(void) {
    FN(0x238,void,const void *,void *,unsigned)(&info,CONFIG,sizeof info);
    ST->present=1;
}
FNSEC(".init3") void touch_init(void) {
    FN(0x76b4,void,void)();
    u8 *p=ST->status;
    p[0]=26;p[1]=3;p[2]='T';p[4]='4';
    for (unsigned i=6;i<26;i+=2) p[i]='-';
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
    s->down=s->release=s->failures=s->idle=0;
    for (unsigned i=0;i<5;i++) s->tx[i]=0;
    int rc=FN(0xdd7a,int,uintptr_t,struct setup *,const void **,u32 *)(h,q,out,len);
    /* 0xdd7a calls 0x74d8 -> 0x7574, which returns configuration 1
     * on success. A zero value request deconfigures even if rc == 1. */
#ifdef R4_AS_INSTALLED
    if (!rc && q->value==1) {
#else
    if ((unsigned)rc<=1u && q->value==1) {
#endif
        rc=FN(0xdaf6,int,uintptr_t,const u16 *,const uintptr_t *)(h,endpoint,callback);
        s->ready=rc==0;
    }
    return rc;
}
FNSEC(".dispatch") int dispatch(uintptr_t h,struct setup *q,const void **out,u32 *len) {
    struct state *s=ST;
    unsigned type=q->type, req=q->req, val=q->value;
    if (type==0x80 && req==6 && val==0x304 && q->index==0x409) {
        *out=s->status; *len=26; return 0;
    }
    if (s->present) {
        if (type==0x80 && req==6 && val==0x0200) {
            *out=CONFIG; *len=sizeof info.config; return 0;
        }
        if (type==0 && req==9 && val<=1 && !q->index && !q->length)
            return configure(h,q,out,len);
        if ((type&31)==1 && q->index) {
            if (q->index!=1) return 5;
            if (type==0x81 && req==6) {
                if (val==0x2100) { *out=CONFIG+41; *len=9; return 0; }
                if (val==0x2200) { *out=REPORT; *len=sizeof info.report; return 0; }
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
        if (s->late==6) {
            if (now-s->sent<60) return;
            enable_panel();
            FN(0xda9c,int,uintptr_t)(h);
        } else if (s->late<5 && h) {
            if (!on || !U8(0x2000065e)) s->sent=now;
            else if (now-s->sent>=2600 && now>4000) {
                unsigned step=++s->late;
                if (detect(step) && !FN(0xd952,int,uintptr_t,unsigned,void *)(h,1,NULL)) {
                    s->late=6;
                    s->sent=now;
                }
            }
        }
        return;
    }
    if (!s->ready || !USB_CONFIGURED || !h || !U32(h+96)) return;
    u8 *f=s->frame;
    bool down=on && !s->release && s->failures<3;
    if (down) {
        down=read_reg(BUS,0x38,0,f,9)=='A';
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
FNSEC(".launch") __attribute__((naked)) void launch(void) {
    __asm("ldr r3, =touch_init\n bx r3\n .ltorg");
}
