"""Build only a RAM diagnostic. Never write the monitor's program flash."""
import hashlib
import os
import shutil
from pathlib import Path
import subprocess as sp
ROOT=Path(__file__).resolve().parent
def tool(variable, preferred, name):
    return os.environ.get(variable) or (preferred if Path(preferred).is_file() else shutil.which(name) or name)
CLANG=tool('CLANG', '/opt/homebrew/opt/llvm/bin/clang', 'clang')
LLD=tool('LLD', '/opt/homebrew/bin/ld.lld', 'ld.lld')
R2='d7089e18f821b2e5e98f875ec0fc70888dc8d83d3b3308b8b1c132778b1f1c81'
def make():
    source=(ROOT.parents[1]/'r2/XQZ-IV01_auto_display_r2.bin').read_bytes()
    if hashlib.sha256(source).hexdigest()!=R2: raise SystemExit('Wrong R2 build')
    obj=sp.check_output([CLANG,'--target=thumbv6m-none-eabi','-mcpu=cortex-m0plus','-mthumb',
        '-Oz','-std=c11','-ffreestanding','-Wall','-Wextra','-Werror','-c','ram.c','-o','-'],cwd=ROOT)
    raw=sp.check_output([LLD,'--oformat=binary','-T','ram.ld','-o','-','/dev/stdin'],cwd=ROOT,input=obj)
    if not (0<len(raw)<=2048 and len(raw)%32==0): raise SystemExit('Size')
    return raw
if __name__=='__main__':
    data=make()
    print('SRAM only, bytes',len(data),'SHA-256',hashlib.sha256(data).hexdigest())
