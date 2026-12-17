# system 库 Windows 移植预研

- 日期：2026-12-11
- 范围：`system` 库及其依赖 `basic`、`data_structure`，以及构建/打包链 `pm`、`pack.sh`
- 目标：评估把当前仅支持 Linux 的系统库扩展到 Windows 的可行性、改造方案、工作量与风险

## 1. 结论摘要

**可行，但不是“补几个 `#ifdef`”级别的工作。** 当前代码里的 Windows 分支基本是占位实现，且公共头文件直接暴露了 POSIX 类型和数据结构。实测用 MinGW-w64 交叉编译，每个 `src/*.cc` 都会报 27~109 个编译错误，尚未到“跑起来再修”的阶段。

核心工作有四项：

1. **先移植 `basic` 依赖**：`basic` 是 `system` 的静态库依赖，当前 Windows 分支只 `#include <windows.h>`，`logger.cc` 使用 `localtime_r/basename`，`debug.cc` 使用 `<execinfo.h>`，不做移植则 `system` 无法在 Windows 链接。
2. **建立平台抽象层（PAL）并清理公共头文件**：`inc/system.h` 暴露了 `pthread_*`、`DIR*`、`struct stat`、`sockaddr_in`、`ssize_t/off_t/uint` 等平台类型，MSVC 下无法通过编译。
3. **用跨平台 C++11 能力替换 POSIX 实现**：线程/互斥/原子/时间改用 `std::thread`、`std::mutex`、`std::condition_variable`、`std::chrono`、`std::atomic`（或编译器原子内建函数）；文件/目录/套接字实现 Win32/Winsock 后端。
4. **构建与打包按平台拆分**：Linux `.a` 不能给 Windows 用；`pm` 需要平台感知的 CMake 生成和包元数据；`pack.sh` 是 Bash + `g++/ar`，需要 Windows 打包脚本或改用 CMake/CPack。

建议路线：**MinGW-w64 先行打通（验证逻辑和测试），再补 MSVC 生产支持**；Windows 支持作为 0.2.0 版本发布，Linux 行为保持不变，包按 `os-arch-toolchain` 分开发布。

## 2. 现状实测

### 2.1 交叉编译结果（MinGW-w64 GCC 10，thread model: win）

对 `src/*.cc` 执行 `x86_64-w64-mingw32-g++ -std=c++11 -fsyntax-only`：

| 源文件 | 首轮错误数 | 主要错误 |
|---|---:|---|
| `system.cc` | 27 | `system.h` 解析失败（`#elif` 空表达式、`thread_id_t` 未定义等） |
| `systeminfo.cc` | 27 | 同上，Windows 分支返回 0 的占位实现 |
| `time.cc` | 31 | 同上；`gettimeofday/nanosleep/strptime/localtime_r` 未适配 |
| `mutex.cc` | 35 | 同上；Windows 分支无任何加锁实现 |
| `thread.cc` | 57 | `pthread_*` 全部缺失；`thread_id_t/thread_callback` 未定义 |
| `file.cc` | 42 | `off_t`、`ssize_t`、`ftruncate64/fchmod/access` 等 |
| `directory.cc` | 109 | `DIR`、`opendir/readdir/readlink/realpath/symlink/lstat`、`PATH_MAX` |
| `socket.cc` | 4+ | 最终 fatal：`poll.h` 不存在；后续还有 Winsock 改造 |

`basic` 源码实测：

| 源文件 | 错误数 | 说明 |
|---|---:|---|
| `logger.cc` | 4 | `localtime_r`、`basename` 在 Windows 不可用 |
| `debug.cc` | 1 | `<execinfo.h>` 不存在 |
| `byte_buffer.cc` | 1 | 受 `debug.h` 的 `execinfo.h` 影响 |
| `wejson.cc` | 1 | 同上 |
| `err_handle.cc` | 0 | 可移植 |

### 2.2 头文件与类型可用性实测

MinGW-w64 下：

- 可用：`pthread.h`、`unistd.h`、`dirent.h`、`sys/stat.h`、`winsock2.h`、`ws2tcpip.h`
- 不可用：`sys/socket.h`、`arpa/inet.h`、`netdb.h`、`execinfo.h`、`poll.h`

`#include <windows.h>` 后实测缺失的类型：

- `off_t`、`mode_t`、`socklen_t`、`uint` 未定义
- `ssize_t` 在 MinGW 可用；**MSVC 不支持 `ssize_t`**，需要自定义

### 2.3 现有 Windows 分支的直接 Bug

`inc/system.h` 的 `Atomic` 模板中写了：

```cpp
#ifdef __RJF_LINUX__
    ...
#elif __RJF_WINDOWS__
#endif
```

而 `basic_head.h` 中：

```cpp
#define __RJF_WINDOWS__
```

这是一个**空值宏**，因此在 Windows 下会变成 `#elif` 后没有表达式，直接编译失败：

```text
inc/system.h:187:26: error: #elif with no expression
inc/system.h:200:26: error: #elif with no expression
inc/system.h:213:26: error: #elif with no expression
```

这是 Windows 编译的第一个硬阻塞点，正确写法应为 `#elif defined(__RJF_WINDOWS__)`。

同时，Windows 分支的实质实现情况：

- `Atomic`：Windows 分支为空，函数无返回值
- `Mutex`：构造/加锁/解锁的 Windows 分支为空，等于无锁
- `Thread`：`thread_id_t/thread_callback` 只在 `__RJF_LINUX__` 下定义，Windows 下没有线程实现
- `ThreadPool`：依赖上面的 Thread/Mutex，Windows 下不可用
- `SystemInfo::get_nprocs/get_nprocs_conf`：Windows 分支固定返回 0
- `ThreadPool` 的 `pthread_cond_t`、`Mutex::get_mutex()` 都是 POSIX 专有

结论：**当前 Windows 分支不能作为“可用实现”看待，只能算宏占位。**

### 2.4 代码级阻塞点（除类型缺失外）

- `src/mutex.cc` 在 Windows 下仍无条件使用 `mutex_ptr_`（该成员只在 `#ifdef __RJF_LINUX__` 下声明），构造/析构都会编译失败；同时 Windows 分支的 `lock/unlock` 为空，即使编译通过也没有互斥语义。
- `src/thread.cc:29` 的 `pthread_attr_destroy(&attr_)` 未加平台保护，Windows 下 `attr_` 不存在。
- `Thread` 构造函数使用 `thread_id_(0)` 初始化；改成 `std::thread::id` 后需要改为默认构造。
- `src/socket.cc` 无条件包含 `<poll.h>`，MinGW/MSVC 都没有该头文件。
- `src/file.cc` 依赖 `ftruncate64`、`fchmod`、`ssize_t/off_t` 和 `open/read/write` 的 POSIX 语义，MSVC 需要替换为 `_chsize_s/_chmod/_read/_write/_lseeki64` 等。
- `src/directory.cc` 依赖 `DIR/dirent`、`d_type`、`readlink/realpath/symlink/lstat`，Windows 需要另一套实现。
- `src/system.cc` 的 `popen/pclose` 在 MSVC 下是 `_popen/_pclose`，且文本/二进制模式不同。


## 3. 模块级盘点

| 模块 | Linux 实现 | Windows 现状 | 改造建议 | 难度 |
|---|---|---|---|---|
| `Time` | `gettimeofday`、`nanosleep`、`strptime`、`localtime_r` | 无分支，直接调用 POSIX | `std::chrono` + `Sleep/std::this_thread::sleep_for`；`localtime_s/localtime_r` 包装；`strptime` 用 `std::get_time` 或自实现 | 中 |
| `SystemInfo` | `get_nprocs/get_nprocs_conf` | 返回 0 占位 | `GetActiveProcessorCount(ALL_PROCESSOR_GROUPS)`、`GetMaximumProcessorCount`，回退 `GetSystemInfo` | 低 |
| `exe_shell_cmd` | `popen/pclose` | 无分支 | MSVC `_popen/_pclose`；MinGW `popen`；建议封装统一 `run_command`，注意二进制/文本模式与编码 | 低 |
| `Atomic` | GCC x86 内联汇编 | 空实现；`#elif` 语法错误 | 改用 `__atomic_*`（GCC/Clang）与 `_Interlocked*`（MSVC），或引导用户使用 `std::atomic`；同时解决 ARM 不可用问题 | 中 |
| `Mutex` | `pthread_mutex_*` | 空实现，等于无锁 | 用 `std::mutex` 实现加锁/尝试加锁/解锁；保留日志与错误码语义 | 中 |
| `Thread` / `ThreadPool` | `pthread_create/join/attr/cond` | 无 `thread_id_t/thread_callback` 定义，完全不可用 | `std::thread` + `std::mutex` + `std::condition_variable`；`thread_id_t` 改为 `std::thread::id`；`current_thread_id` 用 thread_local 记录；重构 `WorkThread` 的条件等待 | 高 |
| `File` | `open/read/write/lseek/ftruncate64/fchmod/fstat/access` | 无分支 | 方案 A：CRT fd 后端（`_wopen/_read/_write/_lseeki64/_chsize_s/_fstat64/_waccess/_chmod`）复用现有逻辑；方案 B：Win32 `HANDLE + ReadFile/WriteFile/SetFilePointerEx/SetEndOfFile`。均需 UTF-8→UTF-16、`O_BINARY`、64 位偏移 | 高 |
| `Directory` | `opendir/readdir/stat/lstat/readlink/realpath/symlink/chdir/mkdir/rmdir/rename` | 无分支 | Win32 宽字符 API：`FindFirstFileW/FindNextFileW`、`GetFileAttributesExW`、`GetModuleFileNameW`、`GetFullPathNameW`、`MoveFileExW`、`CreateDirectoryW`、`RemoveDirectoryW`、`DeleteFileW`、`CreateSymbolicLinkW`；或引入 C++11 可用的 `ghc::filesystem` | 高 |
| `SocketTCP` | BSD socket + `errno` + `fcntl` | 无分支 | Winsock2 后端：`WSAStartup` 单例、`closesocket`、`ioctlsocket(FIONBIO)`、`WSAGetLastError` 错误映射；`SOCKET` 为 64 位句柄，不能继续用 `int` 保存 | 高 |
| `TerminalWindow` | ncurses | 已整体注释 | 无需处理，反而降低了 Windows 移植成本 | 无 |
| `Logger`（basic） | `localtime_r`、`basename`、ANSI 颜色 | `localtime_r/basename` 不可用 | `localtime_s` 包装、路径 basename 自实现；Windows 控制台 ANSI 颜色需开启 VT 模式或降级为无色 | 低 |
| `ByteBuffer`（basic） | 标准 C++ | 使用 `ssize_t` | Windows 下定义 `ssize_t`（MSVC）或改用固定宽度类型；建议公共 API 改为 `int64_t`/`ptrdiff_t` | 低 |
| `debug`（basic） | `<execinfo.h>` | 头文件不存在 | Windows 用 `CaptureStackBackTrace` 简化实现，或直接返回“不支持”；至少要做条件编译 | 低 |
| `data_structure` | 纯头文件、标准 C++ | 可移植 | 无需改动 | 无 |

## 4. 依赖与构建/打包链分析

### 4.1 basic（必须先移植）

`system` 直接链接 `libbasic.a`，而 `basic` 当前的状态：

- `basic_head.h` 的 Windows 分支只有 `#include <windows.h>`，没有补齐 `ssize_t`、套接字、目录等类型/头文件；
- `logger.cc` 使用 `localtime_r`、`basename`，MinGW 实测 4 个错误；
- `debug.cc` 无条件包含 `<execinfo.h>`，MinGW/MSVC 都没有；
- `byte_buffer.h` 公共 API 使用 `ssize_t`，MSVC 不提供；
- `basic` 的 CMake 与 `pack/pack.sh` 只面向 Linux/GCC（`-march=native`、`-rdynamic`、`g++/ar`、`pthread`）；
- `extern_inc/gtest` 是 Linux 预编译的旧版 gtest，Windows 测试需要重新构建或先不跑 basic 单测。

**结论：`basic` 必须先做 Windows 版本并发布，否则 `system` 无法完成链接和端到端验证。**

### 4.2 data_structure

纯头文件（`queue.h` 等只依赖 `<queue>/<vector>/<cstdint>`），MSVC/MinGW 均可直接使用，无需额外工作。

### 4.3 pm（项目/包管理器）

`pm` 是 Go 程序，理论上可用 `GOOS=windows GOARCH=amd64 go build` 交叉编译，但当前源码有明显 Linux 假设：

- `go/core/cmake.go` 生成 CMakeLists 时硬编码 `-g -ggdb`、`-D_FILE_OFFSET_BITS=64`、`-march=native`、`-rdynamic`、`-DCHECK_PTHREAD_RETURN_VALUE`；
- `go/core/project.go` 执行构建前后脚本时固定使用 `$SHELL` 或 `/bin/bash`；
- `PackageManifest` 只有 `name/version/description/author/lib_type/link_libs/deps/include_dirs/lib_dirs`，**没有 os/arch/toolchain 字段**；内置包（builtin）有 OS/Arch 兼容性判断，用户包没有；
- 安装库文件时已识别 `.a/.lib/.so/.dylib/.dll.a`，这部分对 Windows 是友好的；
- `build.sh` 没有 Windows 交叉编译目标。

**结论：Windows 上可以继续用现成 CMake 构建，但“用 pm 一键构建/安装”需要先改 `pm` 的 CMake 生成器和脚本执行逻辑；包仓库必须按平台隔离，或给 manifest 增加平台字段。**

### 4.4 pack.sh

当前 `pack.sh` 是 Bash + `g++/ar`，产物是 Linux 静态库，且包名只有 `system-<version>.pm`。Windows 需要：

- `.lib`（MSVC）或 `lib*.a`（MinGW）静态库；
- 区分 `debug/release`、`x86/x64`、`MSVC/MinGW`，以及 MSVC 运行库（`/MD` vs `/MT`）；
- 独立的打包脚本（PowerShell 或 CMake/CPack）；
- 包命名或 manifest 增加平台标识，例如：
  `system-0.2.0-windows-x64-msvc.pm`、`system-0.2.0-windows-x64-mingw.pm`、`system-0.2.0-linux-x64-gcc.pm`。


## 5. 推荐架构

### 5.1 分层

```text
inc/system.h                    平台无关的公共 API
src/*.cc                        业务实现（不含平台 API）
src/platform/os_platform.h      平台类型、错误码、UTF-8 转换、原子/线程辅助
src/platform/posix/...          Linux/POSIX 后端
src/platform/windows/...        Windows 后端（Win32/Winsock）
```

原则：**业务代码不直接出现 `#ifdef _WIN32`**，平台差异收敛到 `src/platform`；公共头文件不包含 `<windows.h>/<winsock2.h>/<pthread.h>`。

### 5.2 公共头文件改造（关键）

当前 `inc/system.h` 的平台泄漏点：

- `pthread_mutex_t*`、`pthread_attr_t`、`pthread_cond_t`、`pthread_t`
- `DIR*`、`struct stat`、`sockaddr_in`、`socklen_t`
- `ssize_t`、`off_t`、`uint`
- `O_RDWR/O_CREAT/S_IRWXU/PATH_MAX` 等 POSIX 常量

推荐做法：

1. **PIMPL**：`Directory`、`File`、`SocketTCP`、`Thread` 的私有平台成员移入 `src` 内的 `Impl`，头文件只保留 `std::unique_ptr<Impl>` 或前置声明。
2. **类型固定宽度化**：
   - `off_t` → `std::int64_t`（避免 Windows 32 位 `off_t` 与 Linux 差异）
   - `ssize_t` → `std::ptrdiff_t`（MSVC 下自定义 alias）
   - `uint` → `unsigned int`
   - socket 句柄 → `std::intptr_t`（POSIX 转 `int`，Windows 转 `SOCKET`）
   - `thread_id_t` → `std::thread::id`
3. **`struct stat`/`sockaddr_in` 不再出现在公共 API**：
   - `File::fileinfo(struct stat&)` 建议新增可移植的 `FileInfo` 结构并标记旧接口 deprecated；
   - `SocketTCP::set_socket/accept` 的 `sockaddr_in*` 可改为平台无关的重载，或只在平台条件编译下保留旧接口。
4. **常量与错误码**：在 `os_platform.h` 中统一映射 `O_*`、`S_I*`、`E*`、`WSAE*`，业务层只使用 `os::` 命名。

如果暂时不想大改 API，可以先用条件编译保留旧签名，但**公共头文件里仍应避免 include 平台头**，否则 Windows 的 `min/max` 宏、`near/far` 宏会污染所有使用方。

### 5.3 线程、互斥、原子

项目已经是 C++11，建议直接使用标准库，不再手写 pthread/Win32 线程：

- `Mutex`：内部改为 `std::mutex`，`trylock` 映射 `try_lock()`；保留日志、错误码和 `MUTEX_LOCK` 等宏语义。
- `Thread`：`std::thread`；`thread_id_t = std::thread::id`；`create_func` 仍是合适的 trampoline；`current_thread_id()` 可在 trampoline 入口把当前 id 写入 `thread_local` 变量。
- `ThreadPool/WorkThread`：
  - `WorkThread` 内部使用 `std::mutex state_mutex_` + `std::condition_variable state_cv_`；
  - `run_handler` 用 `state_cv_.wait(lock, predicate)`，避免丢失唤醒和虚假唤醒；
  - `resume` 修改状态后 `notify_one`，`stop_handler` 修改为退出状态后 `notify_all`；
  - `ThreadPool` 的 `threads_` 可用 `std::map<std::thread::id, WorkThread*>`。
- `Atomic`：
  - 现有 API 接收普通 `T*`，不是 `std::atomic<T>*`，直接换成 `std::atomic` 会引入未定义行为；
  - 建议短期用编译器内建：GCC/Clang `__atomic_compare_exchange_n`/`__atomic_fetch_add`，MSVC `_InterlockedCompareExchange`/`_InterlockedExchangeAdd`；
  - 长期建议把 `Atomic` 标记 deprecated，引导用户直接用 `std::atomic`；
  - 顺带修复当前内联汇编只支持 x86 的问题（ARM Linux/Windows 也不可用）。

### 5.4 时间与系统信息

```cpp
mtime_t Time::now() {
    return static_cast<mtime_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count());
}

int Time::sleep(uint32_t mills) {
    std::this_thread::sleep_for(std::chrono::milliseconds(mills));
    return 0;
}
```

- `localtime_r` → 包装 `localtime_s`（MSVC）/`localtime_r`（POSIX/MinGW）。
- `strptime` → 优先 `std::get_time`（使用 classic locale），或保留 POSIX 实现并给 Windows 写一个最小解析器。
- 解析失败、毫秒后缀、时区行为要保持与 Linux 现有测试一致。
- `SystemInfo`：Windows 用 `GetActiveProcessorCount(ALL_PROCESSOR_GROUPS)`（Win7+），回退 `GetSystemInfo().dwNumberOfProcessors`；`get_nprocs_conf` 用 `GetMaximumProcessorCount`。


### 5.5 文件与目录

两条路线：

| 路线 | 优点 | 缺点 |
|---|---|---|
| CRT fd 后端（`_wopen/_read/_write/_lseeki64/_chsize_s/_fstat64`） | 改动小，`File` 现有 fd 逻辑可复用 | 权限、符号链接、长路径能力弱；`fchmod` 无 fd 版本 |
| Win32 宽字符 API（`CreateFileW/ReadFile/WriteFile/SetFilePointerEx/FindFirstFileW`） | 行为完整、可控 UTF-16、长路径/符号链接可处理 | 代码量大，需要重写 File/Directory |
| `ghc::filesystem`（C++11 单头文件） | 大幅减少目录/路径/文件属性代码 | 新增第三方依赖，需要评审许可证与维护策略 |

建议：

- `File` 先用 CRT fd 后端快速打通，保留 `File` 的语义；
- `Directory` 用 Win32 宽字符 API（或 `ghc::filesystem`），因为 `dirent` 在 MSVC 不存在、MinGW 的 `d_type` 也不可靠；
- **统一 UTF-8 公共 API**：`std::string` 视为 UTF-8，进入 Win32 前转 UTF-16（`MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, ...)`），返回时转回 UTF-8；
- 路径拼接不要硬编码 `/`，使用平台 join；
- `get_cur_executable_path`：Windows 用 `GetModuleFileNameW`；
- `realpath`：`GetFullPathNameW` + `GetFinalPathNameByHandleW`（需要解析链接时）；
- `symlink`：`CreateSymbolicLinkW` 需要管理员/开发者模式权限，失败要返回明确错误，测试可跳过；
- `move`：Windows 用 `MoveFileExW(MOVEFILE_COPY_ALLOWED)`，天然支持跨卷；
- `remove`：只读文件先清 `FILE_ATTRIBUTE_READONLY`；
- 权限：Windows 没有 POSIX mode，`mode` 参数只映射只读属性，文档中明确说明；
- 文件偏移一律 64 位，避免 2GB/4GB 边界问题。

### 5.6 Socket（Winsock）

需要系统性改造，不能只换头文件：

- `WSAStartup`：进程内只初始化一次（`std::call_once`/静态 RAII），所有 socket、DNS 调用前保证已初始化；
- 句柄类型：Win64 的 `SOCKET` 是 64 位无符号句柄，当前 `int socket_` 会截断。公共 API 建议改为 `std::intptr_t`（或新增 `get_socket_handle()`，旧 `get_socket()` 保留为兼容接口）；
- `close` → `closesocket`；`shutdown` 同名；
- 非阻塞：`fcntl(F_GETFL/F_SETFL)` → `ioctlsocket(FIONBIO)`；当前 `recv` 通过 `fcntl` 反查是否非阻塞，Windows 没有等价查询，建议在类内保存 `bool nonblocking_`；
- 错误码：Winsock 不设置 `errno`，必须使用 `WSAGetLastError()`；`EINTR/EAGAIN/EWOULDBLOCK` 要映射为 `WSAEINTR/WSAEWOULDBLOCK`；
- `send` 的 `MSG_NOSIGNAL` 在 Windows 不存在（Windows 没有 SIGPIPE），条件编译即可；
- `inet_pton/inet_ntop/getaddrinfo/freeaddrinfo` 使用 `ws2tcpip.h`；MSVC 下可能需要 `InetPtonA/InetNtopA` 包装；
- `SO_REUSEADDR` 在 Windows 语义不同，服务端可考虑 `SO_EXCLUSIVEADDRUSE`，至少要写清楚行为差异；
- `accept` 返回 `SOCKET`，`socklen_t` 在 Windows 是 `int`，签名要统一；
- 删除 `socket.cc` 中未使用的 `<poll.h>`。


### 5.7 日志与控制台

- `basic/logger.cc` 的 ANSI 颜色在 Windows 10+ 需要开启 VT：
  ```cpp
  HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
  DWORD mode = 0;
  if (GetConsoleMode(h, &mode)) {
      SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
  }
  ```
  开启失败时建议关闭颜色输出，避免日志出现 `\033[...` 乱码。
- `basename`：自己实现按 `/` 和 `\\` 取文件名。
- `localtime_r`：同上，用 `localtime_s` 包装。
- `debug.cc`：Windows 用 `CaptureStackBackTrace` 做一个简化版，或返回“当前平台不支持 backtrace”；至少不能无条件 include `<execinfo.h>`。
- 源文件是 UTF-8（含中文注释/字符串），MSVC 必须加 `/utf-8`，否则可能出现 C4819 或乱码。

### 5.8 统一错误处理

建议新增：

```cpp
namespace os {
int last_system_error();                       // POSIX: errno; Windows: GetLastError
int last_socket_error();                       // POSIX: errno; Windows: WSAGetLastError
std::string system_error_string(int code);     // FormatMessage / strerror
std::string socket_error_string(int code);     // WSA 错误码可读化
}
```

现有 API 继续返回 `0/-1`，不要在 Windows 分支里混用 `errno` 和 `WSAGetLastError`。

## 6. 构建体系改造

### 6.1 CMake

当前 `CMakeLists.txt`（以及 `pm` 生成版本）直接写入 GCC 专用参数：

```text
-g -ggdb -D_FILE_OFFSET_BITS=64 -march=native -rdynamic
```

Windows/MSVC 下需要按编译器/平台分支：

```cmake
if(MSVC)
    target_compile_options(system PRIVATE /utf-8 /W4)
    target_compile_definitions(system PRIVATE
        WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0601)
    target_link_libraries(system PUBLIC ws2_32)
elseif(WIN32) # MinGW
    target_compile_definitions(system PRIVATE
        WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0601)
    target_link_libraries(system PUBLIC ws2_32)
    target_link_libraries(system PRIVATE winpthread)
else()
    target_link_libraries(system PUBLIC pthread)
endif()
```

其他要点：

- `-march=native` 不要出现在发布构建中（`pack.sh` 的 release 已避开，但 CMake debug 仍带）；
- `-rdynamic` 是 ELF 链接选项，Windows 删除；
- `-D_FILE_OFFSET_BITS=64` 是 glibc 特性，MSVC 无意义；
- MSVC 需要统一运行库（`/MD` 或 `/MT`，Debug 对应 `/MDd`、`/MTd`），否则和 `basic.lib` 混链会出现 LNK2038；
- MSVC 的 `__cplusplus` 默认可能是旧值，若代码依赖它，需要 `/Zc:__cplusplus`；
- 静态库 Debug/Release 文件名要区分（现有 `CMAKE_DEBUG_POSTFIX d` 可用，但 Windows 是 `systemd.lib` 风格）；
- MinGW 的 `std::thread` 依赖 winpthreads，链接参数按工具链配置（MSYS2 的 posix 线程模型通常自动处理）。

### 6.2 工具链选择

| 工具链 | 优点 | 缺点 | 适用 |
|---|---|---|---|
| MinGW-w64（GCC） | 已有的 `pthread/unistd/dirent` 可减少部分改动；`popen`、`ssize_t` 可用；交叉编译方便 | 与 MSVC ABI 不兼容；Winsock 仍需改造；分发包只能给 MinGW 程序用 | 第一版验证、开源工具链用户 |
| MSVC | Windows 主流；调试器/ASan/CI 完善；`std::thread` 完整 | 无 POSIX；头文件类型缺失最多；需要 `/utf-8` 等细节 | 生产环境、闭源/商业用户 |
| clang-cl | MSVC ABI + Clang 诊断 | 生态/CI 配置成本略高 | 可选的严格编译检查 |

**不要试图用同一个 `.lib/.a` 同时服务 MSVC 和 MinGW**，C++ ABI、异常、STL 布局都不兼容。包必须按工具链分开。

### 6.3 pm 生成器与打包

- `pm` 是 Go 写的，理论上可交叉编译到 Windows；但 `go/core/cmake.go` 的编译参数和 `go/core/project.go` 的 `/bin/bash` 假设需要改；
- `PackageManifest` 建议新增：
  ```json
  "os": "windows",
  "arch": "x64",
  "toolchain": "msvc",
  "crt": "md"
  ```
  并在 `InstallToProject`/`deps update` 时按当前平台过滤；
- 若不想改 `pm`，最简方案是**按平台使用不同的本地仓库目录**（如 `~/.project_manager/repo-win-x64-msvc`），包名也可以带平台后缀；
- `pack.sh` 改为 CMake 构建 + CPack/手动归档，或提供 `pack.ps1`；MSVC 产物是 `.lib`，MinGW 是 `lib*.a`，包内都可放在 `lib/debug`、`lib/release` 下（`pm` 已识别 `.lib/.dll.a`）；
- Windows 包建议包含 PDB（可选）和 LICENSE；若未来做 DLL，需要 `__declspec(dllexport/dllimport)` 导出宏。

### 6.4 Linux 现有行为保持

- 所有平台改造走 `#ifdef`/PAL，不改 Linux 路径；
- Linux 现有 `.pm` 包继续发布，Windows 包独立命名；
- 版本策略：Windows 支持引入公共 API 调整（socket 句柄、off_t/ssize_t、thread_id_t），建议发布 `0.2.0`，并在 CHANGELOG 标注不兼容点。


## 7. 测试与 CI

当前测试大量依赖 POSIX：

- `regression_test.cc`：`mkdtemp`、`/proc/self/status`、`symlink`、`access`、`unistd.h`
- `echo_server_test.cc`：`signal(SIGIO)`、`kill(getpid(), SIGIO)`、`setjmp/longjmp`
- `mutex_test/threadpool_test`：交互式 `getchar()`，不适合 CI
- `dns.cc`：依赖外网
- `basic` 的 gtest 是 Linux 预编译库

建议：

1. 拆分 **portable test** 与 **platform test**：
   - portable：Time/Mutex/Atomic/ThreadPool/ByteBuffer/File/Directory（用临时目录 API 替代 `mkdtemp`）；
   - platform：symlink、`/proc`、信号、套接字对；
2. `regression_test` 增加平台条件：
   - 临时目录：Windows 用 `GetTempPathW` + 随机名，或统一封装 `os::Directory::temp_dir()`；
   - `/proc` 测试只在 Linux 执行；
   - symlink 测试在 Windows 权限不足时 skip；
   - socket 测试前确保 WSA 已初始化（库内部应自动完成）；
3. CI 矩阵：
   - Ubuntu GCC（现有）
   - Windows Server 2022 + MSVC x64（`windows-latest`）
   - Windows Server 2022 + MSYS2 MinGW-w64 x64
   - 可选 clang-cl
4. 交叉编译快速检查：Linux 上可用 `x86_64-w64-mingw32-g++ -fsyntax-only` 做前置门禁（当前环境已有该工具链）；
5. 运行时验证：优先用 Windows CI/虚拟机；Wine 可作为 MinGW 冒烟测试的补充（当前环境未安装 Wine）；
6. Linux 侧继续跑 ASan/UBSan；MSVC 侧可开 ASan；ThreadPool 建议加压力测试（启动/停止、任务竞争、退出时等待）。

## 8. 分阶段计划与工作量

以 1 名熟悉 C++/Windows 的工程师估算：

| 阶段 | 内容 | 估算 |
|---|---|---|
| Phase 0 平台基线 | 修复 `#elif`；新增 `os_platform.h`；CMake 平台分支；CI 骨架；确定错误码/类型策略 | 2~3 天 |
| Phase 1 basic 移植 | `basic_head.h` 类型/头文件；`localtime_s`/basename；`debug` 条件编译；Windows 静态库与包 | 3~5 天 |
| Phase 2 核心原语 | Time/SystemInfo/System/Mutex/Atomic/Thread/ThreadPool 改用标准库 + Win32 信息；回归测试子集 | 5~7 天 |
| Phase 3 File/Directory | UTF-8↔UTF-16、CRT/Win32 后端、权限/符号链接/移动语义、目录测试 | 5~8 天 |
| Phase 4 Socket | Winsock 初始化、错误映射、非阻塞、句柄类型、DNS、echo 测试 | 4~6 天 |
| Phase 5 构建打包 | CMake 安装/导出、PowerShell 打包、包元数据、样例工程验证 | 3~5 天 |
| Phase 6 加固发布 | CI 全绿、ASan/压力测试、文档、版本发布 | 3~5 天 |

**结论：**
- 单工具链（建议 MinGW）MVP：约 **3~4 周**；
- MSVC + MinGW 双工具链、完整测试与打包发布：约 **6~8 周**；
- 若只做“能编译”的 PoC（不保证运行/测试）：约 **1 周** 可看到阶段性结果。

### 验收标准（建议）

- Phase 1：Windows 上 `basic` 静态库可编译，最小 Logger/ByteBuffer 程序可运行；
- Phase 2：Time/Mutex/ThreadPool 回归在 Windows 通过；
- Phase 3：File/Directory 回归通过（符号链接测试按权限 skip）；
- Phase 4：本机 echo client/server 回环通过；
- Phase 5：在全新 Windows 样例工程中 `pm`（或 CMake）安装包并成功链接运行。

## 9. 风险清单

| 风险 | 影响 | 应对 |
|---|---|---|
| 公共 API 改动（socket 句柄、off_t/ssize_t、thread_id_t） | 下游源码不兼容 | 0.2.0 版本发布；保留兼容重载/旧接口；CHANGELOG 标注 |
| ThreadPool 条件变量重构 | 死锁、丢唤醒、退出卡死 | 用 predicate wait；补停止/恢复/压力测试；ASan/TSan |
| 文件偏移/`time_t` 32/64 位 | 大文件/2038 问题 | 统一 `int64_t`；Windows x64 使用 64 位 `_lseeki64`/`_fstat64` |
| UTF-8/UTF-16 与中文路径 | 路径乱码/打开失败 | 公共 API 统一 UTF-8；Win32 边界显式转换；测试中文路径 |
| 符号链接权限 | `copy/create` 行为与 Linux 不一致 | 明确错误码；测试 skip；文档说明需开发者模式 |
| Winsock 错误码与 SOCKET 宽度 | 错误处理失效、句柄截断 | 统一错误辅助函数；句柄用 `intptr_t`；echo 测试覆盖 |
| ANSI 颜色/控制台代码页 | 日志乱码 | VT 模式检测；失败降级无色；MSVC `/utf-8` |
| basic 依赖发布顺序 | system 无法链接 | 先发 Windows basic 包，再发 system；版本锁定 |
| pm 平台元数据缺失 | 装错平台库 | 包名带平台后缀或扩展 manifest；按平台隔离仓库 |
| MSVC 编译参数/运行库混用 | LNK2038/LNK4098 | 统一 `/MD`/`/MT`；CMake 目标化配置 |
| 当前环境无 Windows 运行时 | 无法本地验证 | 使用 Windows CI/虚拟机；Wine 仅作补充 |
| 大小写不敏感/长路径 | 与 Linux 语义差异 | 文档说明；`\\?\` 长路径可选支持 |

## 10. 建议的下一步

> **实施进展（2026-12-11，MinGW PoC）**
>
> 已按 MinGW-w64 路线完成第一轮移植：
>
> - `basic` 已适配 Windows 头文件/`localtime_s`/`basename`/`execinfo`，MinGW 可编译；
> - `system` 的 Time/SystemInfo/Mutex/Thread/ThreadPool/File/Directory/Socket 均通过 MinGW 语法检查；
> - `basic`、`system` 的 debug/release `lib*.a` 和 `mingw_smoke_test.exe`（PE32+）已成功编译链接；
> - 冒烟程序静态链接后只依赖 `KERNEL32.dll`、`msvcrt.dll`、`WS2_32.dll`，无 MinGW 运行时 DLL；
> - Linux 侧 `system` 回归测试通过，`basic` gtest 25 项通过；
> - 构建入口：`basic/pack/build_mingw.sh`、`system/pack/build_mingw.sh`（详见 `system/pack/README.md`）。
> - 后续 `pm` 已支持 Windows 交叉编译，验证通过：
>   - `pm build system --platform windows-amd64`（debug）与 `pm build system -t release --platform windows-amd64`（release）全部目标编译成功；
>   - 产出 `output/windows-amd64/<mode>/bin/*.exe`（PE32+）与 `lib/libsystem[d].a`；
>   - `pm build system`（linux-amd64 宿主）同样编译成功，`regression_test` 通过；
>   - `ws2_32` 通过 `deps.libs` 生成器表达式仅在 Windows 链接；`lib/<platform>/<mode>` 依赖库布局已配置。
>
> 仍需完成：
>
> - 在真实 Windows/CI 上运行冒烟程序和回归测试（当前环境无 Windows 运行时）；
> - 文件/目录的 UTF-8 → UTF-16 宽字符 API（当前 MinGW CRT 走 ANSI，中文路径不可靠）；
> - 符号链接、跨卷 move、长路径等 Windows 语义验证；
> - MSVC 编译支持（本次仅 MinGW；`#elif` 空表达式已修复，但 MSVC 缺少 pthread/`ssize_t` 等仍需处理）；
> - Windows `.pm` 包命名/平台元数据与 CI 发布流程；
> - `basic` Windows 包的版本发布（当前只在本地 `output/mingw` 构建，未发布到仓库）。

1. **先确定目标工具链优先级**：
   - 如果 Windows 用户主要是 MSVC 应用/团队，直接以 MSVC 为目标；
   - 如果优先快速验证、或用户是 MSYS2/MinGW 生态，先做 MinGW。
2. **先移植 basic**（Windows 包），这是 system 的前置依赖。
3. **Phase 0 PoC**：
   - 修复 `#elif __RJF_WINDOWS__`；
   - 新增 `inc/os_platform.h`（类型、错误、UTF-8 转换、原子封装）；
   - 用 MinGW `-fsyntax-only` 建立错误基线，逐个模块清零；
   - 搭一个 Windows CI job。
4. **按 Time/SystemInfo → Mutex/Thread/ThreadPool → File/Directory → Socket 的顺序实现**，每步带回归测试。
5. **最后做打包与文档**，Windows 包独立命名/独立仓库，避免和 Linux 包混用。

> 备注：本预研基于当前仓库代码与 MinGW-w64 交叉编译实测；MSVC 的具体错误需在 Windows/MSVC 环境下再跑一轮确认。当前环境没有 Windows 运行时，只有 MinGW 交叉编译器，因此“能编译”和“能稳定运行”之间仍需 CI/虚拟机验证。

