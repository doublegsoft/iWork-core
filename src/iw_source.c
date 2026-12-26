/*
**    ▄▄▄▄  ▄▄▄  ▄▄▄▄
** ▀▀ ▀███  ███  ███▀            ▄▄
** ██  ███  ███  ███ ▄███▄ ████▄ ██ ▄█▀
** ██  ███▄▄███▄▄███ ██ ██ ██ ▀▀ ████
** ██▄  ▀████▀████▀  ▀███▀ ██    ██ ▀█▄
**
** File: iw_source.c
** Desc: 单文件链式补丁解析与应用实现
*/

#ifndef _WIN32
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#endif

#include "iw_source.h"

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#endif

#ifndef EBADMSG
#define EBADMSG EINVAL
#endif

#define IW__PATCH_BEGIN "<<<IW_PATCH"
#define IW__PATCH_WITH  "<<<IW_WITH>>>"
#define IW__PATCH_END   "<<<IW_END>>>"

typedef struct {
  char* data;
  size_t len;
  size_t cap;
  int err;
} iw__strbuf_t;

typedef struct {
  char** lines;
  size_t count;
  size_t cap;
  bool trailing_newline;
  bool is_crlf;
} iw__linebuf_t;

typedef struct {
  size_t start_line;
  size_t end_line;
  bool has_expected;
  char* expected;
  char* replacement;
} iw__patch_t;

typedef struct {
  iw__patch_t* items;
  size_t count;
  size_t cap;
} iw__patch_list_t;

static char*
iw__strndup(const char* s, size_t n) {
  char* p = (char*)malloc(n + 1);
  if (!p) {
    return NULL;
  }
  if (n > 0) {
    memcpy(p, s, n);
  }
  p[n] = '\0';
  return p;
}

static void
iw__sb_append_n(iw__strbuf_t* sb, const char* s, size_t n) {
  if (sb->err != 0 || n == 0) {
    return;
  }
  if (n >= SIZE_MAX - sb->len) {
    sb->err = EOVERFLOW;
    return;
  }

  size_t needed = sb->len + n + 1;
  if (needed > sb->cap) {
    size_t new_cap = (sb->cap == 0) ? 256 : sb->cap;
    while (new_cap < needed) {
      if (new_cap > SIZE_MAX / 2) {
        new_cap = needed;
        break;
      }
      new_cap *= 2;
    }
    char* tmp = (char*)realloc(sb->data, new_cap);
    if (!tmp) {
      sb->err = ENOMEM;
      return;
    }
    sb->data = tmp;
    sb->cap = new_cap;
  }

  memcpy(sb->data + sb->len, s, n);
  sb->len += n;
  sb->data[sb->len] = '\0';
}

static void
iw__sb_append_line(iw__strbuf_t* sb, const char* line, size_t len) {
  iw__sb_append_n(sb, line, len);
  iw__sb_append_n(sb, "\n", 1);
}

static void
iw__sb_free(iw__strbuf_t* sb) {
  free(sb->data);
  memset(sb, 0, sizeof(*sb));
}

static void
iw__lb_free(iw__linebuf_t* lb) {
  for (size_t i = 0; i < lb->count; ++i) {
    free(lb->lines[i]);
  }
  free(lb->lines);
  memset(lb, 0, sizeof(*lb));
}

static int
iw__lb_reserve(iw__linebuf_t* lb, size_t min_cap) {
  if (min_cap <= lb->cap) {
    return 0;
  }
  size_t new_cap = (lb->cap == 0) ? 16 : lb->cap;
  while (new_cap < min_cap) {
    if (new_cap > SIZE_MAX / 2) {
      new_cap = min_cap;
      break;
    }
    new_cap *= 2;
  }
  char** tmp = (char**)realloc(lb->lines, new_cap * sizeof(char*));
  if (!tmp) {
    return ENOMEM;
  }
  lb->lines = tmp;
  lb->cap = new_cap;
  return 0;
}

static int
iw__lb_push(iw__linebuf_t* lb, const char* s, size_t len) {
  int err = iw__lb_reserve(lb, lb->count + 1);
  if (err != 0) {
    return err;
  }
  char* copy = iw__strndup(s, len);
  if (!copy) {
    return ENOMEM;
  }
  lb->lines[lb->count++] = copy;
  return 0;
}

static int
iw__lb_from_text(iw__linebuf_t* lb, const char* text) {
  memset(lb, 0, sizeof(*lb));
  if (!text || text[0] == '\0') {
    return 0;
  }

  size_t total_len = strlen(text);
  lb->trailing_newline = (text[total_len - 1] == '\n');

  bool detected_eol = false;
  const char* p = text;
  while (*p != '\0') {
    const char* start = p;
    while (*p != '\0' && *p != '\n') {
      ++p;
    }
    size_t len = (size_t)(p - start);
    if (*p == '\n' && !detected_eol) {
      lb->is_crlf = (len > 0 && start[len - 1] == '\r');
      detected_eol = true;
    }
    if (len > 0 && start[len - 1] == '\r') {
      --len;
    }
    int err = iw__lb_push(lb, start, len);
    if (err != 0) {
      iw__lb_free(lb);
      return err;
    }
    if (*p == '\n') {
      ++p;
    }
  }
  return 0;
}

static char*
iw__lb_to_text(const iw__linebuf_t* lb) {
  if (lb->count == 0) {
    return iw__strndup("", 0);
  }

  size_t eol_len = lb->is_crlf ? 2 : 1;
  size_t total = 0;
  for (size_t i = 0; i < lb->count; ++i) {
    size_t len = strlen(lb->lines[i]);
    if (len >= SIZE_MAX - total) {
      return NULL;
    }
    total += len;
    if (i + 1 < lb->count || lb->trailing_newline) {
      if (eol_len >= SIZE_MAX - total) {
        return NULL;
      }
      total += eol_len;
    }
  }

  char* out = (char*)malloc(total + 1);
  if (!out) {
    return NULL;
  }

  char* dst = out;
  for (size_t i = 0; i < lb->count; ++i) {
    size_t len = strlen(lb->lines[i]);
    if (len > 0) {
      memcpy(dst, lb->lines[i], len);
      dst += len;
    }
    if (i + 1 < lb->count || lb->trailing_newline) {
      if (lb->is_crlf) {
        *dst++ = '\r';
      }
      *dst++ = '\n';
    }
  }
  *dst = '\0';
  return out;
}

static void
iw__patch_free(iw__patch_t* item) {
  free(item->expected);
  free(item->replacement);
  memset(item, 0, sizeof(*item));
}

static void
iw__patch_list_free(iw__patch_list_t* list) {
  for (size_t i = 0; i < list->count; ++i) {
    iw__patch_free(&list->items[i]);
  }
  free(list->items);
  memset(list, 0, sizeof(*list));
}

static int
iw__patch_list_push(iw__patch_list_t* list, const iw__patch_t* item) {
  if (list->count >= list->cap) {
    size_t new_cap = (list->cap == 0) ? 8 : list->cap * 2;
    iw__patch_t* tmp = (iw__patch_t*)realloc(list->items, new_cap * sizeof(iw__patch_t));
    if (!tmp) {
      return ENOMEM;
    }
    list->items = tmp;
    list->cap = new_cap;
  }
  list->items[list->count++] = *item;
  return 0;
}

static int
iw__parse_size(const char* s, size_t len, size_t* out_val) {
  if (len == 0) {
    return EBADMSG;
  }
  size_t v = 0;
  for (size_t i = 0; i < len; ++i) {
    if (s[i] < '0' || s[i] > '9') {
      return EBADMSG;
    }
    size_t d = (size_t)(s[i] - '0');
    if (v > (SIZE_MAX - d) / 10) {
      return ERANGE;
    }
    v = v * 10 + d;
  }
  *out_val = v;
  return 0;
}

static int
iw__parse_header(const char* line, size_t len, iw__patch_t* item) {
  size_t prefix_len = strlen(IW__PATCH_BEGIN);
  const char* p = line + prefix_len;
  const char* end = line + len;

  while (end > p && (end[-1] == ' ' || end[-1] == '\t')) {
    --end;
  }
  if ((size_t)(end - p) < 3 || strncmp(end - 3, ">>>", 3) != 0) {
    return EBADMSG;
  }
  end -= 3;

  bool has_start = false;
  bool has_end = false;

  while (p < end) {
    while (p < end && (*p == ' ' || *p == '\t')) {
      ++p;
    }
    if (p >= end) {
      break;
    }

    const char* key = p;
    while (p < end && *p != '=' && *p != ' ' && *p != '\t') {
      ++p;
    }
    size_t klen = (size_t)(p - key);
    if (p >= end || *p != '=') {
      return EBADMSG;
    }
    ++p;

    const char* val = p;
    while (p < end && *p != ' ' && *p != '\t') {
      ++p;
    }
    size_t vlen = (size_t)(p - val);
    if (vlen >= 2 &&
        ((val[0] == '"' && val[vlen - 1] == '"') ||
         (val[0] == '\'' && val[vlen - 1] == '\''))) {
      ++val;
      vlen -= 2;
    }
    if (vlen == 0) {
      return EBADMSG;
    }

    if (klen == 5 && strncmp(key, "start", 5) == 0) {
      int err = iw__parse_size(val, vlen, &item->start_line);
      if (err != 0) {
        return err;
      }
      if (item->start_line == 0) {
        return EINVAL;
      }
      has_start = true;
    } else if (klen == 3 && strncmp(key, "end", 3) == 0) {
      int err = iw__parse_size(val, vlen, &item->end_line);
      if (err != 0) {
        return err;
      }
      has_end = true;
    }
  }

  return (has_start && has_end) ? 0 : EBADMSG;
}

static int
iw__parse_patches(const char* patch, iw__patch_list_t* out_list) {
  memset(out_list, 0, sizeof(*out_list));

  bool in_block = false;
  bool seen_with = false;
  iw__patch_t cur = {0};
  iw__strbuf_t buf_a = {0};
  iw__strbuf_t buf_b = {0};
  size_t begin_len = strlen(IW__PATCH_BEGIN);
  size_t with_len = strlen(IW__PATCH_WITH);
  size_t end_len = strlen(IW__PATCH_END);
  int err = 0;

  const char* p = patch;
  while (*p != '\0') {
    const char* line = p;
    while (*p != '\0' && *p != '\n') {
      ++p;
    }
    size_t len = (size_t)(p - line);
    if (len > 0 && line[len - 1] == '\r') {
      --len;
    }
    if (*p == '\n') {
      ++p;
    }

    if (!in_block) {
      if (len > begin_len &&
          strncmp(line, IW__PATCH_BEGIN, begin_len) == 0 &&
          (line[begin_len] == ' ' || line[begin_len] == '\t')) {
        memset(&cur, 0, sizeof(cur));
        seen_with = false;
        err = iw__parse_header(line, len, &cur);
        if (err != 0) {
          break;
        }
        in_block = true;
      }
      continue;
    }

    if (len == with_len && strncmp(line, IW__PATCH_WITH, with_len) == 0) {
      if (seen_with) {
        err = EBADMSG;
        break;
      }
      seen_with = true;
      continue;
    }

    if (len == end_len && strncmp(line, IW__PATCH_END, end_len) == 0) {
      if (seen_with) {
        cur.has_expected = true;
        cur.expected = buf_a.data;
        cur.replacement = buf_b.data;
        memset(&buf_a, 0, sizeof(buf_a));
        memset(&buf_b, 0, sizeof(buf_b));
      } else {
        cur.has_expected = false;
        cur.expected = NULL;
        cur.replacement = buf_a.data;
        memset(&buf_a, 0, sizeof(buf_a));
      }

      err = iw__patch_list_push(out_list, &cur);
      if (err != 0) {
        break;
      }
      memset(&cur, 0, sizeof(cur));
      in_block = false;
      seen_with = false;
      continue;
    }

    iw__strbuf_t* target = seen_with ? &buf_b : &buf_a;
    iw__sb_append_line(target, line, len);
    if (target->err != 0) {
      err = target->err;
      break;
    }
  }

  if (err == 0 && in_block) {
    err = EBADMSG;
  }

  if (err != 0) {
    iw__patch_free(&cur);
    iw__sb_free(&buf_a);
    iw__sb_free(&buf_b);
    iw__patch_list_free(out_list);
  }
  return err;
}

static int
iw__check_file(const char* path) {
#ifdef _WIN32
  DWORD attr = GetFileAttributesA(path);
  if (attr == INVALID_FILE_ATTRIBUTES) {
    DWORD err = GetLastError();
    if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) {
      return ENOENT;
    }
    if (err == ERROR_ACCESS_DENIED) {
      return EACCES;
    }
    return EIO;
  }
  if (attr & FILE_ATTRIBUTE_DIRECTORY) {
    return EISDIR;
  }
  return 0;
#else
  struct stat st;
  if (stat(path, &st) != 0) {
    return errno ? errno : EIO;
  }
  if (S_ISDIR(st.st_mode)) {
    return EISDIR;
  }
  return 0;
#endif
}

static int
iw__read_file(const char* path, char** out_text) {
  *out_text = NULL;
  int err = iw__check_file(path);
  if (err != 0) {
    return err;
  }

  errno = 0;
  FILE* fp = fopen(path, "rb");
  if (!fp) {
    return errno ? errno : EIO;
  }

  size_t cap = 4096;
  size_t len = 0;
  char* buf = (char*)malloc(cap);
  if (!buf) {
    fclose(fp);
    return ENOMEM;
  }

  for (;;) {
    if (len + 4096 + 1 > cap) {
      if (cap > SIZE_MAX / 2) {
        free(buf);
        fclose(fp);
        return EOVERFLOW;
      }
      size_t new_cap = cap * 2;
      char* tmp = (char*)realloc(buf, new_cap);
      if (!tmp) {
        free(buf);
        fclose(fp);
        return ENOMEM;
      }
      buf = tmp;
      cap = new_cap;
    }
    size_t n = fread(buf + len, 1, 4096, fp);
    len += n;
    if (n < 4096) {
      break;
    }
  }

  err = ferror(fp) ? (errno ? errno : EIO) : 0;
  fclose(fp);
  if (err != 0) {
    free(buf);
    return err;
  }

  buf[len] = '\0';
  *out_text = buf;
  return 0;
}

static int
iw__apply_one_patch(iw__linebuf_t* lb, const iw__patch_t* item) {
  size_t idx = item->start_line - 1;
  size_t del_count = 0;

  if (item->end_line < item->start_line) {
    if (item->start_line > lb->count + 1) {
      return ERANGE;
    }
    del_count = 0;
  } else {
    if (item->end_line > lb->count) {
      return ERANGE;
    }
    del_count = item->end_line - item->start_line + 1;
  }

  if (item->has_expected) {
    iw__linebuf_t exp = {0};
    int err = iw__lb_from_text(&exp, item->expected);
    if (err != 0) {
      return err;
    }
    bool match = (exp.count == del_count);
    for (size_t i = 0; match && i < del_count; ++i) {
      if (strcmp(lb->lines[idx + i], exp.lines[i]) != 0) {
        match = false;
      }
    }
    iw__lb_free(&exp);
    if (!match) {
      return EBADMSG;
    }
  }

  iw__linebuf_t rep = {0};
  int err = iw__lb_from_text(&rep, item->replacement);
  if (err != 0) {
    return err;
  }

  size_t new_count = lb->count - del_count + rep.count;
  if (new_count > lb->count) {
    err = iw__lb_reserve(lb, new_count);
    if (err != 0) {
      iw__lb_free(&rep);
      return err;
    }
  }

  for (size_t i = 0; i < del_count; ++i) {
    free(lb->lines[idx + i]);
  }

  size_t tail_count = lb->count - (idx + del_count);
  if (tail_count > 0 && rep.count != del_count) {
    memmove(lb->lines + idx + rep.count,
            lb->lines + idx + del_count,
            tail_count * sizeof(char*));
  }

  if (rep.count > 0) {
    memcpy(lb->lines + idx, rep.lines, rep.count * sizeof(char*));
  }
  free(rep.lines);
  lb->count = new_count;
  return 0;
}

int
iw_source_patch(const char* src_path,
                const char* patch,
                char** out_src) {
  if (out_src) {
    *out_src = NULL;
  }
  if (!src_path || src_path[0] == '\0' || !patch || !out_src) {
    return EINVAL;
  }

  iw__patch_list_t list = {0};
  int err = iw__parse_patches(patch, &list);
  if (err != 0) {
    return err;
  }
  if (list.count == 0) {
    iw__patch_list_free(&list);
    return EBADMSG;
  }

  char* raw = NULL;
  err = iw__read_file(src_path, &raw);
  if (err != 0) {
    iw__patch_list_free(&list);
    return err;
  }

  iw__linebuf_t lb = {0};
  err = iw__lb_from_text(&lb, raw);
  free(raw);
  if (err != 0) {
    iw__patch_list_free(&list);
    return err;
  }

  for (size_t i = 0; i < list.count; ++i) {
    err = iw__apply_one_patch(&lb, &list.items[i]);
    if (err != 0) {
      iw__lb_free(&lb);
      iw__patch_list_free(&list);
      return err;
    }
  }

  char* result = iw__lb_to_text(&lb);
  iw__lb_free(&lb);
  iw__patch_list_free(&list);
  if (!result) {
    return ENOMEM;
  }

  *out_src = result;
  return 0;
}