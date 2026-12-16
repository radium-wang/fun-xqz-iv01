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
volatile unsigned lock_busy,holding,altreads,direct,slow,phase,config_rc,native_endpoints;
AT(lock) int lock_bus(u32 mutex,u32 wait) {
    CHECK(mutex==0x200024cc && !wait && !holding);
    if (lock_busy) return 1;
    holding=1;return 0;
}
AT(unlock) int release_bus(u32 mutex){
    CHECK(mutex==0x200024cc && holding);holding=0;return 0;
}
AT(i2c) int bus(u32 base,struct op *o) {
    CHECK(!o->flags && o->dir==1);
    if (base==0x20002300) {
        CHECK(holding && o->addr==0x38 && !o->regsize && o->count==1 && U8(base+1)==0x85);
        altreads++;return 0x451;
    }
    CHECK(base==0x20002200 && !holding);
    if(o->addr==0x20){
        CHECK(o->reg==0x84 && o->count==1 && o->regsize==1 && U8(base+1)==0x85);
        *o->data=7;return 0;
    }
    CHECK(o->addr==0x38); reads++;
    if (U8(base+1)==0x27)slow++;
    if (!o->regsize) {direct++;CHECK(o->count==1);return 0x451;}
    if (!has_sensor || (has_sensor==3 && U8(base+1)!=0x27)) {
        if (phase==1)o->regsize=0;
        return phase==2?0x44e:0x451;
    }
    o->regsize=0;
    if (o->reg==0xa3) {CHECK(o->count==1);*o->data=has_sensor==2?0x42:0x54;return 0;}
    CHECK(!o->reg && o->count==9);
    u8 *f=o->data;
    f[0]=0;f[2]=press;f[3]=0x81;f[4]=44;f[5]=0x22;f[6]=88;
    return 0;
}
AT(stop) int stop(u32 h,int n,void *p){CHECK(h==H && n==1 && !p);stopped++;return 0;}
AT(run) void run(u32 h){CHECK(h==H);runs++;}
AT(reg) int reg(u32 h,const u16 *e,const u32 *cb){
    if (e[1]==0x281 || e[1]==0x202) {
        CHECK(h==H && e[0]==16 && !e[2] && cb[0] && cb[1]==H);
        native_endpoints++;
        return 0;
    }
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
AT(receive) int receive(u32 h,u32 ep,u8 *buf,unsigned n){
    CHECK(h==H && ep==2 && (u32)buf==0x200001c8 && n==16);
    return 0;
}
AT(configure) int configure(u32 h,struct request *q){
    CHECK(h==H && q->req==9);
    if (config_rc==1) {
        /* Execute the real R2 configuration callback, including 0x7574. */
        int rc=((int(*)(u32,u32))0x74d9)(h,q->val);
        CHECK(rc==1);
        return rc;
    }
    if (!config_rc) U8(0x200001c0)=q->val;
    return config_rc;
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
    U32(0x20002034)=0xc0;U32(0x20002038)=0x800;
    U32(0x20002104)=U32(0x20002108)=0x200;
    U8(0x20002202)=U8(0x20002203)=0x80;
    U8(0x20000658)=U8(0x2000065a)=U8(0x2000065c)=1;
    U32(H+96)=U8(H+104)=U8(0x200001c0)=0;
    U8(0x20002201)=U8(0x20002301)=0x85;
    U8(0x20002302)=U8(0x20002303)=0x80;
    U8(0x2000246c)=1;U8(0x20002459)=1;
    U8(0x200024dc)=1;U8(0x200024c9)=0;
    U8(0x2000065e)=1;
    lock_busy=holding=altreads=direct=slow=phase=native_endpoints=0;
    config_rc=1;
    has_sensor=sensor;press=reports=miss=reads=stopped=runs=endpoint=busy=0;
    CALL(0xf83c);
}
static void tick(unsigned time) {U32(0x20000474)=time;CALL(0x9328);}
AT(main) _Noreturn void start(void) {
    reset(0);
    CHECK(reads==1 && !ask(0x80,6,0x304,0x409,26) && length==26);
    CHECK(response[4]=='4' && response[8]=='W' && response[22]=='8' && response[24]=='5');
    CHECK(!ask(0x80,6,0x200,0,9) && miss==1);
    U8(0x2000065e)=0;tick(300);tick(7100);U8(0x2000065e)=1;tick(8000);
    CHECK(reads==1);tick(9800);tick(9820);tick(9840);tick(9860);tick(9880);tick(11000);
    CHECK(!ask(0x80,6,0x304,0x409,26) && response[6]=='A' && response[10]=='W' && response[12]=='W' && response[14]=='R' && response[16]=='R');
    CHECK(reads==4 && !holding && direct==1 && slow==2 && altreads==1 && !stopped && !reports && U8(0x20002201)==0x85);
    for (unsigned j=1;j<=2;j++){
        reset(0); phase=j;lock_busy=1;
        for (u32 t=8000;t<8400;t+=20) tick(t);
        CHECK(!ask(0x80,6,0x304,0x409,26) && response[10]==(j==1?'R':'D') && response[16]=='B');
        CHECK(!holding && !altreads && U8(0x20002201)==0x85);
    }
    reset(2);CHECK(reads==1 && !ask(0x80,6,0x200,0,57) && miss==1);
    reset(0);has_sensor=3;tick(6900);tick(6940);tick(6980);CHECK(stopped==1 && !runs);
    tick(7000);tick(7060);CHECK(runs==1 && !ask(0x80,6,0x200,0,57) && length==57);
    config_rc=0;
    CHECK(!ask(0,9,1,0,0) && endpoint==1);press=1;tick(7120);
    CHECK(reports==1 && slow==4 && U8(0x20002201)==0x85);
    reset(1);CHECK(reads==3);
    CHECK(!ask(0x80,6,0x200,0,57) && length==57 && response[4]==2 && response[52]==0x83);
    CHECK(!ask(0x81,6,0x2100,1,9) && length==9 && response[7]==50);
    CHECK(!ask(0x81,6,0x2200,1,50) && length==50 && response[1]==13);
    config_rc=5;
    CHECK(ask(0,9,1,0,0)==5 && !endpoint && !U32(H+96));
    config_rc=1;
    int configured=ask(0,9,1,0,0);
    CHECK(native_endpoints==2 && U8(0x200001c0)==1);
#ifdef R4_AS_INSTALLED
    CHECK(configured==1 && !endpoint && !U32(H+96));
    semi(4,"REPRODUCED R4: native config succeeded, HID EP3 missing\n");
    done(0);
#endif
    CHECK(!configured && endpoint==1 && U32(H+96));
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
    CHECK(ask(0,9,0,0,0)==1 && !U32(H+96) && endpoint==1);
    CHECK(ask(0x81,10,0,1,1)==5);
    semi(4,"PASS R4.1: boot / stable panel / W vs R / no PD bus write / lock / restore / absent or mismatched IC / early + late init / config 0, native 1, reject 5 / HID / contact / busy / release / deconfigure\n");
    done(0);
}
