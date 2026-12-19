#ifndef SF_FAS_CPU_H
#define SF_FAS_CPU_H

/* FAS-rs opens every policy, including those with identical OPP tables. Never
 * use DragonFreq's deduplicated g_pol[] as the list of nodes to roll back. */
#define FAS_SAVED FAS_DIR "/limits.saved"
#define FAS_TOUCHED FAS_DIR "/active"
struct fas_policy {
  int id;
  long lo, hi;
  unsigned lomode, himode;
};
struct fas_limits {
  int count;
  struct fas_policy policy[MAX_POLICY];
};

static void fas_path(char path[256], int id, const char *leaf) {
  snprintf(path, 256, CPUFREQ "/policy%d/%s", id, leaf);
}

/* Do not detach an existing per-node mount, even inside our private view.
 * Such a view would make the supervisor and engine see different limits. */
static int fas_external_mount(void) {
  FILE *in = fopen("/proc/self/mountinfo", "r");
  if (!in) return 1;
  char *line = NULL;
  size_t cap = 0;
  int masked = 0;
  while (getline(&line, &cap, in) > 0) {
    char target[512];
    if (sscanf(line, "%*s %*s %*s %*s %511s", target) == 1 &&
        !strncmp(target, CPUFREQ "/", sizeof(CPUFREQ)) &&
        (strstr(target, "/scaling_min_freq") || strstr(target, "/scaling_max_freq"))) {
      masked = 1;
      break;
    }
  }
  free(line);
  fclose(in);
  return masked;
}

/* Limit FAS-rs' view of available frequencies to the range handed back
 * by DragonFreq. This also constrains upstream Info::reset on mode changes. */
static int fas_snapshot_policy(struct fas_policy *p) {
  char path[256], buf[8192];
  struct stat st;
  fas_path(path, p->id, "scaling_min_freq");
  if (stat(path, &st) || (p->lo = read_num(path)) <= 0) return -1;
  p->lomode = st.st_mode & 0777;
  fas_path(path, p->id, "scaling_max_freq");
  if (stat(path, &st) || (p->hi = read_num(path)) < p->lo) return -1;
  p->himode = st.st_mode & 0777;
  fas_path(path, p->id, "scaling_cur_freq");
  if (read_num(path) < 0) return -1;
  fas_path(path, p->id, "affected_cpus");
  if (read_file(path, buf, sizeof buf) || !*buf ||
      buf[strspn(buf, "0123456789 \t\n")]) return -1;
  fas_path(path, p->id, "scaling_available_frequencies");
  if (read_file(path, buf, sizeof buf)) return -1;
  snprintf(path, sizeof path, FAS_DIR "/freq%d", p->id);
  FILE *out = fopen(path, "w");
  if (!out) return -1;
  int n = 0;
  for (char *s = buf, *next; *s; s = next) {
    long v = strtol(s, &next, 10);
    if (next == s || v <= 0) { n = 0; break; }
    if (v >= p->lo && v <= p->hi) {
      fprintf(out, "%ld\n", v);
      ++n;
    }
  }
  /* Do not turn a transient boost or a pinned policy into a game-long lock. */
  if (fclose(out) || n < 2) return -1;
  for (int i = 0; i < g_npol; ++i) {
    const struct policy *orig = &g_pol[i];
    if (orig->pol_no != p->id || p->hi >= cap_base(orig)) continue;
    if (p->hi == orig->last_cap || p->hi == orig->cap) return -1;
  }
  return 0;
}

static int fas_read_policies(struct fas_limits *snap) {
  DIR *d = opendir(CPUFREQ);
  if (!d) return -1;
  int ok = 1;
  struct dirent *e;
  snap->count = 0;
  while ((e = readdir(d))) {
    if (strncmp(e->d_name, "policy", 6)) continue;
    const char *num = e->d_name + 6;
    int id = fas_cfg_number(num, 0, 4095);
    if (id < 0 || snap->count >= MAX_POLICY) { ok = 0; break; }
    struct fas_policy *p = &snap->policy[snap->count++];
    p->id = id;
    if (fas_snapshot_policy(p)) { ok = 0; break; }
  }
  closedir(d);
  return ok && snap->count ? 0 : -1;
}

static int fas_snapshot(struct fas_limits *snap) {
  if (fas_external_mount()) return -1;
  /* Handback can finish asynchronously. Require two complete, consistent
   * reads, including the modes and raw policy numbers. Bound all retries. */
  struct fas_limits prior = {0};
  int stable = 0;
  for (int attempt = 0; attempt < 12 && !fas_quit; ++attempt) {
    usleep(attempt < 2 ? 200000 : 500000);
    if (fas_quit) return -1;
    memset(snap, 0, sizeof *snap);
    if (fas_read_policies(snap)) { prior.count = 0; continue; }
    if (!memcmp(&prior, snap, sizeof prior)) { stable = 1; break; }
    memcpy(&prior, snap, sizeof prior);
  }
  if (!stable) return -1;
  FILE *out = fopen(FAS_SAVED ".tmp", "w");
  if (!out) return -1;
  for (int i = 0; i < snap->count; i++) {
    const struct fas_policy *p = &snap->policy[i];
    fprintf(out, "%d %ld %ld %o %o\n", p->id, p->lo, p->hi, p->lomode, p->himode);
  }
  return fclose(out) || rename(FAS_SAVED ".tmp", FAS_SAVED) ? -1 : 0;
}

/* Re-open the snapshot after waitpid, also covering loss of the guard.
 * Snapshots live on tmpfs: never apply a different boot's policy numbers. */
static int fas_restore(void) {
  FILE *f = fopen(FAS_SAVED, "r");
  if (!f) return errno == ENOENT ? 0 : -1;
  struct fas_policy p;
  int bad = 0, touched = !access(FAS_TOUCHED, F_OK);
  while (fscanf(f, "%d %ld %ld %o %o", &p.id, &p.lo, &p.hi,
                &p.lomode, &p.himode) == 5) {
    if (p.id < 0 || p.id > 4095 || p.lo <= 0 || p.hi < p.lo ||
        p.lomode > 0777 || p.himode > 0777) { bad = 1; break; }
    char lo[256], hi[256];
    fas_path(lo, p.id, "scaling_min_freq");
    fas_path(hi, p.id, "scaling_max_freq");
    int lm = read_mode(lo), hm = read_mode(hi);
    int changed = (lm == 0644 && lm != (int)p.lomode) ||
                  (hm == 0644 && hm != (int)p.himode);
    if (!touched && !changed) continue;
    /* Lower min first, then release max. Re-submit even if readback is
     * unchanged: a final asynchronous request may still be in flight. */
    /* Upstream holds its files at 0644. A later external chmod indicates
     * that a different owner has already reclaimed that particular node. */
    if (lm == 0644) {
      if (write_num(lo, p.lo)) bad = 1;
      else if (lm != (int)p.lomode && chmod(lo, p.lomode)) bad = 1;
    }
    if (hm == 0644) {
      if (write_num(hi, p.hi)) bad = 1;
      else if (hm != (int)p.himode && chmod(hi, p.himode)) bad = 1;
    }
  }
  if (!feof(f)) bad = 1;
  fclose(f);
  if (bad) {
    log("FAS-rs：还原 CPU 节点失败，保留本次开机快照");
    return -1;
  }
  unlink(FAS_SAVED);
  unlink(FAS_TOUCHED);
  return 0;
}
#endif
