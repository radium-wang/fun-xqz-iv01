#include <stdint.h>
typedef uint8_t u8;
typedef uint32_t u32;
struct { u8 id,id2,extra; } logrec;
#define LOG (&logrec)
static u8 simulated_map[32],divider=0x85;
static unsigned pin,TICK,fail,tries;
#define ADDRESS_MOCK 1
#define U8(a) divider
static unsigned high(void){return pin;}
static u8 address_only(u8 a) {
    if(a<8 || a>0x77)__builtin_trap();
    if(divider==0x27)tries++;
    if (fail==1 && a==0x43) return 'B';
    if (fail==2 && a==0x42)pin=0;
    if (fail==3 && a==0x42)TICK+=110;
    if (a==0x20 && fail!=4) return 'A';
    return pin && (a==8||a==0x38||a==0x77)?'A':'W';
}
#include "panel_addresses.h"
int main(void){
    if (!address_pass(0) || LOG->id!=112 || !hit(0,0x20) || hit(0,0x38) || divider!=0x85 || tries!=112) return 1;
    pin=1;
    if(!address_pass(1)||LOG->id2!=112||divider!=0x85 || tries!=224)return 2;
    for (unsigned i=0;i<128;i++) if(hit(1,i)!=(i==8||i==0x20||i==0x38||i==0x77))return 3;
    for(fail=1;fail<=4;fail++){pin=1;if(address_pass(1)||divider!=0x85)return 4;}
    return 0;
}
