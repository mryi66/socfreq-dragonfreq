"""Replay the daemon's CPU ceiling writes with synthetic policies and a fake clock."""
import os
from pathlib import Path
import subprocess
import tempfile

from run_regression import extract

HERE = Path(__file__).resolve().parent
SOURCE = HERE.parent / 'src' / 'socfreqd.c'


def translation_unit(src):
    def section(start, end):
        i = src.index(start)
        return src[i:src.index(end, i)]

    def fn(name):
        return extract(src, r'^static [\w *]+\b' + name + r'\s*\(')

    return '\n'.join([
        '#include "caps_fixture.h"',
        extract(src, r'^struct policy\s*', True),
        'static struct policy g_pol[MAX_POLICY];',
        section('static int sup_light(void)', 'static char g_state['),
        'static char g_state[16] = "normal";',
        section('#define SUP_OPT ', 'static int sup_profile_level(void);'),
        *(fn(name) for name in (
            'cap_from_pct', 'snap_best_from_list', 'snap_freq', 'snap_least_from_list',
            'snap_up_freq', 'cap_floor_m_for', 'cap_floor_apply', 'cap_with_cat',
            'vcap_backoff_sec')),
        section('#define SUP_FALL ', '/* 用户设的进阶最低频'),
        fn('suppress_tick'), fn('caps_patrol'),
        '#include "caps_driver.h"',
    ])


def main():
    cases = [f'phase-{n}' for n in range(5)] + [
        'immediate-read-error', 'next-read-error', 'external-limit',
        'fixed-backoff', 'smart-backoff', 'profile-5100ms', 'category-rounding',
    ]
    failures = []
    with tempfile.TemporaryDirectory(dir=HERE, prefix='replay-') as tmp:
        exe = Path(tmp) / ('caps.exe' if os.name == 'nt' else 'caps')
        src = SOURCE.read_text(encoding='utf-8-sig')
        Path(tmp, 'caps.c').write_text(translation_unit(src), encoding='utf-8')
        subprocess.run([os.environ.get('CC', 'gcc'), '-std=c11', '-O0',
                        '-Werror=implicit-function-declaration', '-I', str(HERE),
                        'caps.c', '-o', str(exe)], cwd=tmp, check=True, timeout=60)
        for case in cases:
            result = subprocess.run([str(exe), case], cwd=tmp, timeout=10)
            if result.returncode:
                failures.append(case)
            print('FAIL' if result.returncode else 'PASS', case)
    print(f'{len(cases) - len(failures)}/{len(cases)} passed')
    return int(bool(failures))


if __name__ == '__main__':
    raise SystemExit(main())
