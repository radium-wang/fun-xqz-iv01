/* Entered from the ROM API with an already trained host link. Never run
 * board init, change PD, touch LCD outputs, or assume the LCD is powered.
 * Inspect the port state before using only the stock display I2C bus.
 * Report before returning to ROM. No SysTick or interrupt dependencies. */
#if !defined(PANEL_LOCAL) || defined(ADDRESS_PASS) || defined(ALSO_I2C0) || defined(LIVE_VIDEO)
#error WARM_PANEL needs the isolated display bus only
#endif
#define D5 U32(0x4004c014)
#define D4 U32(0x4004c010)
#define DPIN U32(0x400ff0d0)
#define DDIR U32(0x400ff0d4)
#define CPIN U32(0x400ff090)
#define CDIR U32(0x400ff094)
#define SNAP ((volatile u32 *)0x20001820u)
static void wait_part(void){
    /* 24000 iterations at <=48 MHz. Units are not calibrated ms. */
    u32 count=24000;
    __asm volatile("1: subs %0,%0,#1\n bne 1b":"+l"(count)::"cc","memory");
}
static void held(void){
    u32 a=SC4,b=SC5;
    SNAP[0]=a;SNAP[1]=b;
    LOG->stage='M';
    SC5=b|PE|PC|(1u<<12);
    if ((SC5&0x3800)!=0x3800 || !ref_off()) goto out;
    u32 p=PCR,d=DIR&BIT,x=C1,y=C2;
    SNAP[2]=p;SNAP[3]=d;SNAP[4]=PIN&BIT;
    SNAP[5]=D4;SNAP[6]=D5;SNAP[7]=DDIR&0x30;SNAP[8]=DPIN&0x30;
    SNAP[9]=x;SNAP[10]=y;SNAP[11]=CPIN&6;
    /* A warm ROM call can leave all three muxes disconnected, PCR=5
     * (slew, pull selection, no pull enabled). Only accept measured
     * input-only defaults or the intact stock E30 low output. */
    int idle=p==5 && !d;
    if ((OUT&BIT) || (!idle && (p!=0x105 || !d))) goto out;
    LOG->stage='C';
    int alt=(x&0x700)==0x200 && (y&0x700)==0x200;
    if (!alt && (x!=5 || y!=5 || (CDIR&6))) goto out;
    SC4=a|I1;
    if (!(SC4&I1)) goto out;
    u8 ctrl=U8(BUS+2),f=U8(BUS+1),s=U8(BUS+3);
    SNAP[12]=ctrl;SNAP[13]=f;SNAP[14]=s;
    if ((s&0x30) || (ctrl && (ctrl!=0x80 || !alt))) goto out;
    if (!alt) {C1=0x203;C2=0x203;}
    if (!ctrl){U8(BUS+1)=0x27;U8(BUS+2)=0x80;}
    if (idle) PCR=0x106; /* input only, weak low baseline */
    wait_part();
    SNAP[15]=CPIN&6;
    if (SNAP[15]==6 && !high()){
        begin();
        for (u32 j=1;j<=300 && LOG->stage=='U';j++){
            wait_part();
            sample(j);
        }
        if (LOG->stage=='U') finish('T');
    }
    if (idle) PCR=p;
    if (!ctrl){U8(BUS+2)=0;U8(BUS+1)=f;}
    if (!alt){C1=x;C2=y;}
    wait_part();
    SNAP[16]=PCR;SNAP[17]=DIR&BIT;SNAP[18]=PIN&BIT;
    SNAP[19]=DPIN&0x30;
    SNAP[20]=PCR==p && (DIR&BIT)==d && !(OUT&BIT) && (!d || !high()) &&
             C1==x && C2==y && U8(BUS+1)==f && U8(BUS+2)==ctrl;
out:
    SC4=a;SC5=b;
    SNAP[21]=SC4==a && SC5==b;
}
__attribute__((section(".entry"),used,noreturn))
void ram_start(u32 token){
    __asm volatile("cpsid i":::"memory");
    init_record(token);
    for (unsigned j=0;j<22;j++) SNAP[j]=0;
    held();
    LOG->complete=~token;
    __asm volatile("dsb\n isb":::"memory");
    CALL(0x90f4);
    for (;;) {}
}
