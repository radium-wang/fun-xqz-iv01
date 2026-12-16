"""R2-specific offline linker. No USB access. Does not publish artifacts."""
from build import ROOT, R2, CLANG, LLD
import struct
import subprocess as sp
from hashlib import sha256
from pathlib import Path
src=(ROOT.parents[1]/'r2/XQZ-IV01_auto_display_r2.bin').read_bytes()
def require(value,msg):
    if not value: raise RuntimeError(msg)
def bl(pc,target):
    delta=target-(pc+4)
    require(not delta%2 and abs(delta)<0x400000,'BL alignment/range')
    return struct.pack('<HH',0xf000|((delta>>12)&2047),0xf800|((delta>>1)&2047))
def linked():
    obj=sp.check_output([CLANG,'--target=thumbv6m-none-eabi','-mcpu=cortex-m0plus','-Oz','-std=c11',
        '-ffreestanding','-Wall','-Wextra','-Werror','-fno-unwind-tables','-ffunction-sections',
        '-fdata-sections','-c','touch_r3.c','-o','-'],cwd=ROOT)
    elf=sp.check_output([LLD,'--nmagic','-T','r3.ld','-o','-','/dev/stdin'],cwd=ROOT,input=obj)
    require(elf[:7]==b'\x7fELF\x01\x01\x01' and elf[18:20]==b'\x28\0','ARM ELF')
    base=struct.unpack_from('<I',elf,32)[0]
    count,index=struct.unpack_from('<HH',elf,48)
    hdr=[struct.unpack_from('<10I',elf,base+i*40) for i in range(count)]
    def raw(i):
        _,_,_,_,off,n,*_=hdr[i]
        return elf[off:off+n]
    def string(tab,off):return raw(tab)[off:].split(b'\0',1)[0].decode()
    parts={};syms={}
    for i,(name,kind,flags,addr,_,size,link,*_) in enumerate(hdr):
        if flags&2 and size:
            require(kind==1,'unsupported section')
            parts[string(index,name)]=(addr,raw(i))
        if kind==2:
            for pos,val,n,info,_,_ in struct.iter_unpack('<IIIBBH',raw(i)):
                if info&15==2:syms[string(link,pos)]=val
    return parts,syms
def package():
    require(len(src)==65536 and sha256(src).hexdigest()==R2,'unexpected input')
    parts,syms=linked()
    bounds={'.loop':(0x9328,0x97c4),'.constants':(0xe6f8,0xe800),'.check':(0xf83c,0xf99c)}
    require(parts.keys()==bounds.keys(),'section set')
    image=bytearray(src)
    for name,(offset,data) in parts.items():
        start,limit=bounds[name]
        require(offset==start and 0<len(data)<=limit-start,'bounds')
        image[offset:offset+len(data)]=data
    require(syms['touch_poll']==0x9329 and syms['touch_init']==0xf83d,'entry points')
    # Preserve the non-HID vendor request path at 737E. 7354 expects the
    # status in r0. Before the new call, r4=h, r5=setup, r3=bmRequestType.
    h=0x733c
    def conditional(at,dest,op):
        d=dest-at-4
        require(not d%2 and -256<=d<=254,'branch')
        return op | ((d//2)&255)
    pre=struct.pack('<6H',0x4203,conditional(0x733e,0x7348,0xd000),
        0x2ba1,conditional(0x7342,0x7348,0xd000),0x2b21,conditional(0x7346,0x737e,0xd100))
    code=pre+bytes.fromhex('2900200005ab04aa')+bl(0x7350,syms['dispatch']&~1)
    require(src[h:h+24].hex()=='03421ed1344b9200d658002e08d02900200005ab04aab047' and len(code)==24,'EP0 ABI')
    image[h:h+24]=code
    require(src[0x772e:0x7732]==bl(0x772e,0x76b4),'init ABI')
    image[0x772e:0x7732]=bl(0x772e,0xf83c)
    approved=[(h,h+24),(0x772e,0x7732),*bounds.values()]
    diff=[i for i,(a,b) in enumerate(zip(src,image)) if a!=b]
    require(all(any(a<=i<b for a,b in approved) for i in diff),'out of scope')
    require({i & ~1023 for i in diff}=={0x7000,0x7400,0x9000,0x9400,0xe400,0xf800},'sectors')
    require(sha256(image).hexdigest()=='fe4a523504d30eb55cb08ad9e62130c114eea38f592233a0898182d47fb67314','R3 build mismatch')
    return bytes(image),syms
if __name__=='__main__':
    data,syms=package()
    print({name:hex(addr) for name,addr in syms.items()})
    print('bytes changed',sum(a!=b for a,b in zip(src,data)), 'R3',sha256(data).hexdigest())
