/*
**    ▄▄▄▄  ▄▄▄  ▄▄▄▄
** ▀▀ ▀███  ███  ███▀            ▄▄
** ██  ███  ███  ███ ▄███▄ ████▄ ██ ▄█▀
** ██  ███▄▄███▄▄███ ██ ██ ██ ▀▀ ████
** ██▄  ▀████▀████▀  ▀███▀ ██    ██ ▀█▄
*/

#ifndef IW_SOURCE_H
#define IW_SOURCE_H

#ifdef __cplusplus
extern "C" {
#endif

/*
** 读取 src_path 文件内容，按顺序链式应用 patch 中的 IW_PATCH 块，
** 将替换后的完整内容写入 *out_src（堆分配，由调用方 free）。
**
** 协议格式:
**   <<<IW_PATCH start=3 end=4>>>
**   (可选) 原文锚点
**   <<<IW_WITH>>>
**   替换后的新代码
**   <<<IW_END>>>
**
** 规则:
**   - 行号为 1-based 闭区间 [start, end]，忽略块外所有文本（可选 file=... 会被忽略）；
**   - 多个块按出现顺序链式执行（后一块基于前一块执行后的最新行号）；
**   - 替换: start <= end，新代码非空；
**   - 删除: start <= end，新代码为空；
**   - 插入: end < start（如 start=8 end=7），在 start 行前插入，允许 start == 总行数 + 1；
**   - 省略 <<<IW_WITH>>> 时，整个块内容直接作为新代码。
**
** 返回:
**   0 成功（*out_src 非 NULL）；失败返回 errno 错误码（*out_src 为 NULL）。
*/
int iw_source_patch(const char* src_path,
                    const char* patch,
                    char** out_src);

#ifdef __cplusplus
}
#endif

#endif /* IW_SOURCE_H */