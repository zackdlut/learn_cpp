# C++17 语法简化：结构化绑定、带初始值的 if/switch、inline 变量、新属性

> 这一篇里的特性没有一个会改变程序的运行结果，但它们改变的是**每天敲代码的手感**。结构化绑定和带初始值的 `if` 是 C++17 里回头率最高的两个特性——写过之后基本回不去了。
> 配套代码：[`cpp17_syntax_demo.cpp`](./cpp17_syntax_demo.cpp.html)（已用 `g++ 13.3 -std=c++17 -Wall -Wextra` 验证通过，零警告）

## 目录

- [1. 概述](#1-概述)
- [2. 结构化绑定](#2-结构化绑定)
- [3. 带初始值设定项的 if / switch](#3-带初始值设定项的-if--switch)
- [4. inline 变量](#4-inline-变量)
- [5. 新的标准属性](#5-新的标准属性)
- [6. 嵌套命名空间与其他小语法](#6-嵌套命名空间与其他小语法)
- [7. 代码示例](#7-代码示例)
- [8. 速查表](#8-速查表)

---

## 1. 概述

| 特性 | C++14 的痛点 | C++17 的做法 |
|------|-------------|-------------|
| 结构化绑定 | 多返回值只能 `p.first` / `p.second`，或者先声明变量再 `std::tie` | `auto [it, ok] = m.insert(...);` |
| 带初始值的 `if`/`switch` | 判断用的临时变量泄漏到外层作用域 | `if (auto it = m.find(k); it != m.end())` |
| `inline` 变量 | 头文件里定义全局常量会重复定义；`static constexpr` 成员要写类外定义 | `inline constexpr int kMax = 5;` |
| `[[nodiscard]]` | 忽略错误码返回值编译器一声不吭 | 忽略返回值就警告 |
| `[[maybe_unused]]` | 抑制未使用警告要靠 `(void)x` 或 `#ifdef` | 标准属性 |
| `[[fallthrough]]` | `switch` 有意贯穿会被警告，只能写 `// fall through` 注释哄编译器 | 标准属性，编译器真的认 |
| 嵌套命名空间 | `namespace a { namespace b { namespace c {` 套三层 | `namespace a::b::c {` |

这些特性的共同点是：**把"程序员心里明白、但编译器看不见"的信息写进语法**。变量该在哪个作用域结束、哪个返回值不能丢、哪次贯穿是故意的——以前全靠注释和自觉，现在编译器能检查了。

---

## 2. 结构化绑定

### 2.1 要解决的问题

C++ 函数只能返回一个值。返回多个值的标准做法是打包成 `pair` / `tuple` / 结构体，但取出来非常难看：

```cpp
// 痛点一：first / second 完全没有语义
auto result = table.insert({"key", 42});
if (result.second) {                       // second 是什么？得回去看文档
    use(result.first->second);             // 两个 second，含义还不一样
}

// 痛点二：std::tie 要求变量先声明、可默认构造、可赋值
int         id;
std::string name;
double      score;
std::tie(id, name, score) = query();       // 三行声明换一行赋值
```

`std::tie` 还有两个硬伤：类型必须**可默认构造**（`std::mutex` 之类的就不行），而且是**赋值**而不是初始化，只可移动的类型（如 `unique_ptr`）没法这么接。

C++17 的结构化绑定一步到位：

```cpp
if (auto [it, inserted] = table.insert({"key", 42}); inserted) {
    use(it->second);
}
auto [id, name, score] = query();
```

### 2.2 原理：三种情形与那个"隐藏对象"

写下 `auto [a, b] = expr;` 时，编译器实际做的是**两步**：

1. 先引入一个**你看不见的匿名对象** `e`，用 `expr` 初始化它。`auto` / `auto&` / `const auto&` 这些修饰词描述的都是 `e` 的类型，不是 `a`、`b` 的类型。
2. 再把 `a`、`b` 定义成 `e` 内部某个东西的**名字**。

```cpp
auto [a, b] = p;
//   ↓ 编译器展开成大致这样
auto e = p;                 // 隐藏对象，你无法用名字访问它
// a 是 e.x 的另一个名字，b 是 e.y 的另一个名字
```

绑定名到底对应什么，取决于 `e` 的类型属于下面哪一种情形：

| 情形 | 条件 | 绑定名的含义 | 数量要求 |
|------|------|-------------|---------|
| 一、数组 | `e` 是数组 | `a` 就是 `e[0]`，`b` 就是 `e[1]` | 必须等于数组长度 |
| 二、tuple-like | `std::tuple_size<E>::value` 有定义 | `a` 是引用，绑到 `get<0>(e)` 的结果 | 必须等于 `tuple_size` |
| 三、公开成员 | 所有非静态数据成员都是 `public`，且都属于同一个类 | `a` 就是第一个成员 | 必须等于成员个数 |

三种情形是**按顺序**判定的，命中一个就不再往下看。注意情形三的两个限制：成员分散在基类里不行（必须都在同一个类中），有 `private` 成员也不行。

### 2.3 三个容易踩的细节

**细节一：`decltype` 给出的是成员的类型，不是引用类型。**

绑定名不是"引用变量"，而是成员的**别名**。所以：

```cpp
Point p{1, 2};
auto& [rx, ry] = p;
static_assert(std::is_same_v<decltype(rx), int>);   // 是 int，不是 int&
rx = 100;                                            // 但改动确实作用在 p 上
```

这一点和 `auto& r = p.x;`（那时 `decltype(r)` 是 `int&`）不一样，写泛型代码时要留意。

**细节二：`auto` 和 `auto&` 的区别在于拷不拷贝，而不是能不能改。**

```cpp
auto  [bx, by] = p;   // 拷贝一份 p，改 bx 不影响 p
auto& [rx, ry] = p;   // 不拷贝，改 rx 就是改 p
const auto& [kx, ky] = p;   // 不拷贝且只读——遍历容器时的默认选择
```

遍历大对象容器时忘记写 `&`，就是一次静默的全量拷贝。

**细节三：个数必须完全匹配，没有"只要前两个"这种写法。**

`std::tie` 可以用 `std::ignore` 跳过不关心的元素，结构化绑定不行。如果 `tuple` 有 5 个元素而你只要第 1 个，只能全列出来，多余的加 `[[maybe_unused]]`（C++17 里给绑定名加属性的支持不完整，实践中更常见的是直接用 `std::get<0>`）。

### 2.4 C++17 里的三条限制

```cpp
constexpr auto [a, b] = std::make_tuple(1, 2);
// error: structured binding declaration cannot be 'constexpr'

static auto [c, d] = t;
// warning: structured binding declaration can be 'static' only in '-std=c++20' [-Wc++20-extensions]

auto [e, f] = t;
auto lam = [e] { return e; };
// 标准上 C++17 禁止捕获结构化绑定（P1091 在 C++20 才放开）；g++ 13 未诊断，
// 但依赖这个行为不可移植
```

### 2.5 让自定义类型支持结构化绑定

如果类型不满足情形一/三（比如成员是 `private`），可以走情形二，提供"三件套"：

```cpp
class Version {
public:
    Version(int a, int b, int c) : major_(a), minor_(b), patch_(c) {}

    template <std::size_t I>
    int get() const {
        if constexpr (I == 0)      return major_;
        else if constexpr (I == 1) return minor_;
        else                       return patch_;
    }
private:
    int major_, minor_, patch_;
};

// 这两个必须在 std 里特化
namespace std {
template <> struct tuple_size<Version> : integral_constant<size_t, 3> {};
template <size_t I> struct tuple_element<I, Version> { using type = int; };
}

Version v{1, 14, 2};
auto [maj, min, pat] = v;   // 1.14.2
```

`get` 既可以是成员模板（写成 `e.get<I>()`），也可以是通过 ADL 找到的自由函数。成员版本优先。

### 2.6 使用场景

| 场景 | 写法 |
|------|------|
| 遍历 `map` / `unordered_map` | `for (const auto& [key, value] : m)` |
| 接收 `insert` / `emplace` 的返回值 | `auto [it, ok] = m.emplace(k, v);` |
| 接收 `equal_range` / `minmax_element` | `auto [lo, hi] = m.equal_range(k);` |
| 拆解 `from_chars` 的结果 | `auto [ptr, ec] = std::from_chars(...);` |
| 函数返回多个值 | 返回 `struct`（比 `tuple` 更好，成员有名字），调用侧用绑定拆开 |

一个提醒：**返回自定义 `struct` 比返回 `tuple` 更好**。`tuple` 的顺序没有语义，调用者写反了编译器也不报错；`struct` 至少在定义处有字段名，而结构化绑定让调用侧一样简洁。

---

## 3. 带初始值设定项的 if / switch

### 3.1 原理

`for` 循环三十年前就允许 `for (int i = 0; ...)`，把循环变量关在循环里。C++17 只是把同样的能力给了 `if` 和 `switch`：

```cpp
if (init-statement; condition) { ... } else { ... }
switch (init-statement; condition) { ... }
```

`init-statement` 就是一条普通的声明语句（结尾的分号是语法的一部分）。它声明的变量：

- 在 `condition` 里可见；
- 在 **`if` 分支和 `else` 分支里都可见**；
- 出了整个 `if` 语句就销毁。

等价于外面套一层大括号：

```cpp
{ auto it = m.find(k); if (it != m.end()) { ... } }
```

区别在于不用多缩进一层，而且意图更明显。

### 3.2 为什么值得用：作用域污染是真的会出 bug

```cpp
// C++14：it1、it2 一直活到函数结束
auto it1 = cache.find(key);
if (it1 != cache.end()) { return it1->second; }

auto it2 = backup.find(key);
if (it1 != backup.end()) {    // 打错成 it1 了，编译器不会报错！
    return it2->second;
}
```

这种复制粘贴造成的错误变量名，是 C++ 代码里非常常见的一类 bug。用 C++17 写法，`it1` 在第二个 `if` 里根本不可见，编译直接失败。

### 3.3 使用场景

```cpp
// 查表
if (auto it = m.find(key); it != m.end())  { use(it->second); }

// 错误码
if (auto ec = do_work(); ec)               { log(ec); return ec; }

// 加锁 + 判断写在一起，锁的生命周期和判断同作用域
if (std::lock_guard lock(mtx); queue.empty()) { return std::nullopt; }

// 正则
if (std::smatch m; std::regex_match(line, m, re)) { use(m[1]); }

// 和结构化绑定组合——C++17 最典型的一行
if (auto [it, ok] = registry.emplace(name, cfg); !ok) { report_duplicate(name); }
```

最后这一行是两个特性叠加的效果：一行里完成"调用、拆包、判断"，且所有临时变量都不外泄。

`switch` 版本用得少一些，典型场景是"取一次值，既要在 `switch` 上分派，又要在分支里用"：

```cpp
switch (const Status s = classify(code); s) {
    case Status::Retry: schedule_retry(s); break;
    ...
}
```

---

## 4. inline 变量

### 4.1 要解决的问题：头文件里没法放全局常量

C++ 的 ODR（单一定义规则）要求：非 inline 的全局变量在整个程序里只能定义一次。所以头文件里这么写会链接失败：

```cpp
// config.hpp
const std::string kAppName = "learn_cpp";   // 每个包含它的 .cpp 都定义一次
```

（`const` 的全局变量默认有内部链接，实际上不会链接报错，但**每个 TU 各有一份副本**，地址不同，也浪费空间。换成 `int` 且不带 `const` 就直接是 `multiple definition` 链接错误了。）

C++14 的三种变通做法都有缺点：

| 做法 | 缺点 |
|------|------|
| `static const int kMax = 5;` | 每个 TU 一份副本，地址不同；如果类型有构造/析构，开销 × TU 数 |
| 头文件 `extern` 声明 + 某个 `.cpp` 里定义 | 要维护两处；头文件里看不到值，编译期常量折叠也用不上 |
| 函数返回静态引用 `inline const T& name()` | 能用，但调用侧要写括号，且有首次调用的线程安全初始化开销 |

还有一个更常见的坑：**`static constexpr` 类成员需要类外定义**。

```cpp
struct Config { static constexpr int kVersion = 17; };   // 这只是「声明」
const int* p = &Config::kVersion;    // 取地址 = ODR-use
// C++14 链接错误：undefined reference to 'Config::kVersion'
// 必须在某个 .cpp 里补一句：constexpr int Config::kVersion;
```

这条规则坑过无数人——`std::min(a, Config::kVersion)` 因为参数是 `const int&` 就构成 ODR-use，突然链接失败。

### 4.2 C++17 的做法

给变量加 `inline`，语义和 `inline` 函数完全一致：**允许在多个 TU 里出现相同的定义，链接器把它们合并成同一个对象**。

```cpp
// config.hpp —— 直接放在头文件里，包含多少次都没问题
inline constexpr int      kMaxRetries = 5;
inline const std::string  kAppName    = "learn_cpp";
inline std::int64_t       g_counter   = 0;    // 非 const 的共享状态也可以
```

同时，**`static constexpr` 数据成员在 C++17 里隐式就是 `inline`**，上面那个类外定义的坑自动消失：

```cpp
struct Config {
    static constexpr int kVersion = 17;   // C++17 起隐式 inline
    inline static int         instances = 0;    // 非 constexpr 的也能就地定义
    inline static std::string prefix    = "cfg::";
};
const int* p = &Config::kVersion;   // C++17 直接通过，不需要类外定义
```

`inline static std::string prefix = "cfg::";` 这一行在 C++14 里是不可能的——非整型的 `static` 成员必须在类外定义。

### 4.3 使用场景

| 场景 | 写法 |
|------|------|
| header-only 库的配置常量 | `inline constexpr auto kTimeout = 30s;` |
| 头文件里的字符串/容器常量 | `inline const std::vector<std::string> kKeywords = {...};` |
| 类的静态成员计数器、缓存 | `inline static std::atomic<int> counter{0};` |
| 单例对象 | `inline Registry g_registry;`（注意静态初始化顺序问题仍在） |

**注意事项**：`inline` 变量仍然是全局变量，跨 TU 的**静态初始化顺序问题**（static initialization order fiasco）一个都没解决。需要严格控制初始化时机时，仍应该用"函数内静态局部变量"的写法。

---

## 5. 新的标准属性

### 5.1 [[nodiscard]]：返回值不能丢

标在函数上，或标在类型上（那么所有返回该类型的函数都自动受保护）：

```cpp
[[nodiscard]] int compute_checksum(const std::string& s);

struct [[nodiscard]] ErrorCode { int value; };
ErrorCode write_all(const std::string& data);   // 返回类型带属性，函数不用再标
```

忽略返回值时，g++ 13.3 报：

```
warning: ignoring return value of 'int compute_checksum(...)', declared with attribute 'nodiscard' [-Wunused-result]
warning: ignoring returned value of type 'ErrorCode', declared with attribute 'nodiscard' [-Wunused-result]
```

**该标在哪些函数上？** 判据是"丢掉返回值几乎肯定是 bug"：

- 返回错误码 / 状态的函数（丢了就是漏检错误）；
- **纯查询函数**——最经典的是 `std::vector::empty()`。它读作"清空吗？"，无数人把它当 `clear()` 用了。C++20 给标准库大量函数补上了 `[[nodiscard]]`；
- 工厂函数（丢掉就是内存泄漏或白白构造）；
- 加锁类型的构造（`[[nodiscard]] lock_guard` 防止 `std::lock_guard{m};` 这种立刻析构的写法）。

**故意忽略**时，`(void)f();` 在 GCC/Clang 下可以消掉这个警告。

### 5.2 [[maybe_unused]]：这个没用是故意的

可以标在变量、参数、函数、类型、枚举项上，抑制 `-Wunused-parameter` / `-Wunused-variable` / `-Wunused-function`：

```cpp
void handle([[maybe_unused]] int debug_id, const std::string& payload) {
    [[maybe_unused]] const auto original_size = payload.size();
    assert(original_size > 0);      // NDEBUG 下 original_size 就没人用了
}
```

典型场景：

- 只在 `assert` 里用到的变量（Release 构建下 `assert` 被消掉）；
- 接口要求的形参，本实现用不到；
- 条件编译下某些分支才用到的东西。

比传统的 `(void)x;` 好在：意图写在声明处，而不是散落在函数体里。

### 5.3 [[fallthrough]]：这次贯穿是故意的

`switch` 里 `case` 不写 `break` 而贯穿到下一个 `case`，绝大多数时候是忘了写 `break`，所以编译器会警告（GCC 的 `-Wimplicit-fallthrough`，`-Wextra` 会打开）。以前只能靠注释哄编译器（GCC 认 `// fall through` 这类注释，但这是方言且很脆弱）。

```cpp
switch (n) {
    case 1:
        trace += "one->";
        [[fallthrough]];      // 必须紧接在下一个 case 标号之前，后面跟分号
    case 2:
        trace += "two";
        break;
    case 3:
        trace += "three";
        // 这里如果贯穿：warning: this statement may fall through [-Wimplicit-fallthrough=]
    case 4:
        break;
}
```

语法细节：`[[fallthrough]];` 本身是一条**空语句**，所以后面的分号不能省。

### 5.4 三个属性的定位

| 属性 | 面向的错误 | 检查在哪一侧 |
|------|-----------|-------------|
| `[[nodiscard]]` | 调用者忽略了重要返回值 | 调用侧 |
| `[[maybe_unused]]` | 编译器误报"这个没用" | 定义侧（抑制警告） |
| `[[fallthrough]]` | 编译器误报"你忘了 break" | 定义侧（抑制警告） |

只有第一个是**发现**错误，后两个是**消除误报**——但消除误报同样有价值：警告一多，真正的警告就被淹没了。

---

## 6. 嵌套命名空间与其他小语法

### 6.1 嵌套命名空间定义

```cpp
// C++14
namespace company { namespace product { namespace detail {
    int magic();
} } }

// C++17
namespace company::product::detail {
    int magic();
}
```

纯语法糖，完全等价。（注意 C++17 里还**不能**在中间加 `inline`，`namespace a::inline b::c` 要到 C++20。）

### 6.2 __has_include

C++17 标准化了这个预处理器运算符，用来检测某个头文件能不能被包含：

```cpp
#if __has_include(<optional>)
#  include <optional>
#  define HAS_STD_OPTIONAL 1
#else
#  include "my_optional.hpp"
#  define HAS_STD_OPTIONAL 0
#endif
```

典型用途是写要兼容多个标准版本或多个平台的库代码。注意它只检查"能不能找到并包含"，不检查内容。

### 6.3 static_assert 可以省略消息

```cpp
static_assert(sizeof(int) >= 4);                    // C++17
static_assert(sizeof(int) >= 4, "需要 32 位 int");   // 两种都行
```

条件本身往往已经说明了问题，省略消息时编译器会把表达式原文打印出来。

### 6.4 模板模板参数可以用 typename

```cpp
// C++14 只能写 class
template <template <typename...> class Container, typename T> ...
// C++17 两个都行
template <template <typename...> typename Container, typename T> ...
```

修的是一个长期的语法不一致：其他地方 `class` 和 `typename` 早就通用了，只有这里必须写 `class`。

### 6.5 using 声明的包展开

多重继承时，把所有基类的同名成员合并到派生类的重载集合里：

```cpp
struct Walk { std::string act() const;      };
struct Swim { std::string act(int) const;   };

template <typename... Bases>
struct Combined : Bases... {
    using Bases::act...;      // C++17
};

Combined<Walk, Swim> creature;
creature.act();     // "walk"
creature.act(1);    // "swim"
```

这个特性的经典用途是 **overloaded 惯用法**（配合 `std::visit` 访问 `variant`），详见[词汇类型篇](./cpp17_vocabulary_types_tutorial.md)。

### 6.6 其他零碎改动

| 改动 | 说明 |
|------|------|
| `auto x{1};` 推导为 `int` | 按 C++14 的字面规定应推导成 `initializer_list<int>`（常见陷阱），C++17 改为 `int`。注意 GCC/Clang 把它当缺陷报告回溯应用了，`-std=c++11` 下推导的也是 `int` |
| 属性可以标在命名空间和枚举项上 | `enum { old_value [[deprecated]] = 1 };` |
| 移除 `register` 关键字 | 仍是保留字，但不再有含义 |
| 移除 `bool` 的 `++` | `b++` 不再合法 |
| 移除三字符组（trigraph） | `??=` 之类不再被识别 |
| 移除动态异常规范 `throw(A, B)` | `throw()` 仍可用但已弃用，应改用 `noexcept` |

最后三条是**破坏性改动**，老代码升级到 C++17 可能编译失败，具体见[总览篇的迁移清单](./cpp17_overview.md#6-从-c14-迁移到-c17-的检查清单)。

---

## 7. 代码示例

完整可运行代码：[`cpp17_syntax_demo.cpp`](./cpp17_syntax_demo.cpp.html)

```bash
g++ -std=c++17 -Wall -Wextra docs/cpp17/cpp17_syntax_demo.cpp -o /tmp/cpp17_syntax_demo
/tmp/cpp17_syntax_demo
```

实际输出（g++ 13.3）：

```text
===== C++17 语法简化 =====

--- 1. 结构化绑定 ---
  数组: auto [cx, cy, cz] = coords; -> 10 20 30
  tuple: 1 zack 99.5
  array: 7 8
  struct: temp 36.6 true
  自定义类型 Version: 1.14.2
  auto [bx, by] = p;  改 bx 后 bx = 100 而 p.x = 1 , by = 2   (改的是副本)
  auto& [rx, ry] = p; 改 rx 后 p.x = 100   (改的是本体)
  const auto& [kx, ky] = p; -> 100,2   (只读，无拷贝)
  decltype(rx) 是 int 而不是 int&（绑定名不是引用变量，是成员的别名）
  遍历 map: alice=90 bob=82 carol=77
    (C++11 要写 kv.first / kv.second，还容易漏掉 pair<const K,V> 的 const)
  std::tie 需要预先声明变量并要求可赋值: 2 tie
  结构化绑定则是声明，支持只可移动类型，也不需要默认构造
  emplace 成功，值 = 1
  C++17 的限制：
    - 不能加 constexpr（error: structured binding declaration cannot be 'constexpr'）
    - 加 static 是 C++20 才允许（g++ 报 -Wc++20-extensions）
    - 不能只绑定一部分，个数必须完全匹配（没有 std::ignore 的等价物）
    - 标准上不能被 lambda 捕获（C++20 才放开；不过 g++ 13 未诊断）

--- 2. 带初始值设定项的 if / switch ---
  C++14 写法: port = 8080
  C++17 写法: port = 8080   (it 只在 if 内可见)
  else 分支也能用 it: it == end() 为 true
  switch: 可重试（s 只在 switch 内可见）
  if (lock_guard lock(m); cond) 形式，锁与判断同作用域，g_shared = 42
  组合写法 if (auto [it, ok] = m.emplace(...); ok) -> 插入了 timeout=3000

--- 3. inline 变量 ---
  inline constexpr int kMaxRetries = 5
  inline const std::string kAppName = learn_cpp
  inline 的非 const 全局变量 g_counter = 3   (所有 TU 共享同一个对象)
  类内 inline static: Config::instances = 2 , prefix = cfg::
  取 static constexpr 成员的地址成功，*p = 17   (C++17 起隐式 inline，无需类外定义)
  C++14 的变通做法及其缺点：
    static const     -> 每个 TU 一份副本，地址不同（本 TU 的值 5）
    extern + 一处定义 -> 要维护两处，头文件里看不到值
    函数返回静态引用  -> learn_cpp（能用，但语法绕）

--- 4. 新的标准属性 ---
  compute_checksum("cpp17") = 427
  write_all("data") 成功
  handle(): payload = hello
  classify(1) = one->two   ([[fallthrough]] 使 1 贯穿到 2)
  classify(3) = three
  去掉 #pragma 后，g++ 13.3 会报：
    warning: ignoring return value of 'int compute_checksum(...)', declared with attribute 'nodiscard' [-Wunused-result]
    warning: ignoring returned value of type 'ErrorCode', declared with attribute 'nodiscard' [-Wunused-result]
  去掉 [[fallthrough]] 后（需 -Wimplicit-fallthrough）：
    warning: this statement may fall through [-Wimplicit-fallthrough=]
  [[maybe_unused]] 抑制的是 -Wunused-parameter / -Wunused-variable

--- 5. 嵌套命名空间与其他小语法 ---
  namespace company::product::detail 一行声明 -> magic() = 17
  __has_include(<optional>) 为真 -> 可以直接用 std::optional
  __has_include(<tbb/tbb.h>) 为假 -> 本机没装 TBB
  static_assert 可以省略消息（C++17）
  模板模板参数写 typename（C++17）: make_one<std::vector>(42).front() = 42
  using Bases::act...; 合并重载 -> walk / swim

全部示例结束。
```

---

## 8. 速查表

| 需求 | 写法 |
|------|------|
| 遍历 map 拿 key/value | `for (const auto& [k, v] : m)` |
| 接住 insert 的两个返回值 | `auto [it, ok] = m.insert(...);` |
| 拆数组 | `auto [a, b, c] = arr;`（个数必须匹配） |
| 拆结构体 | 要求所有成员 public 且在同一个类 |
| 让自定义类支持拆包 | 特化 `tuple_size` + `tuple_element` + 提供 `get<I>` |
| 拆包时不拷贝 | `const auto& [a, b] = obj;` |
| 收紧查表变量的作用域 | `if (auto it = m.find(k); it != m.end())` |
| 加锁与判断同作用域 | `if (std::lock_guard lock(m); cond)` |
| 头文件里定义全局常量 | `inline constexpr T name = ...;` |
| 类内定义非整型 static 成员 | `inline static std::string s = "...";` |
| static constexpr 成员取地址 | C++17 起直接可用，不需要类外定义 |
| 禁止调用者丢弃返回值 | `[[nodiscard]]`（标函数或标返回类型） |
| 抑制"未使用"警告 | `[[maybe_unused]]` |
| 声明有意的 case 贯穿 | `[[fallthrough]];`（分号不能省） |
| 一行声明多层命名空间 | `namespace a::b::c { }` |
| 检测头文件是否存在 | `#if __has_include(<xxx>)` |

---

## 延伸阅读

- [C++17 总览](./cpp17_overview.md)
- [模板与编译期编程](./cpp17_template_tutorial.md)——`if constexpr`、CTAD、折叠表达式
- [词汇类型](./cpp17_vocabulary_types_tutorial.md)——`optional` / `variant` 与结构化绑定的配合
- [cppreference: 结构化绑定](https://en.cppreference.com/w/cpp/language/structured_binding)
