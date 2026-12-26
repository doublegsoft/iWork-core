/*
**    ▄▄▄▄  ▄▄▄  ▄▄▄▄
** ▀▀ ▀███  ███  ███▀            ▄▄
** ██  ███  ███  ███ ▄███▄ ████▄ ██ ▄█▀
** ██  ███▄▄███▄▄███ ██ ██ ██ ▀▀ ████
** ██▄  ▀████▀████▀  ▀███▀ ██    ██ ▀█▄
**
** File: iw_build.c
** Desc: 多构建系统执行、日志落盘、编译结果诊断与错误上下文提取实现
*/

#ifndef _WIN32
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#endif

#include "iw_build.h"

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#define iw__popen _popen
#define iw__pclose _pclose
#else
#include <sys/stat.h>
#include <sys/wait.h>
#define iw__popen popen
#define iw__pclose pclose
#endif

typedef struct {
  char* data;
  size_t len;
  size_t cap;
  int err;
} iw__build_strbuf_t;

typedef struct {
  size_t line_no;
  char* text;
} iw__ring_item_t;

typedef struct {
  iw__ring_item_t* items;
  size_t cap;
  size_t head;
  size_t count;
} iw__ring_t;

static const char*
iw__ltrim(const char* s) {
  while (*s == ' ' || *s == '\t') {
    ++s;
  }
  return s;
}

static void
iw__rtrim_newline(char* s) {
  size_t len = strlen(s);
  while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r')) {
    s[--len] = '\0';
  }
}

static int
iw__check_dir(const char* path) {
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
  if (!(attr & FILE_ATTRIBUTE_DIRECTORY)) {
    return ENOTDIR;
  }
  return 0;
#else
  struct stat st;
  if (stat(path, &st) != 0) {
    return errno ? errno : EIO;
  }
  if (!S_ISDIR(st.st_mode)) {
    return ENOTDIR;
  }
  return 0;
#endif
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

static bool
iw__file_exists_in_dir(const char* dir, const char* name) {
  size_t dlen = strlen(dir);
  size_t nlen = strlen(name);
  char* path = (char*)malloc(dlen + nlen + 2);
  if (!path) {
    return false;
  }
  memcpy(path, dir, dlen);
  size_t pos = dlen;
  if (pos > 0 && dir[pos - 1] != '/' && dir[pos - 1] != '\\') {
#ifdef _WIN32
    path[pos++] = '\\';
#else
    path[pos++] = '/';
#endif
  }
  memcpy(path + pos, name, nlen + 1);
  bool exists = (iw__check_file(path) == 0);
  free(path);
  return exists;
}

static char*
iw__build_shell_cmd(const char* dir, const char* cmd) {
#ifdef _WIN32
  size_t cap = strlen(dir) + strlen(cmd) + 32;
  char* full = (char*)malloc(cap);
  if (!full) {
    return NULL;
  }
  snprintf(full, cap, "cd /d \"%s\" && (%s) 2>&1", dir, cmd);
  return full;
#else
  /* POSIX 单引号转义: ' -> '\'' */
  size_t escaped_len = 0;
  for (const char* p = dir; *p != '\0'; ++p) {
    escaped_len += (*p == '\'') ? 4 : 1;
  }

  size_t cap = escaped_len + strlen(cmd) + 32;
  char* full = (char*)malloc(cap);
  if (!full) {
    return NULL;
  }

  char* w = full;
  memcpy(w, "(cd '", 5);
  w += 5;
  for (const char* p = dir; *p != '\0'; ++p) {
    if (*p == '\'') {
      memcpy(w, "'\\''", 4);
      w += 4;
    } else {
      *w++ = *p;
    }
  }
  memcpy(w, "' && (", 6);
  w += 6;
  size_t clen = strlen(cmd);
  memcpy(w, cmd, clen);
  w += clen;
  memcpy(w, ")) 2>&1", 8);
  return full;
#endif
}

static void
iw__bsb_append_n(iw__build_strbuf_t* sb, const char* s, size_t n) {
  if (sb->err != 0 || n == 0) {
    return;
  }

  if (n >= SIZE_MAX - sb->len) {
    sb->err = EOVERFLOW;
    return;
  }

  size_t needed = sb->len + n + 1;
  if (needed > sb->cap) {
    size_t new_cap = (sb->cap == 0) ? 1024 : sb->cap;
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
iw__bsb_append(iw__build_strbuf_t* sb, const char* s) {
  if (s) {
    iw__bsb_append_n(sb, s, strlen(s));
  }
}

static void
iw__bsb_emit_line(iw__build_strbuf_t* sb,
                  size_t line_no,
                  const char* text,
                  bool is_error) {
  char hdr[32];
  int n = snprintf(hdr, sizeof(hdr), "%s %6lu | ", is_error ? ">" : " ", (unsigned long)line_no);
  if (n > 0) {
    iw__bsb_append_n(sb, hdr, (size_t)n);
  }
  iw__bsb_append(sb, text);
  iw__bsb_append_n(sb, "\n", 1);
}

static int
iw__ring_init(iw__ring_t* ring, size_t cap) {
  memset(ring, 0, sizeof(*ring));
  if (cap == 0) {
    return 0;
  }
  ring->items = (iw__ring_item_t*)calloc(cap, sizeof(iw__ring_item_t));
  if (!ring->items) {
    return ENOMEM;
  }
  ring->cap = cap;
  return 0;
}

static void
iw__ring_free(iw__ring_t* ring) {
  if (ring->items) {
    for (size_t i = 0; i < ring->cap; ++i) {
      free(ring->items[i].text);
    }
    free(ring->items);
  }
  memset(ring, 0, sizeof(*ring));
}

static int
iw__ring_push(iw__ring_t* ring, size_t line_no, const char* text) {
  if (ring->cap == 0) {
    return 0;
  }

  size_t idx;
  if (ring->count < ring->cap) {
    idx = (ring->head + ring->count) % ring->cap;
    ring->count++;
  } else {
    idx = ring->head;
    free(ring->items[idx].text);
    ring->items[idx].text = NULL;
    ring->head = (ring->head + 1) % ring->cap;
  }

  size_t len = strlen(text);
  char* copy = (char*)malloc(len + 1);
  if (!copy) {
    return ENOMEM;
  }
  memcpy(copy, text, len + 1);

  ring->items[idx].line_no = line_no;
  ring->items[idx].text = copy;
  return 0;
}

static bool
iw__match_cc_linker_error(const char* line) {
  static const char* const patterns[] = {
    ": error:",
    ": fatal error:",
    ": error C",
    "error LNK",
    "undefined reference to",
    "multiple definition of",
    "collect2: error:",
    "ld: symbol(s) not found",
    "ld: library not found",
    "clang: error:",
    "gcc: error:",
    "g++: error:",
    "c++: error:",
    NULL
  };

  for (int i = 0; patterns[i] != NULL; ++i) {
    if (strstr(line, patterns[i]) != NULL) {
      return true;
    }
  }
  return false;
}

static bool
iw__match_error_for_tool(iw_build_tool_t tool, const char* line) {
  const char* trimmed = iw__ltrim(line);

  switch (tool) {
    case IW_BUILD_CMAKE:
      return strstr(line, "CMake Error") != NULL ||
             strstr(line, "-- Configuring incomplete, errors occurred!") != NULL ||
             strstr(line, "-- Build files cannot be regenerated") != NULL ||
             iw__match_cc_linker_error(line);

    case IW_BUILD_MAKE:
      return strstr(line, "make: ***") != NULL ||
             (strstr(line, "make[") != NULL && strstr(line, "***") != NULL) ||
             iw__match_cc_linker_error(line);

    case IW_BUILD_NINJA:
      return strncmp(trimmed, "FAILED:", 7) == 0 ||
             strstr(line, "ninja: error:") != NULL ||
             strstr(line, "ninja: build stopped:") != NULL ||
             iw__match_cc_linker_error(line);

    case IW_BUILD_CARGO:
      return strncmp(trimmed, "error[", 6) == 0 ||
             strncmp(trimmed, "error:", 6) == 0 ||
             strstr(line, "could not compile") != NULL ||
             strstr(line, "aborting due to") != NULL;

    case IW_BUILD_MAVEN:
      return strstr(line, "[ERROR]") != NULL ||
             strstr(line, "BUILD FAILURE") != NULL ||
             strstr(line, "COMPILATION ERROR") != NULL;

    case IW_BUILD_GRADLE:
      return strstr(line, "BUILD FAILED") != NULL ||
             strstr(line, "FAILURE: Build failed") != NULL ||
             strstr(line, "> Compilation failed") != NULL ||
             strncmp(trimmed, "e: file://", 10) == 0;

    case IW_BUILD_NPM:
      return strstr(line, "npm ERR!") != NULL ||
             strstr(line, "npm error") != NULL ||
             strstr(line, "ERROR in ") != NULL ||
             strstr(line, "error TS") != NULL ||
             strstr(line, "SyntaxError:") != NULL ||
             strstr(line, "TypeError:") != NULL ||
             strstr(line, "Module not found") != NULL;

    case IW_BUILD_GO:
      return strstr(line, "cannot find package") != NULL ||
             strstr(line, "imported and not used") != NULL ||
             strstr(line, "declared and not used") != NULL ||
             strstr(line, "syntax error:") != NULL ||
             strstr(line, "undefined: ") != NULL ||
             strstr(line, "does not implement") != NULL ||
             strstr(line, "redeclared in this block") != NULL ||
             strstr(line, "missing return") != NULL;

    case IW_BUILD_DOTNET:
      return strstr(line, ": error ") != NULL ||
             strstr(line, "error CS") != NULL ||
             strstr(line, "error MSB") != NULL ||
             strstr(line, "error NU") != NULL ||
             strstr(line, "Build FAILED.") != NULL;

    case IW_BUILD_UNKNOWN:
    default:
      return false;
  }
}

static bool
iw__match_explicit_success(iw_build_tool_t tool, const char* line) {
  const char* trimmed = iw__ltrim(line);
  switch (tool) {
    case IW_BUILD_CMAKE:
      return strstr(line, "-- Build files have been written to:") != NULL ||
             strstr(line, "Built target ") != NULL;
    case IW_BUILD_CARGO:
      return strncmp(trimmed, "Finished ", 9) == 0;
    case IW_BUILD_MAVEN:
      return strstr(line, "BUILD SUCCESS") != NULL;
    case IW_BUILD_GRADLE:
      return strstr(line, "BUILD SUCCESSFUL") != NULL;
    case IW_BUILD_DOTNET:
      return strstr(line, "Build succeeded.") != NULL;
    case IW_BUILD_UNKNOWN:
      return strstr(line, "BUILD SUCCESSFUL") != NULL ||
             strstr(line, "BUILD SUCCESS") != NULL ||
             strstr(line, "Build succeeded.") != NULL ||
             strncmp(trimmed, "Finished ", 9) == 0;
    default:
      return false;
  }
}

static bool
iw__match_explicit_failure(iw_build_tool_t tool, const char* line) {
  switch (tool) {
    case IW_BUILD_CMAKE:
      return strstr(line, "-- Configuring incomplete, errors occurred!") != NULL;
    case IW_BUILD_MAKE:
      return strstr(line, "make: ***") != NULL ||
             (strstr(line, "make[") != NULL && strstr(line, "***") != NULL);
    case IW_BUILD_NINJA:
      return strstr(line, "ninja: build stopped:") != NULL;
    case IW_BUILD_CARGO:
      return strstr(line, "could not compile") != NULL ||
             strstr(line, "aborting due to") != NULL;
    case IW_BUILD_MAVEN:
      return strstr(line, "BUILD FAILURE") != NULL;
    case IW_BUILD_GRADLE:
      return strstr(line, "BUILD FAILED") != NULL;
    case IW_BUILD_DOTNET:
      return strstr(line, "Build FAILED.") != NULL;
    case IW_BUILD_UNKNOWN:
      return strstr(line, "BUILD FAILURE") != NULL ||
             strstr(line, "BUILD FAILED") != NULL ||
             strstr(line, "Build FAILED.") != NULL ||
             strstr(line, "ninja: build stopped:") != NULL ||
             strstr(line, "could not compile") != NULL ||
             strstr(line, "make: ***") != NULL;
    default:
      return false;
  }
}

const char*
iw_build_tool_name(iw_build_tool_t tool) {
  switch (tool) {
    case IW_BUILD_CMAKE:
      return "cmake";
    case IW_BUILD_MAKE:
      return "make";
    case IW_BUILD_NINJA:
      return "ninja";
    case IW_BUILD_CARGO:
      return "cargo";
    case IW_BUILD_MAVEN:
      return "maven";
    case IW_BUILD_GRADLE:
      return "gradle";
    case IW_BUILD_NPM:
      return "npm";
    case IW_BUILD_GO:
      return "go";
    case IW_BUILD_DOTNET:
      return "dotnet";
    case IW_BUILD_UNKNOWN:
    default:
      return "unknown";
  }
}

void
iw_build_strip_ansi(char* text) {
  if (!text) {
    return;
  }

  char* src = text;
  char* dst = text;
  while (*src != '\0') {
    if (*src == '\x1b') {
      ++src;
      if (*src == '[') {
        ++src;
        while (*src != '\0' && !(*src >= '@' && *src <= '~')) {
          ++src;
        }
        if (*src != '\0') {
          ++src;
        }
      } else if (*src == ']') {
        ++src;
        while (*src != '\0' && *src != '\x07') {
          if (*src == '\x1b' && src[1] == '\\') {
            src += 2;
            break;
          }
          ++src;
        }
        if (*src == '\x07') {
          ++src;
        }
      } else if (*src != '\0') {
        ++src;
      }
      continue;
    }
    *dst++ = *src++;
  }
  *dst = '\0';
}

bool
iw_build_check_line(iw_build_tool_t tool, const char* line, iw_build_tool_t* out_tool) {
  if (out_tool) {
    *out_tool = IW_BUILD_UNKNOWN;
  }
  if (!line || line[0] == '\0') {
    return false;
  }

  if (tool != IW_BUILD_UNKNOWN) {
    if (iw__match_error_for_tool(tool, line)) {
      if (out_tool) {
        *out_tool = tool;
      }
      return true;
    }
    return false;
  }

  static const iw_build_tool_t all_tools[] = {
    IW_BUILD_MAVEN,
    IW_BUILD_GRADLE,
    IW_BUILD_CMAKE,
    IW_BUILD_NINJA,
    IW_BUILD_MAKE,
    IW_BUILD_CARGO,
    IW_BUILD_NPM,
    IW_BUILD_GO,
    IW_BUILD_DOTNET,
  };

  size_t n = sizeof(all_tools) / sizeof(all_tools[0]);
  for (size_t i = 0; i < n; ++i) {
    if (iw__match_error_for_tool(all_tools[i], line)) {
      if (out_tool) {
        *out_tool = all_tools[i];
      }
      return true;
    }
  }
  return false;
}

int
iw_build_parse_file(iw_build_tool_t tool,
                    const char* log_path,
                    iw_build_result_t* out_result) {
  if (!log_path || log_path[0] == '\0' || !out_result) {
    return EINVAL;
  }

  memset(out_result, 0, sizeof(*out_result));
  out_result->tool = tool;
  out_result->exit_code = -1;

  int err = iw__check_file(log_path);
  if (err != 0) {
    return err;
  }

  errno = 0;
  FILE* fp = fopen(log_path, "rb");
  if (!fp) {
    return errno ? errno : EIO;
  }

  char line[IW_BUILD_LINE_MAX];
  while (fgets(line, (int)sizeof(line), fp) != NULL) {
    iw_build_strip_ansi(line);
    iw__rtrim_newline(line);

    iw_build_tool_t matched = IW_BUILD_UNKNOWN;
    if (iw_build_check_line(tool, line, &matched)) {
      out_result->error_count++;
      if (out_result->tool == IW_BUILD_UNKNOWN && matched != IW_BUILD_UNKNOWN) {
        out_result->tool = matched;
      }
    }

    if (iw__match_explicit_failure(tool, line)) {
      out_result->explicit_failure = true;
    }
    if (iw__match_explicit_success(tool, line)) {
      out_result->explicit_success = true;
    }
  }

  int read_err = ferror(fp) ? (errno ? errno : EIO) : 0;
  fclose(fp);
  if (read_err != 0) {
    return read_err;
  }

  out_result->ok = (out_result->error_count == 0 && !out_result->explicit_failure);
  return 0;
}

int
iw_build_extract_errors(iw_build_tool_t tool,
                        const char* log_path,
                        int context_before,
                        int context_after,
                        char** out_context) {
  if (out_context) {
    *out_context = NULL;
  }
  if (!log_path || log_path[0] == '\0' || !out_context) {
    return EINVAL;
  }

  size_t before = (context_before < 0) ? (size_t)IW_BUILD_DEFAULT_CONTEXT : (size_t)context_before;
  size_t after = (context_after < 0) ? (size_t)IW_BUILD_DEFAULT_CONTEXT : (size_t)context_after;

  int err = iw__check_file(log_path);
  if (err != 0) {
    return err;
  }

  errno = 0;
  FILE* fp = fopen(log_path, "rb");
  if (!fp) {
    return errno ? errno : EIO;
  }

  iw__ring_t ring;
  err = iw__ring_init(&ring, before);
  if (err != 0) {
    fclose(fp);
    return err;
  }

  iw__build_strbuf_t sb = {0};
  char line[IW_BUILD_LINE_MAX];
  size_t cur_line = 0;
  size_t last_emitted = 0;
  size_t after_remaining = 0;
  bool has_segment = false;

  while (fgets(line, (int)sizeof(line), fp) != NULL && sb.err == 0) {
    ++cur_line;
    iw_build_strip_ansi(line);
    iw__rtrim_newline(line);

    bool is_err = iw_build_check_line(tool, line, NULL);
    if (is_err) {
      bool emitted_before = false;
      if (ring.count > 0) {
        size_t first_no = ring.items[ring.head].line_no;
        if (has_segment && first_no > last_emitted + 1) {
          iw__bsb_append(&sb, "\n--- ... ---\n\n");
        }
        for (size_t i = 0; i < ring.count && sb.err == 0; ++i) {
          size_t idx = (ring.head + i) % ring.cap;
          iw__bsb_emit_line(&sb, ring.items[idx].line_no, ring.items[idx].text, false);
          last_emitted = ring.items[idx].line_no;
          has_segment = true;
          free(ring.items[idx].text);
          ring.items[idx].text = NULL;
        }
        ring.head = 0;
        ring.count = 0;
        emitted_before = true;
      }

      if (has_segment && !emitted_before && cur_line > last_emitted + 1) {
        iw__bsb_append(&sb, "\n--- ... ---\n\n");
      }

      iw__bsb_emit_line(&sb, cur_line, line, true);
      last_emitted = cur_line;
      has_segment = true;
      after_remaining = after;
    } else if (after_remaining > 0) {
      iw__bsb_emit_line(&sb, cur_line, line, false);
      last_emitted = cur_line;
      has_segment = true;
      --after_remaining;
    } else if (before > 0) {
      int push_err = iw__ring_push(&ring, cur_line, line);
      if (push_err != 0) {
        sb.err = push_err;
        break;
      }
    }
  }

  if (sb.err == 0 && ferror(fp)) {
    sb.err = errno ? errno : EIO;
  }

  fclose(fp);
  iw__ring_free(&ring);

  if (sb.err != 0) {
    free(sb.data);
    return sb.err;
  }

  *out_context = sb.data; /* 无错误时为 NULL */
  return 0;
}

int
iw_build_run(iw_build_tool_t tool,
             const char* dir,
             const char* cmd,
             const char* log_path,
             iw_build_result_t* out_result) {
  if (out_result) {
    memset(out_result, 0, sizeof(*out_result));
    out_result->tool = tool;
    out_result->exit_code = -1;
  }

  if (!dir || dir[0] == '\0' || !cmd || cmd[0] == '\0' || !log_path || log_path[0] == '\0') {
    return EINVAL;
  }

  int err = iw__check_dir(dir);
  if (err != 0) {
    return err;
  }

  errno = 0;
  FILE* log_fp = fopen(log_path, "wb");
  if (!log_fp) {
    return errno ? errno : EIO;
  }

  char* full_cmd = iw__build_shell_cmd(dir, cmd);
  if (!full_cmd) {
    fclose(log_fp);
    return ENOMEM;
  }

  errno = 0;
  FILE* pipe_fp = iw__popen(full_cmd, "r");
  free(full_cmd);
  if (!pipe_fp) {
    int popen_err = errno ? errno : EIO;
    fclose(log_fp);
    return popen_err;
  }

  char chunk[4096];
  int write_err = 0;
  for (;;) {
    size_t n = fread(chunk, 1, sizeof(chunk), pipe_fp);
    if (n > 0) {
      if (fwrite(chunk, 1, n, log_fp) != n) {
        write_err = errno ? errno : EIO;
        break;
      }
    }
    if (n < sizeof(chunk)) {
      break;
    }
  }

  int status = iw__pclose(pipe_fp);
  if (fclose(log_fp) != 0 && write_err == 0) {
    write_err = errno ? errno : EIO;
  }
  if (write_err != 0) {
    return write_err;
  }

  int exit_code = -1;
#ifdef _WIN32
  exit_code = status;
#else
  if (status != -1 && WIFEXITED(status)) {
    exit_code = WEXITSTATUS(status);
  }
#endif

  iw_build_result_t local_res;
  err = iw_build_parse_file(tool, log_path, &local_res);
  if (err != 0) {
    return err;
  }

  local_res.exit_code = exit_code;
  local_res.ok = (exit_code == 0 && local_res.error_count == 0 && !local_res.explicit_failure);

  if (out_result) {
    *out_result = local_res;
  }
  return 0;
}

int
iw_build_cmake(const char* dir, const char* log_path, iw_build_result_t* out_result) {
  return iw_build_run(IW_BUILD_CMAKE,
                      dir,
                      "cmake -B build && cmake --build build",
                      log_path,
                      out_result);
}

int
iw_build_make(const char* dir, const char* log_path, iw_build_result_t* out_result) {
  return iw_build_run(IW_BUILD_MAKE, dir, "make", log_path, out_result);
}

int
iw_build_ninja(const char* dir, const char* log_path, iw_build_result_t* out_result) {
  return iw_build_run(IW_BUILD_NINJA, dir, "ninja", log_path, out_result);
}

int
iw_build_cargo(const char* dir, const char* log_path, iw_build_result_t* out_result) {
  return iw_build_run(IW_BUILD_CARGO, dir, "cargo build", log_path, out_result);
}

int
iw_build_maven(const char* dir, const char* log_path, iw_build_result_t* out_result) {
  return iw_build_run(IW_BUILD_MAVEN, dir, "mvn -B compile", log_path, out_result);
}

int
iw_build_gradle(const char* dir, const char* log_path, iw_build_result_t* out_result) {
  if (!dir || dir[0] == '\0') {
    return EINVAL;
  }
#ifdef _WIN32
  const char* cmd = iw__file_exists_in_dir(dir, "gradlew.bat")
                      ? "gradlew.bat build --console=plain"
                      : "gradle build --console=plain";
#else
  const char* cmd = iw__file_exists_in_dir(dir, "gradlew")
                      ? "./gradlew build --console=plain"
                      : "gradle build --console=plain";
#endif
  return iw_build_run(IW_BUILD_GRADLE, dir, cmd, log_path, out_result);
}

int
iw_build_npm(const char* dir, const char* log_path, iw_build_result_t* out_result) {
  return iw_build_run(IW_BUILD_NPM, dir, "npm run build", log_path, out_result);
}

int
iw_build_go(const char* dir, const char* log_path, iw_build_result_t* out_result) {
  return iw_build_run(IW_BUILD_GO, dir, "go build ./...", log_path, out_result);
}

int
iw_build_dotnet(const char* dir, const char* log_path, iw_build_result_t* out_result) {
  return iw_build_run(IW_BUILD_DOTNET, dir, "dotnet build --nologo", log_path, out_result);
}