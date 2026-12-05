#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdint.h>
#include <dirent.h>
#include <time.h>
#define GAME "com.tencent.tmgp.speedmobile"
#define OTHER "org.example.reader"
#define PROFILE "org.example.profile"
#define OVERLAY "com.oplus.games"
struct adapt_cfg {int psi, th, chg;};
struct adapt {int chg_on;};
#define CPUFREQ "cpufreq"
#define NODES_JOURNAL "fixture"
#define SF_MODDIR "fixture"
#define PAUSE_FILE "fixture"
#define log(...) ((void)0)
#define SMART_HEAVY 3
static long now;
static char primary, window;
static int hand, reads, active;
static char events[4096];
static void note(const char *s) {
    if (strlen(events)+strlen(s)+2 > sizeof events) abort();
    strcat(events,s); strcat(events,",");
}
static const char *pkg(char key) {
    switch (toupper((unsigned char)key)) {
        case 'K': return "com.oplus.keyboard";
        case 'B': return "com.google.android.webview";
        case 'G': return GAME;
        case 'N': case 'S': return OTHER;
        case 'O': case 'W': return OVERLAY;
        case 'T': case 'V': return "com.tencent.tim";
        case 'P': return PROFILE;
        default: return "";
    }
}
static long mono_sec(void) {return now;}
static long mono_ms(void) {return now * 1000L;}
static long read_num(const char *path) {
    if (strstr(path,"/policy4/cpuinfo_max_freq")) return 3000;
    if (strstr(path,"/policy4/cpuinfo_min_freq")) return 400;
    if (strstr(path,"/policy4/scaling_max_freq")) return 2700;
    return 0;
}
static long vmax_load(const char *name) {return 0;}
#define journal_value(...) 0
