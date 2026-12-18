/* Each case runs in a new process so the daemon's static state starts clean. */
#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s at %ld ms: %s\n", scenario, clock_ms, #expr); \
    return 1; \
} } while (0)

int main(int argc, char **argv) {
    if (argc != 2) return 2;
    scenario = argv[1];
    int backoff = test_is("fixed-backoff") || test_is("smart-backoff");
    int profile = test_is("profile-5100ms");
    int category = test_is("category-rounding");
    int slow = !strncmp(scenario, "phase-", 6);
    int phase = slow ? atoi(scenario + 6) : 0;
    int external = test_is("external-limit");
    int read_error = test_is("immediate-read-error") || test_is("next-read-error");
    for (int i = 0; i < g_npol; i++) {
        struct policy *p = &g_pol[i];
        strcpy(p->dir, names[i]);
        strcpy(p->name, names[i]);
        p->hw_min = 600000;
        p->hw_max = p->vendor_max = hardware[i];
        p->tier = ((int[]){3, 2, 0})[i];
        p->cap = base[i];
        actual[i] = backoff ? hardware[i] : base[i];
    }
    if (backoff) {
        cfg.strategy = test_is("smart-backoff");
        cfg.suppress = cfg.strategy;
        for (int t = 0; t < 60; t += cfg.strategy ? 2 : 5) {
            clock_ms = 1000000 + 1000 * t;
            caps_patrol(0);
        }
    } else if (profile) {
        /* Direct patrol calls with no dynamic ticks between them. */
        for (int t = 0; t < 4; t++) {
            clock_ms = 1000000 + t * 5100;
            for (int i = 0; i < g_npol; i++)
                g_pol[i].cap = t < 2 ? 1000000 : base[i];
            caps_patrol(t == 0 || t == 2);
        }
    } else {
        for (int t = 0; t <= 60; t++) {
            clock_ms = 1000000 + 1000 * t;
            busy = category || t >= 6 ? 95 : 5;
            for (int i = 0; i < g_npol; i++) {
                if (category) {
                    int pct = ((int[]){75, 40, 36})[i];
                    g_pol[i].cat_cap = t >= 5 && t < 10 ? cap_from_pct(&g_pol[i], pct) : 0;
                }
                if (t == 6 && test_is("next-read-error")) {
                    CHECK(g_pol[i].max_pend);
                    fail_once[i] = 1;
                }
                if (t == 6 && external) {
                    CHECK(g_pol[i].max_pend);
                    queued[i] = 0;
                    actual[i] = 800000;
                }
            }
            if (t % 5 == phase) caps_patrol(category && (t == 5 || t == 10));
            suppress_tick();
            for (int i = 0; i < g_npol; i++) {
                if (slow && t >= 5 && t <= 9) {
                    long mid = ((long[]){1500000, 1100000, 1400000})[i];
                    CHECK(actual[i] == (t < 9 ? mid : 1000000));
                    CHECK(g_pol[i].max_pend == (t < 9));
                }
                if (category && t == 6 && i > 0) CHECK(actual[i] == 1300000);
            }
        }
    }
    CHECK(g_sup_level == SUP_OPT);
    for (int i = 0; i < g_npol; i++) {
        int expected_writes = backoff ? 1 : category && i == 0 ? 0 :
                              profile || category || external ? 2 : 4;
        CHECK(actual[i] == (backoff ? hardware[i] : external ? 800000 : base[i]));
        CHECK(writes[i] == expected_writes);
        CHECK(!g_pol[i].max_pend);
        CHECK(read_errors[i] == read_error);
        if (slow) CHECK(delayed[i] == 1);
    }
    return 0;
}
