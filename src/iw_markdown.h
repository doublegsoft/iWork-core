/*
**    ▄▄▄▄  ▄▄▄  ▄▄▄▄
** ▀▀ ▀███  ███  ███▀            ▄▄
** ██  ███  ███  ███ ▄███▄ ████▄ ██ ▄█▀
** ██  ███▄▄███▄▄███ ██ ██ ██ ▀▀ ████
** ██▄  ▀████▀████▀  ▀███▀ ██    ██ ▀█▄
*/
#ifndef __IW_MARKDOWN_H__
#define __IW_MARKDOWN_H__

#include <stdio.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  char* path;
  char* source;
} iw_markdown_source_t;

/*!
** Extracts all file entries conforming to the Markdown file protocol
** from an in-memory string.
**
** Expected protocol format for each entry:
**
**   ### `relative/path/to/file.ext`
**   ```<lang>
**   <file content>
**   ```
**
** The parser scans line by line for level-3 ATX headings containing an
** inline-code file path (up to 3 leading spaces, matching backtick runs),
** immediately followed by a CommonMark fenced code block (3 or more
** backticks). Inner content is captured verbatim until a closing fence
** with at least as many backticks is reached. Unclosed trailing blocks
** are ignored without discarding earlier valid entries.
**
** @param markdown Pointer to the null-terminated Markdown source string.
** @param items    Output pointer receiving a dynamically allocated array of
**                 iw_markdown_source_t on success (count > 0), or NULL when
**                 count == 0 or on error.
**
** @return int     Number of parsed (path, source) pairs (>= 0) on success,
**                 or a negative errno code on error (-EINVAL, -ENOMEM,
**                 -EOVERFLOW). Free results with iw_markdown_source_free().
*/
int
iw_markdown_sources(const char* markdown, iw_markdown_source_t** items);

/*!
** Frees an array returned by iw_markdown_source().
**
** @param items Array returned via *items (may be NULL).
** @param count Element count returned by iw_markdown_source().
*/
void
iw_markdown_sources_free(iw_markdown_source_t* items, int count);

#ifdef __cplusplus
}
#endif

#endif /* __IW_MARKDOWN_H__ */