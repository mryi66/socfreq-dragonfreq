#ifndef SF_FAS_GUARD_H
#define SF_FAS_GUARD_H

#include <poll.h>
#include <sched.h>
#include <sys/inotify.h>
#include <sys/mount.h>
#include <sys/utsname.h>
#include <sys/wait.h>

#include "fas_config.h"
#define FAS_CONF SF_DATADIR "/fas.conf"
#define FAS_DIR TMP_RUN "/fas"
#define FAS_STATUS TMP_RUN "/fas.status"
#define FAS_LAST TMP_RUN "/fas.last"
#define FAS_ENGINE SF_MODDIR "/fas/fas-rs"
#define FAS_TOML FAS_DIR "/card/Android/fas-rs/games.toml"
#define FAS_REQUEST FAS_DIR "/request"
#define FAS_MODE FAS_DIR "/nodes/mode"
static volatile sig_atomic_t fas_quit;
#include "fas_cpu.h"

static void fas_report(const char *state, const char *why, const char *pkg,
                       const char *mode, int target) {
  char data[768];
  snprintf(data, sizeof data, "state=%s\nreason=%s\npkg=%s\nlive_mode=%s\ntarget=%d\n",
           state, why, pkg, mode, target);
  if (!write_text_file(FAS_STATUS ".tmp", data)) rename(FAS_STATUS ".tmp", FAS_STATUS);
  /* Opening WebUI normally moves the game to the background. Keep the last
   * session outcome in RAM, even after live ownership has been released. */
  if (!strcmp(state, "active") || !strcmp(state, "starting") ||
      !strcmp(state, "blocked") || !strcmp(state, "error")) {
    const char *result = !strcmp(state, "starting") ? "未收到调频回调" :
                         !strcmp(state, "active") ? "已进入调频" : why;
    snprintf(data, sizeof data,
             "last_pkg=%s\nlast_result=%s\nlast_mode=%s\nlast_target=%d\n",
             pkg, result, mode, target);
    if (!write_text_file(FAS_LAST ".tmp", data)) rename(FAS_LAST ".tmp", FAS_LAST);
  }
}

static const char *fas_unsupported(void) {
  char sdk[PROP_VALUE_MAX] = {0};
  struct utsname kernel;
  int maj, min;
  __system_property_get("ro.build.version.sdk", sdk);
  if (atoi(sdk) < 31) return "需要 Android 12 或更高版本";
  if (uname(&kernel) || sscanf(kernel.release, "%d.%d", &maj, &min) != 2 ||
      maj < 5 || (maj == 5 && min < 8)) return "需要 Linux 5.8 或更高版本";
  if (access(FAS_ENGINE, X_OK)) return "FAS-rs 引擎缺失或不可执行";
  const char *mods[] = {"/data/adb/modules/fas_rs", "/data/adb/ap/modules/fas_rs"};
  for (size_t i = 0; i < sizeof mods / sizeof *mods; ++i) {
    char flag[128];
    snprintf(flag, sizeof flag, "%s/disable", mods[i]);
    if (!access(mods[i], F_OK) && access(flag, F_OK))
      return "已安装独立 FAS-rs，请停用并重启后再试";
  }
  DIR *d = opendir("/proc");
  if (!d) return "无法检查调度进程";
  struct dirent *e;
  int conflict = 0;
  while ((e = readdir(d))) {
    if (!isdigit((unsigned char)e->d_name[0])) continue;
    char path[64], comm[32];
    snprintf(path, sizeof path, "/proc/%.16s/comm", e->d_name);
    if (!read_file(path, comm, sizeof comm) &&
        (!strcmp(comm, "fas-rs") || !strcmp(comm, "smartfas"))) {
      conflict = 1;
      break;
    }
  }
  closedir(d);
  return conflict ? "检测到其他 FAS 调度进程，已交还系统" : NULL;
}

static int fas_mkdir(const char *path) {
  struct stat st;
  if (!mkdir(path, 0700)) return 0;
  return errno != EEXIST || lstat(path, &st) || !S_ISDIR(st.st_mode) ||
         st.st_uid != 0 || (st.st_mode & 0022) ? -1 : 0;
}

/* Rebind only in the engine's private namespace. The original, unpatched
 * v4.9.2 binary hardcodes all of these paths. No fallback to a global mount. */
static int fas_isolate(const struct fas_limits *snap) {
  if (unshare(CLONE_NEWNS) || mount(NULL, "/", NULL, MS_REC | MS_PRIVATE, NULL))
    return -1;
  if (mount(FAS_DIR "/card", "/sdcard", NULL, MS_BIND, NULL) ||
      mount(FAS_DIR "/nodes", "/dev/fas_rs", NULL, MS_BIND, NULL))
    return -1;
  /* Cleaner::cleanup unmounts individual files before writing them.
   * Hide their parent directories, including its /cache scratch files. */
  const char *hide[] = {"/sys/module", "/proc/game_opt", "/cache"};
  for (size_t i = 0; i < sizeof hide / sizeof *hide; ++i) {
    struct stat st;
    if (stat(hide[i], &st)) {
      if (errno == ENOENT) continue;
      return -1;
    }
    if (mount(FAS_DIR "/empty", hide[i], NULL, MS_BIND, NULL)) return -1;
  }
  for (int i = 0; i < snap->count; i++) {
    int id = snap->policy[i].id;
    char src[256], dest[256];
    snprintf(src, sizeof src, FAS_DIR "/freq%d", id);
    fas_path(dest, id, "scaling_available_frequencies");
    if (mount(src, dest, NULL, MS_BIND, NULL)) return -1;
  }
  return 0;
}

static void fas_exec(pid_t parent, int output, const struct fas_limits *snap) {
  signal(SIGTERM, SIG_DFL);
  signal(SIGINT, SIG_DFL);
  if (prctl(PR_SET_PDEATHSIG, SIGKILL) || getppid() != parent) _exit(125);
  if (dup2(output, STDOUT_FILENO) < 0 || dup2(output, STDERR_FILENO) < 0) _exit(125);
  close(output);
  if (g_lock_fd > 2) close(g_lock_fd);
  if (g_logfd > 2) close(g_logfd);
  if (fas_isolate(snap)) {
    perror("FAS private mount");
    _exit(126);
  }
  /* The engine needs no shell helpers. Do not advertise a globally installed
   * standalone service via its best-effort 'setprop' subprocess. */
  if (setenv("PATH", FAS_DIR "/empty", 1)) _exit(125);
  execl(FAS_ENGINE, "fas-rs", "run", FAS_TOML, (char *)NULL);
  perror("FAS exec");
  _exit(127);
}

struct fas_live {
  const char *pkg;
  char mode[16];
  int sampling, active, target;
};

static void fas_publish(struct fas_live *s) {
  if (s->active)
    fas_report("active", "已收到 CPU 调频回调", s->pkg, s->mode, s->target);
  else if (s->sampling)
    fas_report("sampling", "正在匹配目标帧率，等待帧时间稳定", s->pkg, s->mode, s->target);
  else
    fas_report("waiting", "等待有效帧数据，尚未接管 CPU", s->pkg, s->mode, 0);
}

/* Once marked, the guard and the owner's crash recovery use the exact same
 * restore procedure. IN_ATTRIB also catches a write before the Lua callback. */
static void fas_mark_touched(void) {
  if (access(FAS_TOUCHED, F_OK)) write_text_file(FAS_TOUCHED, "1\n");
}

static void fas_event(struct fas_live *s, const char *line) {
  const char *marker = strstr(line, "extension: dragon:");
  if (!marker) return;
  marker += strlen("extension: dragon:");
  if (!strcmp(marker, "sample")) s->sampling = 1;
  else if (!strcmp(marker, "active")) {
    fas_mark_touched();
    s->active = s->sampling = 1;
  } else if (!strcmp(marker, "idle")) s->active = s->sampling = s->target = 0;
  else if (!strcmp(marker, "reset")) s->active = 0;
  else if (!strncmp(marker, "target=", 7)) {
    int n = fas_cfg_number(marker + 7, 15, 360);
    if (n < 0) return;
    s->target = n;
    s->sampling = 1;
  } else return;
  fas_publish(s);
}

static int fas_watch_cpu(const struct fas_limits *snap) {
  int fd = inotify_init1(IN_CLOEXEC | IN_NONBLOCK);
  if (fd < 0) return -1;
  for (int i = 0; i < snap->count; ++i) {
    char path[256];
    fas_path(path, snap->policy[i].id, "scaling_max_freq");
    unsigned mask = IN_ONESHOT | IN_ATTRIB | IN_MODIFY;
    if (inotify_add_watch(fd, path, mask) < 0) {
      close(fd);
      return -1;
    }
    fas_path(path, snap->policy[i].id, "scaling_min_freq");
    if (inotify_add_watch(fd, path, mask) < 0) {
      close(fd);
      return -1;
    }
  }
  return fd;
}

static void fas_signal(int sig) { (void)sig; fas_quit = 1; }

static int fas_observe(pid_t child, int input, int notify, const char *pkg) {
  struct fas_live live = {.pkg = pkg};
  struct pollfd fds[] = {{input, POLLIN, 0}, {notify, POLLIN, 0}};
  int status = 0, dead = 0, warned = 0, seen = 0, timeout = 0;
  long start = mono_ms(), checked = 0;
  char line[1024], buf[4096];
  size_t used = 0;
  FILE *trace = fopen(FAS_DIR "/engine.log", "w");
  while (!fas_quit) {
    int rc = poll(fds, 2, live.mode[0] ? 750 : 50);
    if (rc < 0 && errno == EINTR) continue;
    if (rc < 0) break;
    if (fds[1].revents & POLLIN) {
      fas_mark_touched();
      fds[1].fd = -1;
    }
    if (fds[0].revents & POLLIN) {
      ssize_t n = read(input, buf, sizeof buf);
      if (n > 0) {
        if (trace) {
          if (ftell(trace) > 65536) {
            rewind(trace);
            (void)ftruncate(fileno(trace), 0);
          }
          fwrite(buf, 1, (size_t)n, trace);
          fflush(trace);
        }
        for (ssize_t i = 0; i < n; ++i) {
          if (buf[i] == '\n') {
            line[used] = 0;
            fas_event(&live, line);
            if (live.sampling || strstr(line, "New fas buffer on:")) seen = 1;
            used = 0;
          } else if (used + 1 < sizeof line) line[used++] = buf[i];
        }
      }
    }
    pid_t waited = waitpid(child, &status, WNOHANG);
    if (waited == child || (waited < 0 && errno == ECHILD)) { dead = 1; break; }
    long now = mono_ms();
    if (!live.mode[0] && now - start > 12000) break;
    if (live.mode[0] && now - checked < 500) continue;
    checked = now;
    if (!access(PAUSE_FILE, F_OK) || !access(SF_MODDIR "/disable", F_OK) ||
        !access(SF_MODDIR "/remove", F_OK) || !access(SF_DATADIR "/safemode", F_OK))
      break;
    /* Node::init removes and recreates 'mode' with balance. Wait for a
     * complete node before applying the requested profile, also on reload. */
    char actual[16], want[16];
    if (!read_file(FAS_MODE, actual, sizeof actual) && fas_cfg_mode(actual) >= 0 &&
        !read_file(FAS_REQUEST, want, sizeof want) && fas_cfg_mode(want) >= 0) {
      if (strcmp(want, actual) && write_text_file(FAS_MODE, want)) break;
      if (strcmp(want, live.mode)) {
        strcpy(live.mode, want);
        fas_publish(&live);
      }
    }
    if (!seen && !warned && live.mode[0] && now - start >= 30000) {
      warned = 1;
      fas_report("waiting", "尚未采到画面，请检查 64 位游戏、全屏显示和内核 eBPF 支持",
                 pkg, live.mode, 0);
    }
    if (!seen && now - start >= 90000) { timeout = 1; break; }
  }
  if (!dead) {
    kill(child, SIGKILL);
    while (waitpid(child, &status, 0) < 0 && errno == EINTR) {}
  }
  if (trace) fclose(trace);
  if (notify >= 0) {
    struct pollfd check = {notify, POLLIN, 0};
    if (poll(&check, 1, 0) == 1 && (check.revents & POLLIN)) fas_mark_touched();
    close(notify);
  }
  if (fas_quit) return 0;
  if (timeout) return 3;
  return WIFEXITED(status) && WEXITSTATUS(status) == 126 ? 126 : 1;
}

static void fas_guard(pid_t owner, const char *pkg) {
  /* Deliberately retain the inherited flock until the last write is undone,
   * so a watchdog restart cannot race restoration after a killed daemon. */
  prctl(PR_SET_NAME, "sf-fas-guard");
  signal(SIGTERM, fas_signal);
  signal(SIGINT, fas_signal);
  signal(SIGCHLD, SIG_DFL);
  if (prctl(PR_SET_PDEATHSIG, SIGTERM) || getppid() != owner) _exit(1);
  struct fas_limits snap;
  int pipes[2], result = 1;
  const char *why = "无法准备引擎进程";
  int made_nodes = !mkdir("/dev/fas_rs", 0700);
  if (!made_nodes && fas_mkdir("/dev/fas_rs")) {
    why = "FAS 节点目录已被占用";
    goto fail;
  }
  if (fas_quit) goto fail;
  if (fas_snapshot(&snap)) {
    why = "CPU 频点不可用或仍在交权，沿用系统调度";
    goto fail;
  }
  if (pipe2(pipes, O_CLOEXEC)) goto fail;
  int notify = fas_watch_cpu(&snap);
  if (notify < 0) {
    why = "无法监控 CPU 写入，已交还系统";
    goto fail;
  }
  pid_t self = getpid(), child = fork();
  if (child == 0) fas_exec(self, pipes[1], &snap);
  if (child < 0) goto fail;
  close(pipes[1]);
  result = fas_observe(child, pipes[0], notify, pkg);
  close(pipes[0]);
  why = result == 3 ? "90 秒内未采到帧，已回退。请检查 eBPF 支持并重新进入游戏" :
        result == 126 ? "无法建立私有挂载，已停止引擎" :
                        "引擎已退出，请检查内核和引擎日志";
fail:
  if (made_nodes) rmdir("/dev/fas_rs");
  if (fas_restore()) {
    fas_report("error", "CPU 节点还原失败，请查看龙频日志", pkg, "-", 0);
    _exit(2);
  }
  if (!fas_quit) {
    fas_report("blocked", why, pkg, "-", 0);
    log("FAS-rs：%s [%s]", why, pkg);
  } else unlink(FAS_STATUS);
  _exit(fas_quit ? 0 : (result == 3 ? 3 : 1));
}
#endif
