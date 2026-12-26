/*
**    ▄▄▄▄  ▄▄▄  ▄▄▄▄
** ▀▀ ▀███  ███  ███▀            ▄▄
** ██  ███  ███  ███ ▄███▄ ████▄ ██ ▄█▀
** ██  ███▄▄███▄▄███ ██ ██ ██ ▀▀ ████
** ██▄  ▀████▀████▀  ▀███▀ ██    ██ ▀█▄
*/
#ifndef __IW_PROMPT_H__
#define __IW_PROMPT_H__

#ifdef __cplusplus
extern "C" {
#endif

/*!
** Markdown file exchange protocol prompt (Chinese).
**
** Defined as a string literal macro so it can be included across multiple
** translation units without unused-variable warnings or duplicate definitions.
*/
#define IW_PROJECT_PROTOCOL \
  "接下来我们统一使用以下「文件协议」来传递和输出项目文件：\n" \
  "\n" \
  "1. **目录树（可选）**：项目结构以 `text` 代码块给出，忽略 `.*`、`build/`、`target/`。\n" \
  "2. **文件块格式**：每个文件严格按以下结构表示：\n" \
  "   - 标题行：`### ` + 用反引号包裹的相对路径（统一使用 `/` 分隔符，不带前导 `./`）\n" \
  "   - 紧接一行围栏代码块，并标注语言标签（如 `c`、`cpp`、`cmake`、`json`、`md` 等）\n" \
  "   - 若文件内容本身包含 ```` ``` ````，外层围栏使用比内容中最长连续反引号多 1 个的反引号（例如 4 个 ````` ```` `````）\n" \
  "   - 闭合围栏前保留/补齐换行\n" \
  "\n" \
  "示例：\n" \
  "### `src/iw_project.c`\n" \
  "```c\n" \
  "#include \"iw_project.h\"\n" \
  "// 完整文件内容\n" \
  "```\n" \
  "\n" \
  "**输出要求**：\n" \
  "- 当你创建、修改或返回文件时，也必须严格使用上述格式。\n" \
  "- 除非我明确说明只看片段，否则请输出每个修改文件的完整内容，不要用 `...` 省略。\n" \
  "- 文件块之外可以简短说明改动，不要把说明文字混进代码块里。\n"

/*!
** Markdown file exchange protocol prompt (English, compact).
*/
#define IW_PROJECT_PROTOCOL_EN \
  "Use this file protocol for all code exchange:\n" \
  "\n" \
  "Each file is represented as:\n" \
  "### `relative/path/to/file.ext`\n" \
  "```<lang>\n" \
  "<complete file content>\n" \
  "```\n" \
  "\n" \
  "Rules:\n" \
  "- Header line must be `### ` followed by the relative path in backticks (use `/` separators, no leading `./`).\n" \
  "- If the file contains triple backticks (```), wrap it with a longer fence (e.g. ````).\n" \
  "- Always end the file content with a newline before the closing fence.\n" \
  "- When creating or modifying files, output using this exact format with full file contents (do not truncate with `...` unless asked).\n"

#ifdef __cplusplus
}
#endif

#endif /* __IW_PROMPT_H__ */