#define _GNU_SOURCE
#include "log_tz.h"
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

struct state;
struct state *tz_tzalloc(const char *name);
void tz_tzfree(struct state *zone);
struct tm *tz_localtime_rz(struct state *zone, const time_t *t, struct tm *out);

#define PROP_ROOT "/dev/__properties__"
#define PROP_HEADER 128u
#define PROP_VALUE_MAX 92u

static uint32_t word(const void *p) {
  return __atomic_load_n((const uint32_t *)p, __ATOMIC_ACQUIRE);
}

static int range(size_t limit, uint32_t off, size_t len) {
  return off <= limit && len <= limit - off;
}

/* Android property area: three dot-separated keys, each level is a sibling BST. */
static const uint32_t *find_timezone(const unsigned char *area, size_t len) {
  static const char *const keys[] = {"persist", "sys", "timezone"};
  if (len < PROP_HEADER + 20 || word(area + 8) != 0x504f5250 ||
      word(area + 12) != 0xfc6ed0ab) return NULL;
  size_t used = word(area);
  if (used < 20 || used > len - PROP_HEADER) return NULL;
  const unsigned char *data = area + PROP_HEADER;
  uint32_t off = 0;
  for (size_t k = 0; k < sizeof keys / sizeof keys[0]; ++k) {
    size_t keylen = strlen(keys[k]);
    off = word(data + off + 16);
    unsigned remaining = 256;
    for (;;) {
      if (!remaining-- || !off || (off & 3) || !range(used, off, 20)) return NULL;
      const unsigned char *node = data + off;
      uint32_t n = word(node);
      if (!range(used, off + 20, n)) return NULL;
      int cmp = keylen == n ? memcmp(keys[k], node + 20, n) : (keylen < n ? -1 : 1);
      if (!cmp) break;
      off = word(node + (cmp < 0 ? 8 : 12));
    }
  }
  off = word(data + off + 4);
  if (!off || (off & 3) || !range(used, off, 4 + PROP_VALUE_MAX)) return NULL;
  return (const uint32_t *)(data + off);
}

static const uint32_t *map_timezone(void) {
  static const char *const paths[] = {
    PROP_ROOT "/u:object_r:timezone_prop:s0",
    PROP_ROOT "/u:object_r:exported_system_prop:s0",
    PROP_ROOT "/u:object_r:system_prop:s0",
    PROP_ROOT "/u:object_r:default_prop:s0",
    PROP_ROOT
  };
  for (size_t i = 0; i < sizeof paths / sizeof paths[0]; ++i) {
    int fd = open(paths[i], O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0) continue;
    struct stat st;
    void *map = MAP_FAILED;
    if (!fstat(fd, &st) && S_ISREG(st.st_mode) &&
        st.st_size >= PROP_HEADER + 20 && st.st_size <= 32 * 1024 * 1024)
      map = mmap(NULL, st.st_size, PROT_READ, MAP_SHARED, fd, 0);
    close(fd);
    if (map == MAP_FAILED) continue;
    const uint32_t *prop = find_timezone(map, st.st_size);
    if (prop) return prop;
    munmap(map, st.st_size);
  }
  return NULL;
}

static uint32_t be32(const unsigned char *p) {
  return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static int read_exact(int fd, void *out, size_t n, off_t off) {
  unsigned char *p = out;
  while (n) {
    ssize_t got = pread(fd, p, n, off);
    if (got < 0 && errno == EINTR) continue;
    if (got <= 0) return -1;
    p += got;
    n -= got;
    off += got;
  }
  return 0;
}

/* AOSP packed tzdata index records contain a 40-byte ID and a TZif slice. */
static ssize_t read_zone(int fd, const char *name, void *out, size_t cap) {
  enum { ENTRY_SIZE = 52, ID_SIZE = 40 };
  unsigned char header[24], entry[ENTRY_SIZE];
  struct stat st;
  if (fstat(fd, &st) || !S_ISREG(st.st_mode) || read_exact(fd, header, sizeof header, 0) ||
      memcmp(header, "tzdata", 6) || header[11]) return -1;
  uint32_t index = be32(header + 12), data = be32(header + 16), end = be32(header + 20);
  if (index < sizeof header || index > data || data > end || end > st.st_size ||
      (data - index) % ENTRY_SIZE) return -1;
  uint32_t lo = 0, hi = (data - index) / ENTRY_SIZE;
  while (lo < hi) {
    uint32_t mid = lo + (hi - lo) / 2;
    if (read_exact(fd, entry, sizeof entry, index + mid * ENTRY_SIZE)) return -1;
    int cmp = strncmp(name, (const char *)entry, ID_SIZE);
    if (cmp < 0) hi = mid;
    else if (cmp > 0) lo = mid + 1;
    else {
      uint32_t pos = be32(entry + 40), len = be32(entry + 44);
      if (len < 44 || len > cap || !range(end - data, pos, len) ||
          read_exact(fd, out, len, data + pos) || memcmp(out, "TZif", 4)) return -1;
      return len;
    }
  }
  return -1;
}

ssize_t sf_log_tzdata_read(const char *name, void *out, size_t cap) {
  static const char *const paths[] = {
    "/apex/com.android.tzdata/etc/tz/tzdata",
    "/system/usr/share/zoneinfo/tzdata"
  };
  if (*name && strlen(name) < 40) {
    for (size_t i = 0; i < sizeof paths / sizeof paths[0]; ++i) {
      int fd = open(paths[i], O_RDONLY | O_CLOEXEC | O_NONBLOCK);
      if (fd < 0) continue;
      ssize_t n = read_zone(fd, name, out, cap);
      close(fd);
      if (n >= 0) return n;
    }
  }
  errno = ENOENT;
  return -1;
}

/* Java GMT+08:00 is east of UTC; avoid parsing it as POSIX TZ. */
static int digit(char c) { return c >= '0' && c <= '9'; }

static int fixed_offset(const char *name, int *offset) {
  if (!strcmp(name, "GMT") || !strcmp(name, "UTC")) {
    *offset = 0;
    return 1;
  }
  if (strncmp(name, "GMT", 3) || (name[3] != '+' && name[3] != '-')) return 0;
  const char *p = name + 4;
  size_t n = strlen(p);
  const char *colon = strchr(p, ':');
  if (n < 1 || n > 5) return 0;
  size_t digits = colon ? (size_t)(colon - p) : (n > 2 ? n - 2 : n);
  if (digits < 1 || digits > 2) return 0;
  int hours = 0, mins = 0;
  while (digits--) {
    if (!digit(*p)) return 0;
    hours = hours * 10 + (*p++ - '0');
  }
  if (*p) {
    if (*p == ':') ++p;
    if (!digit(p[0]) || !digit(p[1]) || p[2]) return 0;
    mins = (p[0] - '0') * 10 + p[1] - '0';
  }
  if (hours > 23 || mins > 59) return 0;
  *offset = (name[3] == '-' ? -1 : 1) * (hours * 3600 + mins * 60);
  return 1;
}

struct tm *sf_android_localtime(time_t t, struct tm *out) {
  /* Accessed only from the daemon's main thread. */
  static const uint32_t *prop;
  static struct state *zone;
  static uint32_t active_serial = UINT32_MAX;
  static time_t retry_minute;
  static int tried, fixed, offset, pending;
  int saved_errno = errno;
  time_t minute = t / 60;
  if (!prop && (!tried || minute != retry_minute)) {
    prop = map_timezone();
    retry_minute = minute;
    tried = 1;
  }
  if (prop) {
    uint32_t serial = word(prop);
    if (!(serial & 1) && (serial != active_serial || (pending && minute != retry_minute))) {
      unsigned n = serial >> 24;
      char name[PROP_VALUE_MAX + 1] = ":";
      if (n < PROP_VALUE_MAX && !(serial & (1u << 16))) {
        memcpy(name + 1, prop + 1, n);
        name[n + 1] = '\0';
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if (serial == word(prop)) {
          int new_offset = 0;
          int is_fixed = fixed_offset(name + 1, &new_offset);
          struct state *next = !is_fixed && n ? tz_tzalloc(name) : NULL;
          if (zone) tz_tzfree(zone);
          zone = next;
          fixed = is_fixed;
          offset = new_offset;
          active_serial = serial;
          retry_minute = minute;
          pending = !next && !fixed;
        }
      }
    }
  }
  time_t adjusted;
  struct tm *result = zone ? tz_localtime_rz(zone, &t, out) : NULL;
  if (!result && fixed && !__builtin_add_overflow(t, offset, &adjusted))
    result = gmtime_r(&adjusted, out);
  if (!result) result = localtime_r(&t, out);
  errno = saved_errno;
  return result;
}
