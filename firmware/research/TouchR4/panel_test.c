/* Volatile panel comparison for the verified XQZ-IV01 R4 only.
 * Reuse the two factory display modes. No arbitrary SPI commands,
 * no DP video source, flash operations or PD stack. CN200_INIT adds
 * guarded volatile touch initialization on display I2C1 only. */
#include <stdint.h>
typedef uint8_t u8;
typedef uint32_t u32;
#define FN(a,r,...) ((r(*)(__VA_ARGS__))((uintptr_t)(a)|1u))
#define CALL(a) FN(a,void,void)()
#define U32(a) (*(volatile u32 *)(uintptr_t)(a))
#define U8(a) (*(volatile u8 *)(uintptr_t)(a))
#define TICK U32(0x20000474)
#define SPI 0x40076000u
#define ST U8(0x20000540)
#define MODE U8(0x20000542)
#define RESET_HIGH ((U32(0x400ff0d0)>>5)&1)
struct sample {u8 mode, brightness, reset_high, done; u32 started, ended;};
struct report {
    u32 tag;
    u8 stage, completed, restored, sw;
    u8 mux[4], br, c2, c1, ready;
    struct sample phases[3];
    u32 unused[2], inverse;
};
_Static_assert(sizeof(struct report)==64,"SRAM mailbox");
#define LOG ((volatile struct report*)0x20001800u)
#ifndef MODEL
/* The startup BSS has already cleared display state. Skip the I2C0
 * recovery routine at 0x9cc8. Use only native I2C1 and SPI0 init. */
static __attribute__((naked,noinline)) void display_only(void){
    __asm("push {r0,r1,r2,r4,r5,lr}\n"
          "ldr r4,=0x20000510\n"
          "movs r5,#0\n"
          "ldr r3,=0x9ccd\n"
          "bx r3\n .ltorg");
}
static int on(void){return FN(0x8f8c,u32,u32)(0)==1;}
static int settle(u32 ms){
    u32 start=TICK;
    while ((TICK-start)<ms){
        CALL(0x8f34);
        CALL(0x9bb8);
        if (!on()) return 0;
    }
    return 1;
}
static void select_mode(u32 v){FN(0x9a04,void,u32)(v);}
static void step(u32 v){FN(0x9d9c,void,u32)(v);}
static void off(void){CALL(0x9d70);}
#else
#include "panel_test_model.h"
#endif
#if defined(CN200_INIT)
#include "cn200_init.h"
#elif defined(CN200_SWIPE)
#include "cn200_swipe.h"
#elif defined(CN200_SENSE)
#include "cn200_sense.h"
#elif defined(CONTROL_ONLY)
/* Negative control. One normal startup followed by the same 22.5 s
 * dwell, no extra SPI calls or changes to the selector. */
static void phases(void){
    if (!on()) return;
    LOG->stage='A';
    select_mode(0);
    step(0);
    if(!settle(100)) goto close;
    step(1);
    if(!settle(1000)) goto close;
    step(2);
    volatile struct sample *s=&LOG->phases[0];
    s->started=TICK;
    s->mode=MODE;
    s->brightness=ST;
    s->reset_high=RESET_HIGH;
    if(MODE || ST!=3 || !RESET_HIGH || !settle(22500)) goto close;
    if(MODE || ST!=3 || !RESET_HIGH) goto close;
    s->ended=TICK;
    s->done=1;
    LOG->completed=1;
    LOG->stage='D';
close:
    off();
    LOG->restored=(MODE==0 && ST==0);
    settle(150);
}
#elif defined(HOLD_BACKLIGHT)
/* Isolate the same two stock SPI settings with one continuous backlight.
 * The 0x983c return code reports the MCU transfer, NOT a response by the LCD.
 * Two unequal pulses, no reset, brightness or other SPI settings in between. */
#ifndef MODEL
static int set33(u32 test){
    if (ST!=3 || !RESET_HIGH || U8(SPI+1)!=0x23 || U8(SPI+2)!=0x50 ||
        U8(SPI+3)!=0x5e) return 0;
    return FN(0x983c,u32,u32)(test ? 0xfb8a : 0xfb8c)==0;
}
#endif
static void phases(void){
    if(!on()) return;
    LOG->stage='A';
    select_mode(0);
    step(0);
    if(!settle(100)) goto close;
    step(1);
    if(!settle(1000)) goto close;
    step(2);
    if(!settle(3000)) goto close;
    for(u32 n=0;n<2;n++){
        volatile struct sample *s=&LOG->phases[n];
        LOG->stage='B'+n;
        if(!on() || !set33(1)) goto close;
        s->started=TICK;
        s->mode=1;
        s->brightness=ST;
        s->reset_high=RESET_HIGH;
        if(!settle(n?8500:4000)) goto close;
        if(!set33(0)) goto close;
        s->ended=TICK;
        s->done=1;
        LOG->completed=n+1;
        if(!settle(3500)) goto close;
    }
    LOG->stage='D';
close:
    if (on() && ST==3 && RESET_HIGH) LOG->restored=set33(0);
    off();
    if (ST || MODE) LOG->restored=0;
    settle(150);
}
#else
static void phases(void){
    for (u32 n=0;n<3;n++){
        u32 mode=n==1;
        if(!on()) break;
        LOG->stage='0'+n;
        select_mode(mode);
        if(MODE!=mode) break;
        volatile struct sample *s=&LOG->phases[n];
        step(0);
        if(!settle(100)) goto close;
        step(1);
        if(!settle(1000)) goto close;
        step(2);
        s->started=TICK;
        s->mode=MODE;
        s->brightness=ST;
        s->reset_high=RESET_HIGH;
        if (s->mode!=mode || s->brightness!=3 || !s->reset_high) goto close;
        if(!settle(mode?8500:3000)) goto close;
        s->ended=TICK;
        s->done=1;
        LOG->completed=n+1;
close:
        off();
        if (!s->done || !settle(1500)) break;
    }
    select_mode(0);
    LOG->restored=(MODE==0 && ST==0);
    if (LOG->restored && LOG->completed==3) LOG->stage='D';
}
#endif
#ifndef MODEL
static void check_panel(void){
    LOG->stage='C';
    CALL(0xbaec);
    FN(0x238,void,u32,u32,u32)(0xfd58,0x1ffff080,0x200);
    FN(0x24e,void,u32,u32)(0x1ffff280,0x1518);
    CALL(0xc224);CALL(0xc030);CALL(0xbfd8);CALL(0xebc4);
    if (U32(0x1ffff270)!=48000000 || U32(0xe000ed08)!=0) return;
    TICK=0;
    U32(0xe000e010)=0;
    U32(0xe000e014)=47999;
    U32(0xe000e018)=0;
    U32(0xe000e010)=7;
    __asm volatile("cpsie i":::"memory");
    for (unsigned n=0;n<200000 && !TICK;n++) __asm volatile("nop");
    if (!TICK) return;
    LOG->stage='S';
    LOG->sw=on();
    if (!LOG->sw) return;
    CALL(0x92c4);CALL(0xa018);
    FN(0xa078,void,u32,u32)(0,0xe831);
    CALL(0xab40);
    display_only();
    LOG->stage='P';
    if (!settle(300) || !(U32(0x40048034)&(1u<<22))) return;
    for(unsigned i=0;i<4;i++) LOG->mux[i]=(U32(0x4004b010+4*i)>>8)&7;
    LOG->br=U8(SPI+1);LOG->c2=U8(SPI+2);LOG->c1=U8(SPI+3);
    if (LOG->mux[0]!=2 || LOG->mux[1]!=2 || LOG->mux[2]!=2 ||
        LOG->mux[3]!=1 || (LOG->c1&0x50)!=0x50 || (LOG->c2&0x41)!=0x40 ||
        MODE!=0 || ST!=0) return;
    LOG->ready=1;
    phases();
}
__attribute__((section(".entry"),used,noreturn))
void ram_start(u32 token){
    __asm volatile("cpsid i":::"memory");
    for (unsigned i=0;i<sizeof(*LOG);i++) ((volatile u8*)LOG)[i]=0;
    LOG->tag=token;
    check_panel();
    __asm volatile("cpsid i":::"memory");
    U32(0xe000e010)=0;
    U32(0xe000ed04)=1u<<25;
    LOG->inverse=~token;
    __asm volatile("dsb\n isb":::"memory");
    CALL(0x90f4);
    for (;;) {}
}
#endif
