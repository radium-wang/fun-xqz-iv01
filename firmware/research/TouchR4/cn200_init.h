/* FT7421-family candidate, no persistent changes. Keep PTE30 released
 * across panel startup; after stabilization also try a separate low pulse.
 * Only touch the volatile work-mode register if IDs match twice and the
 * device previously reported factory mode. No boot/upgrade/PD commands. */
#define SEL U32(0x4004d078)
#define DIR U32(0x400ff114)
#define OUT U32(0x400ff100)
#define PAD U32(0x400ff110)
#define E30 (1u<<30)
#define G4 U32(0x40048034)
#define G5 U32(0x40048038)
#define IBASE 0x40067000u
#define DIVIDER U8(IBASE+1)
struct request {u32 flags; u8 addr,dir; uint16_t pad; u32 reg,nreg; u8 *ptr; u32 len;};
struct trial {u32 tick; u8 levels, normal, slow, id;};
struct result {
    u32 pcr0,pcr1,early,step0,step2,low,release,done;
    u8 vr,pre,post,bridge0,bridge1,chip[4],mode,action,verify,frame[9],status;
    u8 pad[10];
    struct trial tries[16];
};
_Static_assert(sizeof(struct result)==192,"results size");
#define RES ((volatile struct result*)0x20001840u)
#ifndef INIT_MODEL
_Static_assert(sizeof(struct request)==24,"KL27 SDK");
static u8 transfer(u8 reg,volatile u8 *value){
    /* 0x84 reads the known PTN3460 bridge. NULL only denotes work mode. */
    u8 data[9]={0};
    u32 size=value==RES->frame?9:1;
    struct request op={0,reg==0x84?0x20:0x38,value!=0,0,reg,1,data,size};
    if((!value && reg) || !on() || !(G4&0x80) ||
       (U8(IBASE+2)&0xe5)!=0x80 || (U8(IBASE+3)&0xb0)!=0x80)return 'B';
    u32 rc=FN(0xb320,u32,u32,struct request*)(IBASE,&op);
    if((U8(IBASE+2)&0x20) && rc!=0x44f && rc!=0x44c){
        FN(0xb088,u32,u32)(IBASE);return 'E';
    }
    if(rc==0x451)return op.nreg?'W':'R';
    if(rc)return rc==0x44e?'D':'E';
    if(value)for(u32 i=0;i<size;i++)value[i]=data[i];
    return 'A';
}
#endif
/* Return 1 to continue only on first-address NACK. Any other outcome
 * ends the sequence, preserving partial replies rather than retrying. */
static __attribute__((noinline)) int identify(volatile u8 *id,volatile u8 *code){
    *code=transfer(0xa3,id);
    if(*code=='W')return 1;
    LOG->stage='I';
    if(*code!='A')return 0;
    RES->chip[0]=*id;
    for(u32 j=0;j<4;j++){
        u8 odd=j&1;
        if(j && (RES->status=transfer(odd?0x9f:0xa3,&RES->chip[j]))!='A')return 0;
        if(RES->chip[j]!=(odd?0x22:0x54))return 0;
    }
    LOG->stage='M';
    if((RES->status=transfer(0,&RES->mode))!='A')return 0;
    if(RES->mode==0x40){
        RES->action=transfer(0,0);
        if(RES->action!='A' || !settle(200))return 0;
    }else if(RES->mode!=0)return 0;
    if((RES->status=transfer(0,&RES->verify))!='A' || RES->verify)return 0;
    LOG->stage='F';
    if((RES->status=transfer(0,RES->frame))=='A' && !(RES->frame[0]&0x70)
        && RES->frame[2]<=10) LOG->stage='T';
    return 0;
}
static __attribute__((noinline)) int attempt(void){
    if(LOG->completed>=16 || !on() || !(PAD&E30) || (DIR&E30) ||
       SEL!=0x107 || DIVIDER!=0x85)return 0;
    volatile struct trial *t=&RES->tries[LOG->completed++];
    t->tick=TICK;
    t->levels=2|RESET_HIGH;
    if(!identify(&t->id,&t->normal))return 0;
    DIVIDER=0x27;
    int more=identify(&t->id,&t->slow);
    DIVIDER=0x85;
    return more;
}
static int wait_from(u32 t,u32 ms){
    u32 dt=TICK-t;
    return (dt>=ms || settle(ms-dt)) && on();
}
static __attribute__((noinline)) void sequence(void){
    LOG->stage='U';
    SEL=0x107; /* GPIO weak pull-up with unchanged slew setting */
    if(SEL!=0x107)return;
    DIR&=~E30;
    RES->early=TICK;
    if(!settle(201) || !attempt())return;
    select_mode(0);
    LOG->stage='P';
    LOG->unused[0]=1;
    step(0);RES->step0=TICK;
    if(!RESET_HIGH || !settle(30) || !attempt() || !wait_from(RES->step0,100))return;
    step(1);
    u32 s=TICK;
    if(!wait_from(RES->step0,250) || !attempt() || !wait_from(s,1000))return;
    step(2);RES->step2=TICK;
    if(!settle(220) || !RESET_HIGH || ST!=3 || !attempt() ||
       !wait_from(RES->step2,1500) || !attempt())return;
    LOG->stage='L';
    SEL=0x106; /* input only, weak pull-down */
    if(!settle(1) || SEL!=0x106 || (PAD&E30))return;
    RES->low=TICK;
    if(!settle(6) || (PAD&E30))return;
    SEL=0x107;
    RES->release=TICK;
    LOG->stage='H';
    if(!settle(1) || !(PAD&E30))return;
    static const uint16_t times[5]={202,302,502,1002,2002};
    for(u32 i=0;i<5;i++){
        if(!wait_from(RES->release,times[i]) || !attempt())return;
    }
    LOG->stage='N';
}
static __attribute__((noinline)) void phases(void){
    for(u32 i=0;i<sizeof(*RES);i++) ((volatile u8*)RES)[i]=0;
    LOG->stage='G';
    if((G5&0x3800)!=0x3800 || !(G4&0x80) || !on() || RESET_HIGH ||
       (U32(0x4004b004)&0x700)!=0x200 || (U32(0x4004b008)&0x700)!=0x200 ||
       DIVIDER!=0x85)return;
    u32 g=G4;
    G4=g|(1u<<20);
    if(!(G4&(1u<<20))){G4=g;return;}
    RES->vr=U8(0x40074001);
    G4=g;
    RES->pcr0=SEL;
    if((RES->vr&0x80) || G4!=g || SEL!=0x105 || !(DIR&E30) || ((OUT|PAD)&E30))return;
    RES->pre=transfer(0x84,&RES->bridge0);
    if(RES->pre!='A')return;
    sequence();
    RES->done=TICK;
    DIR|=E30;
    SEL=0x105;
    settle(2);
    RES->pcr1=SEL;
    RES->post=transfer(0x84,&RES->bridge1);
    if(LOG->unused[0]){off();settle(150);}
    LOG->restored=(SEL==0x105 && (DIR&E30) && !((PAD|OUT)&E30) &&
                   DIVIDER==0x85 && !MODE && !ST);
}
