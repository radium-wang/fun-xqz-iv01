/* Only for R4 + PANEL_RUN + PANEL_LOCAL + ADDRESS_PASS in SRAM.
 * The ordinary display startup still talks to its known bridge. The
 * address check itself issues only START, 7-bit address + W, STOP.
 * Records are two 128-bit ACK maps immediately after the result header.
 * Count bytes replace the two chip ID fields. No register or ID is read.
 */
#define ACKS ((volatile u8 *)0x20001820u)
#ifndef ADDRESS_MOCK
/* The R4 display init starts by clearing 52 bytes and reinitializing both
 * buses. The full BSS has just been cleared. Continue at the I2C1 part
 * (0x9ccc), omitting the I2C0 pin routine at 0x9cc8. Reproduce the exact
 * saved registers from 0x9cb0, r4=display state, r5=0. */
static __attribute__((naked,noinline)) void display_driver_only(void){
    __asm("push {r0,r1,r2,r4,r5,lr}\n"
          "ldr r4,=0x20000510\n"
          "movs r5,#0\n"
          "ldr r3,=0x9ccd\n"
          "bx r3\n .ltorg");
}
static u8 address_only(u8 addr){
    if (addr<8 || addr>0x77 || !(SC4&I1) || (C1&0x700)!=0x200 ||
        (C2&0x700)!=0x200 || (U8(BUS+2)&0xe5)!=0x80 ||
        (U8(BUS+3)&0xb0)!=0x80) return 'B';
    /* R4 B3C6 skips the subaddress. B468 jumps to B496, sending STOP
     * without calling the payload writer or reader. */
    struct op o;
    _Static_assert(sizeof o==24,"KL27 I2C ABI");
    FN(0x24e,void,struct op *,u32)(&o,sizeof o);
    o.addr=addr;
    u32 rc=FN(0xb320,u32,u32,struct op *)(BUS,&o);
    if ((U8(BUS+2)&0x20) && rc!=0x44f && rc!=0x44c){
        FN(0xb088,u32,u32)(BUS);return 'E';
    }
    return !rc?'A':rc==0x451?'W':'E';
}
#else
#undef ACKS
#define ACKS simulated_map
#endif
static u8 hit(unsigned pass,unsigned addr){
    return (ACKS[pass*16+(addr>>3)]>>(addr&7))&1;
}
static int address_pass(unsigned pass){
    volatile u8 *map=ACKS+16*pass;
    volatile u8 *count=pass?&LOG->id2:&LOG->id;
    *count=0;
    for(unsigned i=0;i<16;i++)map[i]=0;
    if (U8(BUS+1)!=0x85 || address_only(0x20)!='A') return 0;
    U8(BUS+1)=0x27;
    u32 start=TICK;
    int ok=1;
    for(unsigned addr=8;addr<=0x77;addr++){
        if (high()!=pass || (TICK-start)>100){ok=0;break;}
        u8 state=address_only(addr);
        if (state=='A') map[addr>>3]|=(u8)(1u<<(addr&7));
        else if (state!='W'){LOG->extra=addr;ok=0;break;}
        (*count)++;
    }
    U8(BUS+1)=0x85;
    return ok && *count==112 && high()==pass && hit(pass,0x20) &&
           address_only(0x20)=='A';
}
