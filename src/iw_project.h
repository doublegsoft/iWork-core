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