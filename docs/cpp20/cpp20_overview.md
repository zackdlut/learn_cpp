# C++20 新特性总览

> C++20 是继 C++11 之后最大的一次改动。C++17 立项时被砍掉的四大特性——**模块、概念、协程、范围**——在这一版全部落地，合称 "The Big Four"。它们不是语法糖，而是分别改变了 C++ 的**编译模型、模板写法、异步写法和算法写法**。再加上 `std::format`、`<=>`、日历时区、`span`、`jthread` 这一批库特性，C++20 之后的代码和 C++17 已经不太像同一门语言了。

## 目录

- [本系列文档](#本系列文档)
- [1. C++20 是什么](#1-c20-是什么)
- [2. The Big Four](#2-the-big-four)
- [3. 其余的语言特性](#3-其余的语言特性)
- [4. 新的标准库特性](#4-新的标准库特性)
- [5. 编译器支持与编译选项](#5-编译器支持与编译选项)
- [6. 破坏性改动](#6-破坏性改动)
- [7. 从 C++17 迁移到 C++20 的检查清单](#7-从-c17-迁移到-c20-的检查清单)
- [8. 学习路径建议](#8-学习路径建议)
- [9. 全特性速查索引](#9-全特性速查索引)

---

## 本系列文档

| 文档 | 覆盖的特性 |
|------|-----------|
| [概念 Concepts](./cpp20_concepts_tutorial.md) | `concept`、`requires` 表达式与子句、约束偏序、标准概念库、报错信息实测对比 |
| [范围 Ranges](./cpp20_ranges_tutorial.md) | 范围算法、投影、视图与管道、惰性求值、所有权模型、悬垂保护、五个陷阱 |
| [协程 Coroutines](./cpp20_coroutines_tutorial.md) | `co_await`/`co_yield`/`co_return`、`promise_type`、awaiter 协议、Generator、Task、对称转移 |
| [模块 Modules](./cpp20_modules_tutorial.md) | 四种翻译单元、`export`、全局模块片段、模块分区、头文件单元、构建顺序、GCC 实现成熟度 |
| [核心语言](./cpp20_core_language_tutorial.md) | 指定初始化器、`<=>`、`constexpr` 扩展、`consteval`/`constinit`、新属性、`using enum`、lambda 变化 |
| [format 与日历时区](./cpp20_format_chrono_tutorial.md) | `std::format`/`vformat`、格式说明符、自定义 `formatter`、日历类型、时区换算 |
| [标准库其他](./cpp20_stdlib_tutorial.md) | `span`、`source_location`、`<bit>`、`<numbers>`、`jthread`、`latch`/`barrier`/`semaphore`、`atomic` 扩展、特性测试宏 |

每篇都配有可编译运行的 `*_demo.cpp`，全部在 `g++ 13.3` 下以 `-std=c++20 -Wall -Wextra` 零警告通过，文档里的输出和性能数字都是实测结果。协程和标准库两篇的示例另外通过了 ASan/UBSan 检查。

---

## 1. C++20 是什么

### 1.1 时间线

| 时间 | 事件 |
|------|------|
| 2016.6 | 奥卢会议——概念被投票**移出 C++17** |
| 2017.12 | C++17 发布，四大特性一个没进 |
| 2017.11 | 概念的精简版（去掉了 concepts-lite 的部分设计）合入 C++20 草案 |
| 2019.2 | 科纳会议——**模块和协程同时合入**，C++20 的内容基本定型 |
| 2020.2 | 布拉格会议——特性冻结 |
| 2020.12 | **C++20 正式发布**（ISO/IEC 14882:2020） |
| 2023.4 | GCC 13 发布，`<format>` 到位，libstdc++ 的 C++20 基本补齐 |

从 2016 年被砍到 2020 年落地，四大特性走了四年。这也解释了为什么它们的**实现成熟度差异极大**——概念和范围在 GCC 10 就能用了，模块到今天仍然是半成品。

### 1.2 C++20 改变了什么

**主线一：模板终于有了"接口"。** C++ 的模板从 1990 年代起就是"鸭子类型 + 编译失败时给你 300 行错误"。概念让约束能写进签名，编译器能在**调用点**就报错，而不是在模板内部第 5 层实例化时报错。

**主线二：算法从"迭代器对"变成"范围"。** `std::sort(v.begin(), v.end())` 这种写法存在了 20 年，代价是无法组合。范围库让算法可以用管道串起来，且中间不产生临时容器。

**主线三：异步代码可以顺序地写。** 协程把"回调地狱"或"状态机"变回普通的顺序控制流，编译器负责把函数切成状态机。

**主线四：编译模型第一次有了 `#include` 之外的选项。** 模块用二进制接口取代文本包含，理论上能根治头文件的编译速度和宏污染问题——但注意是"理论上"，见[实现成熟度](#54-modules-的现状要单独说)。

**主线五：编译期计算继续扩张。** `constexpr` 现在能用 `new`、`try`、虚函数、`dynamic_cast`；`consteval` 强制编译期求值；一大批标准库容器和算法变成 `constexpr`。

### 1.3 和 C++17 的体量对比

| | C++17 | C++20 |
|---|---|---|
| 定位 | "本来该是 major，结果成了中版本" | **真正的 major 版本** |
| 语言范式 | 未变 | 模板、异步、编译模型全变 |
| 学习曲线 | 看例子就能用 | Big Four 每个都要理解原理 |
| 编译器支持 | GCC 9 起完整 | GCC 13 起基本完整，模块至今不完整 |
| 破坏性 | 大（移除 `auto_ptr` 等） | 中（主要是 `<=>` 和 `char8_t` 引起的） |

---

## 2. The Big Four

### 2.1 概念（Concepts）

**问题**：C++17 里给模板加约束只能用 SFINAE，写法晦涩、错误信息灾难性。

```cpp
// C++17：看懂这行需要一点功力
template <typename T,
          typename = std::enable_if_t<std::is_integral_v<T>>>
T twice(T x) { return x * 2; }
```

**C++20**：

```cpp
template <std::integral T>
T twice(T x) { return x * 2; }

// 或者更短
auto twice(std::integral auto x) { return x * 2; }
```

三件事变了：

1. **约束写进了签名**，是接口的一部分，能出现在文档里。
2. **错误报在调用点**。实测传 `double` 进去，GCC 直接说 `constraints not satisfied` 并指出是 `std::integral` 不满足，而 SFINAE 版本会给出一大段 "no matching function" 加候选列表。
3. **重载可以按约束的强弱排序**（约束偏序）。`std::sortable` 比 `std::forward_iterator` 更严格，编译器会自动挑更特化的那个，不需要 tag dispatch。

四种等价写法（`requires` 子句、约束模板参数、缩写函数模板、尾置 `requires`）和 `requires` 表达式的四类要求，详见[概念教程](./cpp20_concepts_tutorial.md)。

### 2.2 范围（Ranges）

**问题**：迭代器对有三宗罪——啰嗦、无法组合、容易配错（`std::sort(v1.begin(), v2.end())` 能编译）。

```cpp
// C++17：想"取偶数、平方、前 3 个"，要么三次循环加临时容器，要么手写一个循环
std::vector<int> evens;
std::copy_if(v.begin(), v.end(), std::back_inserter(evens), is_even);
std::vector<int> squared;
std::transform(evens.begin(), evens.end(), std::back_inserter(squared), square);
squared.resize(3);
```

**C++20**：

```cpp
auto result = v | std::views::filter(is_even)
                | std::views::transform(square)
                | std::views::take(3);
```

关键在于**惰性求值**：视图不产生任何中间容器，元素是被"拉"过管道的。demo 里实测，对 20 个元素的数据取前 3 个符合条件的结果，`filter` 只被调用了 9 次、`transform` 只被调用了 3 次，而不是各 20 次。

代价是视图有自己的一套所有权和失效规则（`ref_view` vs `owning_view`、`filter_view::begin()` 的缓存、悬垂保护），有五个必须知道的陷阱，详见[范围教程](./cpp20_ranges_tutorial.md)。

### 2.3 协程（Coroutines）

**问题**：异步代码要么写成回调（嵌套地狱、错误处理割裂），要么手写状态机（把一个顺序流程拆成一堆 `enum State`）。

**C++20**：函数体里出现 `co_await`、`co_yield` 或 `co_return` 中任意一个，这个函数就是协程，编译器负责把它切成状态机。

```cpp
Generator<int> fib() {
    int a = 0, b = 1;
    while (true) {
        co_yield a;                // 挂起，把 a 交出去，下次从这里继续
        std::tie(a, b) = std::make_pair(b, a + b);
    }
}

for (int x : fib()) { /* 无限序列，按需取 */ }
```

C++20 的协程是**无栈**的（状态存在堆上的一个帧里，不是独立的栈），所以开销比线程小几个数量级。

最需要注意的是：**C++20 只给了协程的语言机制，没给库。** 标准库里没有 `Generator`（C++23 才有 `std::generator`）、没有 `Task`、没有调度器。你必须自己写 `promise_type`——demo 里完整实现了 Generator 和带对称转移的 Task。这是 Big Four 里学习成本最高的一个，详见[协程教程](./cpp20_coroutines_tutorial.md)。

### 2.4 模块（Modules）

**问题**：`#include` 是**文本复制**。后果是编译慢（同一个头被 N 个 cpp 各自解析一遍）、宏会泄漏进来、包含顺序会影响语义、`private` 之外没有真正的封装边界。

**C++20**：

```cpp
// math.cppm —— 模块接口单元
export module math;

export int add(int a, int b);      // 导出
int helper();                      // 不导出，外部完全看不见（模块链接）
```

```cpp
// main.cpp
import math;                       // 不是文本复制，是读二进制接口
```

四种翻译单元（主接口单元、接口分区、实现分区、实现单元）、全局模块片段、头文件单元的完整说明见[模块教程](./cpp20_modules_tutorial.md)。

!!! warning "模块是 Big Four 里唯一还不能放心用的"
    GCC 13.3 上实测踩到五个坑，其中三个是**编译器内部错误（ICE）**，包括在模块接口里用 `std::string`、在分区里 `= default` 一个虚析构函数。构建系统的支持也不成熟（模块要求拓扑序编译，CMake 的支持到 3.28 才实用）。详见[实现成熟度实测](./cpp20_modules_tutorial.md#8-实现成熟度gcc-133-实测)。

---

## 3. 其余的语言特性

### 3.1 指定初始化器

```cpp
struct Config { int port; bool verbose; std::string host; };
Config c{.port = 8080, .verbose = true};    // host 值初始化为空串
```

聚合初始化终于能标出字段名，读代码时不用数第几个参数。相比 C99 的版本有**三条限制**：必须按声明顺序、不能跳着乱序、不能和位置初始化混用、不支持数组下标形式 `[2] = x`。

```text
error: designator order for field 'P::x' does not match declaration order in 'P'
error: either all initializer clauses should be designated or none of them should be
```

详见[核心语言](./cpp20_core_language_tutorial.md#1-指定初始化器)。

### 3.2 三路比较运算符 `<=>`

```cpp
struct Version {
    int major, minor, patch;
    auto operator<=>(const Version&) const = default;   // 一行，六个比较运算符全有了
};
```

C++17 要写 `==`、`!=`、`<`、`>`、`<=`、`>=` 六个（且很容易写出不一致的语义）。`<=>` 一个默认实现就够，编译器按成员声明顺序做字典序比较。

返回三种**比较类别**之一：

| 类别 | 含义 | 例子 |
|------|------|------|
| `strong_ordering` | 等价即可替换 | 整数、字符串 |
| `weak_ordering` | 等价但不可替换 | 忽略大小写的字符串 |
| `partial_ordering` | 可能不可比 | 浮点（NaN 和谁都不可比） |

详见[核心语言](./cpp20_core_language_tutorial.md#2-三路比较运算符)。

### 3.3 constexpr 的大幅放宽

C++20 起，`constexpr` 函数里可以用：

- **`new` / `delete`**（但编译期分配的必须在编译期释放）
- **`try` / `catch`**（编译期求值时不能真的抛）
- **虚函数调用**
- **`dynamic_cast` 和 `typeid`**
- **改变 union 的活跃成员**
- **未初始化的局部变量**

配合 `constexpr` 化的 `std::vector` 和 `std::string`（GCC 12 起），编译期可以做真正的容器操作：

```cpp
constexpr auto sorted = []{
    std::array<int, 5> a{5, 3, 1, 4, 2};
    std::sort(a.begin(), a.end());     // <algorithm> 几乎全部 constexpr 化
    return a;
}();
static_assert(sorted[0] == 1);
```

### 3.4 consteval 与 constinit

两个新关键字，都是在补 `constexpr` 语义模糊的洞：

| 关键字 | 保证 | 解决的问题 |
|--------|------|-----------|
| `constexpr` | **可以**编译期求值 | —— |
| `consteval` | **必须**编译期求值，否则编译错误 | `constexpr` 函数可能静默退化到运行期 |
| `constinit` | **必须**静态初始化，但值仍可修改 | 静态初始化顺序问题（SIOF） |

```cpp
consteval int square(int x) { return x * x; }
constexpr int a = square(5);     // OK
int rt = read();
int b = square(rt);              // error: 'rt' is not a constant expression
```

`constinit` 常被误解——它**不是** `const`。它保证的是"这个变量在编译期完成初始化，不会有运行期的动态初始化"，但初始化之后照样可以改。`std::format` 的编译期格式串检查就是靠 `consteval` 实现的。

### 3.5 新的标准属性

```cpp
struct S {
    [[no_unique_address]] Empty e;   // 空成员不再占地方
    int value;
};

if (ptr) [[likely]]   { /* 热路径 */ }
else     [[unlikely]] { /* 冷路径 */ }

[[nodiscard("忽略返回值会导致资源泄漏")]] Handle acquire();
```

`[[no_unique_address]]` 是把"空基类优化（EBO）"从**继承**扩展到了**成员**——以前为了让空的分配器/比较器不占空间，标准库只能让容器去继承它们（`_Vector_base` 那套繁琐设计的由来）。实测加上属性后结构体从 16 字节降到 8 字节。

### 3.6 using enum

```cpp
switch (c) {
    using enum Color;      // 作用域限于这个 switch
    case Red:   return "红";
    case Green: return "绿";
}
```

`enum class` 的类型安全是好事，但每处都写 `Color::Red` 很啰嗦。`using enum` 在受限的作用域里把枚举项引进来，兼顾两者。

### 3.7 lambda 的变化

!!! note "`[*this]` 其实是 C++17"
    不少资料（包括一些教材）把 `[*this]` 按值捕获列在 C++20 下，这是错的——它是 **C++17** 的特性（P0018R3）。C++20 在 lambda 上真正加的是下面四条。

1. **模板 lambda**：`[]<typename T>(std::vector<T> v){}`，终于能拿到类型本身
2. **无状态 lambda 可默认构造**：`std::set<int, decltype(cmp)> s;` 不用再传实例
3. **初始化捕获里展开参数包**：`[...xs = args]{}`
4. **`[=]` 隐式捕获 `this` 被弃用**：这是异步回调里最常见的悬垂来源，现在会警告，要显式写 `[=, this]` 或 `[*this]`

### 3.8 其他小扩展

| 改动 | 说明 |
|------|------|
| 范围 for 支持初始化语句 | `for (auto v = make(); auto& x : v)`，修掉了临时对象悬垂 |
| `char8_t` | UTF-8 有了独立类型，`u8""` 字面量类型改变（**破坏性**） |
| `explicit(bool)` | 条件性 explicit，写包装类型时刚需 |
| 类类型作非类型模板参数 | `template <MyStruct S>`，需要是字面类型 |
| 聚合类支持 CTAD | `Point p{1, 2}` 能推导模板参数 |
| 别名模板支持 CTAD | C++17 的遗留缺口 |
| `__VA_OPT__` | 变参宏里处理"零个参数"的标准方案 |
| 嵌套 `inline` 命名空间 | `namespace a::inline b::c {}` |
| 位域可以有默认成员初始化器 | `int x : 4 = 3;` |
| 有符号整数确定为补码 | 移位等操作的 UB 减少 |
| 弃用 `volatile` 的部分用法 | 复合赋值、`++` 等 |
| 弃用下标里的逗号运算符 | 为 C++23 的多维下标让路 |

---

## 4. 新的标准库特性

### 4.1 std::format

```cpp
std::format("{:>10.3f}", 3.14159);       // "     3.142"
std::format("{0} {1} {0}", "a", "b");    // 位置参数
std::format("{:#010x}", 255);            // "0x000000ff"
```

同时拿到 printf 的简洁和 iostream 的类型安全，还多了两样：**格式串在编译期检查**（靠 `consteval`），以及**没有粘滞状态**（`std::hex` 会一直生效，`{:x}` 只影响这一个替换域）。

```text
error: call to non-'constexpr' function 'void std::__format::__failed_to_parse_format_spec()'
```

这就是把 `{:d}` 用在字符串上时的编译期报错。运行期才知道格式串的场合用 `std::vformat`，它会抛 `format_error` 而不是 UB。

### 4.2 日历和时区

```cpp
auto ymd = 2026y / July / 31;
auto last_friday = 2026y / July / Friday[std::chrono::last];
std::chrono::zoned_time meeting{"Asia/Shanghai", local_time};
std::cout << std::format("{:%F %T %Z}", meeting);
```

C++11 的 chrono 只有时长和时间点，"2026 年 7 月最后一个星期五"这种问题得引第三方库。C++20 补齐了日历类型、时区数据库和 chrono 类型的 `format` 支持。

!!! warning "两个实践问题"
    直接格式化 `system_clock::now()` 会输出 9 位小数，要先 `floor<seconds>`。另外时区功能依赖系统的 tzdata，容器镜像里经常没装，`current_zone()` 会抛异常。

### 4.3 span

```cpp
int sum(std::span<const int> s);    // C 数组、vector、array 都能传
```

取代 `(T* ptr, size_t len)` 这个用了几十年、极易配错的二元组。它是视图，不拥有数据，且是 `borrowed_range` 可以安全进 ranges 管道。

### 4.4 source_location

```cpp
void log(std::string_view msg,
         std::source_location loc = std::source_location::current());
```

默认实参在**调用点**求值，所以拿到的是调用者的位置——这正是 `__FILE__`/`__LINE__` 必须写成宏的原因，现在不用宏了。还多了宏没有的 `column()` 和标准的 `function_name()`。

### 4.5 数学常数

```cpp
std::numbers::pi          // double
std::numbers::pi_v<float> // 变量模板，按精度取
```

取代非标准的 `M_PI`（POSIX 的东西，MSVC 上要 `#define _USE_MATH_DEFINES`，而且只有 double 精度）。

### 4.6 位操作与 bit_cast

```cpp
std::popcount(x)        std::bit_width(x)      std::has_single_bit(x)
std::bit_ceil(x)        std::rotl(x, n)        std::endian::native
std::bit_cast<std::uint32_t>(1.0f)             // 合法的类型双关，且 constexpr
```

这些 CPU 早有单指令、编译器早有内建函数，C++20 只是把它们标准化。`bit_cast` 尤其重要：C++17 里做类型双关的三种写法（union、`reinterpret_cast`、`memcpy`）分别是 UB、违反严格别名、不能用于 `constexpr`。

### 4.7 atomic 的扩展

| 扩展 | 价值 |
|------|------|
| `atomic::wait` / `notify` | 轻量线程通知，不用配 mutex，底层走 futex |
| `std::atomic_ref<T>` | 对**已有的普通对象**临时施加原子语义，数组不用整个变成 `vector<atomic<int>>` |
| 浮点 `fetch_add` | 并行归约求和不用再写 CAS 循环 |
| `std::atomic<std::shared_ptr<T>>` | 取代易用错的 `atomic_load(&sp)` 自由函数（已弃用） |
| `atomic_flag::test()` | 以前只能 `test_and_set`，看一眼都做不到 |

`atomic_ref` 是其中最有实用价值的：并行数值计算里，数组本身要能整块传给 BLAS、能 `memcpy` 到 GPU，只在归约的几行里套一层原子语义。

### 4.8 等待多个线程：latch 和 barrier

| 原语 | 特点 | 典型场景 |
|------|------|---------|
| `std::latch` | 一次性倒计时，归零后永久打开 | 性能测试的起跑线、等 N 个初始化完成 |
| `std::barrier` | 可重复使用，每轮到齐后执行完成函数 | 迭代式并行计算、帧同步 |
| `std::counting_semaphore` | 许可计数，**可跨线程 acquire/release** | 连接池、限流、事件通知 |
| `std::jthread` | 析构自动 `request_stop` + `join` | **默认取代 `std::thread`** |

barrier 的完成函数执行时机很特别：所有线程都到齐、但都还没被放行，此时**保证没有数据竞争**，适合做汇总或交换缓冲区。

### 4.9 特性测试宏

```cpp
#include <version>
#if defined(__cpp_lib_format) && __cpp_lib_format >= 201907L
```

C++20 时代这个特别重要，因为**编译器对 C++20 的支持是逐特性推进的**——GCC 13 声称支持 C++20，但模块要加 `-fmodules-ts`。检查 `__cplusplus == 202002L` 完全不能说明问题。

### 4.10 一批小扩展

| 分类 | 新增 |
|------|------|
| 字符串 | `starts_with` / `ends_with` |
| 容器 | `contains()`、统一的 `std::erase` / `erase_if`、`to_array` |
| 迭代器 | `std::ssize`（有符号长度，避免无符号回绕） |
| 数值 | `midpoint`（不溢出）、`lerp`（保证 t=1 时精确） |
| 算法 | `shift_left` / `shift_right`、几乎全部 `constexpr` 化 |
| IO | `std::osyncstream`（多线程输出不交错） |
| 智能指针 | `make_shared<T[]>`、`make_unique_for_overwrite` |
| 比较 | `std::cmp_less` 等安全整数比较（避免有符号/无符号陷阱） |
| 内存 | `std::assume_aligned` |
| 函数 | `std::bind_front` |

---

## 5. 编译器支持与编译选项

### 5.1 整体情况

| 编译器 | C++20 基本可用 | 备注 |
|--------|--------------|------|
| GCC | **13** | 10 起有概念/范围/协程；13 补上 `<format>` 和时区；模块至今 partial |
| Clang | **17** | libc++ 长期落后于编译器本身，见下表 |
| MSVC | **19.29 (VS 2019 16.10)** | C++20 支持最完整的一家，模块也最可用 |

!!! warning "Clang 的坑：编译器和标准库要分开看"
    Clang 的**语言特性**跟得很快，但 **libc++** 在 C++20 库特性上落后了好几年。如果用 Clang + libstdc++ 组合，情况会好很多。

### 5.2 关键特性的最低版本

数据来自 [cppreference 编译器支持表](https://en.cppreference.com/w/cpp/compiler_support/20)。

**语言特性**

| 特性 | GCC | Clang | MSVC |
|------|-----|-------|------|
| 概念 | 10 | 10 | 19.30（19.23 partial） |
| 协程 | 10 | 17（8 partial） | 19.28 |
| 模块 | 11 partial | 8 partial | 19.28 |
| 指定初始化器 | 8 | 10 | 19.21 |
| `<=>` | 10 | 10 | 19.20 |
| `consteval` | 11（10 partial） | 17（11 partial） | 19.29 |
| `constinit` | 10 | 10 | 19.29 |
| `using enum` | 11 | 13 | 19.24 |
| `[[no_unique_address]]` | 9 | 9 | 19.28* |
| `[[likely]]` / `[[unlikely]]` | 9 | 12 | 19.26 |
| `constexpr` 虚函数 | 9 | 9 | 19.28 |
| `constexpr` 动态分配 | 10 | 10 | 19.28 |

\* MSVC 因 ABI 兼容原因，标准的 `[[no_unique_address]]` 不生效，要用 `[[msvc::no_unique_address]]`。

**库特性**

| 特性 | GCC libstdc++ | Clang libc++ | MSVC STL |
|------|--------------|-------------|----------|
| 范围 | 10 | 15 | 19.29 |
| `std::format` | **13** | 17 | 19.29 |
| 日历与时区 | 13 partial / **14 完整** | 19 partial | 19.29 |
| `span` | 10 | 7 | 19.26 |
| `source_location` | 11 | 16 | 19.29 |
| 数学常数 | 10 | 11 | 19.25 |
| 位操作 | 9 | 9 | 19.25 |
| `bit_cast` | 11 | 14 | 19.27 |
| `jthread` / `stop_token` | 10 | **20** | 19.28 |
| `latch`/`barrier`/`semaphore`/atomic wait | 11 | 11 | 19.28 |
| `atomic_ref` | 10 | **19** | 19.28 |
| 浮点 atomic | 10 | 18 | 19.22 |
| `osyncstream` | 11 | 18 | 19.29 |
| `constexpr` vector / string | 12 | 15 | 19.30 |
| `atomic<shared_ptr>` | 12 | 未实现 | 19.27 |

粗体的几项说明了 libc++ 的滞后程度：`jthread` 要等到 **Clang 20**，`atomic_ref` 要 Clang 19。

### 5.3 常用编译选项

```bash
# 基本
g++ -std=c++20 -Wall -Wextra main.cpp -o main

# 本仓库示例统一用的选项（并发相关的加 -pthread）
g++ -std=c++20 -Wall -Wextra -pthread docs/cpp20/cpp20_stdlib_demo.cpp -o /tmp/demo

# 模块（GCC 必须显式开启）
g++ -std=c++20 -fmodules-ts -x c++ math.cppm -c

# 预编译标准库头文件单元
g++ -std=c++20 -fmodules-ts -x c++-system-header vector

# 协程在 GCC 10 上还需要单独开关（GCC 11+ 不用）
g++ -std=c++20 -fcoroutines main.cpp
```

### 5.4 Modules 的现状要单独说

这是 Big Four 里唯一**不建议现在投入生产**的。在 GCC 13.3 上实测踩到的坑：

| 现象 | 原因 | 绕法 |
|------|------|------|
| 接口里用 `std::string` 参数/返回值 | ICE 或运行期段错误 | 导出签名改用 `const char*` |
| 分区里 `virtual ~T() = default` | ICE（段错误） | 写成 `virtual ~T() {}` |
| 分区的 GMF 里 `#include <memory>` | ICE（locale 模板被错误地附加到模块） | 挪到主接口单元的 GMF |
| 消费者把 `#include` 写在 `import` 之后 | `redefinition of default argument` | 所有 `#include` 必须在 `import` 之前 |
| 从模块外直接 `import mod:part;` | 标准规定应该失败，GCC 不报错 | 靠自觉 |

加上构建系统的问题（模块要求按依赖拓扑序编译，CMake 到 3.28 才有实用支持，且需要 Ninja 1.11+），现阶段的合理策略是：**了解原理、小范围试验、用头文件单元做渐进迁移，但主力代码继续用 `#include`。**

---

## 6. 破坏性改动

C++20 的破坏性比 C++17 小，但有几处会真的编译不过或行为改变：

| 改动 | 影响 | 怎么改 |
|------|------|-------|
| **`char8_t` 是独立类型** | `u8"..."` 类型从 `const char*` 变成 `const char8_t*`，赋值给 `std::string` 编译失败 | `reinterpret_cast` 或改用普通字符串字面量 |
| **`<=>` 引起的重载歧义** | 定义了 `operator==` 和 `operator<` 的老类型，可能因为新的重写候选规则产生歧义 | 补齐或用 `<=>` 重写 |
| **`a == b` 会尝试 `b == a`** | 新增的"重写候选"规则，可能选到意外的重载 | 检查非对称的 `operator==` |
| `[=]` 隐式捕获 `this` 被弃用 | 警告（`-Wdeprecated`） | 改成 `[=, this]` 或 `[*this]` |
| 下标里的逗号运算符弃用 | 警告 | `a[(i, j)]` 加括号 |
| `volatile` 的复合赋值/自增弃用 | 警告 | 拆成读-改-写 |
| 移除 `std::is_pod` | 编译错误（弃用） | 用 `is_trivial` + `is_standard_layout` |
| 移除 `std::result_of` | C++17 已弃用，C++20 移除 | 用 `std::invoke_result_t` |
| 移除 `std::raw_storage_iterator`、`get_temporary_buffer` | 编译错误 | 用分配器或 `uninitialized_*` 系列 |
| `atomic_load(&shared_ptr)` 系列弃用 | 警告 | 用 `std::atomic<std::shared_ptr<T>>` |
| `ATOMIC_FLAG_INIT` 弃用 | 警告 | 直接默认构造 |
| 数组比较 `arr1 == arr2` 弃用 | 警告（比的是地址，几乎总是 bug） | 用 `std::equal` |
| 聚合体不能有用户声明的构造函数 | 更严格（C++17 是"用户提供的"） | 删掉 `= delete` 的构造函数或改设计 |

`char8_t` 是最容易撞上的一个——任何用 `u8""` 字面量的代码都要改。

---

## 7. 从 C++17 迁移到 C++20 的检查清单

### 模板层面

| 看到这样的 C++17 代码 | 换成 C++20 |
|---------------------|-----------|
| `std::enable_if_t<...>` 做约束 | `requires` 子句或概念 |
| `void_t` + 偏特化探测成员 | `requires { t.member(); }` |
| tag dispatch 选重载 | 概念 + 约束偏序 |
| `static_assert(is_integral_v<T>)` 在函数体里 | `template <std::integral T>`（错误报在调用点） |
| `typename std::iterator_traits<It>::value_type` | `std::iter_value_t<It>` |
| 手写 SFINAE 检测可调用性 | `std::invocable<F, Args...>` |

### 算法层面

| 看到这样的 C++17 代码 | 换成 C++20 |
|---------------------|-----------|
| `std::sort(v.begin(), v.end())` | `std::ranges::sort(v)` |
| 按成员排序的 lambda `[](auto&a,auto&b){return a.x<b.x;}` | 投影 `std::ranges::sort(v, {}, &T::x)` |
| `copy_if` 到临时容器再 `transform` | `v` \| `views::filter(..)` \| `views::transform(..)` |
| `v.erase(std::remove_if(...), v.end())` | `std::erase_if(v, pred)` |
| 手写循环取前 N 个符合条件的 | `views::filter(..)` \| `views::take(n)` |

### 语言层面

| 看到这样的 C++17 代码 | 换成 C++20 |
|---------------------|-----------|
| 手写 6 个比较运算符 | `auto operator<=>(const T&) const = default;` |
| 聚合初始化靠位置 `Config{8080, true}` | `Config{.port = 8080, .verbose = true}` |
| `Color::Red` 在 switch 里重复写 | `using enum Color;` |
| 空成员靠继承来省空间 | `[[no_unique_address]]` |
| `constexpr` 但想强制编译期 | `consteval` |
| 静态变量有初始化顺序隐患 | `constinit` |
| `[=]` 捕获（类成员函数里） | `[=, this]` 或 `[*this]`（**必须改，已弃用**） |
| `u8"文本"` 赋给 `std::string` | 去掉 `u8` 前缀（**必须改，类型变了**） |

### 标准库层面

| 看到这样的 C++17 代码 | 换成 C++20 |
|---------------------|-----------|
| `printf` / `ostringstream` 拼字符串 | `std::format` |
| `(const T* ptr, size_t len)` 参数对 | `std::span<const T>` |
| `#define LOG(m) log(m, __FILE__, __LINE__)` | `source_location::current()` 默认实参 |
| `M_PI` | `std::numbers::pi` |
| `__builtin_popcount` / `_BitScanForward` | `std::popcount` / `std::countr_zero` |
| union / `reinterpret_cast` 做类型双关 | `std::bit_cast` |
| `std::thread` + 手动 join | `std::jthread` |
| `std::atomic<bool> stop_flag` | `std::stop_token` |
| `condition_variable` 等 N 个线程 | `std::latch` / `std::barrier` |
| `vector<std::atomic<int>>` | 普通 `vector<int>` + `std::atomic_ref` |
| `m.find(k) != m.end()` | `m.contains(k)` |
| `s.rfind(p, 0) == 0` | `s.starts_with(p)` |
| `(a + b) / 2` | `std::midpoint(a, b)` |
| `i < v.size() - 1` | `i < std::ssize(v) - 1` |
| 多线程 `cout << a << b` | `std::osyncstream` |
| `std::atomic_load(&sp)` | `std::atomic<std::shared_ptr<T>>` |

---

## 8. 学习路径建议

C++20 和 C++17 不同：**不能只看例子就用**。Big Four 里有三个需要理解原理，否则会用错。

### 第一梯队：立刻能用，风险低

1. **`std::format`** —— 立刻替换掉所有字符串拼接，零学习成本
2. **指定初始化器** —— 配置结构体的可读性立竿见影
3. **`<=>`** —— 一行替代六个运算符
4. **`std::span`** —— 把所有 `(ptr, len)` 参数换掉
5. **`jthread`** —— 无脑替换 `std::thread`
6. **`contains` / `starts_with` / `erase_if` / `ssize`** —— 纯粹的便利改进
7. **`using enum`** —— switch 里立刻变清爽

这批不需要理解任何新概念。

### 第二梯队：Big Four 里投入产出比最高的两个

1. **概念** —— 只要写模板就该学。可以从"只用标准概念"开始，不必一上来就自己定义。
2. **范围** —— 从 `std::ranges::sort(v)` 这种最简单的用法开始，视图和管道等熟悉了再上。**务必先看陷阱那一节**，`filter_view` 的缓存行为和悬垂规则不看会踩坑。

### 第三梯队：需要真正理解原理

1. **协程** —— 学习成本最高。标准库没给任何现成的协程类型，必须理解 `promise_type` 和 awaiter 协议才能写出能用的东西。建议顺序：先看生命周期追踪（搞清楚编译器插入了哪些回调、按什么顺序），再写 Generator，最后才碰 Task 和对称转移。生产环境建议直接用 cppcoro 或 libunifex。
2. **`constexpr` 扩展 / `consteval` / `constinit`** —— 写库时才需要，但要知道三者的区别。

### 第四梯队：了解即可，暂不投入

**模块**。原理值得理解（它解释了为什么 C++ 编译这么慢），但 GCC 13 的实现会 ICE，构建系统支持也不成熟。看完教程知道它是什么、能解决什么问题就够了，等 GCC 15+ 和 CMake 生态成熟再说。

### 一条经验

和 C++17 一样，C++20 的特性**组合起来才最有威力**：

```cpp
template <std::ranges::input_range R>
    requires std::formattable<std::ranges::range_value_t<R>, char>
void dump(R&& r) {
    for (auto&& x : r | std::views::take(10))
        std::cout << std::format("{}\n", x);
}
```

这几行里有概念、范围、视图、`std::format` 四个 C++20 特性。再比如"用 `<=>` 生成比较，让类型满足 `std::totally_ordered`，从而能用于 `std::ranges::sort`"——这是三个特性的连锁。

---

## 9. 全特性速查索引

### 语言特性

| 特性 | 一句话 | 详见 |
|------|-------|------|
| 概念 | 模板约束写进签名，错误报在调用点 | [概念](./cpp20_concepts_tutorial.md) |
| 协程 | `co_await`/`co_yield` 让异步代码顺序地写 | [协程](./cpp20_coroutines_tutorial.md) |
| 模块 | 用二进制接口取代文本包含 | [模块](./cpp20_modules_tutorial.md) |
| 指定初始化器 | `Config{.port = 8080}` | [核心语言](./cpp20_core_language_tutorial.md#1-指定初始化器) |
| `<=>` | 一行生成六个比较运算符 | [核心语言](./cpp20_core_language_tutorial.md#2-三路比较运算符) |
| `constexpr` 扩展 | 编译期可用 `new`、`try`、虚函数 | [核心语言](./cpp20_core_language_tutorial.md#3-constexpr-的大幅放宽) |
| `consteval` | 强制编译期求值 | [核心语言](./cpp20_core_language_tutorial.md#4-consteval-与-constinit) |
| `constinit` | 强制静态初始化，但值可改 | [核心语言](./cpp20_core_language_tutorial.md#4-consteval-与-constinit) |
| `[[no_unique_address]]` | 空成员不占空间 | [核心语言](./cpp20_core_language_tutorial.md#5-新的标准属性) |
| `[[likely]]` / `[[unlikely]]` | 分支预测提示 | [核心语言](./cpp20_core_language_tutorial.md#5-新的标准属性) |
| `[[nodiscard("原因")]]` | 带说明的警告 | [核心语言](./cpp20_core_language_tutorial.md#5-新的标准属性) |
| `using enum` | 作用域内免写枚举名前缀 | [核心语言](./cpp20_core_language_tutorial.md#6-using-enum) |
| 模板 lambda | `[]<typename T>(...)` | [核心语言](./cpp20_core_language_tutorial.md#7-lambda-的变化) |
| `[=]` 捕获 this 弃用 | 悬垂的常见来源 | [核心语言](./cpp20_core_language_tutorial.md#7-lambda-的变化) |
| `char8_t`、`explicit(bool)`、`__VA_OPT__` 等 | 一批小扩展 | [核心语言](./cpp20_core_language_tutorial.md#8-其他小扩展) |

### 标准库特性

| 特性 | 一句话 | 详见 |
|------|-------|------|
| 范围、视图、管道 | 算法可组合，且惰性求值不产生临时容器 | [范围](./cpp20_ranges_tutorial.md) |
| `format` / `vformat` | 类型安全 + 编译期检查的格式化 | [format 与 chrono](./cpp20_format_chrono_tutorial.md#1-stdformat为什么需要第三种格式化方式) |
| 日历和时区 | `2026y/July/31`、`zoned_time` | [format 与 chrono](./cpp20_format_chrono_tutorial.md#6-日历类型) |
| `span` | 连续内存的非拥有视图 | [标准库其他](./cpp20_stdlib_tutorial.md#1-stdspan连续内存的非拥有视图) |
| `source_location` | 不用宏拿到调用者位置 | [标准库其他](./cpp20_stdlib_tutorial.md#2-stdsource_location不用宏的位置信息) |
| 数学常数 | `std::numbers::pi` | [标准库其他](./cpp20_stdlib_tutorial.md#4-numbers-头数学常数) |
| 位操作 | `popcount`、`bit_ceil`、`rotl` 等 | [标准库其他](./cpp20_stdlib_tutorial.md#3-bit-头位操作的标准化) |
| `bit_cast` | 合法的类型双关，且 `constexpr` | [标准库其他](./cpp20_stdlib_tutorial.md#34-bit_cast合法的类型双关) |
| atomic 扩展 | `wait`/`notify`、`atomic_ref`、浮点 `fetch_add` | [标准库其他](./cpp20_stdlib_tutorial.md#7-atomic-的扩展) |
| `latch` / `barrier` / `semaphore` | 等待多个线程的三种原语 | [标准库其他](./cpp20_stdlib_tutorial.md#6-latchbarriersemaphore) |
| `jthread` / `stop_token` | 自动 join + 协作式取消 | [标准库其他](./cpp20_stdlib_tutorial.md#5-jthread-与协作式取消) |
| 特性测试宏 | 逐特性判断可用性 | [标准库其他](./cpp20_stdlib_tutorial.md#9-特性测试宏) |
| 更多 `constexpr` | `vector`/`string` 和几乎全部算法 | [标准库其他](./cpp20_stdlib_tutorial.md#87-大批算法变成-constexpr) |
| 小扩展 | `contains`、`erase_if`、`ssize`、`midpoint` 等 | [标准库其他](./cpp20_stdlib_tutorial.md#8-其他小扩展) |

### 各标准的关键演进

| 主题 | C++11 | C++14 | C++17 | C++20 |
|------|-------|-------|-------|-------|
| 模板约束 | SFINAE | 同左 | `if constexpr` 缓解 | **概念** |
| 算法调用 | 迭代器对 | 同左 | 加执行策略 | **范围 + 管道** |
| 异步 | `thread`、`future` | 同左 | 并行算法 | **协程**、`jthread` |
| 编译模型 | `#include` | 同左 | 同左 | **模块**（不成熟） |
| 格式化 | `stringstream` | 同左 | `to_chars` | **`std::format`** |
| 比较运算符 | 手写 6 个 | 同左 | 同左 | **`<=>` 一行** |
| 编译期计算 | `constexpr` 单条 return | 放宽 | lambda、更多库函数 | `new`/虚函数/`consteval` |
| 聚合初始化 | 按位置 | 同左 | 同左 | **指定初始化器** |
| 传数组 | `(T*, size_t)` | 同左 | 同左 | **`span`** |
| 日期时间 | `chrono` 时长/时间点 | 同左 | 同左 | **日历 + 时区** |
| 线程同步 | `mutex`、`cv` | `shared_timed_mutex` | `scoped_lock` | **`latch`/`barrier`/`semaphore`** |
| 位操作 | 编译器内建 | 同左 | 同左 | **`<bit>`** |
| 记录代码位置 | `__FILE__` 宏 | 同左 | 同左 | **`source_location`** |
| lambda | 引入 | 泛型、初始化捕获 | `constexpr`、`[*this]` | 模板形参、可默认构造 |

---

## 参考

- [cppreference: C++20](https://en.cppreference.com/w/cpp/20)
- [cppreference: 编译器支持表](https://en.cppreference.com/w/cpp/compiler_support/20)
- [GCC 13 发布说明](https://gcc.sourceware.org/gcc-13/changes.html)
- 本仓库的 [C++11](../cpp11/cpp11_overview.md)、[C++14](../cpp14/cpp14_overview.md)、[C++17](../cpp17/cpp17_overview.md) 系列
