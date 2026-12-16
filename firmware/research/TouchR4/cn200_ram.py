"""XQZ-IV01, exact R4 only. Build in a pipe, all writes fixed to SRAM.
No Flash programming, arbitrary memory access, or user-supplied payloads.
Run without flags for offline verification. Requires cn200_hid.py for USB.
"""
from pathlib import Path
from functools import lru_cache
import hashlib, re, secrets, struct, subprocess as sp, sys, time
from package4 import CLANG, LLD, R4, package

ROOT=Path(__file__).resolve().parent
SENSE='8abd09bab11a3d081ad9105bec5a79233cfa65d6030d59a96176c133f0bd2d51'
LENGTH=1888
START=0x20001000
MAIL=0x20001800
SIZE=256
TOP=0x20003000
STACK=TOP-16  # aligned within the last SRAM block for ROM Execute
SWIPE_HASH='cafeca21fd73afac5eac96d1df43a28abeb38f0871672bf340936088f9f55bc3'
SWIPE_LENGTH=1696
SWIPE_REPORT=1792
INIT_HASH='e3debe6e0daaed49815eb7513360e6027b49e0ef98f929f7c03382307ba8076e'
INIT_LENGTH=2048
VIDEO_HASH='ff3050b807bcf415b453c8af376bac7d0ee8df93024bd5119f5ee4d897663874'
VIDEO_LENGTH=1760
HELD_HASH='9ea3a39c234243b65386d1133bb2d797dd977c4ed2b875aa913f0e935313114d'
HELD_LENGTH=1568
PROBES={
    'sense': (LENGTH,SENSE,('-DCN200_SENSE',),'panel_test.c'),
    'swipe': (SWIPE_LENGTH,SWIPE_HASH,('-DCN200_SWIPE',),'panel_test.c'),
    'init': (INIT_LENGTH,INIT_HASH,('-DCN200_INIT',),'panel_test.c'),
    'video': (VIDEO_LENGTH,VIDEO_HASH,('-DPANEL_RUN','-DLIVE_VIDEO'),'pte30_probe.c'),
    'held': (HELD_LENGTH,HELD_HASH,('-DPANEL_RUN','-DPANEL_LOCAL','-DWARM_PANEL'),'pte30_probe.c'),
}
# Offline comparison only. These three binaries are not upload candidates.
PANEL_MODELS={
    'normal-test-normal': (832,'44a58ec96af681788497ccdcdccf47675509c79aa3cf9161519cbc3811e83f5d',(),'panel_test.c'),
    'hold-backlight': (960,'7cf8c0fe42364ff6004ada41fffa368b7f56ee39a16f1a85e3e65b8836c2651a',('-DHOLD_BACKLIGHT',),'panel_test.c'),
    'control-only': (768,'4fd1512abc37cdb7b98c9e04226577d6b21f43aa7048f510c76f90ab031411ee',('-DCONTROL_ONLY',),'panel_test.c'),
}
APPROVED={entry[:2] for entry in PROBES.values()}
LENGTHS={n for n,_ in APPROVED}

def check(ok,why):
    if not ok: raise RuntimeError(why)
def digest(b):return hashlib.sha256(b).hexdigest()
@lru_cache(maxsize=1)
def local_r4():
    local,_=package()
    check(len(local)==65536 and digest(local)==R4 and struct.unpack_from('<I',local)[0]==TOP,'local R4 mismatch')
    return local
def build(mode='sense'):
    local_r4()
    size,sha,flags,source=(PROBES if mode in PROBES else PANEL_MODELS)[mode]
    obj=sp.check_output([CLANG,'--target=thumbv6m-none-eabi','-mcpu=cortex-m0plus',
        '-mthumb','-Oz','-std=c11','-ffreestanding','-Wall','-Wextra','-Werror',*flags,'-c',source,'-o','-'],cwd=ROOT)
    raw=sp.check_output([LLD,'--oformat=binary','-T','../TouchR3/ram.ld','-o','-','/dev/stdin'],input=obj,cwd=ROOT)
    check(0<len(raw)<=MAIL-START and len(raw)%32==0 and (len(raw),digest(raw))==(size,sha),
          f'{mode} build mismatch: {len(raw)} bytes, SHA-256 {digest(raw)}')
    return raw

def command(h,tag,*words):
    check(tag in (3,4,7,9,11),'command')
    if tag==4:check(len(words)==2 and words[0]==START and words[1] in LENGTHS,'SRAM boundary')
    if tag==9:check(len(words)==3 and words[0]==START+1 and words[2]==STACK,'entry guard')
    if tag==3:check(words in ((0,65536),(MAIL,SIZE),(MAIL,SWIPE_REPORT)) or
                    (len(words)==2 and words[0]==START and words[1] in LENGTHS),'read boundary')
    if tag==7:check(words in ((1,),(4,),(14,),(15,),(17,)),'property')
    if tag==11:check(not words,'reset')
    h.send(1,struct.pack('<4B%dI'%len(words),tag,int(tag==4),0,len(words),*words))

def reply(h,tag,expected):
    report,out=h.recv()
    check(report==3 and len(out)>=8,'invalid response '+repr((report,out[:16])))
    typ,flags,res,n=out[:4]
    check(1<=n<=7 and len(out)==4+4*n,'invalid response size '+out.hex())
    words=struct.unpack_from('<%dI'%n,out,4)
    check(words[0]==0 and typ==expected,'BL response to %02x: %s'%(tag,out.hex()))
    if expected==0xa0: check(words[1:]==(tag,),'wrong command echo')
    return words[1:]
def status(h,tag):return reply(h,tag,0xa0)
def identify(h):
    for prop,want in [(1,0x4b010100),(4,65536),(14,0x1ffff000),(15,16384),(17,0)]:
        command(h,7,prop)
        got=reply(h,7,0xa7)
        check(got==(want,),f'BL property {prop}: {got}')
    print('K1.1.0, 64 KiB Flash, 16 KiB SRAM, read enabled',flush=True)
def read(h,address,length):
    command(h,3,address,length)
    check(reply(h,3,0xa3)==(length,),'read length')
    out=bytearray()
    while len(out)<length:
        typ,d=h.recv()
        check(typ==4 and 0<len(d)<=min(32,length-len(out)),'bad data report %s'%str((typ,len(d))))
        out.extend(d)
    status(h,3)
    return bytes(out)
def verify(h):
    actual=digest(read(h,0,65536))
    print('Flash SHA-256',actual,flush=True)
    check(actual==R4,'not the installed R4')
def upload(h,payload):
    check((len(payload),digest(payload)) in APPROVED and START+len(payload)<=MAIL,'unexpected SRAM probe')
    command(h,4,START,len(payload))
    status(h,4)
    for i in range(0,len(payload),32):h.send(2,payload[i:i+32])
    status(h,4)
    check(read(h,START,len(payload))==payload,'SRAM readback mismatch')
    print('SRAM verified',len(payload),flush=True)
def decode(buf,token):
    check(len(buf)==SIZE and struct.unpack_from('<I',buf)[0]==token and
          struct.unpack_from('<I',buf,60)[0]==token^0xffffffff,'stale/incomplete report')
    stage,n,restored,sw=buf[4:8]
    print('stage',chr(stage),'windows',n,'PTE30 restored',restored,'switch',sw,'ready',buf[15])
    check(buf[15]==1 and stage in b'GLAHDX','preflight stopped')
    p0,p1,clocks,vref,*mux=struct.unpack_from('<10I',buf,64)
    count,passes=struct.unpack_from('<II',buf,248)
    passive,old=struct.unpack_from('<II',buf,52)
    print('PTB input-only',passive,'prior gates',hex(old))
    print('PCR',hex(p0),hex(p1),'SCGC5',hex(clocks),'VREF',hex(vref),'mux',list(map(hex,mux)))
    check(n<=6 and count<=8 and passes<=2,'invalid mailbox counts')
    print('ms | I2C0 SCL SDA | I2C1 SCL SDA | LCD_RESET E30')
    for i in range(n):
        ms,bits=struct.unpack_from('<II',buf,104+8*i)
        check(bits<64,'bad pins')
        print(ms,' '.join(str((bits>>k)&1) for k in range(6)))
    for i in range(count):
        raw,late,cycles=struct.unpack_from('<III',buf,152+12*i)
        s=f'{raw:032b}'[::-1]
        print('before' if i<4 else 'on', 'down' if i%2 else 'up  ',s,'late',late>>5,'other pins',hex(late&31),'cycles',cycles)
    check(stage==ord('D') and n==6 and count==8 and passes==2 and restored==1 and p0==p1==0x105 and
          not vref&0x80 and (clocks&0x3c00)==0x3c00 and passive in (0,1) and
          [(v>>8)&7 for v in mux]==[2-passive,2-passive,2,2,1,1],'incomplete test')
    check(all((struct.unpack_from('<I',buf,156+12*i)[0]>>5)==1-i%2 for i in range(8)),'unexpected settled levels')
    print('Local samples only. No continuity verdict.')
def hub_address(port):
    check(re.fullmatch('[0-9a-fA-F]{8}',port) and len(port.rstrip('0'))>2,'invalid USB location')
    return port.rstrip('0')[:-1].ljust(8,'0')
def location(name='Kinetis Bootloader'):
    rows=sp.check_output(['/usr/sbin/ioreg','-p','IOUSB','-w0'],text=True).splitlines()
    hits=[r.split(name+'@')[1].split()[0] for r in rows if name+'@' in r]
    check(len(hits)==1,'need exactly one '+name)
    hub='General Purpose USB Hub@'+hub_address(hits[0])+' '
    check(any(hub in r for r in rows),'unexpected upstream hub')
    return hits[0]
def connect_again(loc,swipe=False):
    limit=time.monotonic()+(62 if swipe else 18)
    time.sleep(4.6)
    while time.monotonic()<limit:
        try:
            if location()==loc:return
        except RuntimeError:pass
        time.sleep(.25)
    raise RuntimeError('ROM did not return on expected port')
def decode_init(buf,token):
    check(len(buf)==SIZE and struct.unpack_from('<I',buf)[0]==token and
          struct.unpack_from('<I',buf,60)[0]==token^0xffffffff,'stale/incomplete report')
    stage,n,restored,sw=buf[4:8]
    pre,post,early,s0,s2,low,release,done=struct.unpack_from('<8I',buf,64)
    print('stage',chr(stage),'windows',n,'restored',restored,'PTE30 PCR',hex(pre),hex(post))
    print('release, step0, step2, observed low, release2, done ms',early,s0,s2,low,release,done)
    print('VREF',buf[96],'bridge before/after',buf[97:99],buf[99:101].hex())
    if stage in b'IMFT':
        print('Raw ID/mode/frame slots, unused bytes are zero',buf[101:118].hex())
    check(n<=10 and restored==sw==buf[15]==1 and pre==post==0x105 and
          not buf[96]&0x80 and buf[97:99]==b'AA','incomplete test or bridge unavailable')
    rows=[struct.unpack_from('<I4B',buf,128+8*i) for i in range(n)]
    for t,levels,normal,slow,chip in rows:
        print(t,'ms: E30, PTD5',levels>>1,levels&1,'normal/slow',chr(normal),chr(slow) if slow else '-',
              'ID',hex(chip) if 65 in (normal,slow) else 'not read')
    if buf[106]:
        check(buf[101:105]==bytes.fromhex('54225422') and buf[105]==64,'invalid mode change')
    if stage==ord('N'):
        check(n==10 and all(a==b==87 and lv==2+(j>0) and chip==0 for j,(_,lv,a,b,chip) in enumerate(rows))
              and not any(buf[101:118]) and early<s0<s2<low<release<done+1 and release-low>=5
              and rows[0][0]-early>=200 and rows[5][0]-release>=200 and rows[-1][0]-release>=2000,
              'inconsistent NACK report')
        print('20 first-address NACKs. No configuration sent.')
    elif stage==ord('T'):
        check(buf[101:105]==bytes.fromhex('54225422') and buf[107]==0 and buf[117]==65 and
              not buf[108]&0x70 and buf[110]<=10,'invalid work-mode readback')
        print('Family ID and plausible working-mode frame. Touch coordinates still require verification.')
    else:
        print('Stopped without a confirmed working-mode frame.')
    return rows
def live(mode):
    from cn200_hid import Hid
    swipe=mode=='swipe'
    video=mode=='video'
    raw=build(mode) if mode!='check' else None
    if video:
        from cn200_video import observe,Reader,dp_state
        Reader()
        print('Before SRAM launch, DP',dp_state(),flush=True)
    loc=location()
    token=secrets.randbits(30)|0x40000000
    with Hid() as h:
        identify(h)
        verify(h)
        if raw is None:return
        upload(h,raw)
        if swipe:
            print('Swipe test. Panel sequence starts in 8 seconds.',flush=True)
            time.sleep(8)
        print('Executing only from SRAM, token',hex(token),flush=True)
        command(h,9,START+1,token,STACK)
        status(h,9)
    print('ROM accepted the diagnostic',flush=True)
    if video:
        observe(loc,token)
        return
    connect_again(loc,swipe)
    time.sleep(.5)
    with Hid() as h:
        identify(h)
        buf=read(h,MAIL,SWIPE_REPORT if swipe else SIZE)
        print('report',buf.hex(),flush=True)
        verify(h)
        if swipe:
            from cn200_swipe import decode_swipe
            decode_swipe(buf,token)
        elif mode=='init':decode_init(buf,token)
        else:decode(buf,token)
        command(h,11)
        status(h,11)
        print('Requested normal restart.')
if __name__=='__main__':
    args=sys.argv[1:]
    modes={'--check':'check','--run':'sense','--swipe':'swipe','--init':'init','--video':'video'}
    if not args:
        for name in (*PROBES,*PANEL_MODELS):
            raw=build(name)
            print('PASS  offline',name,len(raw),digest(raw))
    elif len(args)==1 and args[0] in modes:live(modes[args[0]])
    else:raise SystemExit('No option: offline. --check: read R4. --run: weak pulls. --swipe: 40s monitoring. --init: touch initialization. --video: native video and weak pull.')
