/* XQZ-IV01 D-911-030-01 / IC301 KL27, R2 only. Volatile adapter.
 * NO flash vectors, NO NVM driver, NO pin changes by the panel reader.
 * Use the application's own board startup and low-level peripheral services. */
#include "panel.h"
#define U32(a) (*(volatile uint32_t *)(uintptr_t)(a))
#define U8(a)  (*(volatile uint8_t *)(uintptr_t)(a))
#define FN(a,r,...) ((r(*)(__VA_ARGS__))((uintptr_t)(a)|1u))
#define CALL(a) FN(a,void,void)()
#define I2C1 0x40067000u
static bool mux_ok(void) {
    return (U32(0x40048038)&0x800u) && (U32(0x4004b004)&0x700)==0x200 &&
           (U32(0x4004b008)&0x700)==0x200;
}
static bool clock_on(void) {return (U32(0x40048034)&0x80)!=0;}
static uint8_t control(void) {return U8(I2C1+2);}
static uint8_t bus_state(void) {return U8(I2C1+3);}
static unsigned transfer(struct read_op *op) {
    return FN(0xb320,unsigned,uintptr_t,struct read_op *)(I2C1,op);
}
static unsigned end_transfer(void) {
    return FN(0xb088,unsigned,uintptr_t)(I2C1);
}
static struct panel panel;
static uint8_t result[8] __attribute__((aligned(4)));
/* USB PD negotiation can disconnect the upstream hub. Capture once before
 * enumeration as well. Only the RAM product string changes, never the serial.
 * The bridge control read is the EDID emulation register (AN11128). */
static void early_id(void) {
    static struct panel early;
    uint8_t edid=0;
    struct read_op op={0,0x20,1,0,0x84,1,&edid,1};
    uint8_t marker='U';
    if (mux_ok() && clock_on() && (control()&0xe5)==0x80 && (bus_state()&0xb0)==0x80) {
        unsigned rc=transfer(&op);
        if ((control()&0x20) && rc!=0x44f && rc!=0x44c) {
            end_transfer();
            marker='S';
        } else if (rc==0 || rc==0x451) {
            marker=rc==0?'P':'N';
            identify(&early);
        } else marker='E';
    }
    const char *digit="0123456789ABCDEF";
    volatile uint16_t *name=(volatile uint16_t *)0x1ffff0fe;
    name[0]='T';name[1]='3';name[2]=marker;
    name[3]=digit[early.status.stage&15];
    name[4]=digit[(early.result>>4)&15];name[5]=digit[early.result&15];
    name[6]=digit[early.status.id>>4];name[7]=digit[early.status.id&15];
}
static void request(const uint8_t *data,unsigned len) {
    if (len==3 && data[0]=='T' && data[1]=='3' && (data[2]=='?' || data[2]=='!')) {
        /* No I2C activity initiated by the host. Return the captured result. */
        const uint8_t *packet=(const uint8_t *)&panel.status;
        unsigned n=sizeof panel.status;
        if (data[2]=='!') {
            result[0]='T'; result[1]='3'; result[2]='!';
            result[3]=panel.finished; result[4]=panel.result;
            result[5]=panel.result>>8; result[6]=panel.status.stage;
            result[7]=U8(0x2000065a);
            packet=result; n=sizeof result;
        }
        FN(0x77a0,int,const void *,unsigned)(packet,n);
    } else {
        FN(0xa20c,void,const uint8_t *,unsigned)(data,len);
    }
}
__attribute__((section(".entry"),noreturn,used))
void ram_start(void) {
    __asm volatile("cpsid i":::"memory");
    CALL(0xbaec);
    FN(0x238,void,unsigned,unsigned,unsigned)(0xfd58,0x1ffff080,0x200);
    FN(0x24e,void,unsigned,unsigned)(0x1ffff280,0x1518);
    extern unsigned __zero, __end;
    FN(0x24e,void,void *,unsigned)(&__zero,(uintptr_t)&__end-(uintptr_t)&__zero);
    panel.status.signature[0]='T'; panel.status.signature[1]='3';
    panel.status.stage=WAIT_DISPLAY;
    __asm volatile("cpsie i":::"memory");
    /* R2: EBCC and A2B0..A34C, preserving the original service order. */
    CALL(0xc224); CALL(0xc030); CALL(0xbfd8); CALL(0xebc4);
    U8(0x4007d002)|=0x50;
    CALL(0x9108);
    FN(0x8f64,void,unsigned)(0xe839);
    CALL(0x92c4); CALL(0xa018);
    FN(0xa078,void,unsigned,unsigned)(0,0xe831);
    CALL(0xab40); CALL(0x9cb0); CALL(0xa4e4);
    CALL(0x8f34);
    early_id();
    CALL(0x772c);
    FN(0x7794,void,void(*)(const uint8_t *,unsigned))(request);
    CALL(0x7be8); CALL(0xe86c);
    while (U32(0x20000474)<300) {
        CALL(0x8f34); CALL(0x9328); CALL(0x8fb8); CALL(0x77bc);
    }
    FN(0xa10c,void,unsigned,unsigned,unsigned,unsigned,unsigned)(U32(0x1ffff268),3,0xfc5c,127,0xfca2);
    for (;;) {
        CALL(0x8f34); CALL(0xaa5c); CALL(0x9328); CALL(0x8fb8);
        CALL(0x9bb8); CALL(0x77bc); CALL(0x7db8);
        if (!panel.finished)
            panel_step(&panel,U32(0x20000474),U8(0x20000658)==1 &&
                       U8(0x2000065a)==1 && U8(0x2000065c)==1);
    }
}
