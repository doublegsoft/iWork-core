已在 `iw_project.h` / `iw_project.c` 中新增 `iw_project_source`，风格与 `iw_project_layout` 保持一致（`indent=2`、指针左对齐、返回 `errno`、空文件返回合法 `""`）。

### `iw_project.h`
```c
/*
**    ▄▄▄▄  ▄▄▄  ▄▄▄▄
** ▀▀ ▀███  ███  ███▀            ▄▄
** ██  ███  ███  ███ ▄███▄ ████▄ ██ ▄█▀
** ██  ███▄▄███▄▄███ ██ ██ ██ ▀▀ ████
** ██▄  ▀████▀████▀  ▀███▀ ██    ██ ▀█▄
*/

#ifndef IW_PROJECT_H
#define IW_PROJECT_H

#ifdef __cplusplus
extern "C" {
#endif

/*
** 获取指定根目录的文件树结构字符串
** root_path: 根目录路径
** buff:      输出参数，成功后指向堆分配的 '\0' 结尾字符串（需由调用方 free）；
**            失败时置为 NULL
** 返回值:    成功返回 0，失败返回对应 errno（如 EINVAL / ENOENT / ENOTDIR / EACCES / ENOMEM 等）
*/
int iw_project_layout(const char* root_path, char** buff);

/*
** 读取指定文件的完整内容
** file_path: 文件路径
** buff:      输出参数，成功后指向堆分配的 '\0' 结尾字符串（需由调用方 free）；
**            失败时置为 NULL
** 返回值:    成功返回 0，失败返回对应 errno（如 EINVAL / ENOENT / EISDIR / EACCES / ENOMEM 等）
*/
int iw_project_source(const char* file_path, char** buff);

#ifdef __cplusplus
}
#endif

#endif /* IW_PROJECT_H */
```

### `src/iw_project.c`
```c
/*
**    ▄▄▄▄  ▄▄▄  ▄▄▄▄
** ▀▀ ▀███  ███  ███▀            ▄▄
** ██  ███  ███  ███ ▄███▄ ████▄ ██ ▄█▀
** ██  ███▄▄███▄▄███ ██ ██ ██ ▀▀ ████
** ██▄  ▀████▀████▀  ▀███▀ ██    ██ ▀█▄
**
** File: iw_project.c
** Desc: iw_project 目录树与源码读取实现
*/

#ifndef _WIN32
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#endif

#include "iw_project.h"

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

typedef struct {
  char* name;
  bool is_dir;
} iw__entry_t;

typedef struct {
  char* data;
  size_t len;
  size_t cap;
  int err;
} iw__strbuf_t;

#ifdef _WIN32
static int iw__winerr_to_errno(DWORD err) {
  switch (err) {
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND:
      return ENOENT;
    case ERROR_ACCESS_DENIED:
      return EACCES;
    case ERROR_NOT_ENOUGH_MEMORY:
    case ERROR_OUTOFMEMORY:
      return ENOMEM;
    case ERROR_INVALID_NAME:
    case ERROR_INVALID_PARAMETER:
      return EINVAL;
    case ERROR_DIRECTORY:
      return ENOTDIR;
    default:
      return EIO;
  }
}
#endif

static char* iw__strdup(const char* s) {
  size_t len = strlen(s);
  char* copy = (char*)malloc(len + 1);
  if (!copy) {
    return NULL;
  }
  memcpy(copy, s, len + 1);
  return copy;
}

static char* iw__append_str(const char* a, const char* b) {
  size_t alen = strlen(a);
  size_t blen = strlen(b);
  char* out = (char*)malloc(alen + blen + 1);
  if (!out) {
    return NULL;
  }
  memcpy(out, a, alen);
  memcpy(out + alen, b, blen);
  out[alen + blen] = '\0';
  return out;
}

static char* iw__join_path(const char* dir, const char* name) {
  size_t dlen = strlen(dir);
  size_t nlen = strlen(name);
  bool need_sep = (dlen > 0 && dir[dlen - 1] != '/' && dir[dlen - 1] != '\\');

  char* out = (char*)malloc(dlen + (need_sep ? 1 : 0) + nlen + 1);
  if (!out) {
    return NULL;
  }

  memcpy(out, dir, dlen);
  size_t pos = dlen;
  if (need_sep) {
#ifdef _WIN32
    out[pos++] = '\\';
#else
    out[pos++] = '/';
#endif
  }
  memcpy(out + pos, name, nlen);
  out[pos + nlen] = '\0';
  return out;
}

static void iw__sb_append_n(iw__strbuf_t* sb, const char* s, size_t n) {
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

static void iw__sb_append(iw__strbuf_t* sb, const char* s) {
  if (s) {
    iw__sb_append_n(sb, s, strlen(s));
  }
}

static bool iw__is_ignored_dir(const char* name) {
  static const char* const ignored_dirs[] = {
    "build",
    "target",
    NULL
  };

  if (!name || name[0] == '\0' || name[0] == '.') {
    return true;
  }
  for (int i = 0; ignored_dirs[i] != NULL; ++i) {
    if (strcmp(name, ignored_dirs[i]) == 0) {
      return true;
    }
  }
  return false;
}

static void iw__free_entries(iw__entry_t* entries, size_t count) {
  if (!entries) {
    return;
  }
  for (size_t i = 0; i < count; ++i) {
    free(entries[i].name);
  }
  free(entries);
}

static int iw__push_entry(iw__entry_t** entries,
                          size_t* count,
                          size_t* cap,
                          const char* name,
                          bool is_dir) {
  if (*count == *cap) {
    size_t new_cap = (*cap == 0) ? 16 : (*cap * 2);
    iw__entry_t* tmp = (iw__entry_t*)realloc(*entries, new_cap * sizeof(iw__entry_t));
    if (!tmp) {
      return ENOMEM;
    }
    *entries = tmp;
    *cap = new_cap;
  }

  char* name_copy = iw__strdup(name);
  if (!name_copy) {
    return ENOMEM;
  }

  (*entries)[*count].name = name_copy;
  (*entries)[*count].is_dir = is_dir;
  (*count)++;
  return 0;
}

static int iw__cmp_entry(const void* a, const void* b) {
  const iw__entry_t* ea = (const iw__entry_t*)a;
  const iw__entry_t* eb = (const iw__entry_t*)b;
  if (ea->is_dir != eb->is_dir) {
    return ea->is_dir ? -1 : 1; /* 文件夹排在文件前面 */
  }
  return strcmp(ea->name, eb->name);
}

static int iw__check_root_dir(const char* path) {
#ifdef _WIN32
  DWORD attr = GetFileAttributesA(path);
  if (attr == INVALID_FILE_ATTRIBUTES) {
    return iw__winerr_to_errno(GetLastError());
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

static int iw__check_file(const char* path) {
#ifdef _WIN32
  DWORD attr = GetFileAttributesA(path);
  if (attr == INVALID_FILE_ATTRIBUTES) {
    return iw__winerr_to_errno(GetLastError());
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

static int iw__collect_entries(const char* dir_path,
                               iw__entry_t** out_entries,
                               size_t* out_count) {
  *out_entries = NULL;
  *out_count = 0;

  iw__entry_t* entries = NULL;
  size_t count = 0;
  size_t cap = 0;

#ifdef _WIN32
  char* pattern = iw__join_path(dir_path, "*");
  if (!pattern) {
    return ENOMEM;
  }

  WIN32_FIND_DATAA fd;
  HANDLE hFind = FindFirstFileA(pattern, &fd);
  free(pattern);
  if (hFind == INVALID_HANDLE_VALUE) {
    return iw__winerr_to_errno(GetLastError());
  }

  do {
    const char* name = fd.cFileName;
    /* 忽略 . / .. 以及所有以 . 开头的文件和文件夹 */
    if (name[0] == '.') {
      continue;
    }

    bool is_reparse = (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
    bool is_dir = ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) && !is_reparse;

    if (is_dir && iw__is_ignored_dir(name)) {
      continue;
    }

    int err = iw__push_entry(&entries, &count, &cap, name, is_dir);
    if (err != 0) {
      iw__free_entries(entries, count);
      FindClose(hFind);
      return err;
    }
  } while (FindNextFileA(hFind, &fd));

  FindClose(hFind);
#else
  DIR* dir = opendir(dir_path);
  if (!dir) {
    return errno ? errno : EIO;
  }

  struct dirent* de;
  while ((de = readdir(dir)) != NULL) {
    const char* name = de->d_name;
    /* 忽略 . / .. 以及所有以 . 开头的文件和文件夹 */
    if (name[0] == '.') {
      continue;
    }

    char* full_path = iw__join_path(dir_path, name);
    if (!full_path) {
      iw__free_entries(entries, count);
      closedir(dir);
      return ENOMEM;
    }

    /* 使用 lstat 避免符号链接目录造成死循环 */
    struct stat st;
    bool is_dir = (lstat(full_path, &st) == 0 && S_ISDIR(st.st_mode));
    free(full_path);

    if (is_dir && iw__is_ignored_dir(name)) {
      continue;
    }

    int err = iw__push_entry(&entries, &count, &cap, name, is_dir);
    if (err != 0) {
      iw__free_entries(entries, count);
      closedir(dir);
      return err;
    }
  }

  closedir(dir);
#endif

  if (count > 1) {
    qsort(entries, count, sizeof(iw__entry_t), iw__cmp_entry);
  }

  *out_entries = entries;
  *out_count = count;
  return 0;
}

static void iw__append_tree_recursive(iw__strbuf_t* sb,
                                      const char* dir_path,
                                      const char* prefix,
                                      bool is_root) {
  if (sb->err != 0) {
    return;
  }

  iw__entry_t* entries = NULL;
  size_t count = 0;

  int err = iw__collect_entries(dir_path, &entries, &count);
  if (err != 0) {
    if (is_root || err == ENOMEM || err == EOVERFLOW) {
      sb->err = err;
    }
    return;
  }

  for (size_t i = 0; i < count && sb->err == 0; ++i) {
    bool is_last = (i + 1 == count);
    iw__sb_append(sb, prefix);
    iw__sb_append(sb, is_last ? "└── " : "├── ");
    iw__sb_append(sb, entries[i].name);
    if (entries[i].is_dir) {
      iw__sb_append_n(sb, "/", 1);
    }
    iw__sb_append_n(sb, "\n", 1);

    if (entries[i].is_dir) {
      char* child_path = iw__join_path(dir_path, entries[i].name);
      char* child_prefix = iw__append_str(prefix, is_last ? "    " : "│   ");
      if (!child_path || !child_prefix) {
        free(child_path);
        free(child_prefix);
        sb->err = ENOMEM;
        break;
      }
      iw__append_tree_recursive(sb, child_path, child_prefix, false);
      free(child_path);
      free(child_prefix);
    }
  }

  iw__free_entries(entries, count);
}

int iw_project_layout(const char* root_path, char** buff) {
  if (!root_path || root_path[0] == '\0' || !buff) {
    if (buff) {
      *buff = NULL;
    }
    return EINVAL;
  }

  *buff = NULL;

  int err = iw__check_root_dir(root_path);
  if (err != 0) {
    return err;
  }

  iw__strbuf_t sb = {0};
  iw__sb_append(&sb, root_path);
  iw__sb_append_n(&sb, "\n", 1);
  iw__append_tree_recursive(&sb, root_path, "", true);

  if (sb.err != 0) {
    free(sb.data);
    return sb.err;
  }

  *buff = sb.data;
  return 0;
}

int iw_project_source(const char* file_path, char** buff) {
  if (!file_path || file_path[0] == '\0' || !buff) {
    if (buff) {
      *buff = NULL;
    }
    return EINVAL;
  }

  *buff = NULL;

  int err = iw__check_file(file_path);
  if (err != 0) {
    return err;
  }

  errno = 0;
  FILE* fp = fopen(file_path, "rb");
  if (!fp) {
    return errno ? errno : EIO;
  }

  iw__strbuf_t sb = {0};
  char chunk[4096];

  for (;;) {
    size_t n = fread(chunk, 1, sizeof(chunk), fp);
    if (n > 0) {
      iw__sb_append_n(&sb, chunk, n);
      if (sb.err != 0) {
        break;
      }
    }
    if (n < sizeof(chunk)) {
      if (ferror(fp)) {
        sb.err = errno ? errno : EIO;
      }
      break;
    }
  }

  fclose(fp);

  if (sb.err != 0) {
    free(sb.data);
    return sb.err;
  }

  /* 空文件也返回一个合法的 '\0' 结尾字符串 */
  if (!sb.data) {
    sb.data = iw__strdup("");
    if (!sb.data) {
      return ENOMEM;
    }
  }

  *buff = sb.data;
  return 0;
}
```

### 调用示例
```c
char* src = NULL;
int ret = iw_project_source("include/iw_project.h", &src);
if (ret != 0) {
  printf("iw_project_source failed: %d\n", ret);
  return ret;
}
printf("%s", src);
free(src);
```