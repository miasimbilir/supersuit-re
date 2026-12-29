"""CD image layouts: builds the usual kinds of image from your own copy, prepares each one and starts the game from it.

  python tests/cd_images.py <program> <your .cue, one .bin per track, no INDEX 00> <work folder> [case ...] [--keep]

A case passes when the game gets past its own disc check (it measures tracks 9 and 10 and closes if they are not exact) and the
music tracks are byte for byte those of your copy. Needs about 1.4 GB per case while it runs; the work folder's cases are removed."""
import filecmp, os, re, shutil, subprocess, sys
GAP, S = 148, 2352                       # frames of a track that lie in the next track's INDEX 00
msf = lambda n: '%02d:%02d:%02d' % (n // 4500, n // 75 % 60, n % 75)
kind = lambda i: 'MODE2/2352' if i == 0 else 'AUDIO'

def copy(o, path, first, count):
    with open(path, 'rb') as f:
        f.seek(first * S); left = count * S
        while left: b = f.read(min(left, 1 << 22)); o.write(b); left -= len(b); assert b

def make(case, src, size, d):
    """returns the file to choose"""
    n = len(src); start = [sum(size[:i]) for i in range(n)]; out = os.path.join(d, 'disc.')
    if case == 'original': return None
    if case in ('single', 'bin', 'ccd'):
        with open(out + ('img' if case == 'ccd' else 'bin'), 'wb') as o:
            for i in range(n): copy(o, src[i], 0, size[i])
        if case == 'ccd':
            with open(out + 'ccd', 'w') as c:
                c.write('[CloneCD]\nVersion=3\n')
                for i in range(n): c.write('[TRACK %d]\nMODE=%d\n' % (i + 1, 2 if i == 0 else 0) + ('INDEX 0=%d\n' % (start[i] - GAP) if i else '') + 'INDEX 1=%d\n' % start[i])
            return out + 'ccd'
        with open(out + 'cue', 'w') as c:
            c.write('FILE "disc.bin" BINARY\n')
            for i in range(n): c.write('  TRACK %02d %s\n' % (i + 1, kind(i)) + ('    INDEX 00 %s\n' % msf(start[i] - GAP) if i else '') + '    INDEX 01 %s\n' % msf(start[i]))
        return out + ('bin' if case == 'bin' else 'cue')
    if case in ('files', 'eac', 'pregap'):  # one file per track: the gap at the start of the next file / at the end of its own file / not stored
        with open(out + 'cue', 'w') as c:
            for i in range(n):
                name = 'disc (Track %02d).bin' % (i + 1)
                with open(os.path.join(d, name), 'wb') as o:
                    if case == 'files' and i: copy(o, src[i - 1], size[i - 1] - GAP, GAP)
                    copy(o, src[i], 0, size[i] - (GAP if case != 'eac' and i < n - 1 else 0))
                track, file = '  TRACK %02d %s\n' % (i + 1, kind(i)), 'FILE "%s" BINARY\n' % name
                if case == 'eac' and i: c.write(track + '    INDEX 00 %s\n' % msf(size[i - 1] - GAP) + file + '    INDEX 01 00:00:00\n')
                elif case == 'files' and i: c.write(file + track + '    INDEX 00 00:00:00\n    INDEX 01 %s\n' % msf(GAP))
                else: c.write(file + track + ('    PREGAP %s\n' % msf(GAP) if case == 'pregap' and i else '') + '    INDEX 01 00:00:00\n')
        return out + 'cue'
    if case == 'data': shutil.copy(src[0], out + 'bin'); return out + 'bin'
    if case == 'iso':
        with open(src[0], 'rb') as f, open(out + 'iso', 'wb') as o:
            while b := f.read(S): o.write(b[24:24 + 2048])
        return out + 'iso'

def main():
    args = [a for a in sys.argv[1:] if a != '--keep']; program, cue, work = map(os.path.abspath, args[:3])
    src = [os.path.join(os.path.dirname(cue), m) for m in re.findall(r'FILE "([^"]+)"', open(cue).read())]
    size = [os.path.getsize(p) // S for p in src]; bad = 0
    for case in args[3:] or ['original', 'single', 'bin', 'ccd', 'files', 'eac', 'pregap', 'data', 'iso']:
        d = os.path.join(work, case); shutil.rmtree(d, True); os.makedirs(d + '/frames'); data = d + '/data'
        env = dict(os.environ, RECOMPLAUNCHER_DATA=data, RC_AUTO='1', RC_NO_AUDIO='1', RC_DURATION='9000', RC_CAPTURE=d + '/frames', RC_CAPTURE_INTERVAL='4000')
        game = make(case, src, size, d) or cue
        p = subprocess.run([program, '--prepare', '--game=' + game], env=env, capture_output=True, text=True)
        same = short = 0; wavs = sorted(os.listdir(data + '/game/cdaudio')) if p.returncode == 0 else []
        for w in wavs:
            i = int(w[5:7]) - 1; b = open(f'{data}/game/cdaudio/{w}', 'rb').read()[44:]; ref = open(src[i], 'rb').read()
            same += b == ref; short += len(b) != len(ref)
        for f in os.listdir(d):
            if f.startswith('disc'): os.remove(os.path.join(d, f))
        r = subprocess.run([program], env=env, cwd=d, capture_output=True, timeout=60)
        log = open(data + '/recomp-log.txt', errors='replace').read(); started = 'cannot detect' not in log and len(os.listdir(d + '/frames')) > 1
        want = (0, 0) if case in ('data', 'iso') else (27, 0)
        # pregap: the image does not hold those frames, so the lengths match and the end is silence
        ok = p.returncode == 0 and started and len(wavs) == want[0] and not short and (same == len(wavs) or case == 'pregap')
        bad += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {case:9s} prepare {p.returncode}, tracks {len(wavs)} (identical {same}, wrong length {short}), game {'starts' if started else 'CLOSES AT THE DISC CHECK'}, exit {r.returncode}", flush=True)
        if '--keep' not in sys.argv: shutil.rmtree(data, True)
    sys.exit(bad > 0)

if __name__ == '__main__': main()
