# Put all preview frames side by side in one PNG (round-masked).
import sys, struct, zlib, glob
d = sys.argv[1]
fs = sorted(glob.glob(d + '/*.rgb565')); W = 240; cols = 4; pad = 8
rows_n = (len(fs) + cols - 1) // cols
SW = cols * W + (cols + 1) * pad; SH = rows_n * W + (rows_n + 1) * pad
img = [bytearray(b'\x18\x18\x1c' * SW) for _ in range(SH)]
for i, f in enumerate(fs):
    px = struct.unpack('<57600H', open(f, 'rb').read())
    ox = pad + (i % cols) * (W + pad); oy = pad + (i // cols) * (W + pad)
    for y in range(W):
        row = img[oy + y]
        for x in range(W):
            dx, dy = x - 119.5, y - 119.5
            if dx * dx + dy * dy > 14400:
                c = (0x30, 0x30, 0x34)
            else:
                v = px[y * W + x]; c = ((v >> 11 & 31) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31)
            row[(ox + x) * 3:(ox + x) * 3 + 3] = bytes(c)
raw = b''.join(b'\x00' + bytes(r) for r in img)
ch = lambda t, dd: struct.pack('>I', len(dd)) + t + dd + struct.pack('>I', zlib.crc32(t + dd) & 0xffffffff)
open(d + '/sheet.png', 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', SW, SH, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw, 9)) + ch(b'IEND', b''))
print(d + '/sheet.png')
