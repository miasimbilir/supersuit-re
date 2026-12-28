"""Release packages (RecompLauncher format): portable, no installer.

  python tools/package.py windows            build/Release            -> package/output/<file>-<version>-windows-x64.zip
  python tools/package.py linux              build-linux (or BUILD_DIR), SDL3_LIB=<libSDL3.so.0>  -> ...-linux-x64.zip
  python tools/package.py texts <folder>     only the text files, for tools/package_macos.sh

Contents: the program, SDL3, recomplauncher.json, README.txt, LICENSE.txt, licenses/. No game files: the script stops if a
packaged file is identical to a file of the game CD (checked when original/disk is there)."""
import hashlib, json, os, re, subprocess, sys, tempfile, zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
header = open('src/version.h', encoding='utf-8').read()
def define(key): return re.search(r'#define ' + key + r'\s+"([^"]*)"', header).group(1)
NAME, FILE, VERSION = define('APP_NAME'), define('APP_FILE'), define('RC_VERSION')

PLATFORM = {
    'windows': dict(PROGRAM=FILE + '.exe', COMMAND=FILE + '.exe', PLATFORM='', SAVES=f'recompdata/saves next to {FILE}.exe.'),
    'linux': dict(PROGRAM=FILE, COMMAND='./' + FILE, SAVES='recompdata/saves next to the program.',
                  PLATFORM='Linux: x64, glibc 2.34 or later (2022 and newer systems).\n'),
    'macos': dict(PROGRAM=NAME + '.app', COMMAND=f'"{NAME}.app/Contents/MacOS/{FILE}"',
                  SAVES=f"~/Library/Application Support/{NAME}/saves (or the launcher's data folder).",
                  PLATFORM='The app is not notarized by Apple. If macOS blocks the first start, open System Settings > Privacy & Security,\n'
                           '  scroll down and choose Open Anyway.\n'),
}

def fill(path, platform):
    text = open(path, encoding='utf-8').read()
    for key, value in dict(PLATFORM[platform], NAME=NAME, FILE=FILE, VERSION=VERSION).items(): text = text.replace(f'@{key}@', value)
    left = re.search(r'@[A-Z]+@', text)
    if left: sys.exit(f'{path}: unknown placeholder {left.group(0)}')
    return text

def texts(platform):
    """name in the package -> bytes"""
    eol = '\r\n' if platform == 'windows' else '\n'
    launcher = fill('package/recomplauncher.json.in', platform); json.loads(launcher)
    read = lambda p: open(p, 'rb').read()
    return {'README.txt': fill('package/README.txt.in', platform).replace('\n', eol).encode(),
            'recomplauncher.json': launcher.encode(),
            'LICENSE.txt': read('LICENSE'),
            'licenses/SDL3-zlib.txt': read(os.environ.get('SDL3_LICENSE', 'third_party/sdl3/licenses/SDL3/LICENSE.txt')),
            'licenses/Liberation-font-OFL-1.1.txt': read('package/licenses/OFL-1.1.txt')}

def linux_programs():
    """installed (RPATH $ORIGIN only) and stripped copies"""
    build = os.environ.get('BUILD_DIR', 'build-linux'); d = tempfile.mkdtemp()
    subprocess.run(['cmake', '--install', build, '--prefix', d], check=True, stdout=subprocess.DEVNULL)
    lib = os.environ.get('SDL3_LIB') or re.search(r'libSDL3\S* => (\S+)', subprocess.check_output(['ldd', f'{build}/{FILE}'], text=True)).group(1)
    subprocess.run(['strip', f'{d}/{FILE}'], check=True)
    subprocess.run(['strip', '--strip-unneeded', '-o', f'{d}/libSDL3.so.0', os.path.realpath(lib)], check=True)
    glibc = set()
    for f in (f'{d}/{FILE}', f'{d}/libSDL3.so.0'): glibc |= set(re.findall(r'GLIBC_([\d.]+)', subprocess.check_output(['objdump', '-T', f], text=True)))
    print('highest glibc needed:', max(glibc, key=lambda v: [int(x) for x in v.split('.')]))
    return {n: open(f'{d}/{n}', 'rb').read() for n in (FILE, 'libSDL3.so.0')}

def main():
    platform = sys.argv[1] if len(sys.argv) > 1 else ''
    if platform == 'texts':
        for name, data in texts('macos').items():
            p = os.path.join(sys.argv[2], name); os.makedirs(os.path.dirname(p), exist_ok=True); open(p, 'wb').write(data)
        return
    if platform == 'windows': files = {n: open('build/Release/' + n, 'rb').read() for n in (FILE + '.exe', 'SDL3.dll')}
    elif platform == 'linux': files = linux_programs()
    else: sys.exit(__doc__)
    programs = set(files)
    files.update(texts(platform))
    game = {hashlib.sha256(open(os.path.join(dp, f), 'rb').read()).hexdigest() for dp, _, fn in os.walk('original/disk') for f in fn}
    print('game-file check:', len(game), 'CD files' if game else 'SKIPPED (no original/disk)')
    for name, data in files.items():
        if hashlib.sha256(data).hexdigest() in game: sys.exit('STOP: game file in package: ' + name)
    os.makedirs('package/output', exist_ok=True)
    out = f'package/output/{FILE}-{VERSION}-{platform}-x64.zip'
    with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for name, data in files.items():
            info = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0)); info.compress_type = zipfile.ZIP_DEFLATED; info.create_system = 3
            info.external_attr = (0o100755 if name in programs else 0o100644) << 16
            z.writestr(info, data)
    data = open(out, 'rb').read()
    print(out, len(data), 'bytes, sha256', hashlib.sha256(data).hexdigest())

if __name__ == '__main__':
    main()
