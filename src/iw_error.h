/* iw_error.h */
#ifndef __IW_ERROR_H__
#define __IW_ERROR_H__

#include <stdbool.h>

typedef enum {
  IW_ERR_DOMAIN_NONE  = 0,
  IW_ERR_DOMAIN_SYS   = 1,
  IW_ERR_DOMAIN_INFRA = 2,
  IW_ERR_DOMAIN_BIZ   = 3,
} iw_err_domain_t;

typedef enum {
  IW_OK = 0,

  /* System (1000 ~ 1999) */
  IW_ERR_INVALID_ARG    = 1001,
  IW_ERR_OUT_OF_MEMORY  = 1002,
  IW_ERR_OVERFLOW       = 1003,
  IW_ERR_INVALID_STATE  = 1004,

  /* Infrastructure (2000 ~ 2999) */
  IW_ERR_IO             = 2001,
  IW_ERR_FILE_NOT_FOUND = 2002,
  IW_ERR_PERMISSION     = 2003,
  IW_ERR_IS_DIR         = 2004,
  IW_ERR_NOT_DIR        = 2005,
  IW_ERR_PROC_LAUNCH    = 2006,
  IW_ERR_TIMEOUT        = 2007,
  IW_ERR_NET_UNAVAIL    = 2008,

  /* Business (3000 ~ 3999) */
  IW_ERR_PROTOCOL_BAD   = 3001,
  IW_ERR_BUILD_FAILED   = 3002,
  IW_ERR_UNSUPPORTED    = 3003,
  IW_ERR_PATH_ESCAPED   = 3004,
} iw_err_code_t;

typedef struct {
  iw_err_code_t code;    /* 统一错误码（分支判断只看这个） */
  int sys_errno;         /* 保留底层原始 errno / 系统码，无则为 0 */
  bool retryable;        /* 交给调度层判断是否重试 */
  const char* module;    /* 发生错误的模块，如 "iw_build" */
  char message[256];     /* 面向排查的上下文，如 "open src/a.c failed" */
} iw_error_t;

#endif /* __IW_ERROR_H__ */