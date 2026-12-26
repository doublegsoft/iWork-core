/*
**    ▄▄▄▄  ▄▄▄  ▄▄▄▄
** ▀▀ ▀███  ███  ███▀            ▄▄
** ██  ███  ███  ███ ▄███▄ ████▄ ██ ▄█▀
** ██  ███▄▄███▄▄███ ██ ██ ██ ▀▀ ████
** ██▄  ▀████▀████▀  ▀███▀ ██    ██ ▀█▄
*/
#ifndef __IW_BUILD_H__
#define __IW_BUILD_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

#define IW_BUILD_LINE_MAX        8192
#define IW_BUILD_DEFAULT_CONTEXT 20

typedef enum {
  IW_BUILD_UNKNOWN = 0,
  IW_BUILD_CMAKE,
  IW_BUILD_MAKE,
  IW_BUILD_NINJA,
  IW_BUILD_CARGO,
  IW_BUILD_MAVEN,
  IW_BUILD_GRADLE,
  IW_BUILD_NPM,
  IW_BUILD_GO,
  IW_BUILD_DOTNET,
} iw_build_tool_t;

typedef struct {
  iw_build_tool_t tool;  /* Build tool used or matched. */
  int exit_code;         /* Process exit code (0 on success, -1 if log-only check). */
  int error_count;       /* Number of matched error lines in the log file. */
  bool explicit_success; /* True if a tool-specific success marker was found. */
  bool explicit_failure; /* True if a tool-specific failure marker was found. */
  bool ok;               /* Final diagnosis: true if build succeeded with no errors. */
} iw_build_result_t;

/*!
** Returns the lowercase display name of a build tool enum value.
**
** @param tool  Build tool identifier.
**
** @return const char* Static null-terminated tool name string.
*/
const char*
iw_build_tool_name(iw_build_tool_t tool);

/*!
** Strips ANSI terminal color escape sequences from a string in-place.
**
** @param text  Pointer to the mutable null-terminated string buffer.
*/
void
iw_build_strip_ansi(char* text);

/*!
** Checks if a single (ANSI-stripped) log line matches an error signature.
**
** @param tool      Build tool to match against, or IW_BUILD_UNKNOWN to match all.
** @param line      Null-terminated log line string.
** @param out_tool  Optional output pointer receiving the matched tool.
**
** @return bool     Returns true if an error signature was matched.
*/
bool
iw_build_check_line(iw_build_tool_t tool, const char* line, iw_build_tool_t* out_tool);

/*!
** Analyzes an existing build log file and determines whether the build succeeded.
**
** @param tool        Build tool used to produce the log, or IW_BUILD_UNKNOWN
**                    for automatic multi-tool detection.
** @param log_path    Path to the log file to inspect.
** @param out_result  Output pointer receiving diagnosis results.
**
** @return int        Returns 0 on success, or a standard errno code on failure
**                    (EINVAL, ENOENT, EISDIR, EACCES, EIO, etc.).
*/
int
iw_build_parse_file(iw_build_tool_t tool,
                    const char* log_path,
                    iw_build_result_t* out_result);

/*!
** Extracts error segments with surrounding context lines from a build log file.
**
** Overlapping or adjacent context windows around consecutive error lines are
** automatically merged into a single continuous segment. Non-adjacent segments
** are separated by a "--- ... ---" divider line. ANSI escape sequences are
** stripped, each line is prefixed with its 1-based line number, and matched
** error lines are highlighted with '>'.
**
** @param tool            Build tool identifier, or IW_BUILD_UNKNOWN to match all.
** @param log_path        Path to the build log file.
** @param context_before  Lines to keep before each error (< 0 uses default 20).
** @param context_after   Lines to keep after each error (< 0 uses default 20).
** @param out_context     Output pointer receiving a dynamically allocated string
**                        (caller must free). Set to NULL if no errors are found
**                        or on failure.
**
** @return int            Returns 0 on success, or a standard errno code on error
**                        (EINVAL, ENOENT, EISDIR, EACCES, ENOMEM, EOVERFLOW, EIO).
*/
int
iw_build_extract_errors(iw_build_tool_t tool,
                        const char* log_path,
                        int context_before,
                        int context_after,
                        char** out_context);

/*!
** Executes a custom build command in a directory, streams stdout+stderr to a
** log file, and diagnoses the result from both exit status and log content.
**
** @param tool        Build tool identifier used for log diagnosis.
** @param dir         Working directory where the command executes.
** @param cmd         Shell command line to run.
** @param log_path    Path to the output log file (created or truncated).
** @param out_result  Optional output pointer receiving diagnosis results.
**
** @return int        Returns 0 if command execution and log inspection finished
**                    (check out_result->ok for build success), or a standard
**                    errno code if parameters/IO/launch failed.
*/
int
iw_build_run(iw_build_tool_t tool,
             const char* dir,
             const char* cmd,
             const char* log_path,
             iw_build_result_t* out_result);

/*!
** Language/build-system wrappers.
** Each runs its standard build command in `dir`, writes stdout+stderr to
** `log_path`, and populates `out_result` (if non-NULL).
**
** Default commands:
**   iw_build_cmake  : cmake -B build && cmake --build build
**   iw_build_make   : make
**   iw_build_ninja  : ninja
**   iw_build_cargo  : cargo build
**   iw_build_maven  : mvn -B compile
**   iw_build_gradle : ./gradlew build --console=plain (or gradle if no wrapper)
**   iw_build_npm    : npm run build
**   iw_build_go     : go build ./...
**   iw_build_dotnet : dotnet build --nologo
**
** @return int Returns 0 if run+diagnosis completed, or errno on launch/IO error.
*/
int
iw_build_cmake(const char* dir, const char* log_path, iw_build_result_t* out_result);

int
iw_build_make(const char* dir, const char* log_path, iw_build_result_t* out_result);

int
iw_build_ninja(const char* dir, const char* log_path, iw_build_result_t* out_result);

int
iw_build_cargo(const char* dir, const char* log_path, iw_build_result_t* out_result);

int
iw_build_maven(const char* dir, const char* log_path, iw_build_result_t* out_result);

int
iw_build_gradle(const char* dir, const char* log_path, iw_build_result_t* out_result);

int
iw_build_npm(const char* dir, const char* log_path, iw_build_result_t* out_result);

int
iw_build_go(const char* dir, const char* log_path, iw_build_result_t* out_result);

int
iw_build_dotnet(const char* dir, const char* log_path, iw_build_result_t* out_result);

#ifdef __cplusplus
}
#endif

#endif /* __IW_BUILD_H__ */