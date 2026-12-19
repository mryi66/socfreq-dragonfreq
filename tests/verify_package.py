"""Compare a release candidate to the exact original DragonFreq ZIP."""
import argparse
from hashlib import sha256
from pathlib import Path
from struct import unpack_from
from zipfile import ZipFile

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("original", type=Path)
parser.add_argument("package", type=Path)
args = parser.parse_args()
def check_elf(data, dynamic):
    assert data[:6] == b'\x7fELF\x02\x01'
    assert unpack_from("<H", data, 18)[0] == 183
    off = unpack_from('<Q', data, 32)[0]
    size, count = unpack_from('<HH', data, 54)
    interp = None
    load = 0
    for i in range(count):
        kind, flags, pos, addr, _, length, _, align = unpack_from('<IIQQQQQQ', data, off + size * i)
        if kind == 1:
            load += 1
            assert align >= 16384 and addr % 16384 == pos % 16384
        if kind == 3:
            interp = data[pos:pos+length].rstrip(b'\0')
    assert load and interp == (b'/system/bin/linker64' if dynamic else None)

assert sha256(args.original.read_bytes()).hexdigest() == '28d571cd1b6a0c2f95188eb7e28ddb0837b8d6093e22711fc337ff3a23d1a1c7'
with ZipFile(args.original) as a, ZipFile(args.package) as b:
    assert not a.testzip() and not b.testzip()
    assert len(a.namelist()) == 37 and len(set(b.namelist())) == len(b.namelist())
    original, release = set(a.namelist()), set(b.namelist())
    removed = original - release
    assert removed == {'webroot/reward-alipay.png', 'webroot/reward-wechat.jpg'}, removed
    common = original & release
    changed = {n for n in common if a.read(n) != b.read(n)}
    assert changed == {'socfreqd', 'customize.sh', 'module.prop', 'webroot/api.sh', 'webroot/index.html'}, changed
    for name in common:
        assert (a.getinfo(name).external_attr >> 16) & 0o777 == (b.getinfo(name).external_attr >> 16) & 0o777
    added = release - original
    assert added == {'LICENSE', 'NOTICE.md', 'licenses/zlib-LICENSE', 'licenses/tzcode-LICENSE',
                     'fas/LICENSE', 'fas/NOTICES', 'fas/default.conf', 'fas/dragon.lua', 'fas/fas-rs',
                     'fas/INTEGRATION.md', 'webroot/fas.js', 'webroot/fas.css'}, added
    assert (b.getinfo('fas/fas-rs').external_attr >> 16) & 0o777 == 0o755
    assert sha256(b.read('fas/fas-rs')).hexdigest() == 'd56dbaa1380665007235628ea85ca859e58d6e14892a5757f37508450f8c0241'
    assert b'enabled=0' in b.read('fas/default.conf').splitlines()
    prop = b.read('module.prop').splitlines()
    assert b'id=soc_freqcap' in prop and b'versionCode=25015' in prop
    assert not any(line.startswith(b'updateJson=') for line in prop)
    assert b'shadow3aaa/fas-rs' in b.read('webroot/index.html')
    assert b'shadow3aaa/fas-rs' in b.read('NOTICE.md')
    for name in removed:
        assert Path(name).name.encode() not in b.read('webroot/index.html')
    for name in ('customize.sh', 'webroot/api.sh', 'webroot/index.html', 'webroot/fas.js',
                 'webroot/fas.css', 'fas/default.conf', 'fas/dragon.lua'):
        assert b'\r' not in b.read(name), name
    check_elf(b.read('socfreqd'), False)
    check_elf(b.read('fas/fas-rs'), True)
    print(f'PASS {len(release)} entries, {len(common - changed)}/{len(original)} identical, retained modes preserved')
    print('PASS 16 KiB ARM64, static socfreqd, unmodified fas-rs 4.9.2, valid ZIP CRCs')
    print('Changed', ', '.join(sorted(changed)))
    print('SHA256', sha256(args.package.read_bytes()).hexdigest())
