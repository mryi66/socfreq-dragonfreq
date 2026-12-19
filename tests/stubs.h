static struct cfg cfg;
static struct policy g_pol[MAX_POLICY];
static int g_npol = 1;
static char ovr_dir[MAX_POLICY][224];
static long ovr_hw[MAX_POLICY];
static int ovr_n;
static int g_npkg=1, g_nmode=1;
static char g_pkgs[1][PKG_LEN] = {GAME};
static struct app_mode g_modes[1] = {{PROFILE,60,75,45,50}};
static char g_state[16]="normal", g_reason[16]="-", g_game[PKG_LEN], g_fg[PKG_LEN], g_app[PKG_LEN];
static int g_app_pct, g_app_big, g_app_little, g_app_gpu, g_stop;
static int g_deep,g_soff_th,g_soff_keep,g_scr_check,g_screen_off,g_idle_hold;
static char g_soff_pkg[PKG_LEN];
static long g_idle_ema,g_tick_n,g_smart_fg_log_ms,g_sup_reapply_at;
static int g_cpu_overall, g_sup_chg_pause, g_cpuset_static, g_cat_idx=-1;
static uint64_t g_cat_stamp;
static const char *g_cat_names[]={"fixture"};
static const int kSmartTickSec=2;
static struct {int fsm;} g_sm;
static char g_last_good[PKG_LEN],g_fg_src[8],g_fg_cache[PKG_LEN];
static long g_last_good_ms,g_fg_probe_n,g_fg_probed_at,g_fg_pids[FG_PIDS_MAX];
static int g_fast_black,g_fg_cache_ok,g_fg_npid;
static int next_frame(void);
static int fg_from_stream(FILE *,char *,int);
static int fg_from_app(char *out,size_t n) {
    if (!isupper((unsigned char)primary)) return -1;
    snprintf(out,n,"%s",pkg(primary)); return 0;
}
static int fg_top_app_fast(char *out,size_t n) {
    if (!islower((unsigned char)primary)) return -1;
    snprintf(out,n,"%s",pkg(primary)); return 0;
}
static int fg_scan_top_app(char *out,size_t n,int *found,const char *want,int *black) {
    if(found) *found=0; if(black) *black=0; return -1;
}
#define topapp_pids(...) (-1)
static int foreground_pkg(char *out, int live_game_only) {
    reads++;
    FILE *f=fopen("windows.fixture","w+");
    if(!f) abort();
    if (window!='-') fprintf(f,"mCurrentFocus=Window{123 u0 %s/.Activity}\n",pkg(window));
    if (window=='S' || window=='V' || window=='Z') fprintf(f,"mFocusedApp=ActivityRecord{4 u0 " GAME "/.Race}\n");
    if (window=='W' || window=='V') fprintf(f,"mResumedActivity=ActivityRecord{4 u0 " GAME "/.Race}\n");
    rewind(f); int rc=fg_from_stream(f,out,live_game_only); fclose(f); return rc;
}
static void hand_back_full(const char *why) {hand++;}
static void adapt_snapshot(struct adapt *a) {memset(a,0,sizeof *a);}
#define access(...) (-1)
#define sleep(...) ((void)0)
#define reload_if_changed(...) 0
#define cfg_stamp() 1
#define heartbeat() ((void)0)
#define screen_wake_seen() 0
#define read_signed(...) 0
#define batt_current_ma(...) 0
#define idle_step(...) 0
#define screen_awake() 1
#define set_timer_slack(...) ((void)0)
#define adapt_screen_off_tick(...) 0
#define night_active(...) 0
#define leave_screen_off() abort()
#define enter_screen_off() abort()
#define screen_is_off_now(...) 0
#define adapt_tick_ex(...) 0
#define load_game_pkgs() ((void)0)
#define load_app_modes() ((void)0)
#define load_app_categories() ((void)0)
#define category_apply(...) ((void)0)
#define category_clear() ((void)0)
#define smart_tick(...) 0
#define smart_log_fg() ((void)0)
#define camera_hold_update(...) 0
#define gpu_busy_pct() 0
#define boot_boost_active() 0
#define adapt_cancel() ((void)0)
#define game_cpuset_fix() ((void)0)
#define fas_leave() ((void)0)
#define fas_game(pkg) do { if (strcmp(g_reason,"game") || strcmp(g_state,"game") || strcmp(g_game,(pkg))) abort(); } while (0)
#define fas_sleep(...) ((void)0)
#define publish_status() ((void)0)
#define big_offline_restore(...) ((void)0)
#define dnd_engage() ((void)0)
#define assign_pct(...) note("assign_pct")
#define sup_exit() note("sup_exit")
#define perms_restore() note("perms_restore")
#define apply_governor(...) note("apply_governor")
#define boost_off_restore() note("boost_off_restore")
#define boost_off_apply() note("boost_off_apply")
#define bg_light_apply() note("bg_light_apply")
#define bg_light_restore() note("bg_light_restore")
#define suppress_boost_restore() note("suppress_boost_restore")
#define suppress_smooth_restore() note("suppress_smooth_restore")
#define suppress_gov_restore() note("suppress_gov_restore")
#define suppress_uclamp_restore() note("suppress_uclamp_restore")
#define suppress_extra_restore() note("suppress_extra_restore")
#define suppress_boost_apply() note("suppress_boost_apply")
#define suppress_smooth_apply() note("suppress_smooth_apply")
#define suppress_gov_apply() note("suppress_gov_apply")
#define suppress_uclamp_apply() note("suppress_uclamp_apply")
#define suppress_extra_apply() note("suppress_extra_apply")
#define cpu_min_restore_user() note("cpu_min_restore_user")
#define cpu_min_refresh() note("cpu_min_refresh")
#define cpu_min_patrol() note("cpu_min_patrol")
#define cpuset_apply_level(...) note("cpuset_apply_level")
#define gpu_min_to_floor() note("gpu_min_to_floor")
#define apply_gpu_cap(...) note("apply_gpu_cap")
#define caps_patrol(...) note("caps_patrol")
#define gpu_patrol() note("gpu_patrol")
#define big_offline_apply() note("big_offline_apply")
#define set_caps_tiers(...) note("set_caps_tiers")
#define limiter_tick() note("limiter_tick")
#define suppress_tick() note("suppress_tick")
