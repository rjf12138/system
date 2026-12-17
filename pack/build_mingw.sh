#!/bin/bash
# 使用 MinGW-w64 交叉编译 system 静态库和冒烟测试（Windows x64）
#
# 前置条件:
#   1. 安装 MinGW-w64（提供 x86_64-w64-mingw32-g++ / ar）
#   2. basic 已生成 MinGW 静态库:
#        cd ../../basic && ./pack/build_mingw.sh release
#      或通过 BASIC_LIB 指定 libbasic.a 路径
#
# 用法:
#   ./build_mingw.sh [debug|release]
#
# 产物:
#   output/mingw/<mode>/lib/libsystem.a
#   output/mingw/<mode>/bin/mingw_smoke_test.exe
set -e

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CXX="${CXX:-x86_64-w64-mingw32-g++}"
AR="${AR:-x86_64-w64-mingw32-ar}"
MODE="${1:-release}"

case "$MODE" in
    debug)
        FLAGS="-g -O0 -DDEBUG"
        ;;
    release)
        FLAGS="-O2 -DNDEBUG -mtune=generic"
        ;;
    *)
        echo "usage: $0 [debug|release]" >&2
        exit 1
        ;;
esac

BASIC_LIB="${BASIC_LIB:-$ROOT/../basic/output/mingw/$MODE/lib/libbasic.a}"
if [ ! -f "$BASIC_LIB" ]; then
    echo "basic MinGW 库不存在: $BASIC_LIB" >&2
    echo "请先执行: (cd ../basic && ./pack/build_mingw.sh $MODE)" >&2
    exit 1
fi

OUT_DIR="$ROOT/output/mingw/$MODE"
OBJ_DIR="$OUT_DIR/obj"
BIN_DIR="$OUT_DIR/bin"
rm -rf "$OBJ_DIR" "$OUT_DIR/lib" "$BIN_DIR"
mkdir -p "$OBJ_DIR" "$OUT_DIR/lib" "$BIN_DIR"

SRCS=(
    "$ROOT/src/system.cc"
    "$ROOT/src/systeminfo.cc"
    "$ROOT/src/time.cc"
    "$ROOT/src/mutex.cc"
    "$ROOT/src/thread.cc"
    "$ROOT/src/file.cc"
    "$ROOT/src/directory.cc"
    "$ROOT/src/socket.cc"
)

echo "==> 编译 system ($MODE, MinGW-w64)"
for src in "${SRCS[@]}"; do
    base="$(basename "$src" .cc)"
    "$CXX" -std=c++11 $FLAGS -D_WIN32_WINNT=0x0601 \
        -I"$ROOT/inc" -I"$ROOT/extern_inc" -I"$ROOT/src" \
        -c "$src" -o "$OBJ_DIR/$base.o"
done

"$AR" rcs "$OUT_DIR/lib/libsystem.a" "$OBJ_DIR"/*.o
echo "    -> $OUT_DIR/lib/libsystem.a"

echo "==> 编译并链接冒烟测试"
"$CXX" -std=c++11 $FLAGS -D_WIN32_WINNT=0x0601 \
    -I"$ROOT/inc" -I"$ROOT/extern_inc" -I"$ROOT/src" \
    "$ROOT/main/mingw_smoke_test.cc" \
    "$OUT_DIR/lib/libsystem.a" "$BASIC_LIB" \
    -static -static-libgcc -static-libstdc++ \
    -lws2_32 -lwinpthread \
    -o "$BIN_DIR/mingw_smoke_test.exe"
echo "    -> $BIN_DIR/mingw_smoke_test.exe"

if command -v file >/dev/null 2>&1; then
    file "$BIN_DIR/mingw_smoke_test.exe"
fi
