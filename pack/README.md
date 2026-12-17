# system 库打包说明（pm 包）

## 打包

```bash
./pack.sh        # 编译 debug/release 两套 libsystem.a，打包并发布到 ~/.project_manager/repo/
./pack.sh -f     # 同名同版本已存在时强制覆盖（本地迭代用）
```

先确保依赖包已经发布（system 已不依赖 ncurses，无需先打包 ncurses）：

```bash
cd ../data_structure && ./pack/pack.sh
```

> `pack/ncurses/pack.sh` 仍可用于单独发布 ncurses 包，但与 system 构建无关。

产物：

- `~/.project_manager/repo/system-0.1.3.pm`
- `~/.project_manager/repo/system-0.1.3.pm.sha256`

包内结构：

```text
system/
├── manifest.json            # link_libs=[system]，依赖 basic/data_structure
├── include/system.h         # 安装到 extern_inc/system/
└── lib/
    ├── debug/libsystem.a    # -g -O0
    └── release/libsystem.a  # -O2 -mtune=generic
```

`data_structure` 头文件不再随 system 包复制，而是通过 manifest 依赖自动安装；
TerminalWindow 已注释，system 不再依赖 ncurses，包内也不携带 ncurses 库。

## MinGW（Windows x64）构建

使用 MinGW-w64 交叉编译（当前只产出静态库和冒烟测试，尚未发布 Windows .pm）：

```bash
# 1. 先编译 basic 的 MinGW 静态库
cd ../basic
./pack/build_mingw.sh release   # 或 debug

# 2. 编译 system 静态库 + Windows 冒烟测试
cd ../system
./pack/build_mingw.sh release   # 或 debug
```

产物：

```text
../basic/output/mingw/<mode>/lib/libbasic.a
output/mingw/<mode>/lib/libsystem.a
output/mingw/<mode>/bin/mingw_smoke_test.exe
```

说明：

- 交叉编译器：`x86_64-w64-mingw32-g++` / `x86_64-w64-mingw32-ar`
- `mingw_smoke_test.exe` 覆盖 Time/SystemInfo/Mutex/ThreadPool/File/Directory/Socket
- 当前环境没有 Windows 运行时，冒烟程序只验证了编译/链接；实际运行需 Windows 机器或 CI
- Windows 路径编码目前走 MinGW 的 ANSI CRT，中文/非 ANSI 路径需要后续切换宽字符 API

## 通过 pm 交叉编译（推荐）

项目已在 `.pmconfig/config.json` 声明 `platforms: ["linux-amd64", "windows-amd64"]`，
`pm` 会自动生成 Multi-Platform 目录布局并探测 MinGW-w64 工具链：

```bash
# 先准备 Windows 平台的 basic 静态库（当前由 build_mingw.sh 生成后拷贝）
cd ../basic
./pack/build_mingw.sh debug
./pack/build_mingw.sh release
cd ../system
mkdir -p lib/windows-amd64/debug lib/windows-amd64/release
cp ../basic/output/mingw/debug/lib/libbasic.a   lib/windows-amd64/debug/
cp ../basic/output/mingw/release/lib/libbasic.a lib/windows-amd64/release/

# Windows 交叉编译（debug/release）
pm build system --platform windows-amd64
pm build system -t release --platform windows-amd64

# 宿主机 Linux 构建
pm build system
```

产物：

```text
output/windows-amd64/<mode>/bin/*.exe
output/windows-amd64/<mode>/lib/libsystem[d].a
output/linux-amd64/<mode>/bin/*
output/linux-amd64/<mode>/lib/libsystem[d].a
```

说明：

- 依赖库按 `lib/<platform>/<mode>/` 查找（如 `lib/windows-amd64/release/libbasic.a`、
  `lib/linux-amd64/release/libbasic.a`）。
- Windows 链接所需的 `ws2_32` 在 `deps.libs` 中以生成器表达式
  `$<$<BOOL:${WIN32}>:ws2_32>` 声明，Linux 构建时自动为空。
- `pm build --platform windows-amd64` 输出的 PE 可执行文件默认动态依赖
  `libgcc_s_seh-1.dll`、`libstdc++-6.dll`、`libwinpthread-1.dll`；如需单文件分发，
  需在链接阶段追加 `-static`（当前 pm 配置未提供独立的 linker flags 字段）。
- 当前环境只验证了编译/链接，未在 Windows 上运行产物。

## 其它项目依赖 system

```bash
pm deps add system -p MyApp
```

安装后会自动完成：

- `extern_inc/system/system.h`
- `extern_inc/basic/*.h`
- `extern_inc/data_structure/*.h`
- `lib/{debug,release}/libsystem.a`、`libbasic.a`
- `.pmconfig/config.json` 写入依赖和链接库

代码中：

```cpp
#include <system/system.h>
```

## 测试

```bash
pm deps install system
pm build system
```

会构建静态库和 8 个测试可执行文件。`regression_test` 覆盖 File/Directory/Time/
Mutex/Socket/ThreadPool 的关键回归项；`directory_test`、`file_test` 可直接运行；
`mutex_test`、`threadpool_test` 是交互式测试，`echo_client_test`/`echo_server_test`
需要客户端/服务端配合，`dns` 依赖网络环境。

## 升级版本

1. 修改 `.pmconfig/config.json`、`pack/manifest.json`、`pack/pack.sh` 中的版本号；
2. 执行 `./pack.sh`；
3. 使用方执行 `pm pkg install system@<新版> -p MyApp`。
