# Offline daemon regression

Run `python tests/run_regression.py` from the project root with a native GCC on PATH (MinGW-w64 on Windows, or Linux GCC). Add `--baseline` to test the original sibling beta6 source; both use identical assertions. A regression returns exit status 1; compiler/tool failures are distinct from assertion failures. No downloads, device, root or real sysfs. Generated files and compiler temp files live under tests/ and are removed after the run.

## Contract (project spec FR-01..03)

* Given a poisoned array, when a valid policy is discovered from a directory or override, device identity, min/max and vendor ceiling survive and runtime fields start clean.
* Given QQ Speed is foreground, when a different package overlays a still-visible game, the focused window stream can confirm it. When the game disappears, ordinary, app-specific and unknown foreground must leave ownership with the game until the configured deadline. A return inside grace retains game ownership and a later departure starts a fresh grace interval.
* At the deadline, the current ordinary app uses normal CPU/GPU policy; a configured app gets its CPU/GPU settings. Also check already expired + steady state to distinguish one-tick success from a lasting transition.

## Implementation and boundaries

The runner extracts source at run time, includes the daemon's main-loop body plus its selected foreground, profile, policy discovery and state transition functions in a native executable. Clocks, Android probes, high-level node actions and unrelated services are fixtures/spies. Test traces span full iterations including fast patrol after status publication. This verifies control flow and calls, not real HAL/sysfs writes, timing, actual Android dumpsys format variation, startup/cleanup or screen-off behavior. Each case has a new process to reset daemon static caches.

## CPU ceiling regression

Run `python tests/run_caps_regression.py` with Python 3.9+ and a native GCC. The runner compiles the real `caps_patrol()`, `suppress_tick()` and frequency selection functions against a simulated clock, CPU load and three in-memory policies. Every case starts a new process.

The 12 cases check a four-second delay at five patrol offsets, transient read failures, protection of an external limit, retry backoff in fixed and smart modes, a delayed profile check and frequency rounding on category changes. They check effective maxima and write counts as well as the logical level. Android scheduling, the full foreground loop and hardware timing are outside this fixture.

## FAS-rs integration

Run `python tests/test_fas_config.py` with Python 3.11+ and GCC. It compiles the production parser and checks profiles, game overrides, numeric ranges, invalid input and defaults.

To compare the public module with the [previous release](https://github.com/mryi66/socfreq-dragonfreq/releases/download/v2.5-beta6-dragonfreq-async-fix/socfreq-dragonfreq-async-fix.zip), put that ZIP in `dist/` and run the following after building.

```sh
python tests/verify_package.py dist/socfreq-dragonfreq-async-fix.zip dist/socfreq-dragonfreq-fas-rs-4.9.2-arm64.zip
```

### Disposable ARM64 guest

Use only the isolated guest for the two shell tests. **Never run them on an Android device.** The runner creates a temporary initramfs with a mock sysfs, without networking or shared directories. It requires QEMU for AArch64, an uncompressed ARM64 Linux kernel Image with initramfs and devtmpfs support, and a static AArch64 BusyBox. Put Image and busybox in `tests/` or specify their paths with `--kernel` and `--busybox`. Extract the module into a fresh directory.

```sh
python -m zipfile -e dist/socfreq-dragonfreq-fas-rs-4.9.2-arm64.zip dist/arm-root
python tests/run_arm64.py --qemu qemu-system-aarch64 --no-sysfs --root dist/arm-root --script tests/arm64_web.sh
python tests/run_arm64.py --qemu qemu-system-aarch64 --no-sysfs --root dist/arm-root --timeout 170 --script tests/arm64_session.sh
python tests/run_arm64.py --qemu qemu-system-aarch64 --no-sysfs --root dist/arm-root --timeout 170 --script tests/arm64_session.sh -- noframes
```

These tests exercise installation, configuration, session handoff, CPU limit restoration and the 90-second first-frame timeout. The session test uses simulated engine callbacks. Android frame capture and vendor power management require hardware validation.
