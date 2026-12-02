# Convert preview .rgb565 frames to PNGs that look like the round panel.
import sys, os, struct, zlib, glob
src, scale = sys.argv[1], int(sys.argv[2]) if len(sys.argv) > 2 else 2
def png(path, w, h, rows):
    raw = b''.join(b'\x00' + r for r in rows)
    chunk = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))
for f in sorted(glob.glob(os.path.join(src, '*.rgb565'))):
    px = struct.unpack('<57600H', open(f, 'rb').read())
    rows = []
    for y in range(240 * scale):
        r = bytearray()
        for x in range(240 * scale):
            sx, sy = x // scale, y // scale
            dx, dy = sx - 119.5, sy - 119.5
            if dx * dx + dy * dy > 120 * 120:
                r += b'\x30\x30\x34'  # outside the round glass
                continue
            v = px[sy * 240 + sx]
            r += bytes(((v >> 11 & 31) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31))
        rows.append(bytes(r))
    png(f[:-7] + '.png', 240 * scale, 240 * scale, rows)
    print(f[:-7] + '.png')
