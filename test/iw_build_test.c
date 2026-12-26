/*
**    ▄▄▄▄  ▄▄▄  ▄▄▄▄
** ▀▀ ▀███  ███  ███▀            ▄▄
** ██  ███  ███  ███ ▄███▄ ████▄ ██ ▄█▀
** ██  ███▄▄███▄▄███ ██ ██ ██ ▀▀ ████
** ██▄  ▀████▀████▀  ▀███▀ ██    ██ ▀█▄
*/
#include <stdio.h>
#include <stdlib.h>

#include "iw_build.h"

int main(int argc, char** argv)
{
  const char* dir = (argc > 1 && argv[1][0] != '\0') ? argv[1] : ".";
  const char* log_path = (argc > 2 && argv[2][0] != '\0') ? argv[2] : "build.log";
  iw_build_result_t res;

  /* 可替换为 iw_build_make / iw_build_cargo / iw_build_maven / iw_build_gradle 等 */
  int ret = iw_build_cmake(dir, log_path, &res);
  if (ret != 0) {
    printf("iw_build_cmake failed to run: %d\n", ret);
    return ret;
  }

  printf("tool=%s exit=%d errors=%d\n",
         iw_build_tool_name(res.tool), res.exit_code, res.error_count);

  if (!res.ok) {
    char* ctx = NULL;
    ret = iw_build_extract_errors(res.tool, log_path, 15, 15, &ctx);
    if (ret == 0 && ctx) {
      printf("\n%s", ctx);
      free(ctx);
    }
    printf("BUILD FAILED\n");
    return 1;
  }

  printf("BUILD SUCCEEDED\n");
  return 0;
}