#!/usr/bin/env python3
"""Decode Arma/DayZ .paa textures (DXT1 / DXT5, optional LZO1X) to PNG.

Usage: python3 paa2png.py input.paa output.png
Only the largest mip level is decoded. Requires Pillow.
"""
import struct, sys
from PIL import Image


def lzo1x_decompress(src, out_len):
    """Plain LZO1X decompressor (port of the minilzo state machine)."""
    out = bytearray()
    ip = 0

    def copy_match(dist, n):
        p = len(out) - dist
        if p < 0:
            raise ValueError("lzo: bad distance")
        for _ in range(n):
            out.append(out[p])
            p += 1

    def read_len(base, mask_val):
        nonlocal ip
        n = 0
        while src[ip] == 0:
            n += 255
            ip += 1
        n += base + src[ip]
        ip += 1
        return n

    state = 0  # literals copied before the next instruction (0, 1-3, 4+)
    t = src[ip]
    if t > 17:
        ip += 1
        t -= 17
        out += src[ip:ip + t]
        ip += t
        state = 4 if t >= 4 else t
    while len(out) < out_len:
        t = src[ip]
        ip += 1
        if t < 16:
            if state == 0:
                # literal run
                if t == 0:
                    t = read_len(15, 0)
                n = t + 3
                out += src[ip:ip + n]
                ip += n
                state = 4
                continue
            elif state == 4:
                # M1 after a long literal run: 3-byte match, distance 2049+
                dist = 1 + 0x0800 + (t >> 2) + (src[ip] << 2)
                ip += 1
                copy_match(dist, 3)
            else:
                dist = 1 + (t >> 2) + (src[ip] << 2)
                ip += 1
                copy_match(dist, 2)
        elif t >= 64:
            dist = 1 + ((t >> 2) & 7) + (src[ip] << 3)
            ip += 1
            n = (t >> 5) - 1 + 2
            copy_match(dist, n)
        elif t >= 32:
            n = t & 31
            if n == 0:
                n = read_len(31, 0)
            n += 2
            d = src[ip] | (src[ip + 1] << 8)
            ip += 2
            dist = 1 + (d >> 2)
            copy_match(dist, n)
            t = d
        else:  # 16..31
            n = t & 7
            if n == 0:
                n = read_len(7, 0)
            n += 2
            hi = (t & 8) << 11
            d = src[ip] | (src[ip + 1] << 8)
            ip += 2
            dist = hi + (d >> 2)
            if dist == 0:
                break  # end of stream
            dist += 0x4000
            copy_match(dist, n)
            t = d
        # trailing literals encoded in the low 2 bits of the last byte
        s = t & 3
        if s:
            out += src[ip:ip + s]
            ip += s
        state = s
    return bytes(out[:out_len])


def rgb565(c):
    r = (c >> 11) & 31
    g = (c >> 5) & 63
    b = c & 31
    return (r * 255 // 31, g * 255 // 63, b * 255 // 31)


def decode_dxt(data, w, h, dxt5):
    img = bytearray(w * h * 4)
    bs = 16 if dxt5 else 8
    p = 0
    for by in range(0, h, 4):
        for bx in range(0, w, 4):
            alpha = [255] * 16
            if dxt5:
                a0, a1 = data[p], data[p + 1]
                bits = int.from_bytes(data[p + 2:p + 8], "little")
                pal = [a0, a1]
                if a0 > a1:
                    pal += [((7 - i) * a0 + i * a1) // 7 for i in range(1, 7)]
                else:
                    pal += [((5 - i) * a0 + i * a1) // 5 for i in range(1, 5)] + [0, 255]
                alpha = [pal[(bits >> (3 * i)) & 7] for i in range(16)]
                p += 8
            c0, c1 = struct.unpack_from("<HH", data, p)
            idx = struct.unpack_from("<I", data, p + 4)[0]
            p += 8
            a, b = rgb565(c0), rgb565(c1)
            if c0 > c1 or dxt5:
                cols = [a + (255,), b + (255,),
                        tuple((2 * a[k] + b[k]) // 3 for k in range(3)) + (255,),
                        tuple((a[k] + 2 * b[k]) // 3 for k in range(3)) + (255,)]
            else:
                cols = [a + (255,), b + (255,),
                        tuple((a[k] + b[k]) // 2 for k in range(3)) + (255,), (0, 0, 0, 0)]
            for i in range(16):
                x, y = bx + (i & 3), by + (i >> 2)
                if x < w and y < h:
                    c = cols[(idx >> (2 * i)) & 3]
                    o = (y * w + x) * 4
                    img[o:o + 3] = bytes(c[:3])
                    img[o + 3] = min(c[3], alpha[i])
    return Image.frombytes("RGBA", (w, h), bytes(img))


def paa_to_image(path):
    d = open(path, "rb").read()
    typ = struct.unpack_from("<H", d, 0)[0]
    if typ not in (0xFF01, 0xFF05):
        raise ValueError("unsupported PAA type %04x" % typ)
    dxt5 = typ == 0xFF05
    p = 2
    while d[p:p + 4] == b"GGAT":
        ln = struct.unpack_from("<I", d, p + 8)[0]
        p += 12 + ln
    pal = struct.unpack_from("<H", d, p)[0]
    p += 2 + pal * 3
    w, h = struct.unpack_from("<HH", d, p)
    size = d[p + 4] | (d[p + 5] << 8) | (d[p + 6] << 16)
    data = d[p + 7:p + 7 + size]
    lzo = bool(w & 0x8000)
    w &= 0x7FFF
    need = w * h // (1 if dxt5 else 2)
    if lzo:
        data = lzo1x_decompress(data, need)
    return decode_dxt(data, w, h, dxt5)


if __name__ == "__main__":
    paa_to_image(sys.argv[1]).save(sys.argv[2])
