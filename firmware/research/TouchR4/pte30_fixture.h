/* Host-only register model, never linked into the probe. */
#undef LOG
#undef SC5
#undef PCR
#undef DIR
#undef OUT
static struct record record;
#define LOG (&record)
static u32 SC5, PCR, DIR, OUT;
static unsigned vref_enabled, grounded, ack, reads;
static int ref_off(void){return !vref_enabled;}
static unsigned high(void){return !grounded && !(DIR&BIT) && (PCR&3)==3;}
static u8 read_one(u8 addr,u8 reg,volatile u8 *dst){
    if (addr==0x20 && reg==0x84) return 'A';
    if (addr!=0x38 || (reg!=0xa3 && reg!=255)) __builtin_trap();
    ++reads;
    if (high() && ack){*dst=0x54;return 'A';}
    return reg==255?'R':'W';
}
static void begin(void);
static void sample(u32);
int main(void){
    for (unsigned n=0;n<6;n++){
        record=(struct record){0};
        SC5=PE;
#ifdef PANEL_RUN
        DIR=BIT|0x10000;PCR=GPIO|1;
#else
        DIR=0x10000;PCR=GPIO|2;
#endif
        OUT=0x10000;
        if (n==5) PCR=0x200;
        u32 prevdir=DIR,prevp=PCR;
        reads=0;vref_enabled=n==0;grounded=n==1;ack=n==2;
        begin();
        for(unsigned t=1;t<=320;t++){
            if(n==3 && t==269) grounded=1;
            sample(t);
            if(OUT!=0x10000 || !(DIR&0x10000)) return 1;
        }
        if (PCR!=prevp || DIR!=prevdir || LOG->stage!="VLHLHG"[n]) return 2;
        if((n==0||n==5) && reads) return 3;
        if((n==1||n==3) && reads!=1) return 4;
        if(n==2 && (reads!=3 || LOG->id!=0x54 || LOG->id2!=0x54)) return 5;
        if(n==4 && (reads!=4 || LOG->during!='W' || LOG->direct!='R')) return 6;
        if(n>0 && n<5 && !LOG->restored) return 7;
    }
    return 0;
}
