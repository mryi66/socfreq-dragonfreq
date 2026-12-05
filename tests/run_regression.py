import argparse
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
GAME, OTHER, PROFILE, COVER = ('com.tencent.tmgp.speedmobile', 'org.example.reader',
                               'org.example.profile', 'com.oplus.games')


def extract(src, pattern, semicolon=False):
    # Daemon top-level definitions use a closing brace in column zero.
    match = re.search(pattern + r'[^;{]*\{.*?^\}' + (';' if semicolon else ''), src, re.M | re.S)
    if not match:
        raise ValueError('source extraction failed: ' + pattern)
    return match.group()


def translation_unit(src):
    def fn(name):
        return extract(src, r'^static [\w *]+\b' + name + r'\s*\(')
    def struct(name):
        return extract(src, r'^struct ' + name + r'\s*', True)
    def define(name):
        return re.search(r'^#define ' + name + r'[ \t]+[^\n]+', src, re.M)[0]
    main = src.split('\nint main(int argc, char **argv) {', 1)[1]
    start = main.index('  long missing_since = ')
    loop = main[start:main.index('\n  cleanup();', start)]
    anchor = 'for (; !g_stop;) {'
    if loop.count(anchor) != 1:
        raise ValueError('main loop signature changed')
    # One input/trace boundary per actual iteration, including all continue paths.
    loop = loop.replace(anchor, 'for (; !g_stop && next_frame();) {')
    parts = ['#include "fixture.h"', *(define(x) for x in (
        'MAX_POLICY PKG_LEN MODE_FULL MODE_KEEP MODE_SOFF SCREEN_KEEP SCREEN_CAP '
        'SCREEN_UNCAP FSM_STATES FG_PIDS_MAX FG_FORCE_S FG_FAIL_S').split()),
        struct('cfg'), struct('policy'), struct('app_mode'), '#include "stubs.h"']
    for name in ('policy_index policy_vendor_max_init ovr_policies detect_policies_raw '
                 'pkg_base_eq is_game is_game_overlay grab_pkg_relaxed grab_pkg fg_from_stream '
                 'same_pids foreground_pkg_throttled_ex foreground_pkg_throttled multi_window_ttl_s '
                 'mode_lookup suppress_on reclaim_caps_allowed apply_normal unlock_game').split():
        parts.append(fn(name))
    parts += ['static void replay(void) {', loop, '}', '#include "driver.h"']
    return '\n'.join(parts)


# Each event: monotonic second, accessibility/fast pkg selector, window fixture selector.
# W means overlay focus plus resumed QQ; S means plain focus plus a stale mFocusedApp.
CASES = {
    'plain-stale': [(100,'K','S'), (101,'K','S'), (104,'K','Z')],
    'plain-empty': [(100,'b','-')],
    'plain-profile': [(100,'P','P')],
    'plain-single-probe': [(100,'-','N')],
    'entry-same-candidate': [(100,'K','N'), (101,'K','V'), (104,'K','V')],
    'cold-acc-keyboard': [(100,'K','V')],
    'cold-fast-webview': [(100,'b','W')],
    'acc-visible': [(100,'G','G'), (102,'O','W'), (140,'O','W')],
    'fast-visible': [(100,'G','G'), (102,'o','W'), (140,'o','W')],
    'tim-resumed': [(100,'G','G'), (102,'T','V'), (140,'T','V')],
    # The quiet 120s scan TTL exceeds grace. At 132 the deadline must
    # bypass even a negative window cache if the game is visible again.
    'cache-deadline': [(100,'G','G'), (102,'T','T'), (131,'T','T'), (132,'T','V')],
    'cache-expiry': [(100,'G','G'), (102,'N','S'), (131,'N','S'), (132,'N','S'), (134,'N','S')],
    'normal-expiry': [(100,'G','G'), (102,'N','S'), (131,'N','S'), (132,'N','S'), (134,'N','S')],
    'profile-expiry': [(100,'G','G'), (102,'P','P'), (131,'P','P'), (132,'P','P'), (134,'P','P')],
    'return-reset': [(100,'G','G'), (102,'N','S'), (131,'G','G'), (133,'N','S'), (162,'N','S'), (163,'N','S')],
    'unknown-expiry': [(100,'G','G'), (102,'-','-'), (131,'-','-'), (132,'-','-'), (134,'-','-')],
    'limiter-grace': [(100,'G','G'), (102,'N','S'), (131,'N','S'), (132,'N','S')],
}


def check(case, rows, frames):
    if len(rows) != len(frames):
        return ['wrong frame count: ' + str(len(rows))]
    errors = []
    deadline = {'normal-expiry':132,'profile-expiry':132,'return-reset':163,
                'unknown-expiry':132,'limiter-grace':132,'cache-expiry':132}.get(case, float('inf'))
    for row, (t, p, w) in zip(rows, frames):
        stamp, state, reason, game, fg, app, pct, big, little, gpu, hand, reads, events = row.split('|')
        calls = set(events.split(',')) - {''}
        def expect(cond, msg):
            if not cond:
                errors.append(f't={t}: {msg}')
        expect(int(stamp)==t, 'input frame mismatch')
        if case.startswith('plain-') or (case == 'entry-same-candidate' and t < 104):
            expected = {'K':'com.oplus.keyboard','b':'com.google.android.webview','P':PROFILE,'-':OTHER}[p]
            expect((state,game,fg,hand)==('normal','',expected,'0'), f'false game or changed candidate: {row}')
            expect(int(reads)==(0 if t==101 else 1), f'wrong probe budget: {reads}')
            if p=='P': expect((app,pct,big,little,gpu)==(PROFILE,'60','75','45','50'), 'changed profile')
        elif t < deadline:
            expect((state,reason,game)==('game','game',GAME), f'owner={state}/{reason}/{game}')
            expect(not calls, 'normal-path calls=' + ','.join(sorted(calls)))
            if case.startswith('cache-') and t == 131:
                expect(int(reads)==0, 'negative window cache missed its quiet TTL')
            if w in ('W','V'):
                expect(fg==GAME and int(reads)>0, f'visible game missed: fg={fg}, window_reads={reads}')
            if t == 100 or (case == 'return-reset' and p == 'G'):
                expect(fg==GAME and int(hand)>0, f'handback={hand} fg={fg}')
        else:
            expect((state,reason,game)==('normal','-',''), f'owner={state}/{reason}/{game}')
            expect('caps_patrol' in calls, 'no normal CPU patrol')
            if case == 'profile-expiry':
                expect((app,pct,big,little,gpu)==(PROFILE,'60','75','45','50'),
                       f'profile={app}:{pct}/{big}/{little}/{gpu}')
                if t == deadline:
                    expect({'set_caps_tiers','apply_gpu_cap'} <= calls, 'profile CPU/GPU not applied')
            else:
                expect((app,pct,big,little,gpu)==('','0','0','0','0'), 'stale app policy')
    return errors


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--baseline', action='store_true')
    parser.add_argument('--trace', action='store_true')
    args = parser.parse_args()
    source = (ROOT.parent/'socfreq-beta6-night-time' if args.baseline else ROOT)/'src/socfreqd.c'
    raw = source.read_bytes()
    print(source, 'SHA256='+hashlib.sha256(raw).hexdigest(), flush=True)
    cc = shutil.which(os.environ.get('CC','gcc'))
    if not cc:
        raise RuntimeError('no native GCC on PATH')
    bad = []
    with tempfile.TemporaryDirectory(dir=HERE, prefix='replay-') as tmp:
        work = Path(tmp)
        exe = work/('replay.exe' if os.name=='nt' else 'replay')
        env = dict(os.environ, TMP=tmp, TEMP=tmp, TMPDIR=tmp)
        (work/'replay.c').write_text(translation_unit(raw.decode('utf-8-sig')), encoding='utf8')
        subprocess.run([cc,'-std=c11','-O0','-Werror=implicit-function-declaration','-I',str(HERE),
                        'replay.c','-o',str(exe)], cwd=work, env=env, check=True, timeout=60)
        def run(*argv, data=''):
            return subprocess.run([str(exe),*argv], input=data, text=True, capture_output=True,
                                  cwd=work, env=env, timeout=10, check=True).stdout.splitlines()
        for name, frames in CASES.items():
            rows = run(name, data=''.join(f'{t} {p} {w}\n' for t,p,w in frames))
            issues = check(name, rows, frames)
            if args.trace: print(*rows, sep='\n')
            print(('FAIL' if issues else 'PASS'), name, '; '.join(issues))
            if issues: bad.append(name)
        (work/'cpufreq'/'policy4').mkdir(parents=True)
        for name in ('policy-raw','policy-override'):
            rows = run(name)
            ok = rows == ['clean policy4 hw=3000/400 vendor=2700']
            print('PASS' if ok else 'FAIL', name, *rows)
            if not ok: bad.append(name)
    total = len(CASES)+2
    print(f'{total-len(bad)}/{total} passed')
    return int(bool(bad))


if __name__ == '__main__':
    try:
        sys.exit(main())
    except (OSError, ValueError, IndexError, RuntimeError, subprocess.SubprocessError) as exc:
        print('HARNESS ERROR:', exc, file=sys.stderr)
        sys.exit(2)
