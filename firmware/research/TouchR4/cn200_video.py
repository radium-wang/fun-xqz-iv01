"""Host witness for the R4 SRAM live video test. USB string 4 reads only."""
import ctypes as c
from ctypes.util import find_library
import re
import subprocess as sp
import time

def tree(*args):
    return sp.check_output(['/usr/sbin/ioreg','-w0',*args],text=True,errors='ignore')

def dp_state():
    blocks=tree('-r','-c','IOPortTransportStateDisplayPort','-l').split('+-o ')
    for b in blocks:
        if '3460N1' not in b:continue
        def get(name):
            m=re.search('"'+name+r'"\s*=\s*("[^"]*"|[^\s,}]+)',b)
            return m[1].strip('"') if m else '?'
        return tuple(get(k) for k in ('BranchDeviceID','SinkCount','LaneCount','LinkRateDescription','Active'))
    return ()

def normal_port(loc):
    usb=tree('-p','IOUSB')
    return usb.count('XQZ-IV01@')==1 and ('XQZ-IV01@'+loc+' ') in usb

class Reader:
    def __init__(self):
        usb=self.usb=c.CDLL(find_library('usb-1.0') or '/opt/homebrew/lib/libusb-1.0.dylib')
        p,i,b,w=c.c_void_p,c.c_int,c.c_uint8,c.c_uint16
        def bind(name,ret,*args):
            f=getattr(usb,'libusb_'+name)
            f.restype,f.argtypes=ret,args
            return f
        self.init=bind('init',i,p)
        self.finish=bind('exit',None,p)
        self.open=bind('open_device_with_vid_pid',p,p,w,w)
        self.close=bind('close',None,p)
        self.ctrl=bind('control_transfer',i,p,b,b,w,w,p,w,c.c_uint)
    def read(self):
        h=self.open(None,0x054c,0x0e48)
        if not h:return 'open?'
        try:
            buf=(c.c_ubyte*26)()
            n=self.ctrl(h,0x80,6,0x0304,0x0409,buf,26,450)
            if n!=26 or bytes(buf[:2])!=b'\x1a\x03':return 'read?'+str(n)
            return bytes(buf[2:]).decode('utf-16le',errors='replace')
        finally:self.close(h)

def observe(loc,token):
    r=Reader()
    if r.init(None)!=0:raise RuntimeError('libusb init')
    started=time.monotonic()
    prev=None
    last=-1
    tag=f'{token&255:02X}'
    base=weak=done=normal=False
    try:
        while time.monotonic()-started<50:
            s=r.read() if normal_port(loc) else 'detached'
            dp=dp_state()
            t=time.monotonic()-started
            if (s,dp)!=prev or t-last>=3:
                print(f'{t:6.2f}s',repr(s),dp,flush=True)
                prev=(s,dp)
                last=t
            active=dp[:3]==('3460N1','1','2') and dp[4]=='Yes'
            if not active or not s.startswith(('V4','U4','G','T4')):
                base=weak=done=False
            if active and s.startswith('V4'):base=True
            if active and base and s.startswith('U4'):weak=True
            if active and weak and s=='GHAWWWRVA1'+tag:done=True
            if active and s.startswith('T4') and (done or t>37):
                normal=True
                break
            time.sleep(.28)
    finally:r.finish(None)
    print('DP with waiting / pull / tagged NACK + restored pin / R4 status',base,weak,done,normal,flush=True)
    if not (base and weak and done and normal):
        raise RuntimeError('Does not match full negative control. Inspect the record before interpreting.')
