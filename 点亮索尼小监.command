#!/bin/zsh
# Sony XQZ-IV01 • macOS / Homebrew libusb
# USB protocol reference https://github.com/artizirk/sony-xqz-iv01
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
exec python3 -u - "$@" <<'PY'
import ctypes as c
import ctypes.util
import signal
import sys
import time

duration = float(sys.argv[1]) if len(sys.argv) > 1 else 0
usb = c.CDLL(c.util.find_library("usb-1.0") or "/opt/homebrew/lib/libusb-1.0.dylib")
ptr, num = c.c_void_p, c.c_int
def api(name, result, *args):
    func = getattr(usb, "libusb_" + name)
    func.restype, func.argtypes = result, args
    return func

init = api("init", num, ptr)
finish = api("exit", None, ptr)
open_monitor = api("open_device_with_vid_pid", ptr, ptr, c.c_uint16, c.c_uint16)
claim = api("claim_interface", num, ptr, num)
release = api("release_interface", num, ptr, num)
close = api("close", None, ptr)
bulk = api("bulk_transfer", num, ptr, c.c_ubyte, ptr, num, c.POINTER(num), c.c_uint)
error_name = api("error_name", c.c_char_p, num)

def check(status):
    if status < 0:
        raise SystemExit(error_name(status).decode())

def send(command):
    sent = num()
    check(bulk(handle, 0x02, c.create_string_buffer(command), len(command), c.byref(sent), 150))
    if sent.value != len(command):
        raise SystemExit("USB 写入不完整")

running = True
def stop(*_):
    global running
    running = False

for sig in (signal.SIGINT, signal.SIGHUP, signal.SIGTERM):
    signal.signal(sig, stop)
check(init(None))
handle = open_monitor(None, 0x054c, 0x0e48)
claimed = False
try:
    if not handle:
        raise SystemExit("无法打开 Sony XQZ-IV01。请检查 INPUT 接口、数据线和 USB 访问权限。")
    check(claim(handle, 0))
    claimed = True
    print("已连接 Sony XQZ-IV01。保持窗口打开，按 Control+C 停止。")
    start = time.monotonic()
    deadline = start
    last = None
    reply, size = c.create_string_buffer(16), num()
    while running and (duration <= 0 or time.monotonic() - start < duration):
        if time.monotonic() >= deadline:
            send(b"show")
            deadline = time.monotonic() + 0.4
        rc = bulk(handle, 0x81, reply, 16, c.byref(size), 80)
        if rc == -7:  # no event yet
            continue
        check(rc)
        msg = reply.raw[:size.value].strip(b"\0\r\n")
        if msg and (msg != last or msg == b"flip"):
            print("小监返回", repr(msg))
            last = msg
finally:
    if claimed:
        sent = num()
        bulk(handle, 0x02, c.create_string_buffer(b"stop"), 4, c.byref(sent), 150)
        release(handle, 0)
    if handle:
        close(handle)
    finish(None)
PY
