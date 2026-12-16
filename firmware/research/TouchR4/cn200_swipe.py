"""Decode the 40 s in-RAM GPIO capture. Bit order matches cn200_swipe.h."""
import struct
from itertools import groupby

NAMES="PTA0 PTA1 PTA2 PTA3 PTA4 PTA18 PTA19 PTA20 PTB0 PTB1 PTC1 PTC2 PTC3 PTC4 PTC5 PTC6 PTC7 PTD4 PTD5 PTD6 PTD7 PTE0 PTE16 PTE30".split()
FLIP=1<<4
def check(ok,why):
    if not ok: raise RuntimeError(why)
def decode_swipe(buf,token):
    check(len(buf)==1792 and struct.unpack_from('<I',buf)[0]==token and
          struct.unpack_from('<I',buf,60)[0]==token^0xffffffff,'stale/incomplete capture')
    stage,n,restored,sw=buf[4:8]
    print('Stage, bins, restored, switch, ready',chr(stage),n,restored,sw,buf[15])
    start,end,samples,gap,initial,any_change,gates,orig=struct.unpack_from('<8I',buf,64)
    mux=buf[96:120]
    ref,passive=struct.unpack_from('<II',buf,120)
    print('ms',start,end,'samples',samples,'max gap (mod 48000)',gap,'initial',hex(initial),'edges',hex(any_change))
    print('mux',list(mux),'gates',hex(gates),'PTE30 original',hex(orig),'VREF',ref,'PTB passive',passive)
    check(buf[15]==1 and sw==1 and restored==1 and stage==68 and n==160 and
          40000<=end-start<=40100 and samples>n and gates&0x3e00==0x3e00 and
          not ref&0x80 and orig==0x105 and mux[4]==mux[23]==1,'incomplete acquisition')
    bins=list(struct.iter_unpack('<II',buf[128:1408]))
    seen=0
    prev=initial
    for last,events in bins:
        check(not ((last^prev)&~events) and max(last,events)<1<<24,'inconsistent bin')
        prev=last
        seen|=events
    check(seen==any_change,'unmatched edge mask')
    print('Valid digital pins',sum(bool(m) for m in mux),'of 24. Mean samples/s',round(1000*samples/(end-start)))
    for i,(up,down,first,last) in enumerate(struct.iter_unpack('<4I',buf[1408:])):
        bit=1<<i
        check(bool(seen&bit)==bool(up+down) and up-down==int(bool(prev&bit))-int(bool(initial&bit)),'counter mismatch')
        if not mux[i]: print('disabled',NAMES[i]);continue
        if not up+down:continue
        check(1<=first<=last<=end-start+1,'invalid edge timestamps')
        active=sum(1 for val,mask in bins if mask&bit and not (val|mask)&FLIP)
        idle=sum(1 for val,mask in bins if mask&bit and val&FLIP and not mask&FLIP)
        print(NAMES[i],'rise/fall',up,down,'first/last ms',first-1,last-1,'bins during key hold/idle',active,idle)
    print('Key transitions at 250 ms resolution')
    off=0
    for state,items in groupby(bins,lambda row: 'edge' if row[1]&FLIP else 'rest' if row[0]&FLIP else 'hold'):
        j=off+len(list(items))
        print(f'{off/4:.2f}–{j/4:.2f} s',state)
        off=j
    return bins
