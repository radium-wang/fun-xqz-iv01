/* SRAM only; normal R4 panel startup. No extra bus transactions.
 * Sample digital input buffers, never remux an active bus. Excite PTE30 only
 * with the KL27's weak internal pulls while its output driver is off. */
#define E30 (1u<<30)
#define E_PCR U32(0x4004d078)
#define E_DIR U32(0x400ff114)
#define E_OUT U32(0x400ff100)
#define E_IN  U32(0x400ff110)
#define SCGC4 U32(0x40048034)
#define SCGC5 U32(0x40048038)
#define FAST_E 0xf8000110u
#define REF_CLOCK (1u<<20)
#define PORTS (15u<<10) /* PORTB to PORTE */
struct diagnostic {
    u32 start_pcr, end_pcr, gates, vref;
    u32 mux[6]; /* PTB0/1, PTC1/2, PTD5, PTE30 */
    struct {u32 ms, pins;} window[6];
    struct {u32 bits, settle, cycles;} edges[8];
    u32 count, passes;
};
_Static_assert(sizeof(struct diagnostic)==192,"extended report");
#define DLOG ((volatile struct diagnostic*)0x20001840u)
static u32 snapshot(void){
    return (U32(0x400ff050)&3u) | ((U32(0x400ff090)&6u)<<1) |
        (RESET_HIGH<<4) | ((E_IN&E30)>>25);
}
static void capture(u32 n){
    DLOG->window[n].ms=TICK;
    DLOG->window[n].pins=snapshot();
    LOG->completed=n+1;
}
static void pause_short(void){
    for(u32 n=0;n<2400;n++) __asm volatile("nop");
}
/* 32 unrolled samples on the fast GPIO port. The start and end SysTick
 * values bracket the entire sequence, including the PCR store. */
static __attribute__((noinline)) u32 edge(u32 up){
    u32 v[32], n=DLOG->count, p=DLOG->start_pcr;
    u32 before,after;
    if(n>=8 || (E_DIR&E30) || (E_OUT&E30) || (E_PCR&~3u)!=(p&~3u)) return 0;
    __asm volatile("cpsid i":::"memory");
    before=U32(0xe000e018);
#define READ_E(i) "ldr r3,[%[src]]\nstr r3,[%[dst],#" #i "]\n"
    __asm volatile(
        "str %[value],[%[pcr]]\n"
        READ_E(0)  READ_E(4)  READ_E(8)  READ_E(12)
        READ_E(16) READ_E(20) READ_E(24) READ_E(28)
        READ_E(32) READ_E(36) READ_E(40) READ_E(44)
        READ_E(48) READ_E(52) READ_E(56) READ_E(60)
        READ_E(64) READ_E(68) READ_E(72) READ_E(76)
        READ_E(80) READ_E(84) READ_E(88) READ_E(92)
        READ_E(96) READ_E(100) READ_E(104) READ_E(108)
        READ_E(112) READ_E(116) READ_E(120) READ_E(124)
        ::[value]"l"((p&~3u)|2u|up),[pcr]"l"(&E_PCR),
          [src]"l"(FAST_E),[dst]"l"(v):"r3","memory");
#undef READ_E
    after=U32(0xe000e018);
    __asm volatile("cpsie i":::"memory");
    u32 bits=0;
    for(u32 i=0;i<32;i++) bits|=((v[i]>>30)&1u)<<i;
    pause_short();
    u32 late=snapshot();
    DLOG->edges[n].bits=bits;
    DLOG->edges[n].settle=late;
    DLOG->edges[n].cycles=before+(before<after?48000u:0)-after;
    DLOG->count=n+1;
    return (late>>5)==up && (E_PCR&3u)==(2u|up);
}
static int probe(void){
    u32 p=DLOG->start_pcr;
    if(!on() || E_PCR!=p || p!=0x105 || !(E_DIR&E30) || (E_OUT&E30) ||
        (E_IN&E30) || (SCGC5&PORTS)!=PORTS) return 0;
    LOG->restored=0;
    E_PCR=(p&~3u)|2u;  /* select weak pull-down first */
    int ok=0;
    if(E_PCR==0x106){
        E_DIR&=~E30;
        pause_short();
        if(!(E_IN&E30)) {
            ok=1;
            for(u32 i=0;i<2 && ok;i++){
                u32 raised=edge(1);
                u32 lowered=edge(0);
                ok=raised && lowered;
            }
        }
    }
    E_DIR|=E30; /* output latch stays at the factory zero */
    E_PCR=p;
    pause_short();
    DLOG->end_pcr=E_PCR;
    LOG->restored=(E_PCR==p && (E_DIR&E30) && !((E_OUT|E_IN)&E30));
    if(ok && LOG->restored) {DLOG->passes++;return 1;}
    return 0;
}
static __attribute__((noinline)) void observe(void){
    DLOG->gates=SCGC5;
    if((SCGC5&PORTS)!=PORTS || !on())return;
    u32 clocks=SCGC4;
    SCGC4=clocks|REF_CLOCK;
    if(!(SCGC4&REF_CLOCK)){SCGC4=clocks;return;}
    DLOG->vref=U8(0x40074001);
    SCGC4=clocks;
    if((DLOG->vref&0x80) || SCGC4!=clocks) return;
    DLOG->mux[0]=U32(0x4004a000);DLOG->mux[1]=U32(0x4004a004);
    DLOG->mux[2]=U32(0x4004b004);DLOG->mux[3]=U32(0x4004b008);
    DLOG->mux[4]=U32(0x4004c014);
    DLOG->mux[5]=DLOG->start_pcr=E_PCR;
    for(u32 i=0;i<6;i++)
        if((DLOG->mux[i]&0x700)!=((i<2 && LOG->unused[0]) || i>3 ? 0x100:0x200)) return;
    capture(0);
    LOG->stage='L';
    if(!probe() || !on())return;
    LOG->stage='A';
    select_mode(0);
    step(0);
    capture(1);
    if(!settle(100))goto out;
    step(1);
    capture(2);
    if(!settle(1000))goto out;
    step(2);
    capture(3);
    if(!settle(2600) || ST!=3 || !RESET_HIGH)goto out;
    capture(4);
    LOG->stage='H';
    if(probe()) LOG->stage='D';
out:
    off();
    settle(150);
    capture(5);
    if(ST || !LOG->restored || E_PCR!=DLOG->start_pcr ||
       !(E_DIR&E30) || ((E_OUT|E_IN)&E30)) LOG->stage='X';
}
/* The display-only path skips PTB setup and all I2C0 traffic. If B0/B1
 * are disabled, enable high-impedance input buffers only, no pull or
 * direction changes. Never touch the I2C0 controller or its slaves. */
static __attribute__((noinline)) void phases(void){
    for(u32 i=0;i<sizeof(*DLOG);i++) ((volatile u8*)DLOG)[i]=0;
    LOG->stage='G';
    const u32 gate=1u<<10, old=SCGC5;
    volatile u32 *b=(volatile u32*)0x4004a000u;
    LOG->unused[1]=old;
    SCGC5=old|gate;
    if(SCGC5&gate){
        u32 x=b[0],y=b[1];
        if(!((x|y)&0x10f8700) && !(U32(0x400ff054)&3)){
            LOG->unused[0]=1;
            b[0]=0x100;
            b[1]=0x100;
            if(b[0]==0x100 && b[1]==0x100) observe();
            b[0]=x;b[1]=y;
            if(b[0]!=x || b[1]!=y)LOG->stage='X';
        }else if((x&0x700)==0x200 && (y&0x700)==0x200) observe();
    }
    if(!(old&gate)) SCGC5&=~gate;
    if((SCGC5^old)&gate)LOG->stage='X';
}
