/* QEMU micro:bit fixture only. No KL27 peripheral addresses. */
#include <stdint.h>
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned u32;
#define U8(a) (*(volatile u8 *)(a))
#define U32(a) (*(volatile u32 *)(a))
#define AT(name) __attribute__((used,section("." #name)))
#define H 0x20000138
#define CALL(a) ((void(*)(void))((a)|1))()
static void semi(u32 op,const void *arg) {
    register u32 r0 __asm("r0")=op;
    register const void *r1 __asm("r1")=arg;
    __asm volatile("bkpt #0xab":"+r"(r0),"+r"(r1)::"memory");
}
static _Noreturn void done(u32 n) {
    const u32 result[]={0x20026,n};
    semi(32,result);
    for (;;) {}
}
#define CHECK(x) do { if(!(x)) { semi(4,"Failure: " #x "\n");done(1); } }while(0)
struct request { u8 type, req;u16 val,index,len; };
struct op {u32 flags;u8 addr,dir;u16 pad;u32 reg,regsize;u8 *data;u32 count;};
volatile unsigned has_sensor,reads,miss,press,reports,busy,stopped,runs,endpoint;
volatile u8 last[5];
AT(i2c) int bus(u32 base,struct op *o) {
    CHECK(base==0x20002200 && !o->flags && o->dir==1 && o->regsize==1);
    if(o->addr==0x20){ CHECK(o->reg==0x84 && o->count==1);*o->data=7;return 0; }
    CHECK(o->addr==0x38); reads++;
    if (!has_sensor) return 0x451;
    if (o->reg==0xa3) {CHECK(o->count==1);*o->data=has_sensor==1?0x54:0x42;return 0;}
    CHECK(!o->reg && o->count==9);
    u8 *f=o->data;
    f[0]=0;f[2]=press;f[3]=0x81;f[4]=44;f[5]=0x22;f[6]=88;
    return 0;
}
AT(stop) int stop(u32 h,int n,void *p){CHECK(h==H && n==1 && !p);stopped++;return 0;}
AT(run) void run(u32 h){CHECK(h==H);runs++;}
AT(reg) int reg(u32 h,const u16 *e,const u32 *cb){
    CHECK(h==H && e[0]==8 && e[1]==0x383 && !e[2] && cb[0] && !cb[1]);
    U32(H+96)=cb[0];endpoint++;return 0;
}
AT(unreg) int unreg(u32 h,u32 e){CHECK(h==H && e==0x83);U32(H+96)=0;return 0;}
AT(send) int send(u32 h,unsigned ep,u8 *buf,unsigned n){
    CHECK(h==H && ep==3 && n==5);
    if (busy) return 2;
    for (unsigned i=0;i<5;i++) last[i]=buf[i];
    reports++;return 0;
}
AT(configure) int configure(u32 h,struct request *q){
    CHECK(h==H && q->req==9); U8(0x200001c0)=q->val;return 0;
}
AT(fallback) int fallback(void){miss++;return 0;}
AT(init) void init(void){}
extern int route(u32,struct request *,u32 *);
static volatile u8 *response;
static u32 length;
static int ask(u8 t,u8 req,u16 v,u16 idx,u16 n) {
    struct request q={t,req,v,idx,n};
    u32 out[2]={0};
    int r=route(H,&q,out);
    response=(volatile u8 *)out[0];length=out[1];
    return r;
}
static void reset(int sensor) {
    for (unsigned i=0;i<84;i++)U8(0x200004bc+i)=0;
    U32(0x200001bc)=H;
    U32(0x20002034)=0x80;U32(0x20002038)=0x800;
    U32(0x20002104)=U32(0x20002108)=0x200;
    U8(0x20002202)=U8(0x20002203)=0x80;
    U8(0x20000658)=U8(0x2000065a)=U8(0x2000065c)=1;
    U32(H+96)=U8(H+104)=U8(0x200001c0)=0;
    has_sensor=sensor;press=reports=miss=reads=stopped=runs=endpoint=busy=0;
    CALL(0xf83c);
}
static void tick(unsigned time) {U32(0x20000474)=time;CALL(0x9328);}
AT(main) _Noreturn void start(void) {
    reset(0);
    CHECK(reads==1 && !ask(0x80,6,0x304,0x409,18) && length==18);
    CHECK(response[6]=='P' && response[8]=='B' && response[10]=='5' && response[12]=='1');
    CHECK(!ask(0x80,6,0x200,0,9) && miss==1);
    tick(200);tick(4096);tick(6700);CHECK(reads==1);
    tick(6800);tick(7000);tick(9000);CHECK(reads==2 && !stopped && !reports && response[8]=='L');
    reset(2);CHECK(reads==1 && !ask(0x80,6,0x200,0,57) && miss==1);
    reset(0);has_sensor=1;tick(6900);CHECK(stopped==1 && !runs);
    tick(6940);tick(6990);CHECK(runs==1 && !ask(0x80,6,0x200,0,57) && length==57);
    reset(1);CHECK(reads==3);
    CHECK(!ask(0x80,6,0x200,0,57) && length==57 && response[4]==2 && response[52]==0x83);
    CHECK(!ask(0x81,6,0x2100,1,9) && length==9 && response[7]==50);
    CHECK(!ask(0x81,6,0x2200,1,50) && length==50 && response[1]==13);
    CHECK(!ask(0,9,1,0,0) && endpoint==1);
    CHECK(!ask(0x21,10,0x700,1,0) && !ask(0xa1,2,0,1,1) && response[0]==7);
    CHECK(!ask(0x81,10,0,1,1) && response[0]==0);
    CHECK(!ask(1,11,0,1,0) && ask(1,11,1,1,0)==5);
    press=1;tick(7100);CHECK(reports==1 && last[0]==3 && last[1]==44 && last[2]==1 && last[3]==88 && last[4]==2);
    CHECK(!ask(0xa1,1,256,1,5) && length==5 && response[0]==3);
    press=0;U8(H+104)=1;tick(7120);CHECK(reports==1);
    press=1;U8(H+104)=0;tick(7140);CHECK(reports==2 && !last[0]);
    tick(7160);CHECK(reports==3 && last[0]==3);
    press=2;tick(7180);CHECK(!last[0]);
    press=1;tick(7200);U8(0x2000065a)=0;tick(7220);CHECK(!last[0]);
    CHECK(!ask(0,9,0,0,0) && !U32(H+96));
    CHECK(ask(0x81,10,0,1,1)==5);
    semi(4,"PASS: no panel / mismatch / early + late init / HID control / contact / busy / release / deconfigure\n");
    done(0);
}
