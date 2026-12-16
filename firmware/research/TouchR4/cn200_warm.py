"""XQZ-IV01. One FLIP-gated ROM entry. Separate --held probe runs in SRAM
with a retained DisplayPort link. No Flash programming."""
import ctypes as c
import re
import sys
import time
import struct
import secrets
import cn200_ram as rom
from cn200_ram import check
from cn200_video import Reader, normal_port, dp_state, tree

def video():
    dp=dp_state()
    return dp[:3]==('3460N1','1','2') and dp[4]=='Yes'
def trace(start,port):
    prev=None
    while time.monotonic()-start<13:
        usb=tree('-p','IOUSB')
        states=tuple(x for x in ('General Purpose USB Hub@'+rom.hub_address(port),'Kinetis Bootloader@'+port,'XQZ-IV01@'+port) if x in usb)
        state=(states, dp_state())
        if state!=prev:
            print(f'+{time.monotonic()-start:.3f}s',state,flush=True)
            prev=state
        time.sleep(.17)
    print('Observation complete',flush=True)
def enter():
    src=rom.local_r4()
    check(src[0xfc4e:0xfc57]==b'fwupdate\0' and
          0xa6a2+2*src[0xa6ac]==0xa802,'R4 ROM entry check')
    port=rom.location('XQZ-IV01')
    check(normal_port(port) and video(),'wrong port or no active video')
    print('Selected USB port',port,flush=True)
    r=Reader()
    usb=r.usb
    p,i=c.c_void_p,c.c_int
    claim=usb.libusb_claim_interface
    release=usb.libusb_release_interface
    claim.argtypes=release.argtypes=(p,i)
    bulk=usb.libusb_bulk_transfer
    bulk.argtypes=(p,c.c_ubyte,p,i,c.POINTER(i),c.c_uint)
    check(r.init(None)==0,'USB init')
    h=None
    claimed=False
    try:
        s=r.read()
        print('Before',s,dp_state(),flush=True)
        check(s=='T4AWWWRR--85','expected this running R4')
        h=r.open(None,0x054c,0x0e48)
        check(h,'open')
        check(claim(h,0)==0,'interface 0')
        claimed=True
        buf=c.create_string_buffer(16)
        n=i()
        def receive(ms):
            n.value=0
            rc=bulk(h,0x81,buf,16,c.byref(n),ms)
            if rc==-7 and n.value==0:return None
            check(rc==0,'USB read '+str(rc))
            return buf.raw[:n.value].strip(b'\0\r\n')
        for _ in range(24):
            if receive(120) is None:break
        else:raise RuntimeError('No quiet interval')
        print('ARMED. One new flip required in 180 seconds.',flush=True)
        until=time.monotonic()+180
        while time.monotonic()<until:
            msg=receive(350)
            if not msg:continue
            print('Observed',repr(msg),flush=True)
            if msg!=b'flip':continue
            check(normal_port(port) and video(),'link changed')
            t=time.monotonic()
            n.value=0
            rc=bulk(h,0x02,c.create_string_buffer(b'fwupdate'),8,c.byref(n),350)
            print('One ROM entry request, rc',rc,'bytes',n.value,flush=True)
            break
        else:
            print('Expired. No command sent.',flush=True)
            return
    finally:
        if claimed:release(h,0)
        if h:r.close(h)
        r.finish(None)
    trace(t,port)
def decode(buf,token):
    check(len(buf)==rom.SIZE and struct.unpack_from('<I',buf)[0]==token and
          struct.unpack_from('<I',buf,28)[0]==token^0xffffffff,'stale/incomplete report')
    print('report',buf[:120].hex(),flush=True)
    a=struct.unpack_from('<22I',buf,32)
    for label,values in [('gates',a[:2]),('E30 PCR DIR IN',a[2:5]),('D4 D5 PCR / DIR IN',a[5:9]),
                         ('C1 C2 PCR / IN',a[9:12]),('I2C1 ctrl divider status / GPIOC',a[12:16]),
                         ('E30 PCR DIR IN / D4 D5 IN',a[16:20]),('pins bus / gates restored',a[20:])]:
        print(label,*map(hex,values))
    print('VREF stage low high',buf[12],chr(buf[13]),*buf[14:16])
    print('bridge / before / ID1 / ID2 / direct / bridge',*(chr(buf[k]) if buf[k] else '-' for k in (16,17,18,20,22,23)))
    print('restore / mode / samples',buf[24],buf[25],buf[27],flush=True)
    if buf[13]==ord('H'):
        check(buf[15]==1 and buf[24]==1 and a[20:]==(1,1),'pin restoration check')
    return buf[13]==ord('H') and buf[16]==buf[23]==65

def held(port):
    from cn200_hid import Hid
    raw=rom.build('held')
    check(rom.location()==port and video(),'expected retained DP link on the same monitor')
    token=secrets.randbits(30)|0x40000000
    with Hid() as h:
        rom.identify(h)
        rom.verify(h)
        check(video(),'DP lost before test')
        rom.upload(h,raw)
        check(video() and rom.location()==port,'connection changed')
        print('SRAM execution',hex(token),dp_state(),flush=True)
        rom.command(h,9,rom.START+1,token,rom.STACK)
        rom.status(h,9)
    start=time.monotonic()
    link=True
    while time.monotonic()-start<5:
        if not video():link=False
        time.sleep(.10)
    print('Retained DP samples',link,dp_state(),flush=True)
    check(rom.location()==port,'ROM did not return')
    with Hid() as h:
        rom.identify(h)
        buf=rom.read(h,rom.MAIL,rom.SIZE)
        valid=decode(buf,token)
        print('Completed A/B with bridge controls',valid and link,flush=True)
        rom.verify(h)
    print('ROM ready for normal reboot.',flush=True)

def status():
    """Read cached reports, configuration and Mac power-offer data only."""
    port=rom.location('XQZ-IV01')
    r=Reader()
    check(r.init(None)==0,'USB init')
    try:
        for i in range(6):
            line=next((x for x in tree('-r','-c','AppleSmartBattery','-l').splitlines() if '"AppleRawAdapterDetails"' in x),'')
            offers=re.findall(r'"(AdapterVoltage|Current|Watts)"\s*=\s*(\d+)',line)
            dev=tree('-p','IOUSB')
            ids=re.findall('XQZ-IV01@'+port+r'\s+<[^,]+, id (0x[0-9a-f]+)',dev)
            if normal_port(port):
                s=r.read()
                h=r.open(None,0x054c,0x0e48)
                check(h,'open')
                try:
                    buf=(c.c_ubyte*64)()
                    n=r.ctrl(h,0x80,6,0x200,0,buf,64,450)
                    cfg=bytes(buf[:n]).hex() if n>=9 else 'error '+str(n)
                finally:r.close(h)
                print(time.strftime('%H:%M:%S'),ids,s,dp_state(),'cfg',cfg,'power',offers,flush=True)
            else:print('Not in normal mode',dp_state(),offers,flush=True)
            if i<5:time.sleep(2)
    finally:r.finish(None)

def resume(port):
    from cn200_hid import Hid
    check(rom.location()==port,'wrong bootloader')
    with Hid() as h:
        rom.identify(h)
        rom.verify(h)
        check(rom.location()==port,'connection changed')
        rom.command(h,11)
        rom.status(h,11)
    trace(time.monotonic(),port)
    r=Reader()
    check(r.init(None)==0,'USB init')
    try:
        for i in range(25):
            s=r.read() if normal_port(port) else 'detached'
            print('After reboot',s,dp_state(),flush=True)
            if s.startswith('T4A') and video():return
            time.sleep(.5)
        raise RuntimeError('Check normal enumeration')
    finally:r.finish(None)

if __name__=='__main__':
    if sys.argv[1:]==['--arm']:enter()
    elif len(sys.argv)==4 and sys.argv[1] in ('--held','--resume') and sys.argv[2]=='--port':
        port=sys.argv[3]
        rom.hub_address(port)  # validate before any hardware access
        (held if sys.argv[1]=='--held' else resume)(port)
    elif sys.argv[1:]==['--status']:status()
    else:
        print('No action. --arm waits for FLIP and requests ROM entry once. --status reads USB, DP and power. '
              '--held --port PORT runs the SRAM probe. --resume --port PORT restarts R4. Use the PORT printed by --arm.')
        if sys.argv[1:] not in ([],['--help']):raise SystemExit(2)
