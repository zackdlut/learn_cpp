# C++14 放松的 constexpr 与变量模板

> C++11 的 `constexpr` 函数只能写一条 `return`，把编译期计算逼成了递归 + 三目的「函数式方言」。C++14 把它变回普通 C++，代价只是几行标准文本，收益是编译期计算从「炫技」变成「日常工具」。
> 配套代码：[`cpp14_constexpr_and_variable_template_demo.cpp`](./cpp14_constexpr_and_variable_template_demo.cpp.html)（已用 `g++ 13.3 -std=c++14 -Wall -Wextra` 验证通过，零警告）

## 目录

- [1. 概述](#1-概述)
- [2. 放松的 constexpr：能写什么、不能写什么](#2-放松的-constexpr能写什么不能写什么)
- [3. constexpr 成员函数不再隐式 const](#3-constexpr-成员函数不再隐式-const)
- [4. 编译期计算的实战套路](#4-编译期计算的实战套路)
- [5. 变量模板](#5-变量模板)
- [6. 代码示例](#6-代码示例)
- [7. 速查表](#7-速查表)

---

## 1. 概述

| 特性 | C++11 的痛点 | C++14 的做法 |
|------|-------------|-------------|
| 放松的 `constexpr` | 函数体只能是一条 `return`：循环写成递归、分支写成三目、没有局部变量 | 允许局部变量、`if`/`switch`、所有循环、就地修改 |
| `constexpr` 成员函数 | 隐式带 `const`，无法写出「编译期可用的修改器」 | 去掉隐式 `const`（N3598） |
| 变量模板 | 「按类型参数化的常量」只能用函数模板或类模板静态成员模拟 | `template <typename T> constexpr T pi = ...;` |

这两个特性经常一起出现，因为它们服务同一件事：**把计算从运行期挪到编译期**。放松的 `constexpr` 让算法能写出来，变量模板让算出的结果能优雅地命名和参数化。C++17 标准库的 `_v` 系列（`is_integral_v`）、C++20 的 `constexpr` 容器，都建立在这两块地基上。

一句话总结这一版的性质：**C++11 的 `constexpr` 是给库作者的，C++14 的 `constexpr` 是给所有人的。**

---

## 2. 放松的 constexpr：能写什么、不能写什么

### 2.1 C++11 的限制有多紧

C++11 规定 `constexpr` 函数体除了 `typedef`、`static_assert` 和 `using` 之外，**只能有一条 `return` 语句**。后果：

```cpp
// C++11：想要阶乘，必须把循环翻译成递归
constexpr long long factorial(int n)
{
    return n <= 1 ? 1 : n * factorial(n - 1);
}

// C++11：想要素数判定，还得额外造一个只为「携带循环变量」而存在的辅助函数
constexpr bool has_divisor_from(int n, int d)
{
    return d * d > n ? false : (n % d == 0 ? true : has_divisor_from(n, d + 1));
}
constexpr bool is_prime(int n) { return n < 2 ? false : !has_divisor_from(n, 2); }
```

这不只是难看。**递归在编译期是有硬性上限的**——每层递归都要展开一个求值上下文。实测（g++ 13.3）：

```cpp
constexpr long long rec(int n)  { return n <= 0 ? 0 : n + rec(n - 1); }
constexpr long long loop(int n) { long long s = 0; for (int i = 1; i <= n; ++i) { s += i; } return s; }

static_assert(loop(2000) == 2001000LL, "");   // 通过
static_assert(rec(2000)  == 2001000LL, "");   // 编译失败
```

递归版的报错是刷屏的展开轨迹：

```
error: non-constant condition for static assertion
  in ‘constexpr’ expansion of ‘rec(2000)’
  in ‘constexpr’ expansion of ‘rec((n - 1))’
  in ‘constexpr’ expansion of ‘rec((n - 1))’
  ... （重复到 -fconstexpr-depth 上限，GCC 默认 512）
```

`g++ -fconstexpr-depth=4096` 能救回来，但这意味着**你的库要求使用者改编译选项**。循环版没有这个问题：它受 `-fconstexpr-loop-limit`（默认 262144）约束，比递归深度宽松几个数量级。

### 2.2 C++14 放开了什么

把上面的代码改成普通 C++ 写法就行：

```cpp
constexpr long long factorial(int n)
{
    long long result = 1;
    for (int i = 2; i <= n; ++i)   // 循环
    {
        result *= i;               // 修改局部变量
    }
    return result;
}

constexpr bool is_prime(int n)
{
    if (n < 2) { return false; }   // if 语句
    for (int d = 2; d * d <= n; ++d)
    {
        if (n % d == 0) { return false; }   // 多个 return
    }
    return true;
}
```

允许清单：

| 允许 | 说明 |
|------|------|
| 局部变量声明 | 必须**有初始化**、非 `static`、非 `thread_local`、类型是字面类型（literal type） |
| `if` / `switch` | 不必再用三目运算符 |
| 所有循环 | `for`、`while`、`do-while`、范围 for |
| 多条 `return` | 也可以完全没有（返回 `void`） |
| 就地修改 | 修改「生命周期在本次常量求值中开始」的对象 |
| 修改成员 | `constexpr` 非静态成员函数不再隐式 `const`（见第 3 节） |
| 空函数体 | `constexpr void f() {}` 合法（C++11 里 `constexpr` 函数返回 `void` 都不行） |

最后一条「就地修改」是关键限制所在——你能改的只有**这次常量求值过程中创建的对象**。改一个全局变量或者传进来的引用指向的外部对象都不行，否则常量求值就会有副作用，那就不是常量了。

### 2.3 C++14 仍然不允许的

| 禁止 | 放开的版本 | GCC 13 实测 |
|------|-----------|------------|
| 未初始化的局部变量 | C++20 | `-std=c++14` 报 `error: uninitialized variable ‘x’ in ‘constexpr’ function`；`-std=c++20` 通过 |
| `static` / `thread_local` 局部变量 | C++23 | 报 `only available with ‘-std=c++2b’` |
| `goto`、带标签的语句 | C++23 | 报 `only available with ‘-std=c++2b’` |
| `try` / `catch` | C++20 | 标准上 C++14 禁止，但 **GCC 13 在 `-std=c++14` 下不诊断**（只要求值过程中不真的抛异常） |
| `virtual` 函数是 `constexpr` | C++20 | —— |
| `new` / `delete`、动态分配 | C++20（且要求求值内配对释放） | —— |
| `reinterpret_cast`、未定义行为 | 永远 | 常量求值遇到 UB 一律编译失败 |
| 非字面类型的局部变量 | —— | 例如 `std::string`（到 C++20 才有 `constexpr` 版） |

最后一行解释了 C++14 的编译期计算为什么还是「受限」的：**没有 `constexpr` 的容器和字符串**。`std::array` 在 C++14 里连非 `const` 的 `operator[]` 都不是 `constexpr`（C++17 才补上），所以要在编译期填一张表，得自己包一层裸数组（见 [4.1](#41-编译期生成查找表)）。

### 2.4 constexpr 的语义没有变：它是「可能」而非「一定」

一个常见误解：`constexpr` 函数一定在编译期执行。实际上它的意思是「**在常量表达式语境中被调用时**，必须能在编译期算完」。在运行期语境里它就是普通函数：

```cpp
constexpr bool is_prime(int n);

static_assert(is_prime(997), "");     // 编译期，必须算出来
constexpr bool a = is_prime(997);     // 编译期
int arr[is_prime(997) ? 4 : 8];        // 编译期

int n = read_from_stdin();
bool b = is_prime(n);                  // 运行期，就是普通函数调用
```

**如何强制编译期求值**（C++14 没有 `consteval`，只能靠语境）：

| 手段 | 写法 |
|------|------|
| 编译期断言 | `static_assert(f(x) == v, "...")` |
| `constexpr` 变量 | `constexpr auto k = f(x);` |
| 数组长度 | `int a[f(x)];` |
| 模板非类型实参 | `Foo<f(x)> obj;` |
| `case` 标签 | `case f(x):`（见 [4.3](#43-编译期哈希--switch-字符串分派)） |
| 枚举值 | `enum { k = f(x) };` |

真正的「保证编译期」要等 C++20 的 `consteval`。在 C++14 里，把结果赋给一个 `constexpr` 变量是最通用的做法。

---

## 3. constexpr 成员函数不再隐式 const

C++11 规定：`constexpr` 非静态成员函数**隐式带 `const`**。这在当时是自然的——反正函数体只能是一条 `return`，改不了任何东西。C++14 放松了函数体，这条规则就成了障碍，于是被 N3598 删除。

实测对比同一段代码：

```cpp
struct Accumulator
{
    int total = 0;
    int count = 0;

    constexpr void add(int v) { total += v; ++count; }
    constexpr int  average() const { return count == 0 ? 0 : total / count; }
};

constexpr int average_of_three()
{
    Accumulator acc{};
    acc.add(10);
    acc.add(20);
    acc.add(60);
    return acc.average();
}
static_assert(average_of_three() == 30, "");
```

`g++ -std=c++11` 给出两条诊断，正好暴露了 C++11 的两个限制：

```
error: assignment of member ‘Acc::t’ in read-only object
  in member function ‘constexpr void Acc::add(int) const’      <- 注意编译器打印的签名带 const
warning: invalid return type ‘void’ of ‘constexpr’ function [-Winvalid-constexpr]
```

第一条是隐式 `const`（编译器把签名显示成 `add(int) const`），第二条是 C++11 不允许 `constexpr` 函数返回 `void`。`-std=c++14` 下两条都消失。

**这是一个破坏性改动**（虽然影响极小）。如果 C++11 代码依赖了隐式 `const`——例如靠它区分重载，或者在 `const` 对象上调用 `constexpr` 成员函数——升到 C++14 会编译失败：

```cpp
struct S
{
    constexpr int get() { return 1; }   // C++11: 隐式 const; C++14: 非 const
};
const S s{};
constexpr int v = s.get();   // C++11 OK；C++14 编译错误：把 const S 传给非 const 成员函数
```

修复办法就是把该 `const` 的地方显式写上 `const`：`constexpr int get() const { return 1; }`。**结论：写 `constexpr` 成员函数时，该 `const` 就明确写 `const`**，这样代码在 C++11 和 C++14 下语义一致。

---

## 4. 编译期计算的实战套路

### 4.1 编译期生成查找表

这是放松的 `constexpr` 最实用的用途：把运行期的初始化代码搬到编译期，得到一段放在 `.rodata` 里的常量数据，进程启动时零开销。

C++14 的障碍是 `std::array` 的非 `const` `operator[]` 还不是 `constexpr`，所以要自己包一层：

```cpp
template <std::size_t N>
struct Table
{
    int values[N];                    // 裸数组，可在 constexpr 里改

    constexpr int         operator[](std::size_t i) const { return values[i]; }
    constexpr std::size_t size() const { return N; }
};

template <std::size_t N>
constexpr Table<N> make_prime_table()
{
    Table<N>    t{};                  // 聚合初始化，全部置零
    std::size_t filled = 0;
    for (int candidate = 2; filled < N; ++candidate)
    {
        if (is_prime(candidate))
        {
            t.values[filled] = candidate;   // 就地修改：生命周期始于本次求值，合法
            ++filled;
        }
    }
    return t;
}

constexpr Table<12> kPrimes = make_prime_table<12>();
static_assert(kPrimes[0] == 2 && kPrimes[11] == 37, "");
```

`Table<N>` 必须是**字面类型**：没有用户提供的构造函数、析构函数平凡、所有成员都是字面类型。满足这些它才能出现在常量表达式里。

同样的套路可以做编译期排序（配套示例里有一个 `constexpr` 冒泡排序）、CRC 表、三角函数表、状态机转移表。在 C++11 里这些都要靠模板递归 + `index_sequence` 拼出来，代码量和可读性完全不是一个量级。

### 4.2 编译期字符串处理

```cpp
constexpr std::uint64_t fnv1a(const char* s)
{
    std::uint64_t hash = 14695981039346656037ULL;
    while (*s != '\0')
    {
        hash ^= static_cast<std::uint64_t>(static_cast<unsigned char>(*s));
        hash *= 1099511628211ULL;
        ++s;
    }
    return hash;
}
static_assert(fnv1a("cpp14") != fnv1a("cpp11"), "");
```

`while (*s)` 这种最普通的 C 循环，在 C++11 的 `constexpr` 里就得改写成递归 + 参数携带指针。

### 4.3 编译期哈希 + switch 字符串分派

把 4.2 和「`case` 标签必须是常量表达式」合起来，得到一个很实用的模式：**用字符串写路由表，运行期只做一次哈希 + 一次跳转表查找**，没有任何字符串比较。

```cpp
constexpr std::uint64_t operator"" _hash(const char* s, std::size_t) { return fnv1a(s); }

const char* route(const std::string& path)
{
    switch (fnv1a(path.c_str()))
    {
        case "/health"_hash:        return "HealthHandler";
        case "/api/v1/users"_hash:  return "UserHandler";
        case "/api/v1/orders"_hash: return "OrderHandler";
        default:                    return "NotFound";
    }
}
```

`case` 标签在编译期就是整数常量，编译器可以生成跳转表或二分。**工程注意**：这是哈希，理论上存在碰撞。用于安全相关的分派前要么换成 128 位哈希，要么在命中后再做一次真正的字符串比较确认。

### 4.4 数值算法

浮点运算在 `constexpr` 里完全可用，于是牛顿迭代这类算法可以编译期跑完：

```cpp
constexpr double sqrt_c(double x)
{
    if (x < 0.0) { return -1.0; }
    double guess = x > 1.0 ? x : 1.0;
    for (int i = 0; i < 40; ++i)          // 固定上限，避免编译期死循环
    {
        const double next = (guess + x / guess) / 2.0;
        if (abs_c(next - guess) < 1e-15) { return next; }
        guess = next;
    }
    return guess;
}
static_assert(sqrt_c(2.0) > 1.41421356 && sqrt_c(2.0) < 1.41421357, "");
```

**给循环留一个固定上限**是个好习惯：编译期死循环的表现是编译器卡住或报 `-fconstexpr-loop-limit` 超限，都不容易排查。

另外浮点在编译期与运行期可能有细微差异（编译器用更高精度做常量折叠，或受 `-ffast-math` 影响）。对精度敏感的场合用 `-fconstexpr-fp-except` 和 `-ffp-contract=off` 收紧行为。

### 4.5 使用场景与代价

| 场景 | 收益 |
|------|------|
| 查找表、常量数组 | 数据进 `.rodata`，启动零开销，无静态初始化顺序问题 |
| 协议/配置的编译期校验 | `static_assert` 在编译期挡住非法组合 |
| 字符串到枚举/ID 的映射 | 运行期只剩一次跳转 |
| 单位换算、维度检查 | 换算系数编译期算完 |
| 模板元编程的替代品 | 用普通函数语法代替递归模板，编译更快、报错可读 |

代价也要清楚：

| 代价 | 说明 |
|------|------|
| 编译变慢 | 常量求值是解释执行，量大时明显。用 `-ftime-report` 定位 |
| 报错难读 | 求值失败时给的是「展开轨迹」，深层递归尤其糟糕 |
| 不保证真的在编译期 | 语境决定；要确认就赋给 `constexpr` 变量 |
| 调试困难 | 编译期执行没有调试器可用，只能靠 `static_assert` 二分 |
| 上限约束 | `-fconstexpr-depth` / `-fconstexpr-loop-limit` / `-fconstexpr-ops-limit` |

---

## 5. 变量模板

### 5.1 原理

变量模板就是「变量的模板」，和函数模板、类模板并列：

```cpp
template <typename T>
constexpr T pi = T(3.1415926535897932384626433832795028841971693993751L);

pi<float>        // 3.14159274f
pi<double>       // 3.14159265358979312
pi<long double>  // 3.14159265358979323851
```

每个 `pi<T>` 是一个独立的实体。`constexpr` 的情况下它是编译期常量，不占运行期存储（除非取地址）；非 `constexpr` 的情况下**每个实例化各有一份自己的存储**：

```cpp
template <typename T>
int instance_counter = 0;

++instance_counter<int>;
++instance_counter<int>;
++instance_counter<std::string>;
// instance_counter<int> == 2, instance_counter<std::string> == 1
```

### 5.2 C++11 的两种替代方案，以及它们的问题

**方案 A：函数模板。**

```cpp
template <typename T>
constexpr T pi_fn() { return T(3.14159265358979323846L); }

auto area = pi_fn<double>() * r * r;   // 每次都要写空括号
```

问题：它是函数不是变量，用不到需要「对象」的地方（比如取地址、当引用绑定目标），而且 `()` 在密集的数学公式里很碍眼。

**方案 B：类模板的静态成员。**

```cpp
template <typename T>
struct PiHolder { static constexpr T value = T(3.14159265358979323846L); };

template <typename T>
constexpr T PiHolder<T>::value;      // C++17 之前必须补一个类外定义

auto area = PiHolder<double>::value * r * r;   // ::value 噪音
```

问题：多写一个类、多写一个类外定义（否则 ODR-use 时链接错误）、用起来要带 `::value`。这正是 C++11 `<type_traits>` 全都要写 `::value` 的原因。

三者的值完全相同（配套示例用 `static_assert` 证明），但变量模板的写法最短、语义最直接。

### 5.3 最重要的用途：给 traits 写 `_v` 简写

C++11 的类型特征用起来极其啰嗦。变量模板让「`::value` 消失」：

```cpp
// 自己写（C++17 标准库才自带）
template <typename T>          constexpr bool is_pointer_v  = std::is_pointer<T>::value;
template <typename T>          constexpr bool is_integral_v = std::is_integral<T>::value;
template <typename A, typename B> constexpr bool is_same_v  = std::is_same<A, B>::value;

// 使用处的差别
static_assert(std::is_pointer<T>::value, "");   // C++11
static_assert(is_pointer_v<T>, "");             // 有了变量模板
```

C++14 标准库只提供了 `_t` 别名（见 [标准库新特性](./cpp14_stdlib_tutorial.md)），`_v` 要到 C++17。**在只能用 C++14 的项目里，自己写一行 `_v` 是完全值得的**——它和标准库的 `_v` 语义一致，将来升级只需删掉自己的定义。

### 5.4 特化

变量模板可以全特化，也可以偏特化：

```cpp
template <typename T> constexpr const char* type_tag = "unknown";
template <> constexpr const char* type_tag<int>         = "int";
template <> constexpr const char* type_tag<double>      = "double";
template <> constexpr const char* type_tag<std::string> = "std::string";

type_tag<int>    // "int"
type_tag<char>   // "unknown"（走主模板）
```

这让变量模板可以直接充当「类型 → 常量」的映射表，不必再套一层 traits 类。

### 5.5 非类型模板参数与类内变量模板

```cpp
// 非类型参数
template <std::size_t N>
constexpr std::size_t power_of_two = std::size_t{1} << N;
static_assert(power_of_two<10> == 1024, "");

// 类内的变量模板 = 静态成员变量模板
struct Limits
{
    template <typename T>
    static constexpr T max_ratio = T(1) / T(3);
};
Limits::max_ratio<double>;
```

### 5.6 使用场景与踩坑

| 场景 | 写法 |
|------|------|
| 按类型参数化的数学常量 | `template <typename T> constexpr T pi = ...;` |
| traits 的 `_v` 简写 | `template <typename T> constexpr bool is_x_v = is_x<T>::value;` |
| 类型 → 名字/标签映射 | 主模板给默认值 + 全特化 |
| 编译期常量表（按索引） | `template <std::size_t N> constexpr auto value = ...;` |
| 单位换算系数 | `template <typename T> constexpr T meters_per_mile = T(1609.344);` |

| 坑 | 说明 |
|----|------|
| 忘了 `constexpr` | 非 `constexpr` 变量模板每个实例化都有运行期存储和初始化，且是全局状态 |
| 在头文件里定义非 `constexpr` 变量模板 | 变量模板天生是 `inline` 语义的（可跨 TU 重复），不会 ODR 冲突，但共享同一份存储——当全局状态用要谨慎 |
| 取了 `constexpr` 变量模板的地址 | 会强制它有存储（ODR-use）。C++14 里没问题（变量模板隐含外部链接且允许重复定义），但会增大二进制 |
| 精度陷阱 | `constexpr T pi = 3.14159...;` 里的字面量要写成 `long double`（后缀 `L`），否则 `pi<long double>` 的精度被字面量截断 |
| 误以为能推导 | 变量模板的参数**不能推导**，必须显式写 `pi<double>` |
| 与 `_t` / `_v` 命名混用 | `_t` 是类型别名（C++14 标准库有），`_v` 是变量模板（C++17 标准库才有） |

第四条值得注意：配套示例里 `pi` 的字面量带 `L` 后缀，所以 `pi<long double>` 打印出 `3.1415926535897932385`（比 `double` 多几位有效数字）。写成 `3.1415926535897932384626433832795` 不带后缀，整个精度就先被 `double` 截断了。

---

## 6. 代码示例

配套文件 [`cpp14_constexpr_and_variable_template_demo.cpp`](./cpp14_constexpr_and_variable_template_demo.cpp.html)：

```bash
g++ -std=c++14 -Wall -Wextra docs/cpp14/cpp14_constexpr_and_variable_template_demo.cpp -o /tmp/cpp14_cx_demo
/tmp/cpp14_cx_demo
```

| 命名空间 | 演示内容 |
|----------|---------|
| `demo1_relaxed` | 阶乘 / gcd / 素数判定的 C++11 递归版与 C++14 循环版并列对照、编译期素数表、编译期冒泡排序、FNV-1a 哈希、牛顿法开方、`constexpr` 成员函数修改成员；全部结论用 `static_assert` 在编译期证明 |
| `demo2_variable_template` | `pi<T>` 的精度随 `T` 变化、与 C++11 两种替代方案的等价性证明、特化、自己写 `_v` traits、非类型参数、非 `constexpr` 变量模板各自独立的存储、类内变量模板 |
| `demo3_together` | 编译期哈希 + `switch` 做字符串路由分派，运行期零字符串比较 |

### 6.1 实测输出

```
--- 1. 放松的 constexpr ---
  factorial_cpp11(20) = 2432902008176640000
  factorial_cpp14(20) = 2432902008176640000   (循环写法，结果相同)
  gcd_cpp14(1071, 462) = 21
  is_prime_cpp14(997) = true
  编译期素数表 kPrimes = 2 3 5 7 11 13 17 19 23 29 31 37
  编译期排序 {42,7,19,3,25} -> 3 7 19 25 42
  sizeof(runtime_array)/sizeof(int) = 13   (数组长度来自 kPrimes[5])
  fnv1a("/api/v1/users") = 0xB0BADA58577B0EF9
  sqrt_cpp14(2.0) = 1.41421356237309
  constexpr 成员函数修改成员后 average = 30   (C++11 不可能：constexpr 成员隐式 const)
  is_prime_cpp14(n + 991) 运行期求值 = true

--- 2. 变量模板 ---
  pi<float>       = 3.1415927410125732422
  pi<double>      = 3.141592653589793116
  pi<long double> = 3.1415926535897932385   (精度随 T 变化)
  type_tag<int>         = int
  type_tag<char>        = unknown   (未特化，走主模板)
  is_pointer_v<int*> = true , is_integral_v<double> = false   (不用再写 ::value)
  power_of_two<10> = 1024 , power_of_two<20> = 1048576
  instance_counter<int> = 2 , instance_counter<std::string> = 1   (各自独立的存储)

--- 3. 合用：编译期哈希 + switch 分派 ---
  route("/health") -> HealthHandler
  route("/api/v1/users") -> UserHandler
  route("/nope") -> NotFound
  case 标签是编译期常量，运行期没有一次字符串比较
```

---

## 7. 速查表

**放松的 constexpr：C++14 里能写什么**

```cpp
constexpr T f(...)
{
    T local = init;        // ✔ 局部变量（必须初始化、非 static、字面类型）
    if (cond) { ... }      // ✔ if / switch
    for (...) { ... }      // ✔ for / while / do-while / 范围 for
    local.mutate();        // ✔ 修改本次求值中创建的对象
    return local;          // ✔ 多条 return，或一条也没有（void）
}
```

**C++14 里还不能写**

| 禁止 | 放开于 |
|------|-------|
| 未初始化局部变量 | C++20 |
| `try` / `catch` | C++20（GCC 13 在 C++14 模式下不诊断） |
| `virtual` + `constexpr` | C++20 |
| `new` / `delete`、`std::string` / `std::vector` | C++20 |
| `static` / `thread_local` 局部变量 | C++23 |
| `goto`、标签 | C++23 |

**强制编译期求值**

```cpp
static_assert(f(x) == v, "...");   // 断言
constexpr auto k = f(x);           // 常量变量（最通用）
int arr[f(x)];                     // 数组长度
Foo<f(x)> obj;                     // 模板非类型实参
case f(x):                         // switch 标签
```

**变量模板**

| 写法 | 含义 |
|------|------|
| `template <typename T> constexpr T pi = ...;` | 按类型参数化的常量 |
| `template <typename T> constexpr bool is_x_v = is_x<T>::value;` | 自己造 `_v`（C++17 标准库才自带） |
| `template <> constexpr ... name<Int> = ...;` | 全特化，可当映射表 |
| `template <std::size_t N> constexpr ... = ...;` | 非类型参数 |
| 类内 `static constexpr T v = ...;`（带 `template`） | 静态成员变量模板 |
| 非 `constexpr` 变量模板 | 每个实例化各有存储，是全局状态 |

**编译选项**

```bash
g++ -std=c++14 -Wall -Wextra ...
-fconstexpr-depth=512            # 常量求值递归深度上限（默认值；递归式 constexpr 容易撞）
-fconstexpr-loop-limit=262144    # 循环迭代次数上限（默认值）
-fconstexpr-ops-limit=...        # 总操作数上限
-Winvalid-constexpr              # 标了 constexpr 却不可能编译期求值
-ftime-report                    # 编译期计算拖慢构建时用它定位
-ffp-contract=off                # 收紧编译期浮点行为
```

**版本演进**

| 能力 | C++11 | C++14 | C++17 | C++20 / 23 |
|------|-------|-------|-------|-----------|
| `constexpr` 函数体 | 一条 `return` | 局部变量、循环、分支、就地修改 | `if constexpr`、`constexpr` lambda | `try`、`virtual`、`new`/`delete`、`consteval`、`constinit` |
| `constexpr` 成员函数 | 隐式 `const` | 不再隐式 `const` | —— | —— |
| 保证编译期执行 | 无 | 无（靠语境） | 无 | `consteval` |
| 编译期容器 | 无 | 自己包裸数组 | `std::array` 的 `operator[]` 变 `constexpr` | `std::string` / `std::vector` 可 `constexpr` |
| 按类型的常量 | 函数模板 / 类静态成员 | **变量模板** | `inline` 变量（免类外定义） | —— |
| traits 写法 | `X<T>::value` | 自己写 `_v` | 标准 `X_v<T>` | concepts |

---

## 参考

- 本仓库示例：[`cpp14_constexpr_and_variable_template_demo.cpp`](./cpp14_constexpr_and_variable_template_demo.cpp.html)
- 本仓库 C++14 系列：[总览](./cpp14_overview.md) · [泛型 lambda 与类型推导](./cpp14_lambda_and_deduction_tutorial.md) · [字面量与聚合初始化](./cpp14_literals_and_init_tutorial.md) · [标准库新特性](./cpp14_stdlib_tutorial.md)
- 前置知识：[C++11 编译期计算与变参模板](../cpp11/cpp11_constexpr_template_tutorial.md)
- cppreference：[`constexpr`](https://en.cppreference.com/w/cpp/language/constexpr) · [Variable template](https://en.cppreference.com/w/cpp/language/variable_template) · [Constant expression](https://en.cppreference.com/w/cpp/language/constant_expression)
- 标准提案：N3652（放松的 `constexpr`）· N3598（`constexpr` 成员函数不再隐式 `const`）· N3651（变量模板）· P1327R1（C++20 `constexpr` 里的 `try`）· P2242R3（C++23 `goto` 与 `static`）
