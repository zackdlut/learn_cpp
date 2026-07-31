#!/usr/bin/env bash
# C++20 模块示例的构建脚本（GCC 版）
#
# 用法：./build.sh && ./app
#
# 模块与头文件时代最大的不同：编译顺序不再自由。
# 每个模块接口单元会产出一个 .gcm（GCC 的 BMI，二进制模块接口），
# 依赖它的翻译单元必须在它之后编译。所以下面的顺序是强制的：
#
#     接口分区 -> 主接口单元 -> 实现单元 / 使用方
#
# 这正是模块对构建系统提出的新要求：构建系统必须先扫描源码得到模块依赖图，
# 才能决定编译顺序。CMake 3.28+ 配合 Ninja 1.11+ 已支持。

set -euo pipefail

CXX=${CXX:-g++}

# -fmodules-ts 是 GCC 启用模块的开关（GCC 15 起也接受 -fmodules）
FLAGS="-std=c++20 -fmodules-ts -Wall -Wextra"

# GCC 不把 .cppm 当成 C++ 源文件，必须用 -x c++ 显式指定语言。
# （Clang 认 .cppm，MSVC 用 .ixx。文件后缀在标准里没有规定，是各家自定的约定。）
AS_CXX="-x c++"

echo "使用编译器: $($CXX --version | head -1)"
rm -rf gcm.cache obj app
mkdir -p obj

echo
echo "[1/4] 编译接口分区 geometry:shapes"
$CXX $FLAGS -c $AS_CXX geometry-shapes.cppm -o obj/geometry-shapes.o

echo "[2/4] 编译接口分区 geometry:stats（依赖 :shapes）"
$CXX $FLAGS -c $AS_CXX geometry-stats.cppm -o obj/geometry-stats.o

echo "[3/4] 编译主接口单元 geometry（依赖上面两个分区）"
$CXX $FLAGS -c $AS_CXX geometry.cppm -o obj/geometry.o

echo "[4/4] 编译实现单元与使用方，然后链接"
$CXX $FLAGS -c geometry_impl.cpp -o obj/geometry_impl.o
$CXX $FLAGS -c main.cpp -o obj/main.o
$CXX $FLAGS obj/*.o -o app

echo
echo "构建完成。产出的 BMI 缓存："
find gcm.cache -name '*.gcm' | sort | sed 's/^/      /'
echo
echo "运行： ./app"
