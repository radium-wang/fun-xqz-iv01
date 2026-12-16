/* Host model for the A/B/A sequence, stability guards and switch-off. */
#undef TICK
#undef MODE
#undef ST
#undef RESET_HIGH
#undef LOG
static struct report record;
#define LOG (&record)
static u32 TICK, cutoff, ST, MODE, RESET_HIGH, switches, expected;
static void phases(void);
static int on(void){return TICK<cutoff;}
static int settle(u32 ms){TICK+=ms;return on();}
static void select_mode(u32 v){MODE=v;}
static void step(u32 v){
    if (v!=expected++ || v>2 || MODE!=(switches==1)) __builtin_trap();
    if(v==2){ST=3; RESET_HIGH=1;}
}
static void off(void){ST=0;RESET_HIGH=0;expected=0;switches++;}
#if defined(CONTROL_ONLY)
int main(void){
    for(cutoff=0;cutoff<24500;cutoff+=5){
        switches=0;TICK=0;record=(struct report){0};
        phases();
        if (ST || MODE || expected || switches>1) return 1;
        if (cutoff>23750 && (record.stage!='D'||switches!=1 || !record.restored ||
            record.completed!=1 || record.phases[0].mode ||
            record.phases[0].ended-record.phases[0].started!=22500)) return 2;
    }
    return 0;
}
#elif defined(HOLD_BACKLIGHT)
static unsigned command, written;
static int set33(u32 test){
    if (!RESET_HIGH || ST!=3 || MODE!=0 || !on()) __builtin_trap();
    if (test) written|=1u<<command;
    ++command;
    return 1;
}
int main(void){
    for(cutoff=0;cutoff<24500;cutoff+=5){
        switches=0;TICK=0;command=0;written=0;record=(struct report){0};
        phases();
        if (ST || MODE || expected || switches>1) return 1;
        if (cutoff>23750 && (record.stage!='D'||switches!=1 || !record.restored ||
            record.completed!=2 || command!=5 || written!=5 ||
            record.phases[0].ended-record.phases[0].started!=4000 ||
            record.phases[1].ended-record.phases[1].started!=8500)) return 2;
    }
    return 0;
}
#else
int main(void){
    for(cutoff=0;cutoff<24000;cutoff+=5){
        switches=0;TICK=0;record=(struct report){0};
        phases();
        if(!record.restored || ST || MODE || expected || switches>3) return 1;
        if(cutoff>22300){
            if(record.stage!='D'||switches!=3 || record.completed!=3) return 2;
            for(u32 n=0;n<3;n++){
                struct sample s=record.phases[n];
                if (!s.done||s.ended-s.started!=(n==1?8500:3000))return 3;
            }
        }
    }
    return 0;
}
#endif
