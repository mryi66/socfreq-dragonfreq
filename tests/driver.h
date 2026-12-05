static int next_frame(void) {
    if(active)
        printf("%ld|%s|%s|%s|%s|%s|%d|%d|%d|%d|%d|%d|%s\n",now,g_state,g_reason,g_game,g_fg,g_app,
               g_app_pct,g_app_big,g_app_little,g_app_gpu,hand,reads,events);
    active=(scanf("%ld %c %c",&now,&primary,&window)==3);
    hand=reads=0; events[0]=0; return active;
}
static int policy_test(int override) {
    struct policy actual[MAX_POLICY];
    memset(actual,0xa5,sizeof actual);
    strcpy(ovr_dir[0],CPUFREQ "/policy4"); ovr_n=1;
    int count=override?ovr_policies(actual):detect_policies_raw(actual);
    struct policy *p=&actual[0];
    if(count!=1 || strcmp(p->name,"policy4") || strcmp(p->dir,CPUFREQ "/policy4") ||
       p->pol_no!=4 || p->hw_max!=3000 || p->hw_min!=400 || p->vendor_max!=2700) {
        puts("wrong detected policy identity or frequencies"); return 0;
    }
    /* Every runtime member, independent of compiler padding. */
#define CLEAN(field) if(p->field!=0){printf("dirty %s=%ld\n",#field,(long)p->field);return 0;}
    CLEAN(cap) CLEAN(cat_cap) CLEAN(pct) CLEAN(tpct) CLEAN(tier) CLEAN(offline)
    CLEAN(last_cap) CLEAN(last_got) CLEAN(unreach_cap) CLEAN(unreach_got) CLEAN(unreach_at)
    CLEAN(vcap) CLEAN(vcap_at) CLEAN(vcap_fails) CLEAN(log_cap) CLEAN(log_eff)
    CLEAN(fsm_min_hz) CLEAN(be) CLEAN(ppm_idx) CLEAN(be_last) CLEAN(be_fail)
    printf("clean %s hw=%ld/%ld vendor=%ld\n",p->name,p->hw_max,p->hw_min,p->vendor_max);
    return 0;
}
int main(int argc,char **argv) {
    if(argc!=2) return 2;
    if(!strncmp(argv[1],"policy-",7)) return policy_test(!strcmp(argv[1],"policy-override"));
    cfg.grace=30; cfg.interval=2; cfg.screen_policy=SCREEN_KEEP;
    cfg.probe_cadence=!strncmp(argv[1],"cache-",6);
    cfg.limiter=!strcmp(argv[1],"limiter-grace"); cfg.suppress=!cfg.limiter; cfg.bg_light=1;
    replay(); return 0;
}
