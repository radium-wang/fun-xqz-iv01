#!/usr/bin/env bash
# Offline-only checks. No USB access or flashable artifacts.
set -euo pipefail
cd "$(dirname "$0")"
if [ -x /opt/homebrew/opt/llvm/bin/lli ]; then
    PATH="/opt/homebrew/opt/llvm/bin:$PATH"
fi
python3 -B ../r2/verify.py
python3 -B TouchR3/package.py
python3 -B TouchR4/package4.py
python3 -B TouchR4/cn200_ram.py
python3 -B verify_records.py
function check_host_model() {
    clang -std=c11 -O2 -Wall -Wextra -Werror -emit-llvm -c "$@" -o - | lli -
    echo "PASS  $*"
}
check_host_model TouchR3/check.c
check_host_model -DMOCK TouchR4/pte30_probe.c
check_host_model -DMOCK -DPANEL_RUN -DPANEL_LOCAL TouchR4/pte30_probe.c
check_host_model TouchR4/test_addresses.c
check_host_model -DMODEL TouchR4/panel_test.c
check_host_model -DMODEL -DHOLD_BACKLIGHT TouchR4/panel_test.c
check_host_model -DMODEL -DCONTROL_ONLY TouchR4/panel_test.c
python3 -B - <<'PY'
import hashlib
import subprocess as sp
import sys
sys.path.insert(0, 'TouchR3')
from build import CLANG, LLD
flags = ['--target=thumbv6m-none-eabi','-mcpu=cortex-m0plus','-mthumb','-Oz','-std=c11',
         '-ffreestanding','-Wall','-Wextra','-Werror','-fno-unwind-tables','-ffunction-sections',
         '-fdata-sections','-DPANEL_RUN','-DPANEL_LOCAL','-DADDRESS_PASS']
obj = sp.check_output([CLANG,*flags,'-c','TouchR4/pte30_probe.c','-o','-'])
data = sp.check_output([LLD,'--oformat=binary','-T','TouchR3/ram.ld','-o','-','/dev/stdin'],input=obj)
if len(data)!=1504 or hashlib.sha256(data).hexdigest()!='d1016a200e0e44912294dcd29e117d545cfd272d76fbfa88adb62e137b06ca4f':
    raise SystemExit('Address probe build mismatch')
print('PASS  RAM address probe, 1504 bytes')
PY
