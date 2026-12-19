import argparse
import hashlib
import os
from pathlib import Path
import shutil
import stat
import subprocess
import tempfile
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

ROOT = Path(__file__).resolve().parents[1]
MODULE = ROOT / 'module'
SRC = ROOT / 'src'
SHIM = ROOT / 'tools' / 'musl_shim'
ZLIB = ROOT / 'third_party' / 'zlib'
EXECUTABLES = {
    'action.sh', 'customize.sh', 'post-fs-data.sh', 'service.sh', 'uninstall.sh',
    'scripts/deep_sleep.sh', 'scripts/hotinstall.sh', 'webroot/api.sh', 'socfreqd', 'fas/fas-rs',
}


def add(z, name, data):
    info = ZipInfo(name, (2026, 1, 1, 0, 0, 0))
    info.create_system = 3
    mode = 0o755 if name in EXECUTABLES else 0o644
    info.external_attr = (stat.S_IFREG | mode) << 16
    z.writestr(info, data, compress_type=ZIP_DEFLATED, compresslevel=9)


def main():
    cli = argparse.ArgumentParser(description='Build and package the Android arm64 module.')
    cli.add_argument('--zig', default=os.environ.get('ZIG', 'zig'))
    cli.add_argument('--out', type=Path, default=ROOT / 'dist')
    args = cli.parse_args()
    engine = MODULE / 'fas/fas-rs'
    if hashlib.sha256(engine.read_bytes()).hexdigest() != 'd56dbaa1380665007235628ea85ca859e58d6e14892a5757f37508450f8c0241':
        cli.error('Expected unmodified fas-rs 4.9.2 ARM64 binary')
    zig = shutil.which(args.zig)
    if not zig:
        cli.error('Zig not found; provide --zig with its executable path.')
    out = args.out.resolve()
    if out == MODULE or MODULE in out.parents:
        cli.error('--out must be outside the module source tree.')
    out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='socfreq-') as directory:
        tmp = Path(directory)
        cc = [zig, 'cc', '-target', 'aarch64-linux-musl', '-O1']

        def run(*cmd):
            subprocess.run([*cc, *cmd], check=True)

        objects = []
        for name in ('adler32', 'crc32', 'inffast', 'inflate', 'inftrees', 'zutil'):
            obj = tmp / f'{name}.o'
            run('-c', ZLIB / f'{name}.c', '-o', obj)
            objects.append(obj)
        tz = tmp / 'tzcode.o'
        run('-c', '-DRESERVE_STD_EXT_IDS=1', '-DSF_ANDROID_TZDATA=1', '-DALL_STATE=1',
            SRC / 'log_tzcode' / 'localtime.c', '-o', tz)
        exe = tmp / 'socfreqd'
        run('-static', '-s', '-Wl,-z,max-page-size=16384', '-I', SHIM, '-I', ZLIB,
            SRC / 'socfreqd.c', SRC / 'icon.c', SRC / 'appinfo.c', SRC / 'adapt.c',
            SHIM / 'prop_shim.c', *objects, SRC / 'log_tz.c', tz, '-o', exe)
        package = tmp / 'socfreq-dragonfreq-fas-rs-4.9.2-arm64.zip'
        with ZipFile(package, 'w') as z:
            for path in sorted(MODULE.rglob('*')):
                if path.is_file():
                    add(z, path.relative_to(MODULE).as_posix(), path.read_bytes())
            add(z, 'socfreqd', exe.read_bytes())
            add(z, 'LICENSE', (ROOT / 'LICENSE').read_bytes())
            add(z, 'NOTICE.md', (ROOT / 'NOTICE.md').read_bytes())
            add(z, 'licenses/zlib-LICENSE', (ZLIB / 'LICENSE').read_bytes())
            add(z, 'licenses/tzcode-LICENSE', (SRC / 'log_tzcode' / 'LICENSE').read_bytes())
        shutil.copyfile(exe, out / exe.name)
        shutil.copyfile(package, out / package.name)
    print(out / package.name)


if __name__ == '__main__':
    main()
