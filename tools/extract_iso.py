"""Extracts ISO9660 files from a raw 2352-byte data track (MODE1 or MODE2 form 1).
Usage: py -3 -I extract_iso.py <track01.bin> <target_folder>"""
import sys, struct, os
f = open(sys.argv[1], 'rb'); target = sys.argv[2]
def sec(n):
    f.seek(n*2352); r = f.read(2352)
    return r[24:2072] if r[15] == 2 else r[16:2064]
def ents(lba, size):
    d = b''.join(sec(lba+k) for k in range((size+2047)//2048)); p = 0
    while p < len(d):
        l = d[p]
        if l == 0: p = (p//2048+1)*2048; continue
        r = d[p:p+l]; nm = r[33:33+r[32]]
        if nm not in (b'\0', b'\1'):
            yield os.path.basename(nm.decode('latin-1').split(';')[0].replace('\\','/')), struct.unpack('<I', r[2:6])[0], struct.unpack('<I', r[10:14])[0], r[25] & 2
        p += l
def extract(lba, size, dest):
    os.makedirs(dest, exist_ok=True)
    for nm, e, s, isd in ents(lba, size):
        out = os.path.join(dest, nm)
        if isd: extract(e, s, out); continue
        with open(out, 'wb') as o:
            left = s; k = 0
            while left > 0: b = sec(e+k)[:left]; o.write(b); left -= len(b); k += 1
pvd = sec(16); f.seek(16*2352); print('volume', pvd[40:72], 'mode', f.read(16)[15])
root = pvd[156:190]; extract(struct.unpack('<I', root[2:6])[0], struct.unpack('<I', root[10:14])[0], target)
