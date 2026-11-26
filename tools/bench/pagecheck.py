#!/usr/bin/env python3
# pagecheck.py DIR [WAD]: decodes each PN.RAW (TT Low page, 320x480, 8
# interleaved planes) and compares every scanline with the row of SN.RAW
# (the chunky frame it was converted from) that it shows: each row on two
# scanlines at 240 lines, rows in fives on 2, 3, 2, 3, 2 scanlines at 200
# (LINES=200), told apart by SN.RAW's size. With WAD, also writes the
# decoded page as PN.png (its palette from the WAD's PLAYPAL).
import sys, os, glob, struct, zlib
d = sys.argv[1]
pal = None
if len(sys.argv) > 2:
    w = open(sys.argv[2], 'rb').read()
    n, ofs = struct.unpack('<ii', w[4:12])
    for i in range(n):
        p, sz, name = struct.unpack('<ii8s', w[ofs + 16 * i:ofs + 16 * i + 16])
        if name.rstrip(b'\0') == b'PLAYPAL':
            pal = w[p:p + 768]
def png(path, idx, W, H):
    rgb = b''.join(pal[c * 3:c * 3 + 3] for c in idx)
    raw = b''.join(b'\0' + rgb[y * W * 3:(y + 1) * W * 3] for y in range(H))
    def chunk(t, dd):
        c = struct.pack('>I', len(dd)) + t + dd
        return c + struct.pack('>I', zlib.crc32(t + dd) & 0xffffffff)
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', W, H, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))
FIVE = [0, 0, 1, 1, 1, 2, 2, 3, 3, 3, 4, 4]   # scanline of 12 -> row of 5
for fp in sorted(glob.glob(os.path.join(d, 'P*.RAW')), key=lambda f: int(os.path.basename(f)[1:-4])):
    t = os.path.basename(fp)[1:-4]
    page = open(fp, 'rb').read()
    chunky = open(os.path.join(d, 'S%s.RAW' % t), 'rb').read()
    rows = len(chunky) // 320
    bad = 0; badrows = set(); out = bytearray()
    for s in range(480):
        l = s // 2 if rows == 240 else (s // 12) * 5 + FIVE[s % 12]
        line = page[s * 320:(s + 1) * 320]
        for g in range(20):
            w = [(line[g*16 + 2*k] << 8) | line[g*16 + 2*k + 1] for k in range(8)]
            for i in range(16):
                v = 0
                for k in range(8):
                    v |= ((w[k] >> (15 - i)) & 1) << k
                out.append(v)
                if v != chunky[l * 320 + g * 16 + i]:
                    bad += 1; badrows.add(l)
    print('tic %-4s %d rows: %6d pixels differ, rows %s' % (t, rows, bad, sorted(badrows)[:12]))
    if pal:
        png(os.path.join(d, 'P%s.png' % t), out, 320, 480)
