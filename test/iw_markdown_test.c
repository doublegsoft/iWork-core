/*
**    ▄▄▄▄  ▄▄▄  ▄▄▄▄
** ▀▀ ▀███  ███  ███▀            ▄▄
** ██  ███  ███  ███ ▄███▄ ████▄ ██ ▄█▀
** ██  ███▄▄███▄▄███ ██ ██ ██ ▀▀ ████
** ██▄  ▀████▀████▀  ▀███▀ ██    ██ ▀█▄
*/
#include <stdio.h>
#include <stdlib.h>

#include "iw_markdown.h"
#include "iw_project.h"

int main(int argc, char** argv)
{
  if (argc < 2 || argv[1][0] == '\0') {
    printf("usage: %s <markdown_file>\n", argv[0]);
    return 1;
  }

  char* md = NULL;
  int ret = iw_project_source(argv[1], &md);
  if (ret != 0) {
    printf("iw_project_source failed: %d\n", ret);
    return ret;
  }

  iw_markdown_source_t* items = NULL;
  int count = iw_markdown_sources(md, &items);
  free(md);

  if (count < 0) {
    printf("iw_markdown_source failed: %d\n", count);
    return -count;
  }

  printf("count: %d\n\n", count);
  for (int i = 0; i < count; ++i) {
    printf("[%d] %s\n%s\n", i, items[i].path, items[i].source);
  }

  iw_markdown_sources_free(items, count);
  return 0;
}