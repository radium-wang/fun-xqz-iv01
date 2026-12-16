"""Cortex-M0 smoke check with the linked R4 routines, no monitor access."""
from package4 import *
import sys
fixed='--as-installed' not in sys.argv
fw,syms=package(fixed=fixed)
obj=sp.check_output([CLANG,'--target=thumbv6m-none-eabi','-mcpu=cortex-m0','-Oz','-std=c11',
    '-ffreestanding','-Wall','-Wextra','-Werror',*([] if fixed else ['-DR4_AS_INSTALLED']),
    '-c','smoke4.c','-o','-'],cwd=ROOT)
# Keep the fixture separate from the actual R2 image and never install it.
# Use branches to local test doubles for the original board services.
ld=[LLD,'--nmagic','--image-base=0','--entry=start','--defsym=route=0x732d','--section-start=.text=0x1000',
    '--section-start=.rodata=0x15000','--section-start=.bss=0x20000a00','--section-start=.main=0x10000']
hooks={'i2c':0xb320,'init':0x76b4,'configure':0xdd7a,'reg':0xdaf6,'unreg':0xdb3a,
       'send':0xdada,'stop':0xd952,'run':0xda9c,'fallback':0x6000,'lock':0xbb38,'unlock':0xeb0c,
       'receive':0xdaea}
for i,name in enumerate(hooks):
    ld.append(f'--section-start=.{name}={hex(0x2000+0x400*i)}')
elf=sp.check_output(ld+['-o','-','/dev/stdin'],input=obj,cwd=ROOT)
base=struct.unpack_from('<I',elf,32)[0]
rom=bytearray(0x18000)
for i in range(struct.unpack_from('<H',elf,48)[0]):
    name,kind,flags,addr,off,size,*_=struct.unpack_from('<10I',elf,base+i*40)
    if flags&2 and kind==1 and size:
        require(addr>=0x1000 and addr+size<=len(rom),'fixture bounds')
        rom[addr:addr+size]=elf[off:off+size]
struct.pack_into('<II',rom,0,0x20004000,0x10001)
for i,(name,offset) in enumerate(hooks.items()):
    if name=='receive':
        # 0xdaea is only 12 bytes before the endpoint registration entry.
        # Branch to a free fixture slot for the full four-argument thunk.
        struct.pack_into('<H',rom,offset,0xe000|(((0xd902-offset-4)//2)&0x7ff))
        offset=0xd902
    if name in ('send','receive'):
        struct.pack_into('<5HI',rom,offset,0xb408,0x4b01,0x469c,0xbc08,0x4760,0x2001+0x400*i)
        continue
    struct.pack_into('<HHI',rom,offset,0x4b00 if offset%4==0 else 0x4b01,0x4718,0x2001+0x400*i)
    if offset%4:
        struct.pack_into('<I',rom,offset+6,0x2001+0x400*i)
for idx in range(13):struct.pack_into('<I',rom,0xed5c+4*idx,0x6001)
for a,b in [(0x733c,0x7354),(0x9328,0x97c4),(0xe6f8,0xe800),(0xf83c,0xf99c),(0xff58,0x10000),(0x238,0x24e)]:rom[a:b]=fw[a:b]
# Execute stock SET_CONFIGURATION handling, stubbing the actual USB hardware.
for lo,hi in [(0x74d8,0x74fc),(0x7574,0x7648)]:rom[lo:hi]=fw[lo:hi]
require(struct.unpack_from('<I',rom,0x7640)[0]==0x1ffff144,'RX length pointer')
struct.pack_into('<I',rom,0x7640,0x200025e0)
# Redirect MCU peripheral and low SRAM literals to ordinary emulated SRAM.
for mmio,ram in [(0x40048034,0x20002034),(0x4004b004,0x20002104),(0x40067000,0x20002200),(0x40066000,0x20002300),(0x1ffff2dc,0x2000245c),(0x1ffff43f,0x200025bf)]:
    old=struct.pack('<I',mmio);require(rom.count(old)==(3 if mmio==0x40067000 else 1),'literal count')
    rom=rom.replace(old,struct.pack('<I',ram))
# Match stack and incoming registers at the R2 EP0 injection site.
struct.pack_into('<8H',rom,0x732c,0xb5f0,0xb087,0x0017,0x0004,0x000d,0x780b,0x2060,0x2600)
struct.pack_into('<6H',rom,0x7354,0x9a04,0x603a,0x9a05,0x607a,0xb007,0xbdf0)
# Only a QEMU ELF with synthetic vectors. Exclude all flash configuration.
hdr=struct.pack('<16sHHIIIIIHHHHHH',b'\x7fELF\x01\x01\x01',2,40,1,0x10001,52,0,0x5000000,52,32,1,0,0,0)
ph=struct.pack('<8I',1,84,0,0,len(rom),len(rom),5,4)
out=ROOT/'QEMU_ONLY_touch_r4.elf'
out.write_bytes(hdr+ph+rom)
ret=sp.run(['qemu-system-arm','-M','microbit','-nodefaults','-display','none','-serial','none',
     '-monitor','none','-nic','none','-semihosting-config','enable=on,target=native','-kernel',out],timeout=5)
sys.exit(ret.returncode)
