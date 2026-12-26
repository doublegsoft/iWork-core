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
#include <errno.h>

#include "iw_project.h"

int main(int argc, char** argv)
{
  const char* root = (argc > 1 && argv[1][0] != '\0') ? argv[1] : ".";
  char* buff = NULL;
  int ret = iw_project_layout(root, &buff);
  if (ret != 0) {
    printf("iw_project_layout failed: %d\n", ret);
    return ret;
  }
  printf("%s\n", buff);
  free(buff);
  ret = iw_project_source("../../test/iw_project_test.c", &buff);
  if (ret != 0) {
    printf("iw_project_source failed: %d\n", ret);
    return ret;
  }
  printf("%s\n", buff);
  free(buff);
  return 0;
}