# C++20 模块（Modules）：终结头文件

> 模块是 "The Big Four" 里**野心最大**的一个：它要替换掉 C++ 沿用四十年的 `#include` 文本包含机制。收益是真实的（编译提速、真正的封装、宏不再泄漏），但 2026 年的现状是**工具链还没准备好**——本文最后一节记录了我在 GCC 13.3 上实测出的五个具体缺陷，包括一个运行时崩溃。
> 配套代码：[`modules_demo/`](./modules_demo/build.sh)（多文件工程，含两个接口分区、一个实现单元和构建脚本，已实测构建并运行通过）

## 目录

- [1. 概述：#include 到底有什么毛病](#1-概述include-到底有什么毛病)
- [2. 模块的四种翻译单元](#2-模块的四种翻译单元)
- [3. 导出与封装](#3-导出与封装)
- [4. 全局模块片段](#4-全局模块片段)
- [5. 模块分区](#5-模块分区)
- [6. 头文件单元：渐进迁移路径](#6-头文件单元渐进迁移路径)
- [7. 构建：编译顺序不再自由](#7-构建编译顺序不再自由)
- [8. 实现成熟度：GCC 13.3 实测](#8-实现成熟度gcc-133-实测)
- [9. 使用场景与迁移建议](#9-使用场景与迁移建议)
- [10. 代码示例](#10-代码示例)
- [11. 速查表](#11-速查表)

---

## 1. 概述：#include 到底有什么毛病

`#include` 就是**文本粘贴**。预处理器把头文件内容原样插进来，编译器再从头解析一遍。这个 1970 年代的设计带来四个问题：

**一是编译慢，而且是平方级的慢。** 一个头文件被 N 个 .cpp 包含，它就被解析 N 次。`#include <iostream>` 会展开出几万行代码——每个包含它的文件都要重新解析这几万行。项目越大，重复工作越多。

**二是宏无限制泄漏。** 头文件里的 `#define` 会污染之后的所有代码。Windows 的 `<windows.h>` 定义了 `min`/`max` 宏，导致 `std::min` 无法使用，这是几代 C++ 程序员的共同记忆。

**三是包含顺序会影响语义。** 同样两个头，换个包含顺序可能编不过——因为宏和声明的可见性变了。

**四是没有真正的封装。** 头文件里写的东西全部可见。想隐藏实现细节，只能靠 `namespace detail {}` 这种**君子协定**，编译器不会拦着谁去用。

模块从根上换了机制：模块接口被编译成一个**二进制中间文件（BMI）**，使用方 `import` 时直接读这个已经解析好的结构，而不是重新解析源码。

```cpp
// 老世界
#include "geometry.h"     // 文本粘贴，几千行重新解析，宏泄漏

// 新世界
import geometry;          // 读一个已编译好的二进制接口
```

| | 头文件 | 模块 |
|---|---|---|
| 处理方式 | 文本粘贴，每次重新解析 | 二进制接口，解析一次复用 |
| 宏泄漏 | 无限制传播 | 完全不传播 |
| 包含顺序 | 影响语义 | 无关 |
| 封装 | 靠 `detail::` 约定 | `export` 是编译器强制的 |
| 重复包含 | 需要 include guard | 天然幂等 |
| 编译顺序 | 任意 | 必须先编译被依赖的模块 |
| 私有实现改动 | 依赖方全部重编 | 依赖方不受影响 |

---

## 2. 模块的四种翻译单元

这是理解模块的骨架。一个模块由若干翻译单元组成，共四种：

```cpp
// (1) 主模块接口单元 —— 一个模块有且只有一个
export module geometry;

// (2) 模块接口分区 —— 可以有多个，供内部拆分用
export module geometry:shapes;

// (3) 模块实现分区 —— 可以有多个，只放实现
module geometry:impl_detail;

// (4) 模块实现单元 —— 可以有多个，模块版的 .cpp
module geometry;
```

区分要点：

| | 有 `export` 关键字 | 有冒号分区名 | 对外可见 |
|---|---|---|---|
| 主接口单元 | 是 | 否 | 是 |
| 接口分区 | 是 | 是 | 通过主接口转发 |
| 实现分区 | 否 | 是 | 否 |
| 实现单元 | 否 | 否 | 否 |

**实现单元隐式 import 了自己所属模块的主接口单元**，所以里面能直接用模块的类型，不用再写 `import`。而且在实现单元里写 `export` 是**语法错误**——它的存在意义就是"不导出"。

示例工程 [`modules_demo/`](./modules_demo/build.sh) 的结构：

```text
geometry-shapes.cppm    接口分区 geometry:shapes   —— Point / Shape / Circle / Rectangle
geometry-stats.cppm     接口分区 geometry:stats    —— sum<T> / total_area / count_larger_than
geometry.cppm           主接口单元 geometry        —— kPi / distance / describe + 转发两个分区
geometry_impl.cpp       实现单元                   —— 上述函数的定义
main.cpp                使用方                     —— import geometry;
```

!!! note "文件后缀没有标准"
    标准**没有规定**模块文件用什么后缀。GCC 不认 `.cppm`，必须加 `-x c++` 显式指定语言；Clang 认 `.cppm`；MSVC 用 `.ixx`。本示例用 `.cppm` 并在编译命令里加 `-x c++`。

---

## 3. 导出与封装

### 3.1 三种导出写法

```cpp
export module geometry;

// 写法一：逐个导出
export double distance(const Point& a, const Point& b);

// 写法二：导出整个命名空间块里的内容
export namespace geo {
    struct Point { double x, y; };
    double distance(const Point&, const Point&);
}

// 写法三：导出一组声明
export {
    void f();
    void g();
}
```

### 3.2 未导出的东西是真的看不见

这是模块相对头文件最本质的改进。没有 `export` 的声明具有**模块链接（module linkage）**：整个模块内部（含各分区、实现单元）可见，模块外部完全不可见。

```cpp
// geometry.cppm 里
namespace geo {
double square_internal(double v) { return v * v; }   // 没有 export
}
```

模块内部（`geometry_impl.cpp`）可以随便用它——`Circle::area()` 和 `distance()` 都调用了。但使用方碰它就是编译错误，实测：

```text
error: 'square_internal' is not a member of 'geo'
```

对比头文件时代：`namespace detail` 里的东西谁都能用，只是"约定"不要用。现在是**编译器强制**的。

### 3.3 宏不会跨 import 传播

示例第 5 节实测：`geometry.cppm` 的全局模块片段里 `#include <cmath>`（它定义了 `M_PI`），但 `main.cpp` 里 `M_PI` **不可见**：

```text
  M_PI 在这里不可见。geometry.cppm 的全局模块片段里 #include <cmath>，
  但宏不会随 import 传播到使用方。
```

这条性质单独就值得迁移到模块——它彻底消灭了"包含顺序影响编译结果"这一整类问题。

!!! warning "反过来也一样：模块看不见使用方的宏"
    使用方在 `import` 之前 `#define` 的宏，不会影响模块的编译结果——模块早就编译好了。所以靠宏做配置开关（`#define ENABLE_FOO` 然后包含头文件）的那套玩法，在模块世界里**完全失效**。这是迁移时最容易踩的设计问题。

---

## 4. 全局模块片段

存量代码里全是 `#include`。模块提供了**全局模块片段（global module fragment）**来兼容：

```cpp
module;                    // 全局模块片段开始，必须是文件第一行

#include <cmath>           // 只能放预处理指令
#include "legacy.h"

export module geometry;    // 模块声明，片段到此结束

// 从这里开始是模块内容
```

规则：

- `module;` 必须是文件的**第一个声明**（注释和空行不算）
- 片段里**只能放预处理指令**，不能有普通声明
- 片段里包含进来的东西**不属于这个模块**，也不会被导出
- 它们对模块内部可见，但不会传给 `import` 这个模块的使用方

这是模块化的关键过渡设施：模块内部照常用老头文件，外部完全看不到它们。

---

## 5. 模块分区

一个模块的接口很大时，全塞进一个文件不现实。分区允许把模块拆成多个文件，**但对外仍然是一个模块**。

```cpp
// geometry-shapes.cppm
export module geometry:shapes;        // 声明分区
export struct Point { double x, y; };

// geometry-stats.cppm
export module geometry:stats;
import :shapes;                       // 引用同模块的另一分区，只写冒号+名字
export double total_area(...);

// geometry.cppm（主接口单元）
export module geometry;
export import :shapes;                // 必须转发，否则外部看不见
export import :stats;
```

三条硬规则：

**一、每个接口分区都必须被主接口单元 `export import`。** 漏掉会得到实测报错：

```text
error: interface partition is not exported
```

**二、分区对外不可见。** 使用方只能 `import geometry;`，不能 `import geometry:shapes;`。

**三、分区之间引用只写冒号加名字**（`import :shapes;`），因为分区必属于同一个模块。

!!! warning "GCC 13.3 不强制第二条"
    标准规定不能从模块外部导入分区，但实测 GCC 13.3 对 `import geometry:shapes;` **不报错**。别依赖这个行为——它是编译器缺陷，不是特性。

---

## 6. 头文件单元：渐进迁移路径

把整个项目改成模块是个大工程。**头文件单元（header unit）**提供了一条不改代码的中间路线：把 `#include <vector>` 换成 `import <vector>;`。

```cpp
import <vector>;
import <iostream>;
```

构建时先把标准头预编译成 BMI：

```bash
g++ -std=c++20 -fmodules-ts -x c++-system-header vector
g++ -std=c++20 -fmodules-ts -x c++-system-header iostream
g++ -std=c++20 -fmodules-ts -Wall -Wextra header_unit_demo.cpp -o hu
```

实测可用（见 [`modules_demo/header_unit_demo.cpp`](./modules_demo/header_unit_demo.cpp.html)）。

头文件单元和命名模块的**关键差别**：

| | 命名模块 `import geometry;` | 头文件单元 `import <vector>;` |
|---|---|---|
| 宏是否传播给使用方 | 否 | **是**（它本质还是那个头） |
| 是否需要改动被导入方 | 是，要重写成模块 | 否 |
| 封装 | `export` 强制 | 无（头里所有东西都可见） |

所以头文件单元只解决"重复解析慢"这一个问题，**不解决宏泄漏和封装**。它是过渡方案，不是终点。

!!! danger "两个坑"
    第一，`-x c++-system-header` 不能和 `-fmodule-header` 同时给，否则报 `vector: No such file or directory`。
    第二，头文件单元的 BMI 和命名模块的 BMI 共用同一个 `gcm.cache/` 目录，实测**混用会导致缓存冲突和编译器内部错误**。示例工程因此把两者完全分开：主工程一律用全局模块片段 + `#include`，头文件单元单独放在另一个目录构建。

### `import std;` 呢？

`import std;`（一次导入整个标准库）是 **C++23** 的特性，需要 GCC 14+。GCC 13.3 上实测报错：

```text
std: error: failed to read compiled module: No such file or directory
```

---

## 7. 构建：编译顺序不再自由

这是模块对工程实践影响最大的一点。头文件时代，各个 .cpp **可以任意顺序、完全并行**地编译。模块时代不行了：

```text
接口分区 -> 主接口单元 -> 实现单元 / 使用方
```

因为编译 `import geometry;` 时需要读 `geometry.gcm`，那个文件必须已经存在。示例的 [`build.sh`](./modules_demo/build.sh) 把顺序写死了：

```bash
g++ $FLAGS -c -x c++ geometry-shapes.cppm -o obj/geometry-shapes.o   # 1
g++ $FLAGS -c -x c++ geometry-stats.cppm  -o obj/geometry-stats.o    # 2 依赖 1
g++ $FLAGS -c -x c++ geometry.cppm        -o obj/geometry.o          # 3 依赖 1,2
g++ $FLAGS -c geometry_impl.cpp -o obj/geometry_impl.o               # 4 依赖 3
g++ $FLAGS -c main.cpp          -o obj/main.o                        # 5 依赖 3
g++ $FLAGS obj/*.o -o app
```

**这对构建系统提出了新要求**：它必须先扫描所有源文件、提取 `export module` / `import` 语句、建出模块依赖图，才能决定编译顺序。这个"扫描"阶段在 Make 那套"文件时间戳"模型里没有位置。

现状：CMake 3.28+ 配合 Ninja 1.11+ 已经支持（`CXX_SCAN_FOR_MODULES`）。Make 基本没法自动处理，只能手写顺序。

各编译器的 BMI **互不兼容**，也不保证跨版本兼容——BMI 是构建产物，不是分发格式。你不能像分发 `.h` + `.a` 那样分发 `.gcm`。

---

## 8. 实现成熟度：GCC 13.3 实测

写这篇教程时，为了让示例工程能跑起来，我在 GCC 13.3 上撞到了**五个不同的缺陷**。这些不是理论风险，是每一条都实际拦住了我：

### 缺陷 1：跨分区使用 `= default` 虚析构函数 → 编译器崩溃

最小复现：

```cpp
// m:a
export module m:a;
export struct Base { virtual ~Base() = default; virtual int f() const = 0; };

// m:b
export module m:b;
import :a;
export int use(const Base& b) { return b.f(); }
```

```text
b.cppm: In destructor 'constexpr Base@m:a::~Base()':
internal compiler error: Segmentation fault
```

**绕法**：改成用户提供的空实现 `virtual ~Base() {}`。

### 缺陷 2：分区的全局模块片段里 `#include <memory>` → 编译器崩溃

`<memory>` 会拖进 `<ostream>`，编译器在实例化被模块化的 locale 模板时崩溃：

```text
/usr/include/c++/13/bits/locale_classes.tcc:200:60:
internal compiler error: in tsubst_copy, at cp/pt.cc:17327
```

**关键区别**：同样的 `#include <memory>` 放在**主接口单元**的全局模块片段里完全正常，只有放在**分区**里才崩。

**绕法**：分区里不要包含重型标准库头。示例把 `std::unique_ptr<Shape>` 的接口改成了 `const Shape*`。

### 缺陷 3：`std::string` 在模块接口中完全不可用

这是最严重的一个。我做了一组对照实验，测每种类型能否穿过模块边界：

| 模块接口中的类型 | 编译 | 运行 |
|---|---|---|
| 内置类型 `int` / `double` | 通过 | 正常 |
| `const char*` | 通过 | 正常 |
| `std::vector<int>` | 通过 | 正常 |
| `std::span` | 通过 | 正常 |
| **`std::string` 作参数** | **编译器内部错误** | — |
| **`std::string` 作返回值** | 通过 | **运行时段错误** |

`std::string` 作返回值那个尤其危险——**编译链接全过，运行时才崩**。GDB 回溯：

```text
#0  std::__cxx11::basic_string<...>::_M_data() const ()
#3  std::__cxx11::basic_string<...>::~basic_string() ()
#4  geo::describe@geometry[abi:cxx11](geo::Shape@geometry const&) ()
#5  main ()
```

注意符号名里的 `@geometry` 和 `[abi:cxx11]`——`std::string` 被错误地"模块化"了，两侧对同一个类型的认知不一致，析构时炸掉。

作参数时的报错：

```text
/usr/include/c++/13/bits/allocator.h:193:39:
internal compiler error: in make_decl_rtl, at varasm.cc:1442
```

**绕法**：模块接口里不要出现 `std::string`。示例全部改用 `const char*`，`describe()` 改成往调用方给的缓冲区写。

### 缺陷 4：使用方 `import` 写在 `#include` 之前 → 大量重定义错误

```cpp
import geometry;        // 先 import
#include <iostream>     // 再 include —— 出错
```

```text
/usr/include/c++/13/type_traits:893:26: error: redefinition of default argument for 'class _Up'
/usr/include/c++/13/type_traits:949:40: error: redeclaration of 'typedef ... std::__is_destructible_impl<_Tp>::type'
```

模块 BMI 里已经带有"模块化的"标准库声明，之后再文本包含同一批头就冲突。

**绕法**：`#include` 一律写在 `import` **之前**。

### 缺陷 5：头文件单元与命名模块共用 `gcm.cache` → 缓存冲突

同一目录下先用 `-x c++-system-header` 建了头文件单元的 BMI，再编译带分区的命名模块，会得到：

```text
geometry:stats: error: failed to read compiled module: Bad import dependency
```

**绕法**：两者分目录构建。

### 另外：标准规则未被强制

标准禁止从模块外部 `import geometry:shapes;`，实测 GCC 13.3 **不报错**。写出不可移植的代码而编译器不提醒。

### 各编译器现状（2026 年）

| 编译器 | 命名模块 | 分区 | 头文件单元 | `import std;` |
|--------|---------|------|-----------|--------------|
| MSVC 19.3x+ | 较完整 | 支持 | 支持 | 支持 |
| Clang 16+ | 较完整 | 支持 | 部分 | Clang 18+ |
| GCC 13 | 基本可用但缺陷多（见上） | 有崩溃 | 可用但易冲突 | 否（需 GCC 14+） |

**一句话结论**：模块的设计是对的，但 GCC 13 上的实现还不能用于生产。新项目想用模块，优先考虑 MSVC 或较新的 Clang；GCC 建议等 14/15。

---

## 9. 使用场景与迁移建议

### 什么时候值得上模块

- **新项目、且工具链可控**（能锁定 MSVC 或 Clang 17+，构建系统用 CMake 3.28+ / Ninja）
- **编译时间已经是主要痛点**，且头文件解析占大头
- **需要真正的封装**，`detail::` 约定已经压不住了

### 什么时候先别动

- 需要支持多种编译器 / 较老的工具链
- 构建系统是 Make 或自研脚本
- 库要对外分发（BMI 不能分发，你仍然得提供头文件）
- 大量依赖"宏配置开关"的设计（模块里彻底失效）

### 渐进迁移的顺序

1. **先上头文件单元**：`#include <vector>` → `import <vector>;`，改动最小，先拿到编译提速
2. **叶子模块先行**：从没有内部依赖的底层库开始改成命名模块
3. **保留头文件外壳**：对外仍提供 `.h`（内部 `#include` 或转发），让下游可以慢慢迁
4. **最后处理宏配置**：把 `#define` 开关改成模板参数、运行时配置或构建系统选项

### 一个现实的提醒

模块**不会**自动让编译变快。收益来自"接口只解析一次"，但代价是构建的并行度下降（有了顺序依赖）和 BMI 的读写开销。项目结构不合理时，改模块可能反而更慢。上之前先测量。

---

## 10. 代码示例

完整多文件工程见 [`modules_demo/`](./modules_demo/build.sh)：

```bash
cd modules_demo
./build.sh && ./app
```

包含：两个接口分区（`geometry:shapes` / `geometry:stats`）、一个主接口单元、一个实现单元、一个使用方，演示导出/未导出、分区转发、全局模块片段、宏不泄漏。

头文件单元示例（**必须在独立目录构建**，见缺陷 5）：

```bash
mkdir -p /tmp/hu && cp modules_demo/header_unit_demo.cpp /tmp/hu && cd /tmp/hu
g++ -std=c++20 -fmodules-ts -x c++-system-header vector
g++ -std=c++20 -fmodules-ts -x c++-system-header iostream
g++ -std=c++20 -fmodules-ts -x c++-system-header numeric
g++ -std=c++20 -fmodules-ts -Wall -Wextra header_unit_demo.cpp -o hu && ./hu
```

---

## 11. 速查表

**四种翻译单元**

```cpp
export module m;        // 主接口单元（唯一）
export module m:part;   // 接口分区（要被主接口 export import）
module m:impl;          // 实现分区
module m;               // 实现单元（隐式 import m）
```

**导出**

```cpp
export int f();                      // 单个
export namespace ns { ... }          // 整个命名空间块
export { void f(); void g(); }       // 一组
export import :part;                 // 转发分区
export import other_module;          // 转发另一个模块
```

**全局模块片段**

```cpp
module;              // 必须是第一行
#include <cmath>     // 只能放预处理指令
export module m;     // 片段到此结束
```

**GCC 编译命令**

```bash
g++ -std=c++20 -fmodules-ts -c -x c++ iface.cppm -o iface.o   # 接口单元要 -x c++
g++ -std=c++20 -fmodules-ts -c impl.cpp -o impl.o
g++ -std=c++20 -fmodules-ts -x c++-system-header vector       # 头文件单元
```

**GCC 13.3 避坑清单**

| 别这么写 | 改成 | 否则 |
|---------|------|------|
| 分区里 `virtual ~T() = default;` | `virtual ~T() {}` | 编译器崩溃 |
| 分区 GMF 里 `#include <memory>` | 挪到主接口单元 | 编译器崩溃 |
| 接口里用 `std::string` | 用 `const char*` | 崩溃或 ICE |
| `import` 写在 `#include` 前 | `#include` 在前 | 一片重定义错误 |
| 头文件单元和命名模块同目录 | 分目录构建 | BMI 缓存冲突 |
| 依赖 `import m:part;` 被拦截 | 自己遵守规则 | GCC 不报错但不可移植 |

**与其他 C++20 特性的关系**

- 模块导出的模板可以用[概念](./cpp20_concepts_tutorial.md)约束，约束会一起进 BMI
- 模块和[协程](./cpp20_coroutines_tutorial.md)、[范围库](./cpp20_ranges_tutorial.md)正交，可以自由组合
- `import std;` 是 C++23 的特性，不属于 C++20
