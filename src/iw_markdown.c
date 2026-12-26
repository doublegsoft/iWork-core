/*
**    ▄▄▄▄  ▄▄▄  ▄▄▄▄
** ▀▀ ▀███  ███  ███▀            ▄▄
** ██  ███  ███  ███ ▄███▄ ████▄ ██ ▄█▀
** ██  ███▄▄███▄▄███ ██ ██ ██ ▀▀ ████
** ██▄  ▀████▀████▀  ▀███▀ ██    ██ ▀█▄
*/
#include "iw_markdown.h"

#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

static char*
iw__strndup(const char* s, size_t len) {
  char* copy = (char*)malloc(len + 1);
  if (!copy) {
    return NULL;
  }
  if (len > 0) {
    memcpy(copy, s, len);
  }
  copy[len] = '\0';
  return copy;
}

static const char*
iw__next_line(const char* p, const char** line_end) {
  const char* nl = strchr(p, '\n');
  if (nl) {
    *line_end = nl;
    return nl + 1;
  }
  size_t len = strlen(p);
  *line_end = p + len;
  return p + len;
}

static const char*
iw__skip_indent(const char* p, const char* end) {
  int spaces = 0;
  while (p < end && *p == ' ' && spaces < 3) {
    ++p;
    ++spaces;
  }
  return p;
}

static int
iw__push_item(iw_markdown_source_t** items,
              size_t* count,
              size_t* cap,
              const char* path_str,
              size_t path_len,
              const char* src_str,
              size_t src_len) {
  if (*count >= (size_t)INT_MAX) {
    return -EOVERFLOW;
  }

  if (*count == *cap) {
    size_t new_cap = (*cap == 0) ? 8 : (*cap * 2);
    if (new_cap > (size_t)INT_MAX) {
      new_cap = (size_t)INT_MAX;
    }

    iw_markdown_source_t* tmp =
      (iw_markdown_source_t*)realloc(*items, new_cap * sizeof(iw_markdown_source_t));
    if (!tmp) {
      return -ENOMEM;
    }
    *items = tmp;
    *cap = new_cap;
  }

  char* p_copy = iw__strndup(path_str, path_len);
  if (!p_copy) {
    return -ENOMEM;
  }

  char* s_copy = iw__strndup(src_str, src_len);
  if (!s_copy) {
    free(p_copy);
    return -ENOMEM;
  }

  (*items)[*count].path = p_copy;
  (*items)[*count].source = s_copy;
  (*count)++;
  return 0;
}

/*
** 解析形如: ### `path/to/file.c`
** 支持 0~3 个前导空格、多反引号包裹以及 CommonMark 首尾填充空格规则。
*/
static bool
iw__parse_header(const char* start,
                 const char* end,
                 const char** out_path,
                 size_t* out_len) {
  if (end > start && end[-1] == '\r') {
    --end;
  }

  const char* p = iw__skip_indent(start, end);
  if ((size_t)(end - p) < 4) {
    return false;
  }
  if (p[0] != '#' || p[1] != '#' || p[2] != '#') {
    return false;
  }
  p += 3;

  if (p >= end || (*p != ' ' && *p != '\t')) {
    return false;
  }
  while (p < end && (*p == ' ' || *p == '\t')) {
    ++p;
  }

  if (p >= end || *p != '`') {
    return false;
  }

  const char* open_start = p;
  while (p < end && *p == '`') {
    ++p;
  }
  size_t tick_count = (size_t)(p - open_start);
  const char* path_start = p;

  while (p < end) {
    if (*p != '`') {
      ++p;
      continue;
    }

    const char* close_start = p;
    while (p < end && *p == '`') {
      ++p;
    }
    if ((size_t)(p - close_start) != tick_count) {
      continue;
    }

    /* 闭合反引号后只允许空白字符 */
    const char* tail = p;
    while (tail < end && (*tail == ' ' || *tail == '\t')) {
      ++tail;
    }
    if (tail != end) {
      return false;
    }

    const char* path_end = close_start;
    size_t plen = (size_t)(path_end - path_start);

    /* 若首尾各有一个空格且内部不全是空格，去掉填充空格 */
    if (plen >= 2 && path_start[0] == ' ' && path_end[-1] == ' ') {
      bool all_space = true;
      for (size_t i = 0; i < plen; ++i) {
        if (path_start[i] != ' ') {
          all_space = false;
          break;
        }
      }
      if (!all_space) {
        ++path_start;
        --path_end;
        plen -= 2;
      }
    }

    if (plen == 0) {
      return false;
    }

    *out_path = path_start;
    *out_len = plen;
    return true;
  }

  return false;
}

/*
** 解析围栏行。
** is_open=true : 解析起始围栏（>=3 个反引号，info string 中不允许包含反引号）
** is_open=false: 解析闭合围栏（>=min_len 个反引号，后面只允许空白字符）
*/
static size_t
iw__parse_fence(const char* start,
                const char* end,
                bool is_open,
                size_t min_len) {
  if (end > start && end[-1] == '\r') {
    --end;
  }

  const char* p = iw__skip_indent(start, end);
  if (p >= end || *p != '`') {
    return 0;
  }

  const char* fence_start = p;
  while (p < end && *p == '`') {
    ++p;
  }
  size_t fence_len = (size_t)(p - fence_start);
  if (fence_len < min_len) {
    return 0;
  }

  if (is_open) {
    for (const char* q = p; q < end; ++q) {
      if (*q == '`') {
        return 0;
      }
    }
  } else {
    while (p < end && (*p == ' ' || *p == '\t')) {
      ++p;
    }
    if (p != end) {
      return 0;
    }
  }

  return fence_len;
}

void
iw_markdown_sources_free(iw_markdown_source_t* items, int count) {
  if (items && count > 0) {
    for (int i = 0; i < count; ++i) {
      free(items[i].path);
      free(items[i].source);
    }
  }
  free(items);
}

int
iw_markdown_sources(const char* markdown, iw_markdown_source_t** items) {
  if (items) {
    *items = NULL;
  }
  if (!markdown || !items) {
    return -EINVAL;
  }

  iw_markdown_source_t* out_items = NULL;
  size_t count = 0;
  size_t cap = 0;

  const char* p = markdown;
  bool has_header = false;
  const char* hdr_path = NULL;
  size_t hdr_len = 0;

  while (*p != '\0') {
    const char* line_start = p;
    const char* line_end = NULL;
    const char* next = iw__next_line(p, &line_end);

    if (has_header) {
      size_t fence_len = iw__parse_fence(line_start, line_end, true, 3);
      if (fence_len >= 3) {
        has_header = false;
        const char* body_start = next;
        const char* q = next;
        bool closed = false;

        while (*q != '\0') {
          const char* inner_start = q;
          const char* inner_end = NULL;
          const char* inner_next = iw__next_line(q, &inner_end);

          if (iw__parse_fence(inner_start, inner_end, false, fence_len) >= fence_len) {
            size_t body_len = (size_t)(inner_start - body_start);
            int err = iw__push_item(&out_items,
                                    &count,
                                    &cap,
                                    hdr_path,
                                    hdr_len,
                                    body_start,
                                    body_len);
            if (err != 0) {
              iw_markdown_sources_free(out_items, (int)count);
              return err;
            }
            p = inner_next;
            closed = true;
            break;
          }

          q = inner_next;
        }

        if (!closed) {
          /* 末尾未闭合的代码块直接忽略，保留前面已成功解析的结果 */
          break;
        }
        continue;
      }

      /* 紧接行不是围栏：重新把当前行当成候选标题行检查 */
      has_header = false;
    }

    if (iw__parse_header(line_start, line_end, &hdr_path, &hdr_len)) {
      has_header = true;
    }

    p = next;
  }

  *items = out_items;
  return (int)count;
}