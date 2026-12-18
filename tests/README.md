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
