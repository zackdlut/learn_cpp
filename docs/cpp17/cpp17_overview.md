# C++17 新特性总览

> C++17 是一个"中"版本——它本来应该是 major 版本，但四大特性（概念、模块、协程、范围库）全部被推迟到了 C++20。即便如此，它留下的东西依然改变了日常写 C++ 的方式：`if constexpr`、结构化绑定、`optional` / `variant` / `string_view`、文件系统，每一个都是高频使用的。

## 目录

- [本系列文档](#本系列文档)
- [1. C++17 是什么](#1-c17-是什么)
- [2. 新的语言特性](#2-新的语言特性)
- [3. 新的标准库特性](#3-新的标准库特性)
- [4. 编译器支持与编译选项](#4-编译器支持与编译选项)
- [5. 破坏性改动](#5-破坏性改动)
- [6. 从 C++14 迁移到 C++17 的检查清单](#6-从-c14-迁移到-c17-的检查清单)
- [7. 学习路径建议](#7-学习路径建议)
- [8. 全特性速查索引](#8-全特性速查索引)

---

## 本系列文档

| 文档 | 覆盖的特性 |
|------|-----------|
| [语法简化](./cpp17_syntax_tutorial.md) | 结构化绑定、带初始值的 `if`/`switch`、`inline` 变量、`[[nodiscard]]`/`[[maybe_unused]]`/`[[fallthrough]]`、嵌套命名空间、`__has_include` |
| [模板与编译期编程](./cpp17_template_tutorial.md) | 折叠表达式、`auto` 非类型模板参数、类模板参数推导（CTAD）、`if constexpr`、`constexpr` lambda、`[*this]` 捕获 |
| [核心语义变化](./cpp17_core_semantics_tutorial.md) | 保证拷贝省略、严格求值顺序、超对齐类型的动态分配、`std::byte`、enum 底层类型初始化、UTF-8 与十六进制浮点字面量、`noexcept` 进入类型系统 |
| [词汇类型](./cpp17_vocabulary_types_tutorial.md) | `string_view`、`optional`、`variant`、`any` |
| [文件系统](./cpp17_filesystem_tutorial.md) | `std::filesystem` 全套 |
| [标准库其他新特性](./cpp17_stdlib_tutorial.md) | 并行算法、`to_chars`/`from_chars`、`invoke`/`apply`、`pmr`、`scoped_lock`、数学特殊函数、一批小扩展 |

每篇都配有可编译运行的 `*_demo.cpp`，全部在 `g++ 13.3` 下以 `-std=c++17 -Wall -Wextra` 零警告通过，文档里的输出和性能数字都是实测结果。

---

## 1. C++17 是什么

### 1.1 时间线

| 时间 | 事件 |
|------|------|
| 2011 | C++11 发布，语言现代化的起点 |
| 2014 | C++14 发布，小版本，主要在补 C++11 的窟窿 |
| 2016.6 | 奥卢会议——**概念（Concepts）被投票移出 C++17** |
| 2016.11 | 伊萨夸会议——特性冻结 |
| 2017.12 | **C++17 正式发布**（ISO/IEC 14882:2017） |
| 2020 | C++20 发布，把 C++17 砍掉的四大特性全部补上 |

### 1.2 为什么说它"本来应该是 major 版本"

C++17 立项时的目标非常宏大，但最终四个最受期待的特性全部推迟：

| 被推迟的特性 | 落地版本 | 影响 |
|-------------|---------|------|
| 概念（Concepts） | C++20 | 模板约束仍要靠 SFINAE，错误信息依旧劝退 |
| 模块（Modules） | C++20 | 还是 `#include`，编译速度问题没解决 |
| 协程（Coroutines） | C++20 | 异步代码还得靠回调或 future |
| 范围库（Ranges） | C++20 | 算法还是 `begin()/end()` 两个迭代器 |
| 网络库（Networking） | 至今未进 | 仍然只能用 Boost.Asio 或平台 API |

所以 C++17 最终的定位是：**没有改变语言范式，但把日常编码的粗糙面打磨了一遍**。用一个比喻——C++11 是换发动机，C++14 是修补，C++17 是把内饰和操控全面翻新。

### 1.3 C++17 真正带来了什么

尽管少了那四个大家伙，C++17 的实际影响仍然很大，可以归为四条主线：

**主线一：让编译期编程回归正常语法。** `if constexpr` 一个特性就替代了模板元编程里绝大部分的 SFINAE 和 tag dispatch；折叠表达式让参数包展开从"递归 + 终止特化"变成一行；CTAD 让类模板用起来像函数模板。

**主线二：补齐词汇类型。** `optional` / `variant` / `any` / `string_view` 让"可能没有值"、"是几种类型之一"、"我只读不拥有"这些概念能写进函数签名，而不是留在注释里。

**主线三：堵住语言层面的历史漏洞。** 保证拷贝省略、严格求值顺序、超对齐 `new`——这三个都是"你的代码一个字不改，但从 UB 变成了有定义"。

**主线四：填标准库的空白。** 文件系统、并行算法、`charconv`、`pmr` 这几个，以前要么用 Boost 要么自己造轮子。

---

## 2. 新的语言特性

### 2.1 保证拷贝省略

prvalue（纯右值）不再是"一个临时对象"，而是"如何初始化对象的配方"。于是**不可拷贝、不可移动的类型也能从工厂函数返回**：

```cpp
class Immovable {
    Immovable(const Immovable&) = delete;
    Immovable(Immovable&&)      = delete;
};
Immovable make() { return Immovable{42}; }   // C++14 编译失败，C++17 通过
```

注意 NRVO（`T t; return t;`）**仍然只是允许的优化，不在保证范围内**。

详见[核心语义变化](./cpp17_core_semantics_tutorial.md#2-保证拷贝省略)。

### 2.2 超对齐类型的动态分配

C++14 里 `new alignas(64) T` 返回的地址**根本不满足对齐要求**（实测偏移 48 字节），是静默的未定义行为。C++17 加了带对齐参数的 `operator new` 重载，编译器自动选用：

```cpp
struct alignas(64) CacheLine { /* ... */ };
auto* p = new CacheLine;   // C++17 自动走 operator new(size, align_val_t{64})
```

详见[核心语义变化](./cpp17_core_semantics_tutorial.md#4-超对齐类型的动态分配)。

### 2.3 严格指定运算顺序

一批表达式的子表达式顺序被明确规定了：`a.b`、`a[b]`、`a << b` 都是左先于右，而**赋值 `a = b` 是右先于左**。函数实参之间的顺序仍未指定，但保证**不交错**——这堵住了 `f(unique_ptr<T>(new T), g())` 的经典泄漏。

详见[核心语义变化](./cpp17_core_semantics_tutorial.md#3-严格指定的求值顺序)。

### 2.4 UTF-8 字面量

C++11 有了 `u8"字符串"`，C++17 补上单字符版本：

```cpp
auto c = u8'A';   // C++17 里类型是 char（C++20 改成 char8_t）
```

只能写基本字符集里的单个字符。

### 2.5 十六进制浮点字面量

```cpp
0x1.8p3     // 尾数 1.8(hex)=1.5，乘以 2^3  =>  12.0
0x1p-4      // 0.0625
```

`p` 后面是 **2 的指数**。好处是精确对应 IEEE 754 位模式，不经过十进制舍入。输出用 `std::hexfloat`。

### 2.6 折叠表达式

```cpp
template <typename... Ts> auto sum(Ts... v)     { return (0 + ... + v); }
template <typename... Ts> void print(Ts... v)   { ((std::cout << v << ' '), ...); }
```

四种形式：`(pack op ...)`、`(... op pack)`、`(pack op ... op init)`、`(init op ... op pack)`。省略号在哪边就从哪边结合。**空包只有 `&&`、`||`、`,` 有默认值**，所以工具函数要用带初值的二元形式。

详见[模板与编译期编程](./cpp17_template_tutorial.md#2-折叠表达式)。

### 2.7 泛型值模板参数（auto 模板参数）

```cpp
template <auto Value> struct Constant { static constexpr auto value = Value; };
Constant<42>;             // int
Constant<'x'>;            // char
Constant<Backend::Gpu>;   // 枚举

template <auto MemberPtr> auto get_field(const Record& r) { return r.*MemberPtr; }
get_field<&Record::name>(r);   // 成员指针作模板参数
```

仍不支持浮点数、字符串字面量、类类型（那些要到 C++20）。

### 2.8 类模板参数的类型推导（CTAD）

```cpp
std::pair       p{1, 2.5};     // pair<int, double>
std::vector     v{1, 2, 3};    // vector<int>
std::lock_guard lock(m);       // lock_guard<std::mutex>
```

标准库的 `make_pair` / `make_tuple` 从此基本可以退休。需要时可以手写**推导指引**：

```cpp
template <typename Iter>
Buffer(Iter, Iter) -> Buffer<typename std::iterator_traits<Iter>::value_type>;
```

C++17 里**别名模板和聚合类还不支持 CTAD**（都是 C++20 补的）。

详见[模板与编译期编程](./cpp17_template_tutorial.md#4-类模板参数推导ctad)。

### 2.9 编译时 if

```cpp
template <typename T>
std::string to_text(const T& value) {
    if constexpr (std::is_integral_v<T>)      return std::to_string(value);
    else if constexpr (std::is_pointer_v<T>)  return to_text(*value);   // 非指针时这句不实例化
    else                                      return value;
}
```

**丢弃的分支不会被实例化**，所以可以写出"只对某些类型合法"的代码。这是 C++17 影响最深远的语言特性。

两个易错点：非模板函数里两个分支都要能编译；`else` 里不能直接写 `static_assert(false)`。

详见[模板与编译期编程](./cpp17_template_tutorial.md#5-编译期-ifif-constexpr)。

### 2.10 带有初始值设定项的选择语句

```cpp
if (auto it = m.find(key); it != m.end())     { use(it->second); }
if (std::lock_guard lock(mtx); queue.empty()) { return {}; }
switch (const Status s = classify(code); s)   { /* ... */ }
```

把判断用的临时变量关在 `if`/`switch` 里，避免作用域污染导致的复制粘贴 bug。

详见[语法简化](./cpp17_syntax_tutorial.md#3-带初始值设定项的-if--switch)。

### 2.11 constexpr 匿名函数

满足 `constexpr` 函数要求的 lambda，其 `operator()` **隐式就是 `constexpr`**：

```cpp
constexpr auto square = [](int x) { return x * x; };
static_assert(square(5) == 25);

// 最实用的场景：编译期生成查找表
constexpr auto squares = make_table<8>([](int i) { return i * i; });
```

同时新增了 `[*this]` 捕获——**拷贝整个对象**进闭包，解决异步回调里捕获 `this` 悬垂的经典问题。

### 2.12 inline 变量

```cpp
// 头文件里直接定义全局常量，包含多少次都不会重复定义
inline constexpr int     kMaxRetries = 5;
inline const std::string kAppName    = "learn_cpp";

struct Config {
    inline static std::string prefix = "cfg::";   // 类内定义非整型 static 成员
    static constexpr int kVersion = 17;           // C++17 起隐式 inline，不用类外定义
};
```

顺带修掉了"`static constexpr` 成员取地址导致链接错误"这个坑过无数人的问题。

详见[语法简化](./cpp17_syntax_tutorial.md#4-inline-变量)。

### 2.13 结构化绑定

```cpp
for (const auto& [key, value] : m)              { /* ... */ }
auto [it, inserted] = m.insert({"key", 42});
auto [x, y, z]      = point;
```

三种情形：数组、tuple-like（要有 `tuple_size`）、所有成员都 public 的类。绑定名是成员的**别名**而不是引用变量，所以 `decltype` 给出的是成员类型。

C++17 里不能加 `constexpr`、不能加 `static`（C++20 才行）、标准上不能被 lambda 捕获。

详见[语法简化](./cpp17_syntax_tutorial.md#2-结构化绑定)。

### 2.14 新的标准属性

```cpp
[[nodiscard]] int compute();          // 忽略返回值就警告
struct [[nodiscard]] ErrorCode {};    // 也能标在类型上
void f([[maybe_unused]] int id);      // 抑制「未使用」警告
switch (n) { case 1: ...; [[fallthrough]]; case 2: ... }   // 声明有意的贯穿
```

第一个是**发现**错误，后两个是**消除误报**。

### 2.15 std::byte 类型

```cpp
enum class byte : unsigned char {};   // 标准库里就是这么定义的
```

不是整数也不是字符，**只支持位运算**，取值必须 `std::to_integer<T>(b)`。用来表达"原始字节"，取代语义混乱的 `char` / `unsigned char`。

详见[核心语义变化](./cpp17_core_semantics_tutorial.md#5-stdbyte)。

### 2.16 用底层类型的值来初始化 enum

带固定底层类型的枚举可以用**直接列表初始化**从底层类型构造：

```cpp
enum class UserId : std::uint64_t {};   // 一个枚举项都没有
UserId id{1001};     // ✅ C++17
UserId u = 1001;     // ❌ 仍不允许隐式转换
```

最大的用途是**零开销的强类型 ID**——`UserId` 和 `OrderId` 在类型上互不兼容，传错编译报错。`std::byte` 就是靠这个特性才能 `std::byte b{0x3F}`。

### 2.17 一些小的扩展

| 改动 | 说明 |
|------|------|
| 嵌套命名空间 | `namespace a::b::c { }`（中间加 `inline` 要到 C++20） |
| `__has_include` | 标准化的头文件存在性检测 |
| `static_assert` 可省略消息 | `static_assert(cond);` |
| 模板模板参数可用 `typename` | 以前只能写 `class` |
| `using` 声明的包展开 | `using Bases::act...;`——overloaded 惯用法的基础 |
| `noexcept` 进入类型系统 | `void(*)()` 和 `void(*)() noexcept` 是不同类型 |
| `auto x{1}` 推导为 `int` | 修正 C++14 的 `initializer_list` 陷阱（GCC/Clang 已回溯应用） |
| 属性可标在命名空间和枚举项上 | `enum { old [[deprecated]] = 1 };` |
| 移除 `register`、`bool` 的 `++`、三字符组、动态异常规范 | 见[破坏性改动](#5-破坏性改动) |

---

## 3. 新的标准库特性

### 3.1 文件系统

```cpp
namespace fs = std::filesystem;
for (const auto& entry : fs::recursive_directory_iterator{root}) {
    if (entry.is_regular_file()) total += entry.file_size();
}
fs::create_directories("a/b/c");
fs::copy(src, dst, fs::copy_options::recursive);
```

源自 Boost.Filesystem，是 C++17 体量最大的库特性。核心抽象是 `fs::path`（纯字符串封装，不代表真实文件）加一批访问磁盘的自由函数。提供**异常和 `error_code` 两套错误处理**。

详见[文件系统](./cpp17_filesystem_tutorial.md)。

### 3.2 并行算法

```cpp
std::sort(std::execution::par, v.begin(), v.end());
std::reduce(std::execution::par, v.begin(), v.end(), 0.0);
```

69 个标准算法获得了执行策略重载：`seq` / `par` / `par_unseq`。同时新增 `reduce`、`transform_reduce`、`inclusive_scan`、`exclusive_scan` 这几个"可并行版本"的归约算法。

**GCC 用户注意**：libstdc++ 的后端是 Intel TBB，没装 TBB 时 `par` 会**静默退化为串行**。

详见[标准库其他新特性](./cpp17_stdlib_tutorial.md#2-并行算法)。

### 3.3 数学特殊函数

`<cmath>` 新增 21 个函数：贝塞尔函数、勒让德/厄米/拉盖尔多项式、黎曼 ζ、椭圆积分、指数积分、贝塔函数等。用于物理仿真、信号处理、统计。MSVC 曾长期不支持。

### 3.4 string_view

```cpp
void process(std::string_view text);   // 传 const char* 不再构造临时 string
auto sub = sv.substr(20, 27);          // O(1)，零分配
```

一个指针加一个长度（16 字节），**从不分配内存**。实测把 `const std::string&` 参数换成 `string_view` 后，用字符串字面量调用时的堆分配从 1 次降到 0 次。

三个陷阱：**悬垂**（只适合做参数和短命局部变量）、**不保证 `\0` 结尾**（没有 `c_str()`）、只读。

### 3.5 any

```cpp
std::any value = 42;
if (const int* p = std::any_cast<int>(&value)) { /* ... */ }
```

类型擦除的"任意类型盒子"，带小对象优化。**能用 `variant` 就别用 `any`**——真正适合的场合是插件系统、脚本绑定这类类型集合无法在编译期枚举的地方。

### 3.6 variant

```cpp
using State = std::variant<Idle, Connecting, Connected, Failed>;
std::visit(overloaded{
    [](const Idle&)      { ... },
    [](const Connected& c) { ... },
    /* 漏写任何一个候选类型都会编译报错 */
}, state);
```

类型安全的 union，**不做堆分配**。典型用法是状态机、JSON 值、"成功或失败"的返回值。相比"基类 + 虚函数"，它的候选类型集合是**封闭**的，换来的是零分配、值语义和编译期穷尽检查。

### 3.7 optional

```cpp
std::optional<int> parse_port(std::string_view text);
if (const auto port = parse_port(text); port) { use(*port); }
int p = parse_port(text).value_or(80);
```

把"可能没有值"写进类型，取代"返回 -1"、"bool + 出参"这类约定。**不做堆分配**，也是"不可默认构造的成员"的标准解法（`optional<Connection>` + `emplace`）。

C++17 还没有 `and_then` / `transform`（C++23 才有）。

详见[词汇类型](./cpp17_vocabulary_types_tutorial.md)。

### 3.8 invoke()

```cpp
std::invoke(free_func, 1, 2);
std::invoke(&Widget::method, obj, 3);    // 成员函数指针
std::invoke(&Widget::field, obj);        // 成员变量指针
```

统一 C++ 里五种"可调用对象"的调用语法。配套 `is_invocable_v` / `invoke_result_t`（后者取代了设计有缺陷的 `result_of`）。

相关的还有 `std::apply`（把 tuple 展开成实参）和 `std::make_from_tuple`。

### 3.9 to_chars() 和 from_chars()

```cpp
std::array<char, 32> buf{};
auto [ptr, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), 12345);
auto [p2, ec2] = std::from_chars(text.data(), text.data() + text.size(), value);
```

最快的数字↔文本转换：**不分配、不抛异常、不查 locale、不用虚函数**。实测比 `ostringstream` 快约 5 倍。"不查 locale"这一条尤其重要——JSON、配置文件、网络协议里小数点必须是 `.`。

### 3.10 多态分配器（pmr）

```cpp
std::array<std::byte, 8192> buffer{};
std::pmr::monotonic_buffer_resource pool{buffer.data(), buffer.size()};
std::pmr::vector<std::pmr::string> v{&pool};
```

把分配器从**编译期的模板参数**改成**运行期的一个指针**，于是 `pmr::vector<int>` 无论底层用什么资源都是同一个类型。实测：装 200 个长字符串，系统堆分配从 209 次降到 **0 次**。

四种标准资源：`monotonic_buffer_resource`、`unsynchronized_pool_resource`、`synchronized_pool_resource`、`null_memory_resource`。

### 3.11 scoped_lock

```cpp
std::scoped_lock lock{from.mutex, to.mutex};   // 一行，免死锁
```

一次锁多把互斥量，内部用免死锁算法，取代 C++11 那套 `std::lock` + 多个 `adopt_lock` 的三行写法。

### 3.12 一些小的扩展

| 分类 | 新增 |
|------|------|
| 算法 | `clamp`、`sample`、`gcd`、`lcm` |
| 容器 | `try_emplace`、`insert_or_assign`、节点句柄 `extract`/`merge`、`emplace_back` 返回引用 |
| 类型工具 | 所有 traits 的 `_v` 后缀、`void_t`、`conjunction`/`disjunction`/`negation`、`as_const`、`not_fn` |
| 迭代器 | `std::size` / `std::data` / `std::empty`（对数组和容器通用） |
| 智能指针 | `shared_ptr<T[]>`（`make_shared<T[]>` 要到 C++20）、`weak_from_this` |
| 异常 | `uncaught_exceptions()` 返回个数而非 bool |
| 其他 | `std::launder`、`std::byte`、`std::in_place` 系列标签 |

详见[标准库其他新特性](./cpp17_stdlib_tutorial.md#8-一批小扩展)。

---

## 4. 编译器支持与编译选项

### 4.1 编译器支持情况

| 编译器 | 完整支持 C++17 起始版本 | 备注 |
|--------|----------------------|------|
| GCC | 9 | 7/8 大部分可用；`<filesystem>` 在 8 及更早需要 `-lstdc++fs` |
| Clang | 9 | 早期版本 `<filesystem>` 需要 `-lc++fs` |
| MSVC | VS 2017 15.7 | 需要 `/std:c++17`；长期缺数学特殊函数 |
| Apple Clang | Xcode 11 | `<filesystem>` 需要 macOS 10.15+ 运行时 |

三个**库层面**的实现落后于语言特性，要单独确认：

| 特性 | 注意事项 |
|------|---------|
| 并行算法 | GCC 需要 Intel TBB，否则 `par` 静默退化为串行；libc++ 长期不支持 |
| 浮点 `to_chars`/`from_chars` | GCC 11+ 才完整（整数版本更早） |
| 数学特殊函数 | MSVC 曾长期缺失 |

### 4.2 常用编译选项

```bash
# 基本
g++ -std=c++17 -Wall -Wextra main.cpp -o main

# 本仓库示例统一用的选项
g++ -std=c++17 -Wall -Wextra -pthread docs/cpp17/cpp17_stdlib_demo.cpp -o /tmp/demo

# 需要并行算法（先装 libtbb-dev）
g++ -std=c++17 -O2 main.cpp -ltbb -o main

# GCC 8 及更早用 filesystem
g++ -std=c++17 main.cpp -lstdc++fs -o main

# 在 C++14 项目里提前打开超对齐 new（迁移期有用）
g++ -std=c++14 -faligned-new main.cpp -o main
```

用[特性测试宏](https://en.cppreference.com/w/cpp/feature_test)可以在代码里精确判断：

```cpp
#include <version>
#if __cpp_if_constexpr >= 201606
#if __cpp_lib_optional  >= 201606
```

本机（g++ 13.3）实测全部为标准值：`__cpp_if_constexpr = 201606`、`__cpp_structured_bindings = 201606`、`__cpp_fold_expressions = 201603`、`__cpp_deduction_guides = 201703`、`__cpp_lib_to_chars = 201611`、`__cpp_lib_memory_resource = 201603`。

---

## 5. 破坏性改动

C++17 是**从 C++11 以来破坏性最强的一个版本**。老代码升级时可能真的编译不过：

| 改动 | 影响 | 怎么改 |
|------|------|-------|
| 移除 `std::auto_ptr` | 编译错误 | 换 `std::unique_ptr` |
| 移除 `std::random_shuffle` | 编译错误 | 换 `std::shuffle`（要显式传随机数引擎） |
| 移除 `std::bind1st` / `bind2nd` / `ptr_fun` | 编译错误 | 换 lambda |
| 移除 `std::unary_function` / `binary_function` | 编译错误 | 直接写 typedef 或删掉 |
| 移除动态异常规范 `throw(A, B)` | 编译错误 | 换 `noexcept` 或删掉 |
| 移除三字符组（`??=` 等） | 字符串内容可能变化 | 极少见 |
| 移除 `bool` 的 `++` | 编译错误 | 改成 `b = true` |
| `register` 不再有含义 | 警告 | 删掉 |
| `noexcept` 进入类型系统 | 函数指针模板特化可能匹配不上 | 补一份 `noexcept` 版本的特化 |
| 超对齐 `new` 走新重载 | 自定义 `operator new` 的类可能行为变化 | 补 `align_val_t` 版本的重载 |
| `auto x{1}` 推导规则变化 | 类型从 `initializer_list<int>` 变 `int` | 通常是修 bug；GCC/Clang 早已回溯应用 |
| 求值顺序变严格 | 依赖旧顺序的代码行为变化 | 通常是修 bug |
| 保证拷贝省略 | 构造/析构次数减少 | 依赖副作用计数的测试可能要改 |

其中前五条最常撞上，尤其是 `auto_ptr` 和 `random_shuffle`。

---

## 6. 从 C++14 迁移到 C++17 的检查清单

搜索这些模式，逐个替换：

### 语法层面

| 看到这样的 C++14 代码 | 换成 C++17 |
|---------------------|-----------|
| `it->first` / `it->second` 遍历 map | `for (const auto& [k, v] : m)` |
| `auto r = m.insert(...); if (r.second)` | `auto [it, ok] = m.insert(...); if (ok)` |
| `std::tie(a, b) = f();`（且变量只用一次） | `auto [a, b] = f();` |
| `auto it = m.find(k); if (it != m.end())` | `if (auto it = m.find(k); it != m.end())` |
| 头文件里 `static const T kX = ...;` | `inline constexpr T kX = ...;` |
| `.cpp` 里补 `constexpr int C::kV;` 定义 | 删掉（C++17 起隐式 inline） |
| 类外定义非整型 static 成员 | `inline static std::string s = "...";` |
| `namespace a { namespace b {` 套多层 | `namespace a::b {` |
| `// fall through` 注释 | `[[fallthrough]];` |
| `(void)unused;` | `[[maybe_unused]]` |

### 模板层面

| 看到这样的 C++14 代码 | 换成 C++17 |
|---------------------|-----------|
| 递归 + 终止重载展开参数包 | 折叠表达式 |
| `using expander = int[]; (void)expander{...}` | 逗号折叠 `(f(args), ...)` |
| `enable_if` 做互斥的重载分派 | `if constexpr`（仅当不需要改变重载集时） |
| tag dispatch（`_impl` + `true_type`/`false_type`） | `if constexpr` |
| `template <typename T, T Value>` | `template <auto Value>` |
| `std::make_pair` / `make_tuple` | CTAD：`std::pair p{...}` |
| `std::lock_guard<std::mutex> lock(m);` | `std::lock_guard lock(m);` |
| `typename std::is_integral<T>::type` | `std::is_integral_v<T>` |
| `std::result_of<F(Args...)>::type` | `std::invoke_result_t<F, Args...>` |
| 手写 `index_sequence` 展开 tuple | `std::apply` |

### 标准库层面

| 看到这样的 C++14 代码 | 换成 C++17 |
|---------------------|-----------|
| `const std::string&` 只读参数 | `std::string_view` |
| 返回 -1 / 空指针表示"没找到" | `std::optional<T>` |
| 带 tag 的 `union` 或继承 + 虚函数（类型集合固定） | `std::variant` |
| `void*` + 手工类型标记 | `std::any` 或 `std::variant` |
| `ostringstream` / `to_string` 在热路径 | `std::to_chars` |
| `stoi` / `stod` 且要处理异常 | `std::from_chars` |
| POSIX / Windows API 操作文件 | `std::filesystem` |
| `std::lock` + 多个 `adopt_lock` | `std::scoped_lock` |
| `std::min(std::max(v, lo), hi)` | `std::clamp(v, lo, hi)` |
| `m[k] = v`（值类型不可默认构造） | `m.insert_or_assign(k, v)` |
| `m.emplace(k, expensive())`（key 常已存在） | `m.try_emplace(k, args...)` |
| 改 map 的 key：erase + insert | `extract` + 改 `key()` + `insert` |
| `sizeof(arr)/sizeof(arr[0])` | `std::size(arr)` |
| `unsigned char*` 表示原始字节 | `std::byte*` |
| `std::not1(pred)` | `std::not_fn(pred)` |
| `std::auto_ptr` | `std::unique_ptr`（**必须改，已移除**） |
| `std::random_shuffle` | `std::shuffle`（**必须改，已移除**） |

---

## 7. 学习路径建议

### 第一梯队：立刻就能用上，改完代码就变短变安全

1. **结构化绑定**——遍历 map、接住多返回值，回头率最高
2. **带初始值的 `if`**——和上一条组合使用
3. **`std::optional`**——重新设计所有"可能失败"的函数签名
4. **`std::string_view`**——把只读字符串参数全换掉
5. **`inline` 变量**——头文件里的常量终于能好好写了
6. **CTAD**——少写一堆模板实参
7. **`[[nodiscard]]`**——给错误码返回值加上，白捡一批 bug

这七个不需要理解任何深层原理，看完例子就能用。

### 第二梯队：写库、关心性能时必须懂

1. **`if constexpr`**——彻底改变模板代码的写法
2. **折叠表达式**——变参模板的日常工具
3. **`std::variant` + `std::visit`**——状态机、错误处理的正确姿势
4. **保证拷贝省略**——理解 prvalue 的新语义
5. **`std::filesystem`**——需要碰文件时
6. **`to_chars` / `from_chars`**——序列化热路径

### 第三梯队：按需查阅

并行算法、`pmr`、`std::any`、数学特殊函数、超对齐 `new`、十六进制浮点字面量。这些是"用到时再学"的特性，但要知道它们存在——否则你会重新发明一遍。

### 一条经验

C++17 的很多特性是**组合起来才最有威力**的。比如：

```cpp
if (auto [it, ok] = registry.try_emplace(name, cfg); !ok) { ... }
```

这一行里有结构化绑定、带初始值的 `if`、`try_emplace` 三个 C++17 特性。再比如 overloaded 惯用法：

```cpp
template <typename... Ts> struct overloaded : Ts... { using Ts::operator()...; };
template <typename... Ts> overloaded(Ts...) -> overloaded<Ts...>;
```

两行里有 `using` 包展开和 CTAD 两个特性，服务于 `std::visit` 这第三个特性。**学的时候可以拆开，用的时候要合起来。**

---

## 8. 全特性速查索引

### 语言特性

| 特性 | 一句话 | 详见 |
|------|-------|------|
| 保证拷贝省略 | prvalue 不再产生临时对象 | [核心语义](./cpp17_core_semantics_tutorial.md#2-保证拷贝省略) |
| 超对齐动态分配 | `new alignas(64) T` 终于真的对齐 | [核心语义](./cpp17_core_semantics_tutorial.md#4-超对齐类型的动态分配) |
| 严格求值顺序 | 赋值右先于左，实参不交错 | [核心语义](./cpp17_core_semantics_tutorial.md#3-严格指定的求值顺序) |
| UTF-8 字面量 | `u8'A'` | [核心语义](./cpp17_core_semantics_tutorial.md#71-utf-8-字符字面量-u8x) |
| 十六进制浮点字面量 | `0x1.8p3` == 12.0 | [核心语义](./cpp17_core_semantics_tutorial.md#72-十六进制浮点字面量-0x18p3) |
| 折叠表达式 | `(0 + ... + values)` | [模板与编译期](./cpp17_template_tutorial.md#2-折叠表达式) |
| `auto` 模板参数 | `template <auto V>` | [模板与编译期](./cpp17_template_tutorial.md#3-auto-非类型模板参数) |
| CTAD | `std::pair p{1, 2.5};` | [模板与编译期](./cpp17_template_tutorial.md#4-类模板参数推导ctad) |
| `if constexpr` | 丢弃的分支不实例化 | [模板与编译期](./cpp17_template_tutorial.md#5-编译期-ifif-constexpr) |
| 带初始值的选择语句 | `if (init; cond)` | [语法简化](./cpp17_syntax_tutorial.md#3-带初始值设定项的-if--switch) |
| `constexpr` lambda | lambda 可在编译期调用 | [模板与编译期](./cpp17_template_tutorial.md#6-constexpr-lambda-与-this-捕获) |
| `inline` 变量 | 头文件里定义全局常量 | [语法简化](./cpp17_syntax_tutorial.md#4-inline-变量) |
| 结构化绑定 | `auto [a, b] = pair;` | [语法简化](./cpp17_syntax_tutorial.md#2-结构化绑定) |
| 新标准属性 | `[[nodiscard]]` 等三个 | [语法简化](./cpp17_syntax_tutorial.md#5-新的标准属性) |
| `std::byte` | 表示原始字节的独立类型 | [核心语义](./cpp17_core_semantics_tutorial.md#5-stdbyte) |
| enum 底层类型初始化 | `UserId id{1001};` | [核心语义](./cpp17_core_semantics_tutorial.md#6-用底层类型的值初始化-enum) |
| 小扩展 | 嵌套命名空间、`__has_include` 等 | [语法简化](./cpp17_syntax_tutorial.md#6-嵌套命名空间与其他小语法) |

### 标准库特性

| 特性 | 一句话 | 详见 |
|------|-------|------|
| 文件系统 | 跨平台的文件目录操作 | [文件系统](./cpp17_filesystem_tutorial.md) |
| 并行算法 | 加一个执行策略参数就并行 | [标准库其他](./cpp17_stdlib_tutorial.md#2-并行算法) |
| 数学特殊函数 | 贝塞尔、勒让德、黎曼 ζ 等 21 个 | [标准库其他](./cpp17_stdlib_tutorial.md#7-数学特殊函数) |
| `string_view` | 只读字符串视图，零分配 | [词汇类型](./cpp17_vocabulary_types_tutorial.md#2-stdstring_view) |
| `any` | 任意类型的盒子 | [词汇类型](./cpp17_vocabulary_types_tutorial.md#5-stdany) |
| `variant` | 类型安全的 union | [词汇类型](./cpp17_vocabulary_types_tutorial.md#4-stdvariant) |
| `optional` | 可能没有值的 T | [词汇类型](./cpp17_vocabulary_types_tutorial.md#3-stdoptional) |
| `invoke()` | 统一五种可调用对象的调用语法 | [标准库其他](./cpp17_stdlib_tutorial.md#4-stdinvoke-与-stdapply) |
| `to_chars` / `from_chars` | 最快的数字↔文本转换 | [标准库其他](./cpp17_stdlib_tutorial.md#3-基本字符串转换-to_chars--from_chars) |
| 多态分配器 | 分配器从模板参数变成运行期指针 | [标准库其他](./cpp17_stdlib_tutorial.md#5-多态分配器-stdpmr) |
| `scoped_lock` | 一次锁多把互斥量，免死锁 | [标准库其他](./cpp17_stdlib_tutorial.md#6-stdscoped_lock) |
| 小扩展 | `clamp`、`gcd`、`try_emplace` 等 | [标准库其他](./cpp17_stdlib_tutorial.md#8-一批小扩展) |

### 各标准的关键演进（快速定位"这个特性是哪个版本的"）

| 主题 | C++11 | C++14 | C++17 | C++20 |
|------|-------|-------|-------|-------|
| lambda | 引入 | 泛型 lambda、初始化捕获 | `constexpr`、`[*this]` | 模板形参、可默认构造 |
| `constexpr` | 单条 return | 放宽（循环、局部变量） | lambda、大量标准库函数 | `consteval`、动态分配、虚函数 |
| 类型推导 | `auto`、`decltype` | `decltype(auto)`、返回类型推导 | CTAD、`template <auto>` | 缩写函数模板 `auto` 形参 |
| 编译期分支 | 模板特化 | 模板特化 | `if constexpr` | concepts、`requires` |
| 变参模板 | 引入 | `index_sequence` | 折叠表达式 | — |
| 多返回值 | `tie` + `tuple` | 同左 | 结构化绑定 | — |
| 字符串参数 | `const string&` | 同左 | `string_view` | — |
| 表达"可能没有" | 指针 / 特殊值 | 同左 | `optional` | — |
| 表达"几种之一" | `union` / 虚函数 | 同左 | `variant` | — |
| 数字↔文本 | `stringstream` | 同左 | `to_chars` / `from_chars` | `std::format` |
| 文件操作 | 平台 API | 同左 | `filesystem` | — |
| 并发 | `thread`、`future` | `shared_timed_mutex` | `scoped_lock`、并行算法 | `jthread`、`latch`、协程 |
| 分配器 | 模板参数 | 同左 | `pmr` | — |
| 头文件常量 | `extern` / 函数 | 同左 | `inline` 变量 | — |

---

## 参考

- [cppreference: C++17](https://en.cppreference.com/w/cpp/17)
- [cppreference: 特性测试宏](https://en.cppreference.com/w/cpp/feature_test)
- 本仓库的 [C++11](../cpp11/cpp11_overview.md) 与 [C++14](../cpp14/cpp14_overview.md) 系列
