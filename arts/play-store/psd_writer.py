# Writes a layered 8-bit RGB PSD file (RLE channels) without extra packages.
import struct

def packbits(row):
    out = bytearray()
    i, n = 0, len(row)
    while i < n:
        j = i
        while j + 1 < n and row[j + 1] == row[i] and j - i < 127:
            j += 1
        if j > i:
            out += bytes([257 - (j - i + 1), row[i]])
            i = j + 1
            continue
        j = i
        while j < n and j - i < 128 and not (j + 2 < n and row[j] == row[j + 1] == row[j + 2]):
            j += 1
        out += bytes([j - i - 1]) + row[i:j]
        i = j
    return bytes(out)

def rle_channel(plane, w, h):
    rows = [packbits(plane[y * w:(y + 1) * w]) for y in range(h)]
    return b''.join(struct.pack('>H', len(r)) for r in rows), b''.join(rows)

def write_psd(path, size, layers, merged):
    W, H = size
    recs, data, count = b'', b'', 0
    for name, im in layers:
        box = im.getchannel('A').getbbox()
        if not box:
            continue
        crop = im.crop(box)
        w, h = crop.size
        chans = []
        for cid, band in [(-1, 'A'), (0, 'R'), (1, 'G'), (2, 'B')]:
            counts, body = rle_channel(crop.getchannel(band).tobytes(), w, h)
            blob = struct.pack('>H', 1) + counts + body
            chans.append((cid, blob))
        nm = name.encode('latin-1', 'replace')[:255]
        pas = bytes([len(nm)]) + nm
        pas += b'\0' * ((4 - len(pas) % 4) % 4)
        extra = struct.pack('>I', 0) + struct.pack('>I', 0) + pas
        rec = struct.pack('>iiii', box[1], box[0], box[3], box[2]) + struct.pack('>H', len(chans))
        for cid, blob in chans:
            rec += struct.pack('>hI', cid, len(blob))
        rec += b'8BIMnorm' + bytes([255, 0, 0, 0]) + struct.pack('>I', len(extra)) + extra
        recs += rec
        data += b''.join(blob for _, blob in chans)
        count += 1
    info = struct.pack('>h', count) + recs + data
    if len(info) % 2:
        info += b'\0'
    layer_info = struct.pack('>I', len(info)) + info
    lmi = layer_info + struct.pack('>I', 0)
    out = b'8BPS' + struct.pack('>H', 1) + b'\0' * 6 + struct.pack('>HIIHH', 3, H, W, 8, 3)
    out += struct.pack('>I', 0) + struct.pack('>I', 0) + struct.pack('>I', len(lmi)) + lmi
    counts, bodies = b'', b''
    for band in 'RGB':
        c, b = rle_channel(merged.getchannel(band).tobytes(), W, H)
        counts += c
        bodies += b
    out += struct.pack('>H', 1) + counts + bodies
    open(path, 'wb').write(out)
