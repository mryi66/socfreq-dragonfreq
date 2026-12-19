"""Compile the production FAS parser with GCC. Requires Python 3.11+."""
import os
from pathlib import Path
import subprocess
import tempfile
import tomllib
import unittest

ROOT = Path(__file__).resolve().parents[1]
DEFAULT = (ROOT / 'module/fas/default.conf').read_bytes()
DRIVER = r'''
#include "fas_config.h"
int main(int argc, char **argv) {
  char mode[16] = {0};
  int result = fas_config(argv[1], argc == 3 ? argv[2] : NULL,
                          argc == 3 ? stdout : NULL, mode);
  fprintf(stderr, "%d|%s", result, mode);
  return 0;
}
'''
BASE = b"""enabled=1
mode=performance
powersave=3,45000
balance=1,90000,120:1.2,90:0
performance=0.30,105000
fast=10.00,disabled
"""
PKG = 'com.example.Game_9'


class FasConfig(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        work = tempfile.TemporaryDirectory()
        cls.addClassCleanup(work.cleanup)
        cls.config = Path(work.name) / 'fas.conf'
        cls.exe = Path(work.name) / ('parse.exe' if os.name == 'nt' else 'parse')
        subprocess.run(
            ['gcc', '-std=c11', '-pedantic', '-Wall', '-Wextra', '-Werror', '-O2',
             '-I', ROOT / 'src', '-x', 'c', '-', '-o', cls.exe],
            input=DRIVER.encode(), check=True,
        )

    def parse(self, data, pkg=PKG, result='1|performance'):
        if data is None:
            self.config.unlink(missing_ok=True)
        else:
            self.config.write_bytes(data)
        args = [self.exe, self.config]
        if pkg is not None:
            args.append(pkg)
        p = subprocess.run(args, capture_output=True, check=True, timeout=5)
        self.assertEqual(p.stderr.decode(), result)
        if pkg is None or result == '-1|':
            self.assertEqual(p.stdout, b'')
            return
        doc = tomllib.loads(p.stdout.decode())
        self.assertEqual(doc['config'], {'keep_std': False, 'scene_game_list': False})
        self.assertEqual(list(doc['game_list']), [pkg])
        self.assertEqual(set(doc), {'config', 'game_list', 'powersave', 'balance',
                                    'performance', 'fast'})
        return doc

    def test_upstream_defaults(self):
        games = {
            'com.hypergryph.arknights': [30, 60],
            'com.miHoYo.Yuanshen': [30, 60],
            'com.miHoYo.enterprise.NGHSoD': [30, 60, 90],
            'com.miHoYo.hkrpg': [30, 60, 90, 120],
            'com.kurogame.mingchao': [24, 30, 45, 60],
            'com.pwrd.hotta.laohu': [25, 30, 45, 60, 90],
            'com.mojang.minecraftpe': [60, 90, 120],
            'com.netease.party': [30, 60],
            'com.shangyoo.neon': 60,
            'com.tencent.tmgp.pubgmhd': [60, 90, 120],
            'com.tencent.tmgp.sgame': [30, 60, 90, 120],
        }
        self.assertEqual(DEFAULT.count(b'\ngame.'), len(games))
        self.parse(DEFAULT, None, '0|balance')
        for pkg, targets in games.items():
            with self.subTest(pkg=pkg):
                d = self.parse(DEFAULT, pkg, '0|balance')
                self.assertEqual(d['game_list'][pkg], targets)
                for mode, margin, temp in [('powersave', 3, 80000), ('balance', 1, 90000),
                                           ('performance', 0.3, 95000), ('fast', 0, 95000)]:
                    self.assertEqual(d[mode], {'margin_fps': margin, 'core_temp_thresh': temp})

    def test_mode_and_single_game(self):
        data = BASE + b'game.com.example.Game_9=15,60,360\ngame.com.other=30'
        self.parse(data, None)
        d = self.parse(data.replace(b'\n', b'\r\n'))
        self.assertEqual(d['game_list'][PKG], [15, 60, 360])
        self.assertEqual(d['balance']['margin_fps'], {'base': 1, '120': 1.2, '90': 0})
        self.assertEqual(d['fast'], {'margin_fps': 10, 'core_temp_thresh': 'disabled'})
        self.assertEqual(d['performance'], {'margin_fps': 0.3, 'core_temp_thresh': 105000})
        self.assertEqual(d['powersave']['core_temp_thresh'], 45000)
        for mode in ('balance', 'powersave', 'fast', 'performance'):
            d = self.parse(data.replace(b'mode=performance', b'mode=' + mode.encode()),
                           PKG.lower(), '1|' + mode)
            self.assertEqual(d['game_list'][PKG.lower()], 'auto')

    def test_package_names(self):
        self.parse(BASE, 'a.' + 'b' * 125)
        for pkg in ['', '.', 'app', 'app.', '.app', 'app..name', 'app./path',
                    'a.' + 'b' * 126, 'app.名', 'org.game:x', 'app.name" = 2',
                    'a.b\n[config]', 'a.b c', 'a.b$(cmd)']:
            with self.subTest(pkg=pkg):
                self.parse(BASE, pkg, '-1|')
                self.parse(BASE + b'game.' + pkg.encode() + b'=60', None, '-1|')

    def test_missing_duplicate_unknown_or_invalid_keys(self):
        for line in BASE.splitlines(keepends=True):
            with self.subTest(line=line):
                self.parse(BASE.replace(line, b''), None, '-1|')
                self.parse(BASE + line, PKG, '-1|')
        for extra in [b'game.a.b=30\ngame.a.b=60', b'game.=60', b'game.a.b=auto',
                      b'x=y', b'mode', b' enabled=0', b'=', b'game.a.b=60=30',
                      b'[game_list]', b'\0', b'#\0', b'#\rgame.a.b=30']:
            with self.subTest(extra=extra):
                self.parse(BASE + extra, PKG, '-1|')
        self.parse(None, None, '-1|')
        self.parse(b'', None, '-1|')
        self.parse(BASE.replace(b'enabled=1', b'enabled=2'), None, '-1|')
        self.parse(BASE.replace(b'mode=performance', b'mode=other'), None, '-1|')

    def test_numeric_fields(self):
        for invalid in [b'', b'46000,', b'+1,90000', b'-.1,90000', b'1.000,90000',
                        b'1.,90000', b'01,90000', b'0.001,90000', b'10.01,90000',
                        b'11,90000', b'0,44999', b'0,105001', b'1,disabled ',
                        b'1,90000,', b'1,90000,60', b'1,90000,60:1,60:2',
                        b'1,90000,14:0', b'1,90000,361:0', b'1,90000,60:10.1',
                        b'1,90000,60:1:0', b'1,90000,60:NaN', b'1,90000,60:']:
            with self.subTest(invalid=invalid):
                self.parse(BASE.replace(b'3,45000', invalid), PKG, '-1|')
        for fps in [b'', b'60,', b',60', b'30,,60', b'30,60,30', b'60.0', b'14',
                    b'0', b'361', b'9' * 150, b'0060', b'60 # comment', b'60;id']:
            with self.subTest(fps=fps):
                self.parse(BASE + b'game.a.b=' + fps, PKG, '-1|')

    def test_limits(self):
        valid = (BASE + b'#').ljust(60 * 1024, b'x')
        self.parse(valid)
        self.parse(valid + b'x', None, '-1|')
        values = list(range(15, 31))
        fps = ','.join(map(str, values)).encode()
        overrides = ''.join(f',{v}:1.01' for v in values).encode()
        data = BASE.replace(b'3,45000', b'3,45000' + overrides) + b'game.a.b=' + fps
        d = self.parse(data, 'a.b')
        self.assertEqual(d['game_list']['a.b'], values)
        self.assertEqual(len(d['powersave']['margin_fps']), 17)
        self.parse(data + b',60', None, '-1|')
        self.parse(data.replace(overrides, overrides + b',60:1'), None, '-1|')
        many = BASE + b''.join(f'game.a.b{i}=30\n'.encode() for i in range(3000))
        self.parse(many, 'a.b2901')
        self.parse(many + b'game.a.b0=60', None, '-1|')


if __name__ == '__main__':
    unittest.main(verbosity=2)
