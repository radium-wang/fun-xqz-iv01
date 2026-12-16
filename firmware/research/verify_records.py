"""Verify the published captures without compiling code or contacting USB."""
import base64
import contextlib
import hashlib
import io
import json
from pathlib import Path
import struct
import sys
import zlib

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT / 'TouchR4'))
from cn200_ram import R4, decode, decode_init
from cn200_swipe import decode_swipe


def check(ok, label):
    if not ok:
        raise ValueError(label)


def stamped(buf, offset=28):
    tag = struct.unpack_from('<I', buf)[0]
    inverse = struct.unpack_from('<I', buf, offset)[0]
    check(tag ^ inverse == 0xffffffff, 'incomplete record')
    return tag


def check_panel(rows):
    expected = [[(0, 3000), (1, 8500), (0, 3000)], [(1, 4000), (1, 8500)], [(0, 22500)]]
    check(len(rows) == 3, 'panel capture count')
    for index, (row, phases) in enumerate(zip(rows, expected)):
        buf = bytes.fromhex(row)
        check(len(buf) == 64 and stamped(buf, 60) == 0x42331101 + index, 'panel tag')
        check(buf[4:8] == bytes((68, len(phases), 1, 1)), 'panel completion')
        check(buf[8:16] == bytes.fromhex('0202020123505e01'), 'SPI0 setup')
        for k, (mode, ms) in enumerate(phases):
            state, level, high, done, start, end = struct.unpack_from('<4BII', buf, 16 + 12*k)
            check((state, level, high, done, end-start) == (mode, 3, 1, 1, ms), 'panel interval')
    print('PASS  three SPI captures, including the 22.5 s unchanged control')


def check_probe(buf):
    stamped(buf)
    check(buf[12:16] == b'\0H\0\1' and buf[24] == 1, 'weak pull / restore')
    check(bytes(buf[k] for k in (16, 17, 18, 20, 22, 23)) == b'AWWWRA', 'I2C1 codes')


def verify(data):
    check(data['flash_sha256'] == R4, 'R4 hash')
    check_panel(data['panel_spi_hex'])
    probes = [bytes.fromhex(line) for line in data['early_and_panel_hex']]
    again = bytes.fromhex(data['reconnect_hex'])
    check(len(probes) == 3 and again[4:28] == probes[-1][4:28] and again[26] == 82, 'reconnection')
    for buf in probes + [again]:
        check(len(buf) == 32, 'early header size')
        check_probe(buf)
    scans = bytes.fromhex(''.join(data['address_bitmap_hex']))
    stamped(scans)
    check(len(scans) == 64 and scans[19] == scans[21] == 112, 'address counts')
    check(all(int.from_bytes(scans[k:k+16], 'little') == 1 << 0x20 for k in (32, 48)), 'ACK maps')
    print('PASS  four early/panel probes and two address maps, 0x20 only')

    sense = bytes.fromhex(''.join(data['sense_hex']))
    init = bytes.fromhex(''.join(data['init_hex']))
    swipe = zlib.decompress(base64.b64decode(data['swipe_zlib_base64'], validate=True))
    check(hashlib.sha256(swipe).hexdigest() ==
          'dd5631690e0e2ff2517949bcf6ac238fde54ce6f3b772193ba47308ac6da4462', 'swipe digest')
    with contextlib.redirect_stdout(io.StringIO()):
        decode(sense, 0x5dac33c2)
        bins = decode_swipe(swipe, 0x5bccc25a)
        rows = decode_init(init, 0x60dbd070)
    check(struct.unpack_from('<I', swipe, 72)[0] == 21313428 and
          {edges for _, edges in bins} == {0, 1 << 4}, 'FLIP-only transitions')
    check(len(rows) == 10 and all(a == b == 87 for _, _, a, b, _ in rows), 'ID attempts')
    print('PASS  GPIO snapshots, 40 s swipe, 20 initial-address NACKs')

    warm = data['warm_entry']
    first, held = (bytes.fromhex(warm[k]) for k in ('preflight_120_hex', 'held_120_hex'))
    check(len(first) == len(held) == 120 and stamped(first) == 0x4f4f1cd2 and
          first[13] == ord('M') and first[16:24] == bytes(8), 'initial stop')
    check(stamped(held) == 0x43aa0cbb and warm['power_connected'] is False, 'warm test')
    check_probe(held)
    snap = struct.unpack_from('<22I', held, 32)
    check(snap[2:4] == snap[16:18] == (5, 0) and snap[5:7] == (1, 1) and
          snap[9:11] == (5, 5) and snap[20:] == (1, 1), 'mux and gates')
    cfg = bytes.fromhex(data['powered_boot']['configuration_hex'])
    check(cfg[4] == 1 and cfg[14] == 255 and len(cfg) == int.from_bytes(cfg[2:4], 'little'),
          'powered USB descriptor')
    check(data['powered_boot']['usb_string4'] == 'T4AWWWRR--85' and
          data['powered_boot']['held_test_performed'] is False, 'powered test scope')
    print('PASS  warm ROM snapshots and powered R4 cache, no powered weak-pull capture')


if __name__ == '__main__':
    verify(json.loads((ROOT / 'records.json').read_text(encoding='utf-8')))
