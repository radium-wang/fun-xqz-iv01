#include "panel.h"
#include <assert.h>
#include <stdio.h>
static unsigned kind, reads, stops;
static uint8_t c1;
static bool mux_ok(void){return kind!=1;}
static bool clock_on(void){return kind!=2;}
static uint8_t control(void){return c1;}
static uint8_t bus_state(void){return kind==3 ? 0xa0 : 0x80;}
static unsigned end_transfer(void){++stops;c1=0x80;return 0;}
static unsigned transfer(struct read_op *op){
    assert(op->address==0x38 && op->direction==1 && op->flags==0 && op->subaddress_size==1);
    ++reads;
    if (reads==3){
        assert(op->subaddress==0 && op->count==9);
        if (kind==8) return 0x451;
        op->out[2]=1;
        return 0;
    }
    assert(reads<3 && op->subaddress==0xa3 && op->count==1);
    if (kind==4) return 0x451;
    if (kind==5) {c1=0xb0; return 0x450;}
    if (kind==10) return 0x44f;
    if (kind==11 && reads==2) return 0x451;
    op->out[0]=kind==6 || (kind==7 && reads==2) ? 0x22 : 0x54;
    return 0;
}
int main(void){
    const unsigned stages[]={FRAME_READY,MUX_OFF,CONTROLLER_OFF,BUS_ACTIVE,READING_ID,
        READING_ID,UNRECOGNIZED,DIFFERENT_ID,FRAME_READ,CONTROLLER_OFF,READING_ID,CHECK_ID};
    const unsigned expected[]={3,0,0,0,1,1,1,2,3,0,1,2};
    for (kind=0;kind<sizeof(stages)/sizeof(*stages);++kind){
        struct panel p={0};
        reads=stops=0;c1=kind==9?0:0x80;
        panel_step(&p,4096,true);
        panel_step(&p,6099,true);
        assert(reads==0);
        panel_step(&p,6100,false);
        panel_step(&p,6101,true);
        panel_step(&p,7900,true);
        assert(!p.finished && reads==0);
        for(unsigned t=7901;t<14000;t++)panel_step(&p,t,true);
        assert(p.finished && p.status.stage==stages[kind] && reads==expected[kind]);
        assert(stops==(kind==5));
        assert((p.status.frame[2]==1)==(kind==0));
    }
    puts("12/12 simulated panel paths passed");
}
