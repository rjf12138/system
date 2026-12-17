#ifndef __OS_PLATFORM_HELPERS_H__
#define __OS_PLATFORM_HELPERS_H__

#include "system.h"

#include <cerrno>
#include <cstring>
#include <string>

#ifdef __RJF_WINDOWS__
#include <windows.h>
#include <direct.h>
#include <io.h>
#include <sys/stat.h>
#endif

namespace os {
namespace platform {

// 创建目录（Windows 的 _mkdir 没有 mode 参数）
inline int mkdir(const std::string &path, unsigned int mode)
{
#ifdef __RJF_WINDOWS__
    (void)mode;
    return ::_mkdir(path.c_str());
#else
    return ::mkdir(path.c_str(), static_cast<mode_t>(mode));
#endif
}

// 修改已打开文件的权限（Windows 暂不处理，POSIX 用 fchmod）
inline int fchmod(int fd, int mode)
{
#ifdef __RJF_WINDOWS__
    (void)fd;
    (void)mode;
    return 0;
#else
    return ::fchmod(fd, static_cast<mode_t>(mode));
#endif
}

// lstat：Windows 没有符号链接语义，退化为 stat
inline int lstat(const std::string &path, struct stat *info)
{
#ifdef __RJF_WINDOWS__
    return ::stat(path.c_str(), info);
#else
    return ::lstat(path.c_str(), info);
#endif
}

// 规范化绝对路径
inline std::string realpath(const std::string &path)
{
#ifdef __RJF_WINDOWS__
    char buffer[PATH_MAX] = {0};
    if (::_fullpath(buffer, path.c_str(), sizeof(buffer)) == nullptr) {
        return "";
    }
    return buffer;
#else
    char buffer[PATH_MAX] = {0};
    if (::realpath(path.c_str(), buffer) == nullptr) {
        return "";
    }
    return buffer;
#endif
}

// 读取符号链接目标；Windows 暂不支持
inline int readlink(const std::string &path, char *buffer, size_t size)
{
#ifdef __RJF_WINDOWS__
    (void)path;
    (void)buffer;
    (void)size;
    errno = ENOSYS;
    return -1;
#else
    return static_cast<int>(::readlink(path.c_str(), buffer, size));
#endif
}

// 创建符号链接；Windows 需要开发者模式/管理员权限
inline int symlink(const std::string &target, const std::string &link_path)
{
#ifdef __RJF_WINDOWS__
    if (!::CreateSymbolicLinkA(link_path.c_str(), target.c_str(), 0)) {
        errno = EEXIST;
        return -1;
    }
    return 0;
#else
    return ::symlink(target.c_str(), link_path.c_str());
#endif
}

// 获取当前可执行文件路径
inline std::string executable_path(void)
{
#ifdef __RJF_WINDOWS__
    char buffer[2048] = {0};
    DWORD len = ::GetModuleFileNameA(nullptr, buffer, static_cast<DWORD>(sizeof(buffer)));
    if (len == 0 || len >= sizeof(buffer)) {
        return "";
    }
    return std::string(buffer, len);
#else
    char buffer[2048] = {0};
    ssize_t len = ::readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
    if (len < 0) {
        return "";
    }
    buffer[len] = '\0';
    return buffer;
#endif
}

// 文件类型：Windows 通过文件属性判断 reparse point（符号链接）
inline EFileType file_type(const std::string &path)
{
#ifdef __RJF_WINDOWS__
    DWORD attr = ::GetFileAttributesA(path.c_str());
    if (attr == INVALID_FILE_ATTRIBUTES) {
        return EFileType_Unknown;
    }
    if ((attr & FILE_ATTRIBUTE_REPARSE_POINT) != 0) {
        return EFileType_Link;
    }
    if ((attr & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        return EFileType_Dir;
    }
    return EFileType_File;
#else
    struct stat info;
    if (::lstat(path.c_str(), &info) != 0) {
        return EFileType_Unknown;
    }
    if (S_ISDIR(info.st_mode)) {
        return EFileType_Dir;
    }
    if (S_ISLNK(info.st_mode)) {
        return EFileType_Link;
    }
    if (S_ISREG(info.st_mode)) {
        return EFileType_File;
    }
    return EFileType_Unknown;
#endif
}

} // namespace platform
} // namespace os

#endif
