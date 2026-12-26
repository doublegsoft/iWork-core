/*
**    ▄▄▄▄  ▄▄▄  ▄▄▄▄
** ▀▀ ▀███  ███  ███▀            ▄▄
** ██  ███  ███  ███ ▄███▄ ████▄ ██ ▄█▀
** ██  ███▄▄███▄▄███ ██ ██ ██ ▀▀ ████
** ██▄  ▀████▀████▀  ▀███▀ ██    ██ ▀█▄
*/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "iw_source.h"

int main(void)
{
  const char* src_path = "tmp_iw_source_test.c";
  const char* src =
    "#include <stdio.h>\n"
    "#include <stddef.h>\n"
    "size_t my_strlen(const char *str)\n"
    "{\n"
    "  const char *p = str;\n"
    "  while (*p != '\\0')\n"
    "  {\n"
    "    p++;\n"
    "  }\n"
    "  return (size_t)(p - str);\n"
    "}\n"
    "int main(void)\n"
    "{\n"
    "  const char *text = \"Hello, World!\";\n"
    "  size_t len = my_strlen(text);\n"
    "  printf(\"String: %s\\n\", text);\n"
    "  printf(\"Length: %zu\\n\", len);\n"
    "  return 0;\n"
    "}\n";

  /* 4 次链式 patch（replace * 2 + insert + delete）：
  **   1) replace: 替换第 3..5 行（3 行 -> 7 行，净增 +4 行）
  **   2) replace: 替换第 18 行（原第 14 行 + 4）
  **   3) insert : 在第 22 行（原第 18 行 + 4）前插入 1 行
  **   4) delete : 删除第 20 行（原第 16 行 + 4，即 printf("String: ...")）
  */
  const char* patch =
    "<<<IW_PATCH start=3 end=5>>>\n"
    "size_t my_strlen(const char *str)\n"
    "{\n"
    "  const char *p = str;\n"
    "<<<IW_WITH>>>\n"
    "size_t my_strlen(const char* str)\n"
    "{\n"
    "  if (str == NULL)\n"
    "  {\n"
    "    return 0;\n"
    "  }\n"
    "  const char* p = str;\n"
    "<<<IW_END>>>\n"
    "\n"
    "<<<IW_PATCH start=18 end=18>>>\n"
    "  const char *text = \"Hello, World!\";\n"
    "<<<IW_WITH>>>\n"
    "  const char* text = \"Hello, iw_source_patch!\";\n"
    "<<<IW_END>>>\n"
    "\n"
    "<<<IW_PATCH start=22 end=21>>>\n"
    "<<<IW_WITH>>>\n"
    "  printf(\"Null length: %zu\\n\", my_strlen(NULL));\n"
    "<<<IW_END>>>\n"
    "\n"
    "<<<IW_PATCH start=20 end=20>>>\n"
    "  printf(\"String: %s\\n\", text);\n"
    "<<<IW_WITH>>>\n"
    "<<<IW_END>>>\n";

  const char* expected =
    "#include <stdio.h>\n"
    "#include <stddef.h>\n"
    "size_t my_strlen(const char* str)\n"
    "{\n"
    "  if (str == NULL)\n"
    "  {\n"
    "    return 0;\n"
    "  }\n"
    "  const char* p = str;\n"
    "  while (*p != '\\0')\n"
    "  {\n"
    "    p++;\n"
    "  }\n"
    "  return (size_t)(p - str);\n"
    "}\n"
    "int main(void)\n"
    "{\n"
    "  const char* text = \"Hello, iw_source_patch!\";\n"
    "  size_t len = my_strlen(text);\n"
    "  printf(\"Length: %zu\\n\", len);\n"
    "  printf(\"Null length: %zu\\n\", my_strlen(NULL));\n"
    "  return 0;\n"
    "}\n";

  FILE* fp = fopen(src_path, "wb");
  if (!fp) {
    printf("create temp file failed: %s\n", src_path);
    return 1;
  }
  fwrite(src, 1, strlen(src), fp);
  fclose(fp);

  char* out_src = NULL;
  int ret = iw_source_patch(src_path, patch, &out_src);
  remove(src_path);

  if (ret != 0) {
    printf("iw_source_patch failed: %d\n", ret);
    return ret;
  }

  printf("=== BEFORE ===\n%s\n", src);
  printf("=== AFTER ===\n%s\n", out_src);

  if (strcmp(out_src, expected) != 0) {
    printf("TEST FAIL: output mismatch\n");
    free(out_src);
    return 1;
  }

  printf("TEST PASS\n");
  free(out_src);
  return 0;
}