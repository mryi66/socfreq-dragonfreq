#ifndef SF_FAS_CONFIG_H
#define SF_FAS_CONFIG_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The WebUI validates with the same parser that generates each game session.
 * Parse the entire file before emitting anything. Only the foreground package
 * goes into the FAS list, so an override cannot opt a new app into scheduling. */
enum { FAS_CFG_BYTES = 60 * 1024, FAS_CFG_ITEMS = 16, FAS_CFG_MODES = 4 };
static const char *const fas_cfg_modes[FAS_CFG_MODES] = {
  "powersave", "balance", "performance", "fast"
};

struct fas_cfg_profile {
  char *base, *temp;
  int count, fps[FAS_CFG_ITEMS];
  char *margin[FAS_CFG_ITEMS];
};

static int fas_package_valid(const char *pkg) {
  if (!pkg || !*pkg) return 0;
  int dotted = 0;
  for (size_t i = 0; pkg[i]; i++) {
    char c = pkg[i];
    if (i >= 127) return 0;
    if (c == '.') {
      if (!i || !pkg[i + 1] || pkg[i - 1] == '.') return 0;
      dotted = 1;
    } else if (c != '_' && !(c >= '0' && c <= '9') &&
               !(c >= 'A' && c <= 'Z') && !(c >= 'a' && c <= 'z')) {
      return 0;
    }
  }
  return dotted;
}

/* Preserve empty fields, including a trailing comma. */
static char *fas_cfg_take(char **cursor, char sep) {
  char *part = *cursor;
  if (part) {
    *cursor = strchr(part, sep);
    if (*cursor) *(*cursor)++ = 0;
  }
  return part;
}

static int fas_cfg_number(const char *s, int min, int max) {
  if (!s || !*s || (*s == '0' && s[1])) return -1;
  int n = 0;
  for (; *s; s++) {
    if (*s < '0' || *s > '9') return -1;
    n = 10 * n + (*s - '0');
    if (n > max) return -1;
  }
  return n >= min ? n : -1;
}

/* Validate the decimal spelling directly, independent of the C locale. */
static int fas_cfg_margin(char *s) {
  if (!s) return 0;
  char *dot = strchr(s, '.');
  if (dot) *dot = 0;
  int whole = fas_cfg_number(s, 0, 10);
  if (!dot) return whole >= 0;
  *dot++ = '.';
  size_t digits = strspn(dot, whole == 10 ? "0" : "0123456789");
  return whole >= 0 && digits >= 1 && digits <= 2 && !dot[digits];
}

/* A game has FPS entries. A mode has FPS:margin pairs. */
static int fas_cfg_list(char *s, int *fps, char **margins) {
  int n = 0;
  while (s) {
    if (n == FAS_CFG_ITEMS) return -1;
    char *item = fas_cfg_take(&s, ',');
    char *key = margins ? fas_cfg_take(&item, ':') : item;
    int value = fas_cfg_number(key, 15, 360);
    if (value < 0) return -1;
    for (int j = 0; j < n; j++) if (fps[j] == value) return -1;
    if (margins) {
      if (!fas_cfg_margin(item)) return -1;
      margins[n] = item;
    }
    fps[n++] = value;
  }
  return n;
}

static int fas_cfg_mode(const char *name) {
  for (int i = 0; i < FAS_CFG_MODES; i++)
    if (!strcmp(fas_cfg_modes[i], name)) return i;
  return -1;
}

static int fas_cfg_compare(const void *a, const void *b) {
  return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static int fas_cfg_emit(FILE *out, const char *pkg, const int *fps, int count,
                        const struct fas_cfg_profile *profiles) {
  fprintf(out, "[config]\nkeep_std = false\nscene_game_list = false\n\n"
               "[game_list]\n\"%s\" = ", pkg);
  if (!count) fputs("\"auto\"", out);
  if (count > 1) fputc('[', out);
  for (int j = 0; j < count; j++) fprintf(out, "%s%d", j ? ", " : "", fps[j]);
  if (count > 1) fputc(']', out);
  fputc('\n', out);
  for (int i = 0; i < FAS_CFG_MODES; i++) {
    const struct fas_cfg_profile *p = profiles + i;
    fprintf(out, "\n[%s]\nmargin_fps = ", fas_cfg_modes[i]);
    if (p->count) {
      fprintf(out, "{ base = %s", p->base);
      for (int j = 0; j < p->count; j++)
        fprintf(out, ", \"%d\" = %s", p->fps[j], p->margin[j]);
      fputs(" }", out);
    } else {
      fputs(p->base, out);
    }
    fprintf(out, "\ncore_temp_thresh = %s\n",
            !strcmp(p->temp, "disabled") ? "\"disabled\"" : p->temp);
  }
  return fflush(out) == 0 && !ferror(out);
}

/* Return the enabled flag, or -1 on invalid input or I/O error.
 * Pass pkg == out == NULL to validate without producing a session file. */
static int fas_config(const char *path, const char *pkg, FILE *out, char mode[16]) {
  if (!path || !mode || (!!pkg != !!out) || (pkg && !fas_package_valid(pkg))) return -1;
  FILE *in = fopen(path, "rb");
  if (!in) return -1;
  char *data = malloc(FAS_CFG_BYTES + 1);
  if (!data) { fclose(in); return -1; }
  size_t len = fread(data, 1, FAS_CFG_BYTES + 1, in);
  int bad = ferror(in) || len > FAS_CFG_BYTES || memchr(data, 0, len);
  if (fclose(in) || bad) { free(data); return -1; }
  data[len] = 0;

  /* At least "game.=" bytes per entry, even before validating the key. */
  const char **names = malloc((len / 6 + 1) * sizeof(*names));
  if (!names) { free(data); return -1; }
  size_t games = 0;
  struct fas_cfg_profile profiles[FAS_CFG_MODES] = {0};
  int enabled = -1, selected = -1, result = -1, fps[FAS_CFG_ITEMS], count = 0;
  char *cursor = data, *line;
  while ((line = fas_cfg_take(&cursor, '\n'))) {
    size_t n = strlen(line);
    if (cursor && n && line[n - 1] == '\r') line[n - 1] = 0;
    if (strchr(line, '\r')) goto done;
    if (!*line || *line == '#') continue;
    char *key = fas_cfg_take(&line, '=');
    if (!line || !*line) goto done;
    if (!strcmp(key, "enabled")) {
      if (enabled >= 0 || (enabled = fas_cfg_number(line, 0, 1)) < 0) goto done;
    } else if (!strcmp(key, "mode")) {
      if (selected >= 0 || (selected = fas_cfg_mode(line)) < 0) goto done;
    } else if (!strncmp(key, "game.", 5)) {
      const char *name = key + 5;
      if (!fas_package_valid(name)) goto done;
      names[games++] = name;
      int values[FAS_CFG_ITEMS];
      int items = fas_cfg_list(line, values, NULL);
      if (items < 1) goto done;
      if (pkg && !strcmp(pkg, name)) {
        count = items;
        memcpy(fps, values, count * sizeof(*fps));
      }
    } else {
      int slot = fas_cfg_mode(key);
      if (slot < 0 || profiles[slot].base) goto done;
      struct fas_cfg_profile *p = profiles + slot;
      p->base = fas_cfg_take(&line, ',');
      p->temp = fas_cfg_take(&line, ',');
      if (!fas_cfg_margin(p->base) || !p->temp ||
          (strcmp(p->temp, "disabled") && fas_cfg_number(p->temp, 45000, 105000) < 0))
        goto done;
      p->count = fas_cfg_list(line, p->fps, p->margin);
      if (p->count < 0) goto done;
    }
  }
  if (enabled < 0 || selected < 0) goto done;
  for (int i = 0; i < FAS_CFG_MODES; i++) if (!profiles[i].base) goto done;
  qsort(names, games, sizeof(*names), fas_cfg_compare);
  for (size_t i = 1; i < games; i++) if (!strcmp(names[i - 1], names[i])) goto done;
  if (out && !fas_cfg_emit(out, pkg, fps, count, profiles)) goto done;
  strcpy(mode, fas_cfg_modes[selected]);
  result = enabled;
done:
  free(names);
  free(data);
  return result;
}

#endif
