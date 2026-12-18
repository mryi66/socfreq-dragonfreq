/* In-memory sysfs fixture. All CPU frequencies are in kHz. */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_POLICY 16
#define NODES_JOURNAL "mock"
#define log(...) ((void)0)
#define suppress_boost_apply() ((void)0)
#define suppress_uclamp_apply() ((void)0)
#define suppress_extra_apply() ((void)0)
#define suppress_uclamp_max_apply() ((void)0)
#define cpu_min_refresh() ((void)0)
#define limiter_active() 0
#define vendor_max_observe(...) ((void)0)
#define apply_governor(...) ((void)0)
#define walt_follow_apply() ((void)0)
#define be_apply_max(...) ((void)0)
#define window_floor(...) 0L
#define trim(...) ((void)0)

static struct {
    int sup_style, strategy, suppress, cap_floor_m, min_window;
} cfg = {.sup_style = 1, .suppress = 1};

static int g_npol = 3, g_screen_off, g_cat_video_fg, busy;
static long g_capfloor_log_at = -600, g_restore_log_at[MAX_POLICY];
static long clock_ms = 1000000;
static long mono_ms(void) { return clock_ms; }
static long mono_sec(void) { return clock_ms / 1000; }
static int cpu_busy_pct_ex(int skip0) { return busy; }

static const char *scenario;
static int test_is(const char *name) { return !strcmp(scenario, name); }
static const char *names[] = {"policy0", "policy4", "policy7"};
static const long base[] = {1800000, 1400000, 1700000};
static const long hardware[] = {2400000, 3300000, 3730000};
static long actual[3], queued[3], ready_ms[3];
static int writes[3], fail_once[3], read_errors[3], delayed[3];

static int policy_id(const char *path) {
    for (int i = 0; i < g_npol; ++i)
        if (strstr(path, names[i])) return i;
    abort();
}

static long read_num(const char *path) {
    int i = policy_id(path);
    if (strstr(path, "scaling_min_freq")) return 600000;
    if (!strstr(path, "scaling_max_freq")) abort();
    if (fail_once[i]) {
        fail_once[i] = 0;
        read_errors[i]++;
        return -1;
    }
    if (queued[i] && clock_ms >= ready_ms[i]) {
        actual[i] = queued[i];
        queued[i] = 0;
    }
    return actual[i];
}

static int read_file(const char *path, char *buf, size_t size) {
    if (!strstr(path, "scaling_available_frequencies")) return -1;
    snprintf(buf, size, "600000 800000 900000 1000000 1100000 1200000 "
                        "1300000 1400000 1500000 1600000 1700000 1800000");
    return 0;
}

static int write_journaled(const char *file, const char *path, long want) {
    int i = policy_id(path);
    if (!strstr(path, "scaling_max_freq")) abort();
    writes[i]++;
    if (test_is("fixed-backoff") || test_is("smart-backoff")) return 0;
    if (want == 1000000 && test_is("immediate-read-error")) {
        actual[i] = want;
        fail_once[i] = 1;
    } else if (want == 1000000 || (test_is("category-rounding") && want < base[i])) {
        /* Simulate the driver's downward rounding to this table's 100 MHz grid. */
        queued[i] = want / 100000 * 100000;
        ready_ms[i] = clock_ms + (!strncmp(scenario, "phase-", 6) ? 4000 : 10);
        delayed[i]++;
    } else {
        actual[i] = want;
    }
    return 0;
}
