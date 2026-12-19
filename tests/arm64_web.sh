#!/bin/sh
# Guest-only smoke test. Pass an unpacked module ZIP as --root to tests/run_arm64.py,
# add --no-sysfs and run this file with --script. Never run on a phone.
set -eu
fail() { echo "FAIL $*" >&2; exit 1; }
check() { "$@" || fail "$*"; }

# The throwaway initramfs must be empty of Android data and real CPU nodes.
[ "$(uname -m)" = aarch64 ] && [ -x /bin/busybox ] &&
  grep -q 'rdinit=/init' /proc/cmdline && grep -q 'ARMTEST-' /init &&
  [ ! -e /system/bin/getprop ] && [ ! -e /data/adb ] &&
  [ ! -e /sys/devices ] && [ -f /customize.sh ] && [ -f /socfreqd ] ||
  fail 'requires the ARM64 disposable RAM disk with --no-sysfs and an unpacked ZIP'

data=/data/adb/soc_freqcap
conf=$data/fas.conf
stage=/data/adb/modules_update/soc_freqcap
live=/data/adb/modules/soc_freqcap
api=$live/webroot/api.sh
engine=$live/fas/fas-rs
status=/dev/soc_freqcap/fas.status
mkdir -p /sys/devices/system/cpu/cpufreq/policy0 /data/adb/modules /dev/soc_freqcap
echo 2800000 > /sys/devices/system/cpu/cpufreq/policy0/cpuinfo_max_freq
echo 0-7 > /sys/devices/system/cpu/present

install_module() (
  log=/tmp/install-$1
  mkdir -p "$stage"
  cp -R /adapt /fas /scripts /webroot /*.conf /*.txt /module.prop /socfreqd \
    /action.sh /customize.sh /post-fs-data.sh /service.sh /uninstall.sh "$stage/"
  MODPATH=$stage
  export MODPATH
  ui_print() { echo "$*"; }
  abort() { fail 'installer aborted'; }
  set_perm() { [ ! -e "$1" ] || chmod "$4" "$1"; }
  set_perm_recursive() {
    find "$1" -type d -exec chmod "$4" {} +
    find "$1" -type f -exec chmod "$5" {} +
  }
  getprop() { echo offline_fixture; }
  pm() { [ "$*" = "list packages" ] && echo package:com.example.game; }
  pidof() { return 1; }
  sleep() { :; }
  # Upstream expects a non-strict installer shell. Staging prevents daemon startup.
  set +eu
  . "$MODPATH/customize.sh" >"$log" 2>&1
  rc=$?
  set -eu
  if [ "$rc" != 0 ] || ! grep -Fq '自检通过' "$log"; then
    cat "$log"
    fail "installer $1 rc=$rc"
  fi
  check grep -Fq 'FAS-rs' "$log"
  if [ -e "$live" ]; then mv "$live" /tmp/previous-module; fi
  mv "$stage" "$live"
)

permissions() {
  for file in "$engine" "$api" "$live/socfreqd"; do
    check test "$(stat -c %a "$file")" = 755
  done
  check test "$(stat -c %a "$live/fas/default.conf")" = 644
  check test "$(stat -c %a "$data")" = 700
  check test "$(stat -c %a "$conf")" = 600
}
state() {
  "$api" fas_get > /tmp/view
  check grep -Fxq "state=$1" /tmp/view
  check test "$(grep -c '^state=' /tmp/view)" = 1
}
unlocked() {
  check test ! -e "$data/.api-write.lock"
  for f in "$data"/.fas.conf.*; do check test ! -e "$f"; done
}
reject() {
  if "$api" fas_set "$1" >/tmp/out 2>/tmp/error; then fail 'invalid input accepted'; fi
  check grep -q '^E/FAS' /tmp/error
  check cmp /tmp/saved "$conf"
  unlocked
}
unchanged() {
  for name in socfreq.conf games.txt app_modes.conf app_categories.conf dsleep.conf; do
    check cmp "/tmp/before/$name" "$data/$name"
  done
}

install_module fresh
permissions
check cmp /fas/default.conf "$conf"
check grep -Fxq enabled=0 "$conf"
check grep -Fxq mode=balance "$conf"
state off
check grep -Fxq enabled=0 /tmp/view
check grep -Fxq game.com.tencent.tmgp.sgame=30,60,90,120 /tmp/view
check test "$("$api" ping)" = PONG
"$api" conf_get > /tmp/dragon
check grep -Fxq GAME_GRACE_SEC=30 /tmp/dragon
"$api" games_list all > /tmp/games
check test -s /tmp/games
mkdir /tmp/before
for name in socfreq.conf games.txt app_modes.conf app_categories.conf dsleep.conf; do
  cp "$data/$name" /tmp/before/
done
echo 'PASS fresh install, permissions, defaults, ping, conf_get, games_list'

# A stale lock from an interrupted writer must not block the next save.
mkdir "$data/.api-write.lock"
echo 99999999 > "$data/.api-write.lock/pid"
for mode in powersave balance performance fast; do
  cat > /tmp/saved <<EOF
enabled=1
mode=$mode
powersave=3,80000
balance=1,90000,120:1.2,90:0
performance=0.25,95000
fast=0,disabled
game.com.example.game=30,60,90,120
EOF
  result=$("$api" fas_set "$(cat /tmp/saved)")
  check test "$result" = OK
  check cmp /tmp/saved "$conf"
  state idle
  grep -Ev '^(state|reason)=' /tmp/view > /tmp/fields
  check cmp /tmp/saved /tmp/fields
  unlocked
done
permissions
echo 'PASS fas_set and fas_get round trips, all four modes, stale lock recovery'

printf 'state=active\nreason=test\n' > "$status"
state active
for flag in "$data/pause" "$data/safemode" "$live/remove" "$live/disable"; do
  touch "$flag"
  state idle
  rm "$flag"
done
chmod 0644 "$engine"
state blocked
chmod 0755 "$engine"
rm "$status"
echo 'PASS engine and pause state precedence'

reject ''
reject "$(sed 's/^mode=.*/mode=unknown/' /tmp/saved)"
reject "$(sed 's/95000/150000/' /tmp/saved)"
reject "$(sed 's/30,60/30,30/' /tmp/saved)"
reject "$(sed 's/120:1.2/120:10.1/' /tmp/saved)"
reject "$(sed 's/com.example/com..example/' /tmp/saved)"
reject "$(sed '/^powersave=/d' /tmp/saved)"
reject "$(cat /tmp/saved; echo enabled=0)"
reject "$(cat /tmp/saved; echo bogus=1)"
permissions
unchanged
echo 'PASS 9 invalid writes rejected, old config and legacy files intact, lock released'

echo com.example.extra >> "$data/games.txt"
mkdir -p /data/adb/modules/fas_rs
install_module upgrade
check grep -Fq '独立 FAS-rs' /tmp/install-upgrade
check cmp /tmp/saved "$conf"
permissions
"$api" games_list all > /tmp/games
check grep -Fxq com.example.extra /tmp/games
check test "$("$api" ping)" = PONG
echo 'PASS upgrade retained user settings and game list, standalone install warning'

echo 'invalid' > "$live/fas/default.conf"
if "$api" fas_reset >/tmp/out 2>/tmp/error; then fail 'invalid defaults accepted'; fi
check cmp /tmp/saved "$conf"
unlocked
cat /fas/default.conf > "$live/fas/default.conf"
result=$("$api" fas_reset)
check test "$result" = OK
unlocked
permissions
check cmp /fas/default.conf "$conf"
state off
check grep -Fxq com.example.extra "$data/games.txt"
echo 'PASS fas_reset rejected invalid defaults and restored valid ones without altering games'
