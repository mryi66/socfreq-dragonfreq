#ifndef SF_FAS_SESSION_H
#define SF_FAS_SESSION_H
#include "fas_guard.h"
#include <limits.h>

/* A session exists only after unlock_game. A full-power app, a boot boost
 * or a screen-off handback must never grant the game engine ownership. */
static struct {
  pid_t guard;
  uint64_t stamp;
  char pkg[128];
  long retry_at;
  int enabled;
} fas;

static void fas_reap(int stop) {
  if (fas.guard <= 0) return;
  if (stop) kill(fas.guard, SIGTERM);
  int status;
  pid_t pid;
  do { pid = waitpid(fas.guard, &status, stop ? 0 : WNOHANG); }
  while (pid < 0 && errno == EINTR);
  if (!pid) return;
  fas.guard = 0;
  if (pid < 0 || !WIFEXITED(status)) {
    fas_restore();
    fas_report("error", "调频监护进程意外结束", fas.pkg, "-", 0);
  }
  if (!stop) fas.retry_at = pid > 0 && WIFEXITED(status) && WEXITSTATUS(status) == 3
                             ? LONG_MAX : mono_sec() + 60;
}

static void fas_leave(void) {
  if (!fas.pkg[0] && !fas.guard && !fas.retry_at) return;
  fas_reap(1);
  if (fas_restore()) log("FAS-rs：还原存在异常，请检查频率和权限");
  else unlink(FAS_STATUS);
  memset(&fas, 0, sizeof fas);
}

static int fas_prepare(void) {
  const char *dirs[] = {FAS_DIR, FAS_DIR "/card", FAS_DIR "/card/Android",
                         FAS_DIR "/card/Android/fas-rs", FAS_DIR "/empty",
                         FAS_DIR "/nodes", FAS_DIR "/nodes/extensions"};
  for (size_t i = 0; i < sizeof dirs / sizeof *dirs; ++i)
    if (fas_mkdir(dirs[i])) return -1;
  char lua[4096];
  if (read_file(SF_MODDIR "/fas/dragon.lua", lua, sizeof lua) ||
      write_text_file(FAS_DIR "/nodes/extensions/dragon.lua", lua)) return -1;
  unlink(FAS_MODE);
  return 0;
}

static void fas_game(const char *fg) {
  uint64_t stamp = file_stamp(FAS_CONF);
  fas_reap(0);
  if (!stamp || g_stop) { fas_leave(); return; }
  size_t len = strcspn(fg, ":");
  char pkg[128];
  if (!len || len >= sizeof pkg) { fas_leave(); return; }
  memcpy(pkg, fg, len);
  pkg[len] = 0;
  if (!fas_package_valid(pkg)) { fas_leave(); return; }
  if (strcmp(fas.pkg, pkg)) fas_leave();
  if (fas.stamp == stamp && fas.pkg[0]) {
    if (!fas.enabled || fas.retry_at > mono_sec()) return;
    if (fas.guard) {
      if (screen_sig_read() != 1 && !screen_awake()) fas_leave();
      return;
    }
  }
  char *toml = NULL, mode[16];
  size_t size = 0;
  FILE *out = open_memstream(&toml, &size);
  int enabled = out ? fas_config(FAS_CONF, pkg, out, mode) : -1;
  if (out && fclose(out)) enabled = -1;
  if (enabled < 1 || (screen_sig_read() != 1 && !screen_awake()) ||
      !access(SF_DATADIR "/safemode", F_OK)) {
    free(toml);
    fas_leave();
    if (enabled < 1) {
      strcpy(fas.pkg, pkg);
      fas.stamp = stamp;
      if (enabled < 0)
        fas_report("blocked", "FAS 配置无效，请恢复默认设置", pkg, "-", 0);
    }
    return;
  }
  if (fas.guard) {
    char old[8192];
    /* Do not discard the frame buffer for a mode change or an edit to
     * another game. The guard applies the request after Node::init. */
    if (!read_file(FAS_TOML, old, sizeof old) && size == strlen(old) + 1 &&
        !memcmp(old, toml, size - 1) && !write_text_file(FAS_REQUEST, mode)) {
      fas.stamp = stamp;
      free(toml);
      return;
    }
    fas_leave();
  }
  strcpy(fas.pkg, pkg);
  fas.stamp = stamp;
  fas.enabled = 1;
  fas.retry_at = mono_sec() + 60;
  const char *why = fas_unsupported();
  if (!why && (fas_restore() || fas_prepare() || write_text_file(FAS_TOML, toml) ||
               write_text_file(FAS_REQUEST, mode)))
    why = "无法准备私有配置或还原上一局频率";
  free(toml);
  if (!why) {
    fas_report("starting", "正在准备帧采集", pkg, "-", 0);
    signal(SIGCHLD, SIG_DFL);
    pid_t owner = getpid(), child = fork();
    if (child == 0) fas_guard(owner, pkg);
    if (child > 0) {
      fas.guard = child;
      fas.retry_at = 0;
      log("FAS-rs：启动游戏会话 %s [%s]", pkg, mode);
      return;
    }
    why = "无法创建监护进程";
  }
  fas_report("blocked", why, pkg, "-", 0);
  log("FAS-rs：%s [%s]", why, pkg);
}

/* Preserve the original game's polling interval. Early wake only for an
 * enabled session when settings, exit flags or screen state change. */
static void fas_sleep(int seconds) {
  if (!fas.enabled) { sleep(seconds); return; }
  for (int i = 0; i < seconds && !g_stop; ++i) {
    sleep(1);
    fas_reap(0);
    if (file_stamp(FAS_CONF) != fas.stamp || !access(PAUSE_FILE, F_OK) ||
        !access(SF_MODDIR "/disable", F_OK) || !access(SF_MODDIR "/remove", F_OK) ||
        !access(SF_DATADIR "/safemode", F_OK)) break;
    if (fas.guard && screen_sig_read() == 0 && !screen_awake()) {
      fas_leave();
      break;
    }
  }
}
#endif
