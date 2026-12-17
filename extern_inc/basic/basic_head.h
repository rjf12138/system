#ifndef __BASIC_HEAD_H__
#define __BASIC_HEAD_H__

// 平台检测必须在任何系统头之前完成：
// MinGW 的 C++ 标准头可能提前定义 _WIN32_WINNT（默认 0x502），导致后续 API 被屏蔽。
#if defined(_WIN32) || defined(_WIN64) || defined(__WIN32__)
    #define __RJF_WINDOWS__
#elif defined(__gnu_linux__) || defined(__linux__)
    #define __RJF_LINUX__
#endif

#if defined(__RJF_WINDOWS__)
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #ifndef _WIN32_WINNT
        #define _WIN32_WINNT 0x0601  // Windows 7+
    #endif
    #ifndef WINVER
        #define WINVER 0x0601
    #endif
#endif

// 当前可用的线程后端：Linux pthread 或 MinGW-w64 的 winpthreads
#if defined(__RJF_LINUX__) || (defined(__RJF_WINDOWS__) && defined(__MINGW32__))
    #define __RJF_HAS_PTHREAD__
#endif

/////////////// c++ header file //////////////////////

#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <cstdarg>
#include <map>
#include <memory>
#include <queue>
#include <utility>
#include <regex>
#include <csignal>
#include <set>

//using namespace std;

#if defined(__RJF_LINUX__)
////////////// linux system header file ////////////////
#include <pthread.h>
#include <unistd.h>
#include <fcntl.h>
#include <setjmp.h>

#include <sys/types.h>
#include <sys/stat.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <sys/time.h>
#include <sys/sysinfo.h>

#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <dirent.h>
#include <sys/stat.h>

#elif defined(__RJF_WINDOWS__)
////////////// windows system header file ////////////////

#include <cstdint>
#include <climits>

#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>

#include <io.h>
#include <direct.h>
#include <process.h>

#if defined(__MINGW32__)
// MinGW-w64 提供了一部分 POSIX 兼容层
#include <sys/time.h>
#include <unistd.h>
#include <dirent.h>
#include <pthread.h>
#elif defined(_MSC_VER)
#include <BaseTsd.h>
typedef SSIZE_T ssize_t;
#endif

// winsock2.h 必须先于 windows.h 包含
#include <winsock2.h>
#include <ws2tcpip.h>
#endif


#endif
