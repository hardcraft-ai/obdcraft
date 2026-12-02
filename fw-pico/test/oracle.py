#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Independent encoder for classical CAN frames: checks the bit sequences printed by test_frame.

Written a different way from can/frame.c on purpose: the frame is first built as a list of unstuffed bits, the CRC
is a polynomial division over that list, and the stuff bits are added in a separate pass.
"""
import sys


def crc15(bits):
    reg = 0
    for b in bits + [0] * 15:                   # divide the message, extended by 15 zeros, by the generator
        reg = (reg << 1) | b
        if reg & 0x8000:
            reg ^= 0xC599                       # x^15 + x^14 + x^10 + x^8 + x^7 + x^4 + x^3 + 1
    return reg


def field(value, width):
    return [(value >> i) & 1 for i in range(width - 1, -1, -1)]


def encode(extended, ident, remote, dlc, data):
    if extended:
        head = [0] + field(ident >> 18, 11) + [1, 1] + field(ident & 0x3FFFF, 18) + [remote, 0, 0]
    else:
        head = [0] + field(ident, 11) + [remote, 0, 0]
    body = head + field(dlc, 4)
    if not remote:
        for byte in data[:min(dlc, 8)]:
            body += field(byte, 8)
    body += field(crc15(body), 15)
    out, run, last = [], 0, None
    for b in body:
        out.append(b)
        run = run + 1 if b == last else 1
        last = b
        if run == 5:
            out.append(1 - b)
            last, run = 1 - b, 1
    return out + [1] * 10


bad = n = 0
for line in sys.stdin:
    p = line.split()
    want = encode(int(p[0]), int(p[1], 16), int(p[2]), int(p[3]), [int(x, 16) for x in p[4:12]])
    n += 1
    if "".join(map(str, want)) != p[12]:
        bad += 1
        if bad < 5:
            print("differs:", line.strip(), "\n  oracle:", "".join(map(str, want)))
print(f"oracle: {n} frames, {bad} differ")
sys.exit(1 if bad or not n else 0)
