#!/bin/sh
# QEMU disposable initramfs only. Uses the production socfreqd with a scripted
# engine peer. No real Android device or eBPF attachment is involved.
set -eu
[ "$(uname -m)" = aarch64 ] && [ -x /bin/busybox ] &&
  grep -q 'rdinit=/init' /proc/cmdline && grep -q 'ARMTEST-' /init &&
  [ ! -e /system/bin/getprop ] && [ ! -e /data/adb ] && [ ! -e /sys/devices ] &&
  [ -f /socfreqd ] || exit 99
D=/data/adb/soc_freqcap
M=/data/adb/modules/soc_freqcap
R=/dev/soc_freqcap
A=/data/user/0/com.mess1on.socfreqcap/files
P=/sys/devices/system/cpu/cpufreq/policy0
mkdir -p "$D/run" "$M" "$A" "$P" /sys/module/migt/parameters /sdcard/Android/fas-rs /cache
echo untouched > /sdcard/Android/fas-rs/games.toml
echo untouched > /cache/mount_mask_0
echo untouched > /sys/module/migt/parameters/glk_disable
cp -R /fas /webroot /socfreqd "$M/"
echo 400000 > "$P/cpuinfo_min_freq"
echo 400000 > "$P/scaling_min_freq"
echo 1600000 > "$P/scaling_max_freq"
echo 2000000 > "$P/cpuinfo_max_freq"
echo 1000000 > "$P/scaling_cur_freq"
echo '400000 1000000 1200000 1600000 2000000' > "$P/scaling_available_frequencies"
echo '0 1' > "$P/affected_cpus"
echo schedutil > "$P/scaling_governor"
chmod 0660 "$P/scaling_min_freq"
chmod 0664 "$P/scaling_max_freq"
echo 0-1 >/sys/devices/system/cpu/online
echo 0-1 >/sys/devices/system/cpu/present
echo 1 >/sys/brightness
cat > /system/bin/getprop <<'EOF'
#!/bin/sh
case "$1" in
 ro.build.version.sdk) cat /tmp/sdk ;;
 sys.boot_completed) echo 1 ;;
esac
EOF
echo 35 > /tmp/sdk
cat > /system/bin/dumpsys <<'EOF'
#!/bin/sh
if [ "$1" = power ]; then
  if grep -q '^1' /sys/brightness; then echo mWakefulness=Awake; else echo mWakefulness=Asleep; fi
fi
EOF
chmod 755 /system/bin/getprop /system/bin/dumpsys
cat > "$D/socfreq.conf" <<'EOF'
INTERVAL=2
STRATEGY=cap
GAME_GRACE_SEC=2
FG_ACC=1
SCREEN_POLICY=keep
SCREEN_STATE_PATH=/sys/brightness
BOOT_FULL_S=0
SUPPRESS=0
LIMITER=0
GAME_CPUSET_FIX=0
WIFI_PS=off
EOF
printf 'com.test.game\ncom.test.second\n' > "$D/games.txt"
echo org.test.full=full > "$D/app_modes.conf"
echo com.test.game > "$A/fg_acc"
cp /fas/default.conf "$D/fas.conf"
cat > "$M/fas/fas-rs" <<'EOF'
#!/bin/sh
set -eu
export PATH=/bin
p=/sys/devices/system/cpu/cpufreq/policy0
conf=/sdcard/Android/fas-rs/games.toml
[ "$1" = run ] && cmp "$conf" "$2" || exit 30
[ -r /dev/fas_rs/extensions/dragon.lua ] || exit 31
[ ! -e /sys/module/migt/parameters/glk_disable ] || exit 32
[ ! -e /cache/mount_mask_0 ] || exit 33
[ "$(grep -c '^"com\.' "$conf")" = 1 ] || exit 34
grep -q 'scene_game_list = false' "$conf" || exit 35
if grep -q '^2000000$' "$p/scaling_available_frequencies"; then exit 36; fi
echo $$ > /tmp/child
echo x >> /tmp/starts
echo balance > /dev/fas_rs/mode
if [ -e /tmp/no-frames ]; then exec /bin/sleep 120; fi
sleep 0.2
echo 'INFO: extension: dragon:sample'
echo 'INFO: extension: dragon:target=90'
sleep 0.2
chmod 644 "$p/scaling_min_freq" "$p/scaling_max_freq"
echo 1000000 > "$p/scaling_max_freq"
echo 1000000 > "$p/scaling_min_freq"
echo 'INFO: extension: dragon:active'
exec /bin/sleep 120
EOF
chmod 755 "$M/fas/fas-rs"
fail() {
  echo "FAIL $*"
  cat "$D/socfreqd.log" "$R/status" "$R/fas.status" "$R/fas/engine.log" 2>/dev/null || :
  ls -la "$P"
  cat "$P/scaling_min_freq" "$P/scaling_max_freq"
  exit 1
}
await_line() {
  i=0
  until grep -Fxq "$2" "$1" 2>/dev/null; do
    i=$((i+1)); [ "$i" -lt 100 ] || fail "waiting for $1 = $2"
    sleep 0.1
  done
}
restored() {
  await_line "$P/scaling_min_freq" 400000
  await_line "$P/scaling_max_freq" 1600000
  [ "$(stat -c %a "$P/scaling_min_freq")" = "$lmode" ] || fail minmode
  [ "$(stat -c %a "$P/scaling_max_freq")" = "$hmode" ] || fail maxmode
  [ ! -e "$R/fas/limits.saved" ] || fail snapshot
}
active() {
  await_line "$R/fas.status" "pkg=$1"
  await_line "$R/fas.status" state=active
  await_line "$R/fas.status" target=90
  await_line "$P/scaling_min_freq" 1000000
  await_line "$P/scaling_max_freq" 1000000
}
start() { "$M/socfreqd" start & owner=$!; }
setconf() {
  output=$("$M/webroot/api.sh" fas_set "$(sed "$1" "$D/fas.conf")")
  [ "$output" = OK ] || fail save
}
start
await_line "$R/status" reason=game
sleep 1
[ ! -e /tmp/starts ] || fail default
lmode=$(stat -c %a "$P/scaling_min_freq")
hmode=$(stat -c %a "$P/scaling_max_freq")
echo "PASS off by default, legacy handback modes $lmode $hmode"
if [ "$#" -gt 0 ] && [ "$1" = noframes ]; then
  touch /tmp/no-frames
  setconf 's/^enabled=0/enabled=1/'
  await_line "$R/fas.status" state=waiting
  # The real accessibility service refreshes the 90 s foreground TTL.
  sleep 50
  touch "$A/fg_acc"
  sleep 45
  await_line "$R/fas.status" state=blocked
  grep -q '90 秒' "$R/fas.status" || fail timeout
  restored
  [ "$(wc -l </tmp/starts)" = 1 ] || fail repeated-start
  echo 'PASS no-frame timeout, no false-active, CPU untouched'
  kill "$owner"
  wait "$owner"
  exit 0
fi
setconf 's/^enabled=0/enabled=1/;s/^mode=balance/mode=performance/'
active com.test.game
await_line "$R/fas.status" live_mode=performance
await_line "$R/fas/nodes/mode" performance
grep -Fxq '"com.test.game" = "auto"' "$R/fas/card/Android/fas-rs/games.toml" || fail auto
for f in /sdcard/Android/fas-rs/games.toml /cache/mount_mask_0 /sys/module/migt/parameters/glk_disable; do
  grep -qx untouched "$f" || fail isolation
done
grep -q '2000000' "$P/scaling_available_frequencies" || fail frequencies
echo "PASS isolated configuration, masked vendor paths, bounded OPPs, callbacks and requested mode"
setconf 's/^mode=performance/mode=fast/'
await_line "$R/fas.status" live_mode=fast
[ "$(wc -l </tmp/starts)" = 1 ] || fail mode-restart
echo com.test.second > "$A/fg_acc"
active com.test.second
[ "$(wc -l </tmp/starts)" = 2 ] || fail game-switch
echo "PASS live mode switch without restart, game to game handover"
echo 0 >/sys/brightness
restored
echo 'PASS screen off with SCREEN_POLICY=keep'
echo 1 >/sys/brightness
active com.test.second
kill -9 "$(cat /tmp/child)"
await_line "$R/fas.status" state=blocked
restored
sleep 4
[ "$(wc -l </tmp/starts)" = 3 ] || fail backoff
echo "PASS engine crash restores limits and modes, respects backoff"
setconf 's/^mode=fast/mode=balance/'
active com.test.second
setconf 's/^enabled=1/enabled=0/'
restored
echo 'PASS disable while playing'
mkdir -p /data/adb/modules/fas_rs
setconf 's/^enabled=0/enabled=1/'
await_line "$R/fas.status" state=blocked
grep -q '独立 FAS' "$R/fas.status" || fail conflict
restored
rmdir /data/adb/modules/fas_rs
echo 30 > /tmp/sdk
setconf 's/^mode=balance/mode=performance/'
await_line "$R/fas.status" 'reason=需要 Android 12 或更高版本'
echo 'PASS conflicting standalone module and unsupported SDK fall back'
echo 35 > /tmp/sdk
setconf 's/^mode=performance/mode=balance/'
active com.test.second
echo org.test.full > "$A/fg_acc"
await_line "$R/status" reason=app
[ ! -e "$R/fas/limits.saved" ] || fail full
"$M/webroot/api.sh" fas_get > /tmp/last
grep -Fxq last_pkg=com.test.second /tmp/last || fail history
grep -Fxq last_target=90 /tmp/last || fail last_target
grep -Fxq last_result=已进入调频 /tmp/last || fail last_result
echo 'PASS full-power non-game excluded after game grace'
echo com.test.game > "$A/fg_acc"
active com.test.game
kill -9 "$owner"
wait "$owner" 2>/dev/null || :
restored
echo 'PASS guard restored on sudden parent death'
start
active com.test.game
touch "$D/pause"
wait "$owner"
[ ! -e "$R/fas/limits.saved" ] && [ ! -e "$R/fas.status" ] || fail cleanup
echo 'PASS pause and graceful cleanup'
rm "$D/pause"
echo 0 > /sys/brightness
sed -i 's/^SCREEN_POLICY=keep/SCREEN_POLICY=cap/' "$D/socfreq.conf"
echo SOFF_INTERVAL=5 >> "$D/socfreq.conf"
start
await_line "$R/status" screen=off
[ ! -e "$R/fas/limits.saved" ] || fail screen-cap
echo 1 > /sys/brightness
active com.test.game
echo 0 > /sys/brightness
await_line "$R/status" screen=off
restored
echo 'PASS screen off and wake with SCREEN_POLICY=cap'
kill "$owner"
wait "$owner"
echo 1 > /sys/brightness
mv /sdcard /tmp/card
start
await_line "$R/fas.status" state=blocked
grep -q '私有挂载' "$R/fas.status" || fail mount-fallback
restored
mv /tmp/card /sdcard
echo 'PASS private mount failure leaves system in control'
echo 1600000 > "$P/scaling_min_freq"
setconf 's/^mode=balance/mode=fast/'
await_line "$R/fas.status" state=starting
sleep 1
[ ! -f "$R/fas/limits.saved" ] || fail pinned
echo 400000 > "$P/scaling_min_freq"
active com.test.game
echo 'PASS transient pinned CPU was not used for the session'
echo 1200000 > "$P/scaling_max_freq"
chmod 0444 "$P/scaling_max_freq"
setconf 's/^enabled=1/enabled=0/'
await_line "$P/scaling_min_freq" 400000
await_line "$P/scaling_max_freq" 1200000
[ "$(stat -c %a "$P/scaling_max_freq")" = 444 ] || fail acquired
echo 'PASS external max ownership retained, FAS min restored'
kill "$owner"
wait "$owner"
