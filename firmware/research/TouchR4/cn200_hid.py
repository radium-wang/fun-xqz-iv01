"""Single-threaded macOS IOHID transport for the KL27 ROM (15a2:0073).

Use "with Hid() as h" on one thread. Only HID framing is handled here.
The observed 36-byte reports use NXP SPSDK MbootBulkProtocol's <2BH>
header. The reserved byte is absent from some early manual diagrams.
"""

import ctypes as C
import plistlib
from collections import deque
from contextlib import ExitStack
from struct import Struct
from threading import get_ident
from time import monotonic


_HEADER = Struct("<BBH")
_MAX_PAYLOAD = 32
_SIZE = _HEADER.size + _MAX_PAYLOAD
_MATCH = {"Transport": "USB", "VendorID": 0x15A2, "ProductID": 0x0073}
_P, _I, _U, _N = C.c_void_p, C.c_int32, C.c_uint32, C.c_long
_Callback = C.CFUNCTYPE(None, _P, _I, _P, _U, _U, _P, _N)


def _encode(report_id, payload):
    if type(report_id) is not int or report_id not in (1, 2):
        raise ValueError("Expected output report ID 1 or 2")
    if not isinstance(payload, bytes):
        raise TypeError("payload must be bytes")
    if len(payload) > _MAX_PAYLOAD:
        raise ValueError("Maximum payload is 32 bytes")
    return (_HEADER.pack(report_id, 0, len(payload)) + payload).ljust(_SIZE, b"\0")


def _decode(report_id, raw):
    if not _HEADER.size <= len(raw) <= _SIZE:
        raise ValueError(f"Invalid HID report size {len(raw)}")
    rid, reserved, length = _HEADER.unpack_from(raw)
    if rid not in (3, 4) or rid != report_id or reserved:
        raise ValueError(f"Invalid HID input header {raw[:4].hex()} for ID {report_id}")
    end = _HEADER.size + length
    if end > len(raw):
        raise ValueError(f"Invalid payload size {length} in {len(raw)}-byte report")
    # Preserve empty reports for the caller to interpret.
    return rid, raw[_HEADER.size:end]


def _check(status, operation):
    if status:
        raise OSError(f"{operation} failed (IOReturn 0x{status & 0xffffffff:08x})")


class _Native:
    def __init__(self):
        def bind(library, name, result, *args):
            fn = getattr(library, name)
            fn.restype, fn.argtypes = result, args
            setattr(self, name, fn)

        base = "/System/Library/Frameworks/"
        cf = C.CDLL(base + "CoreFoundation.framework/CoreFoundation")
        io = C.CDLL(base + "IOKit.framework/IOKit")
        bind(cf, "CFRelease", None, _P)
        bind(cf, "CFDataCreate", _P, _P, _P, _N)
        bind(cf, "CFPropertyListCreateWithData", _P, _P, _P, C.c_ulong, _P, _P)
        bind(cf, "CFStringCreateWithCString", _P, _P, C.c_char_p, _U)
        bind(cf, "CFSetGetCount", _N, _P)
        bind(cf, "CFSetGetValues", None, _P, C.POINTER(_P))
        bind(cf, "CFRunLoopGetCurrent", _P)
        bind(cf, "CFRunLoopRunInMode", _I, _P, C.c_double, C.c_ubyte)
        bind(io, "IOHIDManagerCreate", _P, _P, _U)
        bind(io, "IOHIDManagerSetDeviceMatching", None, _P, _P)
        bind(io, "IOHIDManagerCopyDevices", _P, _P)
        bind(io, "IOHIDDeviceOpen", _I, _P, _U)
        bind(io, "IOHIDDeviceClose", _I, _P, _U)
        bind(io, "IOHIDDeviceScheduleWithRunLoop", None, _P, _P, _P)
        bind(io, "IOHIDDeviceUnscheduleFromRunLoop", None, _P, _P, _P)
        bind(io, "IOHIDDeviceRegisterInputReportCallback", None, _P, _P, _N, _Callback, _P)
        bind(io, "IOHIDDeviceSetReport", _I, _P, _U, _N, _P, _N)


class Hid:
    def __init__(self):
        self._stack = None

    def __enter__(self):
        if self._stack is not None:
            raise RuntimeError("HID context is already open")
        api = self._api = _Native()
        with ExitStack() as stack:
            def own(ref):
                if not ref:
                    raise OSError("Could not create CoreFoundation or IOHID object")
                stack.callback(api.CFRelease, ref)
                return ref

            plist = plistlib.dumps(_MATCH, fmt=plistlib.FMT_BINARY)
            data = own(api.CFDataCreate(None, plist, len(plist)))
            match = own(api.CFPropertyListCreateWithData(None, data, 0, None, None))
            manager = own(api.IOHIDManagerCreate(None, 0))
            api.IOHIDManagerSetDeviceMatching(manager, match)
            # Enumerate before opening. Never open multiple matching devices.
            devices = api.IOHIDManagerCopyDevices(manager)
            count = api.CFSetGetCount(own(devices)) if devices else 0
            if count != 1:
                raise RuntimeError(f"Expected one USB HID 15a2:0073, found {count}")
            device = _P()
            api.CFSetGetValues(devices, C.byref(device))
            _check(api.IOHIDDeviceOpen(device, 0), "IOHIDDeviceOpen")
            stack.callback(api.IOHIDDeviceClose, device, 0)

            queue = self._queue = deque()

            @_Callback
            def receive(context, status, sender, kind, report_id, pointer, size):
                try:
                    _check(status, "IOHID input")
                    if kind != 0 or not pointer or not 0 < size <= _SIZE:
                        raise ValueError(f"Invalid HID input type {kind} or size {size}")
                    queue.append(_decode(report_id, C.string_at(pointer, size)))
                except Exception as exc:
                    # ctypes cannot propagate exceptions across the C callback.
                    queue.append(exc.with_traceback(None))

            # Keep both the C callback and its buffer alive until unscheduled.
            self._receive = receive
            self._buffer = (C.c_ubyte * _SIZE)()
            self._device = device
            loop = api.CFRunLoopGetCurrent()
            mode = self._mode = own(api.CFStringCreateWithCString(None, b"cn200.hid", 0x08000100))
            register = api.IOHIDDeviceRegisterInputReportCallback
            register(device, self._buffer, _SIZE, receive, None)
            stack.callback(register, device, self._buffer, _SIZE, _Callback(), None)
            api.IOHIDDeviceScheduleWithRunLoop(device, loop, mode)
            stack.callback(api.IOHIDDeviceUnscheduleFromRunLoop, device, loop, mode)
            self._owner = get_ident()
            self._stack = stack.pop_all()
        return self

    def _require_open(self):
        if self._stack is None or self._owner != get_ident():
            raise RuntimeError("Use Hid inside its context on the opening thread")

    def __exit__(self, *exc):
        self._require_open()
        stack, self._stack = self._stack, None
        stack.close()

    def send(self, report_id: int, payload: bytes) -> None:
        self._require_open()
        raw = _encode(report_id, payload)
        # IOHID requires the report ID in the argument and in byte zero.
        status = self._api.IOHIDDeviceSetReport(self._device, 1, report_id, raw, len(raw))
        _check(status, "IOHIDDeviceSetReport")

    def recv(self, timeout_ms: int = 2500) -> tuple[int, bytes]:
        self._require_open()
        if not isinstance(timeout_ms, int) or timeout_ms < 0:
            raise ValueError("timeout_ms must be a nonnegative integer")
        deadline = monotonic() + timeout_ms / 1000
        while not self._queue:
            remaining = max(0.0, deadline - monotonic())
            result = self._api.CFRunLoopRunInMode(self._mode, remaining, True)
            if not self._queue:
                if result in (1, 2):  # kCFRunLoopRunFinished / Stopped
                    raise ConnectionError("HID run loop lost its input source or stopped")
                if monotonic() >= deadline:
                    raise TimeoutError(f"HID receive timed out after {timeout_ms} ms")
        item = self._queue.popleft()
        if isinstance(item, Exception):
            raise item
        return item
