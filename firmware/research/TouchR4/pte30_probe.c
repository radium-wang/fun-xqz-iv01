/* XQZ-IV01 R4. SRAM-only diagnostic. No flash driver or push-pull high.
 * Early check returns to ROM. PANEL_RUN instead wraps the R4 main loop. */
#include <stdint.h>
#include <stddef.h>
typedef uint32_t u32;
typedef uint8_t u8;
#define BIT (1u<<30)
#define VG (1u<<20)
#define PE (1u<<13)
#define PC (1u<<11)
#define I1 (1u<<7)
#define GPIO 0x100u
#define ISF (1u<<24)
#define BUS 0x40067000u
#define FN(a,r,...) ((r(*)(__VA_ARGS__))((uintptr_t)(a)|1u))
#define CALL(a) FN(a,void,void)()
#define U32(a) (*(volatile u32 *)(uintptr_t)(a))
#define U8(a) (*(volatile u8 *)(uintptr_t)(a))
#define SC4 U32(0x40048034)
#define SC5 U32(0x40048038)
#define VREF U8(0x40074001)
#define PCR U32(0x4004d078)
#define OUT U32(0x400ff100)
#define DIR U32(0x400ff114)
#define PIN U32(0x400ff110)
#define C1 U32(0x4004b004)
#define C2 U32(0x4004b008)
#define TICK U32(0x20000474)
struct op { u32 flags; u8 addr,dir; uint16_t pad; u32 reg,nreg; u8 *ptr; u32 n; };
struct record {
    u32 token, initial_pcr, final_pcr;
    u8 vref, stage, low, high, bridge, before, during, id;
    u8 second, id2, direct, after, restored, mode, extra, samples;
    u32 complete;
};
_Static_assert(sizeof(struct record)==32,"mailbox");
#if defined(LIVE_VIDEO) && (!defined(PANEL_RUN) || defined(PANEL_LOCAL) || defined(ALSO_I2C0) || defined(ADDRESS_PASS) || defined(MOCK))
#error Live test requires normal R4 startup and only I2C1 probe reads
#endif
#if defined(ADDRESS_PASS) && (defined(ALSO_I2C0) || !defined(PANEL_LOCAL) || !defined(PANEL_RUN))
#error Address test requires the local display only
#endif
#ifdef MOCK
#include "pte30_fixture.h"
#else
#define LOG ((volatile struct record *)0x20001800u)
static int ref_off(void){
    u32 old=SC4;
    SC4=old|VG;
    if (!(SC4&VG)) return 0;
    LOG->vref=VREF;
    SC4=old;
    return !(LOG->vref&0x80);
}
static unsigned high(void){return !!(PIN&BIT);}
#if defined(PANEL_LOCAL) && defined(ALSO_I2C0)
/* Only for the local LCD sequence, before starting PD. Leave the mux and
 * all PD devices alone. No subaddress, data write, scan or retry. */
static u8 check_other(void){
    const u32 b=0x40066000u, gate=1u<<6;
    if (!(SC5&0x400) || (U32(0x4004a000)&0x700)!=0x200 ||
        (U32(0x4004a004)&0x700)!=0x200 ||
        (U32(0x400ff050)&3)!=3) return 'M';
    u32 old=SC4;
    SC4=old|gate;
    u8 state='B';
    if ((SC4&gate) && !U8(b+2) && !(U8(b+3)&0x30)){
        u8 f=U8(b+1);
        U8(b+1)=0x27;
        U8(b+2)=0x80;
        for(unsigned n=0;n<200;n++) __asm volatile("nop");
        if (high() && (U8(b+3)&0xb0)==0x80 && (U32(0x400ff050)&3)==3){
            u8 byte=0;
            struct op req={0,0x38,1,0,0,0,&byte,1};
            u32 rc=FN(0xb320,u32,u32,struct op *)(b,&req);
            state=!rc?'A':rc==0x451?'R':'E';
            if ((U8(b+2)&0x20)&&rc!=0x44f&&rc!=0x44c){
                FN(0xb088,u32,u32)(b);
                state='E';
            }
        }
        U8(b+2)=0;
        U8(b+1)=f;
    }
    SC4=old;
    return state;
}
#endif
#ifdef ADDRESS_PASS
#include "panel_addresses.h"
#else
static u8 read_one(u8 addr,u8 reg,volatile u8 *value){
    u8 v=0;
    if (!(SC4&I1) || (C1&0x700)!=0x200 || (C2&0x700)!=0x200 ||
        (U8(BUS+2)&0xe5)!=0x80 || (U8(BUS+3)&0xb0)!=0x80) return 'B';
    struct op o={0,addr,1,0,reg,reg!=255,&v,1};
    u32 rc=FN(0xb320,u32,u32,struct op *)(BUS,&o);
    if ((U8(BUS+2)&0x20)&&rc!=0x44f&&rc!=0x44c){
        FN(0xb088,u32,u32)(BUS);return 'E';
    }
    if (!rc) {*value=v;return 'A';}
    if (rc==0x451) return o.nreg?'W':'R';
    return rc==0x44e?'D':'E';
}
#endif
#endif
static void begin(void){
    volatile struct record *r=LOG;
    r->stage='V';
    if (!ref_off() || !(SC5&PE)) return;
    u32 p=PCR;
    r->initial_pcr=p;
    r->stage='G';
    if ((p&0x10f8700u)!=GPIO || (OUT&BIT)) return;
    r->mode=!!(DIR&BIT);
#if defined(WARM_PANEL)
    if (r->mode && p!=0x105) return;
#elif defined(PANEL_RUN)
    if (!r->mode) return;
#else
    if (r->mode) return;
#endif
    r->low=high();
    if (r->low) return;
#ifdef ADDRESS_PASS
    r->stage='B';
    r->bridge=address_only(0x20);
    if (r->bridge!='A' || !address_pass(0)) return;
    r->before=hit(0,0x38)?'A':'W';
#else
    r->bridge=read_one(0x20,0x84,&r->extra);
#if defined(LIVE_VIDEO) || defined(WARM_PANEL)
    if (r->bridge!='A') return;
#endif
    r->before=read_one(0x38,0xa3,&r->id);
#endif
    r->stage='B';
    if (r->before!='W' && r->before!='R') return;
    r->stage='P';
    PCR=(p&~ISF)|3u;
    if ((PCR&0x703u)!=0x103u) {PCR=p&~ISF;return;}
    DIR&=~BIT;
    r->stage='U';
}
static void finish(u8 code){
    volatile struct record *r=LOG;
    if (r->mode) DIR|=BIT;
    PCR=r->initial_pcr&~ISF;
    r->final_pcr=PCR;
    r->restored=(!!(DIR&BIT)==r->mode && !(OUT&BIT) &&
                 (r->initial_pcr==r->final_pcr));
    r->stage=code;
}
static void sample(u32 ms){
    volatile struct record *r=LOG;
    if (r->stage!='U' || ms<2) return;
    if (!high() || (DIR&BIT) || (PCR&0x703)!=0x103){
        finish('L');return;
    }
    r->high=1;
    if (r->samples<255) r->samples++;
#ifdef LIVE_VIDEO
    if (ms<2200) return;
#else
    if (ms<300) return;
#endif
#if defined(PANEL_RUN) && !defined(MOCK) && !defined(PANEL_LOCAL) && !defined(LIVE_VIDEO)
    /* Let R4 do its single pre-existing, mutex-protected I2C0 read now.
     * The preceding poll ended at late=4. Never add a second PD read. */
    CALL(0x9328);
    if (!high()) {finish('L');return;}
#endif
#ifdef ADDRESS_PASS
    if(!address_pass(1)) {finish('E');return;}
    r->during=hit(1,0x38)?'A':'W';
    r->after=address_only(0x20);
#else
    r->during=read_one(0x38,0xa3,&r->id);
    if (!high()) {finish('L');return;}
    r->second=read_one(0x38,0xa3,&r->id2);
    if (r->during!='A' && r->second!='A')
        r->direct=read_one(0x38,255,&r->extra);
    r->after=read_one(0x20,0x84,&r->extra);
#if defined(PANEL_LOCAL) && defined(ALSO_I2C0) && !defined(MOCK)
    if (r->after=='A' && r->direct=='R' && high()) r->extra=check_other();
#endif
#endif
    finish(high()?'H':'L');
}
#ifndef MOCK
static void init_record(u32 token){
    for (unsigned i=0;i<32;i++) ((volatile u8 *)LOG)[i]=0;
    LOG->token=token;
}
#ifndef PANEL_RUN
static void delay(void){
    for (volatile unsigned i=0;i<4700;i++) __asm volatile("nop");
}
/* On exit of ROM Execute the exact clocks can differ. This is a bounded
 * settling delay only. Neither CC nor USB nor the PD I2C bus is changed. */
static void early(void){
    u32 a=SC4,b=SC5;
    SC5=b|PE|PC;
    SC4=a|I1;
    LOG->stage='M';
    if ((SC5&(PE|PC))!=(PE|PC) || !(SC4&I1)) goto done;
    u32 p=PCR,x=C1,y=C2;
    if ((p&0x10f8700) || (x&0x10f8700) || (y&0x10f8700) ||
        (DIR&BIT) || (OUT&BIT) || U8(BUS+2) || !ref_off()) goto done;
    u8 f=U8(BUS+1);
    PCR=0x102; /* weak pulldown input, no output driver */
    C1=0x203;C2=0x203;
    U8(BUS+1)=0x27;
    U8(BUS+2)=0x80;
    for (unsigned i=0;i<6;i++) delay();
    begin();
    for (unsigned i=0;i<300 && LOG->stage=='U';i++){delay();sample(i+1);}
    if (LOG->stage=='U') finish('T');
    U8(BUS+2)=0;
    U8(BUS+1)=f;
    C1=x;C2=y;PCR=p;
    if (PCR!=p || C1!=x || C2!=y || (DIR&BIT)) LOG->restored=0;
done:
    SC4=a;SC5=b;
}
__attribute__((section(".entry"),used,noreturn))
void ram_start(u32 token){
    __asm volatile("cpsid i":::"memory");
    init_record(token);
    early();
    LOG->complete=~token;
    __asm volatile("dsb\n isb":::"memory");
    CALL(0x90f4); /* stock runBootloader(NULL) */
    for (;;) {}
}
#elif defined(WARM_PANEL)
#include "cn200_held.h"
#elif defined(PANEL_LOCAL)
/* Run the display driver without the PD/USB application startup. Return
 * the result to ROM in the same mailbox as the independent early test.
 * The native 0x9d9c(0/1/2) sequence uses a 100/1000 ms timer pair. */
static int switch_on(void){return FN(0x8f8c,u32,u32)(0)==1;}
static void settle(u32 ms){
    u32 start=TICK;
    while ((TICK-start)<ms){
        CALL(0x8f34);
        CALL(0x9bb8);
    }
}
static void with_panel(void){
    LOG->stage='V';
    if (!ref_off()) return;
    CALL(0xbaec);
    FN(0x238,void,u32,u32,u32)(0xfd58,0x1ffff080,0x200);
    FN(0x24e,void,u32,u32)(0x1ffff280,0x1518);
    CALL(0xc224);CALL(0xc030);CALL(0xbfd8);CALL(0xebc4);
    LOG->stage='C';
    if (U32(0x1ffff270)!=48000000 || U32(0xe000ed08)!=0) return;
    /* Reuse the original 1 ms SysTick handler. Do not start a watchdog
     * that would remain configured while ROM is reading the result. */
    TICK=0;
    U32(0xe000e010)=0;
    U32(0xe000e014)=47999;
    U32(0xe000e018)=0;
    U32(0xe000e010)=7;
    __asm volatile("cpsie i":::"memory");
    for (unsigned n=0;n<200000 && !TICK;n++) __asm volatile("nop");
    if (!TICK) return;
    LOG->stage='S';
    if (!switch_on()) return;
    CALL(0x92c4);CALL(0xa018);
    FN(0xa078,void,u32,u32)(0,0xe831);
    CALL(0xab40);
#ifdef ADDRESS_PASS
    display_driver_only();
    settle(300);
    LOG->stage='A';
    if (!switch_on() || address_only(0x20)!='A') return;
#else
    CALL(0x9cb0);
    settle(300);
    LOG->stage='A';
    if (!switch_on() || read_one(0x20,0x84,&LOG->extra)!='A') return;
#endif
    for (u32 k=0;k<3;k++){
        u32 start=TICK;
        FN(0x9d9c,void,u32)(k);
        u32 gap=k==0?100:k==1?1000:2600;
        if (k==2) start=TICK;
        u32 dt=TICK-start;
        if (dt<gap) settle(gap-dt);
        if (!switch_on()) {LOG->stage='S';goto off;}
    }
    LOG->stage='Z';
    if (U8(0x20000540)==3 && (U32(0x400ff0d0)&(1u<<5))){
        begin();
        u32 start=TICK;
        while (LOG->stage=='U'){
            CALL(0x8f34);
            if (!switch_on() || TICK-start>500) finish('T');
            else sample(TICK-start);
        }
        settle(10);
        if (high()) LOG->restored=0;
    }
off:
    CALL(0x9d70);
    settle(150);
}
__attribute__((section(".entry"),used,noreturn))
void ram_start(u32 token){
    __asm volatile("cpsid i":::"memory");
    init_record(token);
    with_panel();
    __asm volatile("cpsid i":::"memory");
    U32(0xe000e010)=0;
    U32(0xe000ed04)=1u<<25;
    LOG->complete=~token;
    __asm volatile("dsb\n isb":::"memory");
    CALL(0x90f4);
    for (;;) {}
}
#else
#define LATE U8(0x200004f8)
#define PRESENT U8(0x200004fd)
#define STR ((volatile u8 *)0x200004d4)
static int panel_on(void){
    return U8(0x20000658) && U8(0x2000065a) && U8(0x2000065c) &&
           U8(0x2000065e) && U8(0x200001c0);
}
static void publish(void){
    volatile struct record *r=LOG;
    const char *digits="0123456789ABCDEF";
    u8 id=r->during=='A'?r->id:r->id2;
    int ok=r->during=='A'||r->second=='A';
    u8 msg[12]={'G',r->stage,r->bridge,r->before,r->during,r->second,
        r->direct,STR[16],r->after,(r->restored && !high())?'1':'0',
        ok?digits[id>>4]:'-',ok?digits[id&15]:'-'};
#ifdef LIVE_VIDEO
    /* No new access to the PD bus. Replace cached I2C0 result with a test
     * marker, and use the ID field for a run tag only if no ID was read. */
    msg[7]='V';
    if (r->before=='A') {id=r->id;ok=1;}
    if (!ok) id=(u8)r->token;
    msg[10]=digits[id>>4];msg[11]=digits[id&15];
#endif
    __asm volatile("cpsid i":::"memory");
    for (unsigned i=0;i<12;i++) STR[2+i*2]=msg[i]?msg[i]:'-';
    __asm volatile("cpsie i":::"memory");
}
/* Copy the unmodified board startup and loop call sequence. All ABI
 * addresses below are conditional on a complete, exact R4 readback. */
__attribute__((section(".entry"),used,noreturn))
void ram_start(u32 token){
    __asm volatile("cpsid i":::"memory");
    if (!ref_off()){CALL(0x90f4);for (;;){}}
    CALL(0xbaec);
    FN(0x238,void,u32,u32,u32)(0xfd58,0x1ffff080,0x200);
    FN(0x24e,void,u32,u32)(0x1ffff280,0x1518);
    init_record(token);
    __asm volatile("cpsie i":::"memory");
    CALL(0xc224);CALL(0xc030);CALL(0xbfd8);CALL(0xebc4);
    U8(0x4007d002)|=0x50;
    CALL(0x9108);
    FN(0x8f64,void,u32)(0xe839);
    CALL(0x92c4);CALL(0xa018);
    FN(0xa078,void,u32,u32)(0,0xe831);
    CALL(0xab40);CALL(0x9cb0);CALL(0xa4e4);CALL(0x772c);
    FN(0x7794,void,u32)(0xa20d);
    CALL(0x7be8);CALL(0xe86c);
    while (TICK<300) {
        CALL(0x8f34);CALL(0x9328);CALL(0x8fb8);CALL(0x77bc);
    }
    FN(0xa10c,void,u32,u32,u32,u32,u32)(U32(0x1ffff268),3,0xfc5c,127,0xfca2);
    u32 start=0,ended=0;
#ifdef LIVE_VIDEO
    /* V = waiting for the device's panel and USB states. Confirm the
     * actual DP link independently on the host. U = weak input interval.
     * Hand control back to the exact R4 loop even if no host reads this. */
    u32 stable=0;
    u8 saved[12];
    STR[2]='V';
#endif
    for (;;){
        CALL(0x8f34);CALL(0xaa5c);
#ifdef LIVE_VIDEO
        CALL(0x9328);
#else
        if (LOG->stage!='U') CALL(0x9328);
#endif
        CALL(0x8fb8);CALL(0x9bb8);CALL(0x77bc);CALL(0x7db8);
#ifdef LIVE_VIDEO
        if (LOG->complete){
            if (TICK-ended<10000) continue;
            __asm volatile("cpsid i":::"memory");
            for (unsigned i=0;i<12;i++) STR[2+i*2]=saved[i];
            __asm volatile("cpsie i":::"memory");
            break;
        }
        int ready=LATE==5 && panel_on() && U8(0x20000540) &&
                  (U32(0x400ff0d0)&0x20) && !PRESENT;
        if (!LOG->stage){
            if (PRESENT || TICK>35000){STR[2]='T';break;}
            if (!ready){stable=0;continue;}
            if (!stable) stable=TICK;
            if (TICK-stable<4500 || TICK<11500) continue;
            for (unsigned i=0;i<12;i++) saved[i]=STR[2+i*2];
            saved[0]='T';
            begin();start=TICK;
            if (LOG->stage=='U') STR[2]='U';
        }
        if (LOG->stage=='U'){
            if (!ready || TICK-start>2600) finish('T');
            else sample(TICK-start);
        }
        if (LOG->stage && LOG->stage!='U'){
            if (!ended) ended=TICK;
            if (TICK-ended>=40){
                publish();
                ended=TICK;
                LOG->complete=~token;
            }
        }
#else
        if (LOG->complete || PRESENT) continue;
        if (!LOG->stage && LATE==4 && panel_on() && STR[6]=='A' &&
            STR[14]=='R' && TICK>=4000 && TICK<30000){
            begin();start=TICK;
        }
        if (LOG->stage=='U'){
            if (!panel_on() || TICK-start>500) finish('T');
            else sample(TICK-start);
        }
        if (LOG->stage && LOG->stage!='U'){
            if (!ended) ended=TICK;
            if (TICK-ended>=40 && LATE==5){
                publish();
                LOG->complete=~token;
            }
        }
#endif
    }
#ifdef LIVE_VIDEO
    CALL(0xa31e);
    for (;;) {}
#endif
}
#endif
#endif
