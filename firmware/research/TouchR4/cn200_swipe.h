/* Digital levels only. All 24 mux-capable pins of the KL27 QFN32.
 * Keep the native LCD sequence. No additional SPI/I2C transfers.
 * 40 seconds in 160 bins, with the physical FLIP key as timing reference. */
#define SEL U32(0x4004d078)
#define DIR U32(0x400ff114)
#define OUT U32(0x400ff100)
#define E30 (1u<<30)
#define G4 U32(0x40048034)
#define G5 U32(0x40048038)
#define SYST U32(0xe000e018)
#define BINS 160u
struct scan {
    u32 start,end,samples,maxgap,initial,any,clock,orig;
    u8 mux[24];
    u32 ref,passive;
    struct {u32 end,edges;} bin[BINS];
    struct {u32 rise,fall,first,last;} pin[24];
};
_Static_assert(sizeof(struct scan)==1728,"SRAM bounds");
#define TRACE ((volatile struct scan*)0x20001840u)
static const u8 pins[24]={0,1,2,3,4,18,19,20,32,33,65,66,67,68,69,70,71,100,101,102,103,128,144,158};
static u32 levels(void){
    const u32 a=U32(0xf8000010),b=U32(0xf8000050),c=U32(0xf8000090),
              d=U32(0xf80000d0),e=U32(0xf8000110);
    return (a&31)|((a>>13)&0xe0)|((b&3)<<8)|((c&254)<<9)|
           ((d&240)<<13)|((e&1)<<21)|((e&0x10000)<<6)|((e&E30)>>7);
}
static __attribute__((noinline)) void count_event(u32 change,u32 value,u32 dt){
    for(u32 j=0;change;j++,change>>=1){
        if(!(change&1))continue;
        if(!TRACE->pin[j].first)TRACE->pin[j].first=dt+1;
        TRACE->pin[j].last=dt+1;
        if(value&(1u<<j)) TRACE->pin[j].rise++;
        else TRACE->pin[j].fall++;
    }
}
static __attribute__((noinline)) void listen(void){
    TRACE->clock=G5;
    for(u32 j=0;j<24;j++){
        u32 v=pins[j];
        TRACE->mux[j]=(U32(0x40049000+((v>>5)<<12)+4*(v&31))>>8)&7;
    }
    u32 previous=levels(), start=TICK, old=SYST, gap=0, total=0, any=0;
    TRACE->initial=previous;
    TRACE->start=start;
    LOG->stage='W';
    for(u32 i=0;i<BINS;i++){
        u32 changed=0, limit=(i+1)*250;
        do {
            u32 value=levels();
            u32 now=SYST;
            u32 delta=old+(old<now?48000:0)-now;
            if(delta>gap)gap=delta;
            old=now;
            u32 diff=value^previous;
            if(diff) {
                changed|=diff;
                count_event(diff,value,TICK-start);
                previous=value;
            }
            total++;
        } while(TICK-start<limit);
        TRACE->bin[i].edges=changed;
        TRACE->bin[i].end=previous;
        any|=changed;
        LOG->completed=i+1;
        CALL(0x8f34);
        if(!on() || !RESET_HIGH || ST!=3 || SEL!=0x107 || (DIR&E30)) break;
    }
    TRACE->end=TICK;
    TRACE->samples=total;
    TRACE->any=any;
    TRACE->maxgap=gap;
    if(LOG->completed==BINS)LOG->stage='D';
}
static __attribute__((noinline)) void monitor(void){
    u32 p=SEL;
    TRACE->orig=p;
    if(p!=0x105 || !(DIR&E30) || ((OUT|U32(0x400ff110))&E30))return;
    SEL=0x107; /* GPIO, preserve SRE and select weak pull-up */
    if(SEL==0x107){
        DIR&=~E30;
        if(!(DIR&E30) && settle(15))listen();
        DIR|=E30;
    }
    SEL=p;
    if(SEL!=p || !(DIR&E30) || (OUT&E30)) LOG->stage='X';
}
static __attribute__((noinline)) void prepare_inputs(void){
    LOG->stage='G';
    u32 gate=1u<<10, old=G5, ref=G4;
    volatile u32 *b=(volatile u32*)0x4004a000u;
    G4=ref|(1u<<20);
    if(!(G4&(1u<<20))){G4=ref;return;}
    TRACE->ref=U8(0x40074001);
    G4=ref;
    if((TRACE->ref&0x80) || G4!=ref) return;
    G5=old|gate;
    if((G5&0x3e00)==0x3e00){
        if((U32(0x40049010)&0x700)!=0x100 || (U32(0x400ff014)&16))goto restore;
        u32 x=b[0],y=b[1];
        if(!((x|y)&0x10f8700) && !(U32(0x400ff054)&3)){
            TRACE->passive=1;
            b[0]=0x100;b[1]=0x100;
            if(b[0]==0x100 && b[1]==0x100) monitor();
            b[0]=x;b[1]=y;
            if(b[0]!=x || b[1]!=y)LOG->stage='X';
        }else if((x&0x700)==0x200 && (y&0x700)==0x200)monitor();
    }
restore:
    if(!(old&gate))G5&=~gate;
    if((G5^old)&gate)LOG->stage='X';
}
static void phases(void){
    for(u32 i=0;i<sizeof(*TRACE);i++) ((volatile u8*)TRACE)[i]=0;
    if(!on())return;
    LOG->stage='A';
    select_mode(0);
    step(0);
    if(!settle(100))goto out;
    step(1);
    if(!settle(1000))goto out;
    step(2);
    if(!settle(300) || ST!=3 || !RESET_HIGH)goto out;
    prepare_inputs();
out:
    off();
    settle(150);
    LOG->restored=(LOG->stage!='X' && !MODE && !ST && SEL==0x105 &&
       (DIR&E30) && !((OUT|U32(0x400ff110))&E30));
}
