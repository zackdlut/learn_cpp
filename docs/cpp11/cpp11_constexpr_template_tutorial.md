# C++11 编译期计算与变参模板：constexpr、noexcept、参数包、类型特征

> 从「代码在编译期还是运行期执行」讲起，覆盖 constexpr、noexcept、变参模板与类型特征的原理与实战。
> 配套代码：[`cpp11_constexpr_template_demo.cpp`](./cpp11_constexpr_template_demo.cpp.html)（已用 `g++ 13.3 -std=c++11 -Wall -Wextra` 验证通过，零警告）

## 目录

- [1. 概述：编译期与运行期的分界线](#1-概述编译期与运行期的分界线)
- [2. constexpr：让求值提前到编译期](#2-constexpr让求值提前到编译期)
- [3. noexcept：把「不抛异常」写进类型系统](#3-noexcept把不抛异常写进类型系统)
- [4. 变参模板：参数包与包展开](#4-变参模板参数包与包展开)
- [5. 手写 Tuple 与 IndexSeq](#5-手写-tuple-与-indexseq)
- [6. 类型特征与 SFINAE](#6-类型特征与-sfinae)
- [7. static_assert：把模板报错前移](#7-static_assert把模板报错前移)
- [8. 相关小特性](#8-相关小特性)
- [9. 代码示例](#9-代码示例)
- [10. 速查表](#10-速查表)
- [参考](#参考)

---

## 1. 概述：编译期与运行期的分界线

C++ 有两个执行阶段：**编译期**由编译器执行（模板实例化、常量折叠、重载决议），**运行期**由 CPU 执行。把计算从后者搬到前者，收益是三重的：零运行期开销、错误在编译时就暴露、结果可以用在「必须是常量」的地方（数组维度、模板非类型实参、`case` 标签、位域宽度）。

C++98 没有为编译期计算提供任何专门语法，只能拿模板系统凑：

```cpp
// C++98 三件套：模板递归 + 特化终止 + enum hack
template <unsigned N>
struct Factorial
{
    enum { value = N * Factorial<N - 1>::value };
};

template <>
struct Factorial<0>
{
    enum { value = 1 };
};

int buffer[Factorial<5>::value];   // 120
```

这段代码能跑，但它把「一个阶乘函数」写成了「一族类型」。用 `enum` 而不是 `static const int` 是因为前者不需要类外定义、也不会被 odr-use；这个技巧叫 enum hack，本质是在滥用语言的边角。C++11 的四个特性各自替掉了这套体系的一部分：

| 特性 | 取代了什么 | 核心作用 |
|------|-----------|---------|
| `constexpr` | 模板递归 + enum hack | 用**普通函数语法**写编译期计算 |
| 变参模板 | 可变参数宏 / 穷举重载 | 用**一份代码**处理任意个数任意类型的参数 |
| 类型特征 + SFINAE | 手写特化、`sizeof` 探测 | 在编译期**查询和变换类型** |
| `static_assert` | `typedef char x[cond ? 1 : -1]` | 编译期断言，**带人类可读的消息** |
| `noexcept` | `throw()` 动态异常规格 | 把「不抛异常」变成可查询、可优化的**编译期事实** |

本篇把这五件事串起来讲。所有代码都限定在 **C++11** 内 —— 这个约束不是形式上的，C++11 的 `constexpr` 限制极严、又没有 `std::index_sequence` / `void_t` / 折叠表达式，逼出的写法和 C++14 之后完全不同，而这些写法至今仍大量存在于必须兼容老编译器的代码库里。

---

## 2. constexpr：让求值提前到编译期

### 2.1 原理：`constexpr` 是许可，不是保证

`constexpr` 加在函数上的含义是：**当实参都是常量表达式时，这次调用可以在编译期求值**。它不承诺任何一次调用一定发生在编译期。同一个函数：

```cpp
constexpr int fib(int n)
{
    return n < 2 ? n : fib(n - 1) + fib(n - 2);
}

int compile_time()  { return fib(20); }        // 语境不强制，编译器可以选择不算
int forced()        { constexpr int v = fib(20); return v; }  // 语境强制，必须编译期算
int run_time(int n) { return fib(n); }         // 实参非常量，只能运行期算
```

把这三个函数在 `-O0` 下反汇编，差异一目了然：

```asm
_Z12compile_timev:              _Z6forcedv:
    movl    $20, %edi               movl    $6765, -4(%rbp)
    call    _Z3fibi                 movl    $6765, %eax
    ret                             ret
```

`compile_time()` 里 GCC 老老实实生成了一次函数调用 —— **`constexpr` 函数在非常量语境里就是普通函数**。只有把结果绑到 `constexpr` 变量上（或塞进 `static_assert`、数组维度、模板实参），才进入「必须是常量表达式」的语境，编译器才被迫在编译期求值。开了 `-O2` 后 `compile_time()` 通常也会被折叠成常量，但那是**优化器的功劳，不是标准的保证**。

**强制编译期求值的语境**（这些地方不算就是编译错误）：

| 语境 | 例子 |
|------|------|
| `constexpr` 变量的初始化 | `constexpr int v = fib(20);` |
| `static_assert` 的条件 | `static_assert(fib(20) == 6765, "...");` |
| 数组维度 | `int a[fib(10)];` |
| 模板非类型实参 | `std::array<int, fib(10)> a;` |
| `case` 标签、位域宽度、枚举值 | `case fib(5):` |
| `alignas` 的实参 | `alignas(fib(4) * 2) char buf[64];` |

配套示例用「输出 + `static_assert` 双重证明」把这件事钉死：`static_assert(fib(20) == 6765, ...)` 通过说明编译期算对了，运行期再用一个 `volatile` 变量喂进去，同一个 `fib` 走的是普通调用路径。

### 2.2 C++11 的严格限制：函数体只能有一条 return

这是 C++11 `constexpr` 最难受的地方，也是本篇很多写法看起来「绕」的根源。C++11 的 `constexpr` 函数体里**只允许**：

- 空语句（`;`）
- `static_assert` 声明
- `typedef` / `using` 类型别名声明（但不能定义新的类或枚举）
- **恰好一条 `return` 语句**

也就是说：**没有循环、没有局部变量、没有 `if` 语句、没有多条语句**。循环只能改写成递归，`if` 只能改写成三目运算符。

```cpp
// C++11：递归 + 三目运算符
constexpr unsigned long long factorial(unsigned n)
{
    return n <= 1 ? 1ULL : n * factorial(n - 1);
}

// C++14 起：可以写成人话
constexpr unsigned long long factorial14(unsigned n)
{
    unsigned long long r = 1;
    for (unsigned i = 2; i <= n; ++i)   // C++11 下 g++ 直接报错
    {
        r *= i;
    }
    return r;
}
```

C++14 的写法在 `-std=c++11` 下的真实报错：

```
error: body of 'constexpr' function 'constexpr int fact14(int)' not a return-statement
```

各版本放宽的进度：

| 能力 | C++11 | C++14 | C++17 | C++20 |
|------|:-----:|:-----:|:-----:|:-----:|
| 多条语句、局部变量、循环、`if`/`switch` | ✗ | ✓ | ✓ | ✓ |
| 修改在常量求值内创建的对象 | ✗ | ✓ | ✓ | ✓ |
| `constexpr` 成员函数隐含 `const` | **是** | 否 | 否 | 否 |
| `constexpr` lambda | ✗ | ✗ | ✓ | ✓ |
| `if constexpr` | ✗ | ✗ | ✓ | ✓ |
| `try` / `throw`、虚函数调用、`new`/`delete` | ✗ | ✗ | ✗ | ✓ |
| `std::string` / `std::vector` 在编译期可用 | ✗ | ✗ | ✗ | ✓ |
| `consteval`（强制编译期）、`constinit` | ✗ | ✗ | ✗ | ✓ |

### 2.3 `constexpr` 变量 vs `const` 变量

两者都不可修改，但保证的东西完全不同：

```cpp
int read_config();

const     int a = read_config();   // 合法：运行期初始化的只读变量
constexpr int b = read_config();   // 编译错误：初始化式不是常量表达式

const     int c = 42;              // 恰好也是编译期常量（整型 + 常量初始化式）
constexpr int d = 42;              // 显式声明「我是编译期常量」

int arr1[c];   // 合法（整型 const 的特殊待遇）
int arr2[a];   // 错误：a 不是常量表达式
```

| 维度 | `const` | `constexpr` |
|------|---------|-------------|
| 语义 | 「**不可修改**」 | 「**编译期已知**」 |
| 初始化时机 | 可以是运行期 | 必须编译期 |
| 能否作数组维度 / 模板实参 | 只有整型/枚举且用常量表达式初始化时可以 | 总是可以 |
| 修饰函数时的含义 | 成员函数不改对象状态 | 函数**可能**在编译期求值 |
| 修饰指针时的位置含义 | `const int* p`：指向常量 | `constexpr int* p`：**指针本身**是常量（等价于 `int* const`） |
| 隐含 `inline`（函数） | 否 | 是 |

最后两行容易踩：`constexpr` 作用在声明的**最外层**，所以 `constexpr int* p = ...;` 里 `p` 是 top-level const 的指针，指向的 `int` 仍可改。

工程建议：**能用 `constexpr` 就别用 `const`**，因为前者会在初始化式不是常量时报错，把「我以为这是编译期常量」的误解在编译时抓出来。

### 2.4 `constexpr` 构造函数与字面量类型

要在编译期构造对象，类必须是**字面量类型（literal type）**。C++11 的要求：

1. 析构函数是 trivial 的（不能自定义析构）
2. 是聚合类型，或者至少有一个非拷贝/非移动的 `constexpr` 构造函数
3. 所有非静态数据成员和基类都是字面量类型
4. 标量类型、引用类型、字面量类型的数组也都算字面量类型

`constexpr` 构造函数自身的额外要求（C++11）：函数体必须为空（只有空语句），不能有 `try` 块，所有非静态数据成员和基类都必须被初始化列表初始化，且用到的每个构造函数都是 `constexpr`。

```cpp
class Point
{
public:
    constexpr Point(double x, double y) : x_(x), y_(y)
    {
    }                             // 函数体必须是空的

    constexpr double x() const { return x_; }
    constexpr double y() const { return y_; }

private:
    double x_;
    double y_;
};

constexpr double dist2(const Point& a, const Point& b)
{
    return (a.x() - b.x()) * (a.x() - b.x()) + (a.y() - b.y()) * (a.y() - b.y());
}

constexpr Point origin(0.0, 0.0);
constexpr Point p(3.0, 4.0);
static_assert(dist2(origin, p) == 25.0, "3-4-5 直角三角形");   // 编译期完成整个计算
```

注意 `dist2` 接受的是 `const Point&`：引用传递在常量表达式里没问题，只要被引用的对象本身是编译期已知的。

### 2.5 常量表达式的判定：哪些操作被禁止

一个表达式想成为常量表达式，求值过程中不能出现下面任何一项。这张表解释了绝大多数「为什么我的 `constexpr` 编译不过」：

| 禁止的操作 | 说明 | 何时放宽 |
|-----------|------|---------|
| 调用非 `constexpr` 函数 | 包括标准库里没标 `constexpr` 的函数（C++11 的 `std::sin`、`std::max` 都不是） | 逐版本增加 `constexpr` 标注 |
| 任何未定义行为 | 有符号溢出、除零、数组越界、空指针解引用 | 永不放宽（这是 `constexpr` 能查出 UB 的原因） |
| `new` / `delete` | 编译期不能有动态分配 | C++20（要求同一常量求值内配对释放） |
| 虚函数调用 | 需要运行期的 vptr | C++20 |
| 读取非 `constexpr` 的变量 | 例外：用常量表达式初始化的 `const` 整型/枚举 | — |
| 修改对象 | C++11 完全禁止 | C++14（仅限生存期始于本次常量求值的对象） |
| `reinterpret_cast`、指针与整数互转 | 编译期没有真实地址 | 永不放宽 |
| 读取 `volatile` 对象 | 语义上要求真实访存 | 永不放宽 |
| `throw` / `try` | — | C++20 |
| 使用 lambda | — | C++17 |
| 引用非 constexpr 的静态/线程局部变量 | — | — |

反过来说，`constexpr` 求值器是一个**完整的 UB 检测器**：

```cpp
constexpr int overflow = 2147483647 + 1;   // 编译错误，而非运行期悄悄回绕
constexpr int oob = [] { int a[3]{}; return a[5]; }();  // C++17：编译期抓出越界
```

### 2.6 `constexpr` 隐含 `inline`；成员函数隐含 `const`

**`constexpr` 函数隐含 `inline`**。所以 `constexpr` 函数可以直接写在头文件里、被多个 TU 包含而不违反 ODR，这也是它适合替代宏的原因之一。

**C++11 中 `constexpr` 非静态成员函数隐含 `const`**：

```cpp
struct Counter
{
    constexpr int get() { return n_; }   // C++11：实际是 int get() const
    int n_;
};
```

这个规则在 C++14 被移除（因为 C++14 允许 `constexpr` 函数修改对象，隐含 `const` 就自相矛盾了）。跨版本兼容的做法是**显式把 `const` 写出来**：`constexpr int get() const { return n_; }`，两个版本下语义一致。

### 2.7 使用场景

**① 编译期查表** —— 最经典的用途。C++11 的 `std::sin` 不是 `constexpr`，但泰勒展开可以自己写成递归 `constexpr`：

```cpp
constexpr double int_pow(double b, int e)   { return e == 0 ? 1.0 : b * int_pow(b, e - 1); }
constexpr double factorial_d(int n)         { return n <= 1 ? 1.0 : n * factorial_d(n - 1); }
constexpr double sin_term(double x, int k)
{
    return (k % 2 == 0 ? 1.0 : -1.0) * int_pow(x, 2 * k + 1) / factorial_d(2 * k + 1);
}
constexpr double sin_series(double x, int k) { return k < 0 ? 0.0 : sin_term(x, k) + sin_series(x, k - 1); }
constexpr double const_sin(double x)         { return sin_series(x, 9); }

static_assert(const_sin(1.5707963267948966) - 1.0 < 1e-9, "sin(pi/2) 约等于 1");
```

要把结果铺成一整张表，需要配合变参模板 —— 见 [5.4](#54-indexseq编译期整数序列)。

**② 替代宏**：`#define MAX_BUF 1024` 没有类型、不受作用域约束、调试器看不到；`constexpr std::size_t kMaxBuf = 1024;` 三个问题全解决。

**③ 替代 enum hack**：`enum { value = ... }` 的类型是实现定义的整型，混进算术表达式会有意外的提升行为；`constexpr` 变量类型明确。

**④ 模板非类型实参 / 数组维度**：`std::array<int, kMaxBuf>`、`char buf[kMaxBuf]`。

**⑤ 单位换算与字面量**：`constexpr` 是用户自定义字面量运算符的天然搭档，详见[用户自定义字面量](../misc/user_defined_literals_tutorial.md)。

### 2.8 与模板元编程（TMP）的对比

两者能力有重叠，但可读性差得远：

```cpp
// TMP：一族类型，靠特化终止递归
template <unsigned N> struct FactTMP { enum { value = N * FactTMP<N - 1>::value }; };
template <>           struct FactTMP<0> { enum { value = 1 }; };
int a = FactTMP<10>::value;

// constexpr：一个函数
constexpr unsigned long long fact(unsigned n) { return n <= 1 ? 1ULL : n * fact(n - 1); }
int b = fact(10);
```

| 维度 | 模板元编程 | `constexpr` 函数 |
|------|-----------|-----------------|
| 语法 | 类模板 + 特化，与普通代码毫无相似之处 | 就是普通函数 |
| 参数 | 只能是类型和整型/枚举等非类型模板实参 | 任意字面量类型，含浮点、自定义类 |
| 浮点计算 | **不可能**（模板实参不能是浮点） | 可以 |
| 运行期复用同一份逻辑 | 不能 | 能（同一函数两种用法） |
| 编译速度 | 每个 `N` 实例化一个类型，符号表爆炸 | 常量求值器直接算，通常快得多 |
| 调试 | 报错是几十行模板展开 | 报错定位到具体行 |
| 类型层面的操作 | **强项**（类型列表、类型变换） | 做不到（`constexpr` 只算值） |

结论：**算值用 `constexpr`，算类型用模板**。这也是为什么后面第 6 节的类型特征仍然靠模板特化实现 —— 那是 TMP 无法被 `constexpr` 取代的部分。

### 2.9 陷阱

**① 单 return 限制导致可读性崩塌。** 复杂逻辑写成一长串嵌套三目运算符后基本不可维护。C++11 下的实用建议：拆成多个小的 `constexpr` 辅助函数（就像上面的 `sin_term` / `sin_series`），每个只做一件事。

**② 递归深度有上限。** GCC 默认 `-fconstexpr-depth=512`：

```
error: 'constexpr' evaluation depth exceeds maximum of 512
       (use '-fconstexpr-depth=' to increase the maximum)
```

同时还有 `-fconstexpr-ops-limit`（总操作数上限，默认 3300 万）和 `-fconstexpr-loop-limit`。朴素递归 `fib(40)` 会因为 \(O(2^n)\) 次调用触发操作数上限 —— 编译期计算的复杂度和运行期是一样的，只是账记在编译时间上。

**③「以为编译期算了，其实没有」。** 见 [2.1](#21-原理constexpr-是许可不是保证)。三种验证手段：

| 手段 | 做法 | 强度 |
|------|------|------|
| `static_assert` | `static_assert(f(x) == expected, "...");` | **最强**，不通过就编译失败 |
| `constexpr` 局部变量 | `constexpr auto v = f(x);` | 强，强制进入常量语境 |
| 看汇编 | `g++ -O0 -S`，搜 `call` | 直观，但结论依赖优化等级 |

**④ 参数是运行期值时静默退化。** 模板参数化的场景里尤其危险：`f(n)` 里 `n` 是形参就一定走运行期，哪怕调用方传的是字面量。想强制编译期，把值挪到模板非类型实参上：`template <int N> void f()`。

**⑤ `constexpr` 静态数据成员在 C++11 仍需类外定义。** 如果被 odr-use（取地址、绑引用），必须在某个 TU 里写一行 `template <...> constexpr int Table<...>::values[N];`。C++17 起 `static constexpr` 隐含 `inline`，这行可以省。

---

## 3. noexcept：把「不抛异常」写进类型系统

### 3.1 原理：`noexcept` 有两副面孔

同一个关键字在两个位置是两个完全不同的东西：

```cpp
void f() noexcept;              // ① 说明符（specifier）：声明 f 不抛异常
bool b = noexcept(f());         // ② 运算符（operator）：编译期判断 f() 是否可能抛
```

**说明符**是对编译器的承诺：「这个函数不会有异常逃出来」。编译器据此不生成异常处理相关的代码；一旦承诺被违反，直接调用 `std::terminate`。

**运算符**是编译期的**布尔常量**，不求值它的操作数（和 `sizeof`、`decltype` 一样是未求值语境）。它的判定规则是纯语法的：只要表达式里任何一个子表达式**可能**抛异常，结果就是 `false`。

```cpp
void may_throw()   { throw std::runtime_error("boom"); }
void never_throw() noexcept {}

static_assert(!noexcept(may_throw()),  "没标 noexcept，编译器只能假设它会抛");
static_assert( noexcept(never_throw()), "标了就是 true");
static_assert( noexcept(1 + 1),         "内建运算不抛");
static_assert(!noexcept(new int),       "operator new 可能抛 bad_alloc");
```

第一条要特别注意：`noexcept(expr)` 判断的是**声明**而不是实现。一个函数体里明明不会抛异常，但没标 `noexcept`，运算符就返回 `false`。它查的是类型系统里的事实，不做程序分析。

### 3.2 与 C++98 `throw()` 的区别：为什么 `noexcept` 能生成更快的代码

C++98 的动态异常规格 `void f() throw(A, B);` 声明「只会抛 A 或 B」。它的问题在**违约时的语义**：

```
throw() 违约时的流程（C++98）：
    f 抛出 std::bad_alloc
        ↓
    运行期检查：bad_alloc 在允许列表里吗？   ← 需要编译器在 f 外面包一层检查代码
        ↓ 不在
    调用 std::unexpected()
        ↓
    unexpected_handler（用户可替换）可以再抛一个新异常
        ↓
    如果新异常也不在列表里 → 换成 std::bad_exception 或 terminate
        ↓
    整个过程要求栈可展开 → 所有帧的展开信息必须保留

noexcept 违约时的流程（C++11）：
    f 抛出任何异常
        ↓
    std::terminate()          ← 不要求栈展开，不需要检查代码
```

关键差别：`throw()` 承诺「不合规的异常会被转换」，这是一个**必须在运行期兑现的语义**，所以编译器要在函数出口插入检查代码、并保留完整的展开表；`noexcept` 承诺「不合规就地去死」，**不要求栈展开**，编译器可以直接把这个函数的展开信息扔掉，调用方也不必为它准备清理路径。

| 维度 | `throw()`（C++98） | `noexcept`（C++11） |
|------|-------------------|---------------------|
| 违约后果 | `std::unexpected()` → 可能转换成别的异常 | `std::terminate()` |
| 是否要求栈展开 | **要求**（handler 可能再抛，需要能继续展开） | **不要求**（实现可以直接终止） |
| 运行期检查代码 | 需要 | 不需要 |
| 生成的代码体积 | 更大 | 更小 |
| 能否带异常列表 | 能（`throw(A, B)`） | 不能（只有「抛/不抛」二值） |
| 能否条件化 | 不能 | 能（`noexcept(cond)`） |
| 能否编译期查询 | 不能 | 能（`noexcept(expr)` 运算符） |
| 标准状态 | C++11 **弃用**，C++17 移除（`throw()` 留作 `noexcept` 的弃用同义词），C++20 彻底删除 | 现行 |

实践共识（早在 C++11 之前就形成）：**动态异常规格是失败的设计**，除了 `throw()` 之外的形式几乎无人使用。C++11 用 `noexcept` 只保留了确实有价值的那个二值信息。

### 3.3 条件式 `noexcept` 与「完美传播」惯用法

泛型代码没法预先知道自己会不会抛 —— 取决于模板参数。所以说明符可以带条件：

```cpp
template <typename T>
void maybe(T& t) noexcept(std::is_nothrow_copy_constructible<T>::value);
```

更常见的是让「外层是否 noexcept」完全跟随「内层表达式是否 noexcept」，于是出现了 `noexcept(noexcept(...))` 这种一眼看不懂的写法：

```cpp
template <typename T>
class Wrapper
{
public:
    // 外层 noexcept(...) 是说明符，内层 noexcept(...) 是运算符
    void work() noexcept(noexcept(std::declval<T&>().work()))
    {
        value_.work();
    }
private:
    T value_;
};

static_assert( noexcept(std::declval<Wrapper<QuietWorker>&>().work()), "内层不抛，外层也不抛");
static_assert(!noexcept(std::declval<Wrapper<NoisyWorker>&>().work()), "内层可能抛，外层也不敢保证");
```

这个惯用法确实很丑，而且随函数体变化容易忘记同步（内层写的表达式必须和函数体里真正执行的表达式一致，否则承诺就是错的）。标准库里到处都是它，因为在 C++11 没有更好的办法。C++20 有了 concepts 也没能改善这一点。

### 3.4 哪些函数应该标 `noexcept`

判断标准只有一条：**这个函数是否在任何情况下都不可能有异常逃出**。如果答案是「是」，标上；如果不确定，不标。

| 函数 | 是否 noexcept | 原因 |
|------|--------------|------|
| **析构函数** | **隐式已是** | C++11 起析构函数默认 `noexcept`，抛异常的析构在栈展开中会直接 terminate |
| **移动构造 / 移动赋值** | **强烈建议显式标** | 直接影响 `std::vector` 等容器的扩容策略，见 [3.5](#35-标准库如何靠-noexcept-做优化) |
| **`swap`** | 建议（条件式） | 泛型算法大量依赖 swap 不抛 |
| **内存释放函数** | 隐式已是 | `operator delete` 默认 `noexcept` |
| **默认构造函数** | 视情况 | 只有确实不分配资源时才标 |
| **拷贝构造 / 拷贝赋值** | 通常**不能** | 一般要分配内存，可能抛 `bad_alloc` |
| **返回容器 / 字符串的函数** | 通常**不能** | 同上 |
| **`main`、线程入口** | 不要标 | 想看到异常的诊断信息 |

移动操作是重点：一个「把指针搬过去、把源置空」的移动构造本质上不可能抛，但如果不显式标 `noexcept`，编译器不会替你推断（只有编译器**隐式生成**的移动操作才会自动推导 noexcept 属性）。

### 3.5 标准库如何靠 `noexcept` 做优化

`std::vector` 扩容要提供**强异常保证**：要么全部搬完，要么容器状态完全不变。

```
vector 扩容的两条路：

移动构造是 noexcept：
    分配新内存 → 逐个 move 旧元素 → 销毁旧元素 → 释放旧内存
    move 不会抛，所以不需要回滚方案

移动构造可能抛：
    分配新内存 → 逐个 copy 旧元素 → 销毁旧元素 → 释放旧内存
                    ↑ 中途抛异常时，旧内存里的元素还完好无损，直接释放新内存即可
    如果用 move，抛异常时源元素已经被搬空了一半，无法恢复 → 破坏强保证
```

实现这个选择的就是 `std::move_if_noexcept`：移动不抛时返回 `T&&`（走移动），否则返回 `const T&`（走拷贝）。

```cpp
static_assert(std::is_rvalue_reference<decltype(std::move_if_noexcept(safe))>::value,  "走移动");
static_assert(!std::is_rvalue_reference<decltype(std::move_if_noexcept(risky))>::value, "退化成拷贝");
```

配套示例里两个类只差一个 `noexcept`，实测行为（`reserve(1)` 后连续两次 `push_back`，第二次必然触发重新分配）：

```
    SafeMove ：扩容后 拷贝构造 0 次，移动构造 3 次
    RiskyMove：扩容后 拷贝构造 1 次，移动构造 2 次
```

两次 `push_back(T())` 各自把临时对象移动进容器（2 次移动），差异在搬迁那 1 个已有元素上：`SafeMove` 移动，`RiskyMove` 拷贝。元素越大、数量越多，这个差距越夸张 —— 一个 `noexcept` 的有无可以让 `vector<std::string>` 的扩容成本相差一个数量级。移动语义与容器扩容的完整分析见[移动语义教程](./cpp11_move_semantics_tutorial.md)。

其他依赖 `noexcept` 的地方：`std::swap` 的条件 noexcept 传播、`std::terminate` 路径的优化、`std::vector::push_back` 与 `std::deque` 的异常保证等级、`std::function` 的小对象优化判定。

### 3.6 陷阱

**① 标错了比不标更糟。** 给可能抛的函数标 `noexcept`，异常发生时直接 `std::terminate` —— 你连 `catch` 的机会都没有。这比未定义行为「礼貌」（行为确定），但一样致命。

```cpp
void load(const std::string& path) noexcept   // 危险
{
    std::ifstream f(path);
    std::string content((std::istreambuf_iterator<char>(f)), {});  // 可能抛 bad_alloc
}
```

**② `noexcept` 不参与重载。** 不能靠它区分两个函数：

```cpp
void f(int);
void f(int) noexcept;   // 错误：重定义
```

**③ C++11/14 里 `noexcept` 不是函数类型的一部分。** 所以下面的赋值在 C++11 是**合法**的，一个不抛的保证被悄悄丢掉：

```cpp
void g() noexcept;
void (*p)() = g;        // C++11/14：合法
void (*q)() noexcept = g;
```

C++17 起 `noexcept` 进入函数类型，只允许「noexcept → 非 noexcept」这一个方向的转换，反方向是错误。这是 C++17 的一个**破坏性变更**（模板可以在 noexcept 上特化了）。

**④ 条件式 `noexcept` 里的表达式写错了不会有人提醒你。** `noexcept(noexcept(a.f()))` 里如果函数体实际调用的是 `a.g()`，编译器不会检查两者一致性。

**⑤ 用 `static_assert` 自查。** 写完移动构造，立刻加一行断言，比 code review 靠得住：

```cpp
static_assert(std::is_nothrow_move_constructible<MyType>::value, "MyType 的移动必须是 noexcept");
static_assert(std::is_nothrow_swappable<MyType>::value, "...");   // C++17
```

---

## 4. 变参模板：参数包与包展开

### 4.1 原理：两种「包」和一个「展开」

变参模板引入三个新概念：

```cpp
template <typename... Ts>      // ① 模板参数包：Ts 代表 0 个或多个类型
void f(Ts... args)             // ② 函数参数包：args 代表 0 个或多个函数参数
{
    g(args...);                // ③ 包展开：args... 展开成逗号分隔的列表
}
```

**包不是一个实体，而是「一串东西的占位符」。** 你不能直接用 `args`（那是语法错误），只能对它做两件事：用 `sizeof...` 问长度，或者用 `...` 展开它。

**包展开的语义**：`pattern...` 里 `...` 前面的整个表达式是**模式（pattern）**，展开结果是「把模式里的包依次替换成第 0、1、2… 个元素，用逗号连起来」。

```
包 args = {a, b, c}

模式        →  展开结果
args...     →  a, b, c
f(args)...  →  f(a), f(b), f(c)
&args...    →  &a, &b, &c
args + 1... →  a + 1, b + 1, c + 1
```

展开只能出现在**语法上接受逗号分隔列表**的地方：函数实参列表、模板实参列表、初始化列表、基类列表、构造函数初始化列表、`sizeof...`、属性列表、lambda 捕获列表。

### 4.2 编译器到底生成了什么

拿最常见的递归打印为例：

```cpp
void print()                                    // 终止重载（非模板）
{
    std::cout << '\n';
}

template <typename T, typename... Rest>
void print(const T& first, const Rest&... rest)
{
    std::cout << first;
    if (sizeof...(rest) != 0)
    {
        std::cout << ", ";
    }
    print(rest...);                             // 包每次少一个元素
}

print(1, "a", 2.5);
```

`print(1, "a", 2.5)` 触发的实例化链条（下面的签名是 `g++ -std=c++11` 用 `__PRETTY_FUNCTION__` 实测打出来的）：

```
print(1, "a", 2.5)
│
├─► 实例化 #1  print<int, char[2], double>(const int&, const char(&)[2], const double&)
│   │   输出 1，输出 ", "
│   └─► print("a", 2.5)
│       │
│       ├─► 实例化 #2  print<char[2], double>(const char(&)[2], const double&)
│       │   │   输出 a，输出 ", "
│       │   └─► print(2.5)
│       │       │
│       │       ├─► 实例化 #3  print<double>(const double&)
│       │       │   │   输出 2.5，sizeof...(rest) == 0 所以不输出 ", "
│       │       │   └─► print()
│       │       │       │
│       │       │       └─► 非模板重载 print()   ◄── 递归终点，输出换行
```

**四个函数体真实存在于目标文件里**（除非被内联优化掉），不是一个循环。这带来两个直接后果：

- 参数个数每变一次，就多一整套实例化。`print` 被用 1/2/3/4 个参数调用过，就会生成 4 个模板实例。这是变参模板影响编译时间和代码体积的根源。
- 参数**类型**不同也算不同实例：`print(1, 2)` 和 `print(1, 2.0)` 是两个不同的函数。

注意实例化 #1 里 `T` 被推导成 `char[2]` 而不是 `const char*`：形参写成 `const T&` 时字符串字面量**不会退化成指针**，`T` 就是数组类型。想要退化，形参得写成按值传递的 `T`。

`print(rest...)` 里为什么要有非模板的 `print()` 终止重载？因为 `rest` 空掉时调用变成 `print()`，模板版本要求至少一个 `first` 形参，匹配不上。C++17 有了 `if constexpr` 可以在函数内部剪掉递归分支，C++11 只能靠重载。

### 4.3 `sizeof...`

`sizeof...(X)` 返回包 `X` 的元素个数，是 `std::size_t` 类型的编译期常量：

```cpp
template <typename... Ts>
void f(const Ts&... args)
{
    static_assert(sizeof...(Ts) == sizeof...(args), "类型包和值包长度必然相同");
    std::cout << sizeof...(Ts);
}
```

它和 `sizeof` 是两个不同的运算符（注意 `sizeof...(args)` 是「args 有几个」，不是「args 占多少字节」）。类型包和值包长度总是相等，写哪个都一样。

### 4.4 C++11 处理参数包的三种技术

C++17 有了折叠表达式 `(f(args), ...)`，一行就能对包里每个元素做一件事。C++11 没有，只有下面三招。**认识这三招是读懂 C++11 时代模板库的前提。**

#### a. 递归 + 终止重载

见 [4.2](#42-编译器到底生成了什么)。适用范围最广：可以在每个元素之间插入不同行为（比如分隔符）、可以携带累积状态、可以提前退出。

```cpp
int sum() { return 0; }                            // 终止

template <typename T, typename... Rest>
T sum(T first, Rest... rest)
{
    return first + sum(rest...);
}
// sum(1, 2, 3, 4, 5) == 15
```

代价：实例化数量随参数个数线性增长，编译慢；写两个函数才能表达一件事。

#### b. 初始化列表展开

把「对每个元素做一件事」塞进一个数组的初始化式里：

```cpp
template <typename... Ts>
void print_all(const Ts&... args)
{
    int dummy[] = {0, ((std::cout << args << ' '), 0)...};
    (void)dummy;
}
```

拆解这行的每个部件：

| 部件 | 作用 |
|------|------|
| `(std::cout << args << ' ')` | 真正要执行的动作，对包里每个元素做一次 |
| `, 0` | 逗号表达式，把动作的结果丢掉、整体产出 `int` 类型的 `0`，好放进 `int` 数组 |
| 外层的 `( )` | 必要：防止 `,` 被当成初始化列表的元素分隔符 |
| `...` | 包展开，产生 `(动作1, 0), (动作2, 0), (动作3, 0)` |
| 开头的 `0,` | 空包时数组会变成 `int dummy[] = {}`，零长数组非法，所以补一个元素 |
| `(void)dummy` | 消除 `-Wunused-variable` 警告 |

**为什么必须用初始化列表而不是逗号表达式？** 因为**求值顺序**。花括号初始化列表里各元素的求值顺序被标准规定为**严格从左到右**；而下面这种「逗号表达式技巧」的求值顺序在 C++17 之前是**未指定**的：

```cpp
// 危险：C++11/14 下 f(a), f(b), f(c) 的执行顺序不确定
template <typename... Ts>
void bad(Ts... args)
{
    int dummy = 0;
    (void)std::initializer_list<int>{(dummy = (f(args), 0))...};   // 这样才有序
}
```

打印、序列化、日志这类**顺序敏感**的操作必须走初始化列表。等价的另一种写法是直接构造一个临时 `initializer_list`：

```cpp
(void)std::initializer_list<int>{((std::cout << args << ' '), 0)...};
```

这个版本不需要「开头补 0」（空的 `initializer_list` 合法），但需要 `(void)` 消除 `-Wunused-value` 警告，并且要 `#include <initializer_list>`（`<iostream>` 通常已间接包含）。

#### c. 模式展开

不需要逐个「执行」，只需要逐个「变换」再整体传下去时，直接写模式：

```cpp
int twice(int v)               { return v * 2; }
int sum3(int a, int b, int c)  { return a + b + c; }

template <typename... Ts>
int sum3_of_twice(Ts... args)
{
    return sum3(twice(args)...);   // 展开成 sum3(twice(a), twice(b), twice(c))
}
```

这是最干净的一招，但只在「包长度恰好匹配目标函数的参数个数」时可用。完美转发本质上也是模式展开。

### 4.5 展开位置：`f(args)...` vs `f(args...)`

这是变参模板最容易写错的地方。`...` 的位置决定模式的边界：

| 写法 | 展开成 | 语义 |
|------|--------|------|
| `f(args...)` | `f(a, b, c)` | 调用 `f` **一次**，整个包作为实参列表 |
| `f(args)...` | `f(a), f(b), f(c)` | 调用 `f` **三次**，产出一个逗号分隔列表 |
| `f(g(args)...)` | `f(g(a), g(b), g(c))` | 先逐个变换，再整体传给 `f` 一次 |
| `f(g(args))...` | `f(g(a)), f(g(b)), f(g(c))` | 每个元素各走一遍 `g` 再走 `f` |
| `h(x, args...)` | `h(x, a, b, c)` | 包可以和普通实参混用 |
| `std::forward<Ts>(args)...` | `std::forward<T1>(a), std::forward<T2>(b), ...` | **两个包同步展开**（长度必须相同） |

```cpp
template <typename... Ts>
void demo(Ts... args)
{
    print(args...);        // 打印一行："a, b, c"
    // print(args)...;     // 语法错误：语句位置不接受逗号分隔列表
    int d[] = {0, (print(args), 0)...};  // 打印三行，每行一个元素
    (void)d;
}
```

记住两条：**`...` 展开的是它前面那个最小完整模式**；**展开只能出现在接受逗号列表的语法位置**。

### 4.6 参数包的完美转发

`emplace_back`、`make_shared`、工厂函数的标准套路 —— 两个包（`Args` 和 `args`）同步展开：

```cpp
template <typename T, typename... Args>
std::unique_ptr<T> MakeUnique(Args&&... args)
{
    return std::unique_ptr<T>(new T(std::forward<Args>(args)...));
}

std::unique_ptr<Widget> w = MakeUnique<Widget>(7, std::string("name"));
```

`Args&&... args` 是**转发引用包**：每个元素独立推导，左值实参得到 `T&`，右值实参得到 `T&&`。`std::forward<Args>(args)...` 把每个元素的值类别原样还原。三个环节缺一不可：形参必须是 `Args&&`（不能是 `const Args&`）、必须逐个 `forward`、`forward` 的模板实参必须是 `Args` 而不是 `Args&&`。详细机理见[移动语义与完美转发](./cpp11_move_semantics_tutorial.md)。

C++11 标准库漏掉了 `std::make_unique`（C++14 补上），所以这个函数是几乎每个 C++11 项目都会自己写一遍的东西。

### 4.7 C++98 的替代方案有多痛苦

| 方案 | 致命问题 |
|------|---------|
| 可变参数宏 + `va_list`（`printf` 风格） | **完全不类型安全**：格式串和实参不匹配就是未定义行为；不能传非 POD（传 `std::string` 给 `%s` 直接崩）；拿不到实参个数，得靠约定（结尾 `NULL`、或格式串自己数） |
| 穷举重载 | `boost::tuple` 写了 10 个参数的版本，`boost::bind` 写了 9 个 —— 全靠预处理器代码生成器（Boost.PP）批量吐出来。超过上限就用不了，编译错误信息灾难，头文件巨大 |
| 类型擦除 + 容器 | 只能处理同一族类型，且引入运行期开销 |
| 手写代码生成器 | 需要额外构建步骤 |

变参模板一次解决全部问题：类型安全、个数任意、零运行期开销、编译期可检查。`std::tuple`、`std::function`、`emplace_back`、`std::thread` 的构造函数、`std::make_shared` 全都建立在它上面。

### 4.8 陷阱

**① 展开位置写错**，见 [4.5](#45-展开位置fargs-vs-fargs)。这是最高频的错误，症状通常是一堆莫名其妙的「无法把 N 个实参传给 1 个形参的函数」。

**② 空包时的终止重载选择。** 递归写法必须保证包空掉时有一个能匹配的重载：

```cpp
void print() {}                                   // 处理空包
template <typename T, typename... R>
void print(const T&, const R&... r) { print(r...); }

print();   // 直接匹配非模板版本
```
反过来，如果终止条件写成「单参数模板」，那么零参数调用就会失败：

```cpp
template <typename T> void bad(const T&) {}       // 终止条件是「剩 1 个」
template <typename T, typename... R>
void bad(const T& t, const R&... r) { /* ... */ }
bad();     // 编译错误：没有匹配的重载
```

**③ 模板参数包在类模板里必须放最后。** 编译器实测报错：

```
error: parameter pack 'Ts' must be at the end of the template parameter list
```

**函数模板是例外**：包后面可以有别的模板参数，只要它们能被推导或被显式指定。

```cpp
template <typename... Ts, typename Last>
void f(Ts... a, Last l);          // 合法，但 Ts 是非推导语境
f<int, int>(1, 2, 3);             // 必须显式给出 Ts
f(1);                             // 也行：Ts 推导为空包，Last = int
```

实践中的可用形式是把包放在返回类型/首个参数之外，例如 `template <typename R, typename... Ts> R make(Ts&&...)` —— `R` 必须显式指定，`Ts` 靠推导。

**④ 包展开后的形参无法推导。** 函数参数列表里，出现在包展开之后的形参处于非推导语境，实践上等于不能用。

**⑤ 递归导致的编译期爆炸。** 递归深度 = 参数个数，每层一个实例。`std::tuple` 早期实现的递归继承在参数超过几十个时会显著拖慢编译；现代实现改用多重继承 + 索引展开（见 [5.4](#54-indexseq编译期整数序列)）把深度压到 \(O(1)\)。

**⑥ 别忘了 `(void)`。** `int dummy[] = {...}` 和 `std::initializer_list<int>{...}` 两种技巧都会在 `-Wall -Wextra` 下产生 unused 警告，必须显式丢弃。

---

## 5. 手写 Tuple 与 IndexSeq

这一节把前面的东西组装成两个真实的库设施。手写它们的价值在于：`std::tuple` 和 `std::index_sequence` 的实现里没有任何编译器魔法，全部是前面讲过的机制。

### 5.1 递归继承实现 Tuple

思路：每一层只存**一个**元素，剩下的交给基类。

```cpp
template <typename... Ts>
class Tuple;

template <>                       // 递归终点：空 Tuple
class Tuple<>
{
};

template <typename Head, typename... Tail>
class Tuple<Head, Tail...> : public Tuple<Tail...>
{
public:
    Tuple() : Tuple<Tail...>(), head_() {}
    Tuple(const Head& h, const Tail&... t) : Tuple<Tail...>(t...), head_(h) {}

    Head&       head()       { return head_; }
    const Head& head() const { return head_; }

private:
    Head head_;
};
```

`Tuple<int, double, std::string>` 展开后的继承链：

```
Tuple<int, double, std::string>          head_ : int
        │  继承
        ▼
Tuple<double, std::string>               head_ : double
        │  继承
        ▼
Tuple<std::string>                       head_ : std::string
        │  继承
        ▼
Tuple<>                                  空类（递归终点）
```

三个类型 → 四个类被实例化。构造函数的初始化列表里 `Tuple<Tail...>(t...)` 是一次包展开：把除首元素外的实参全部转交基类。

### 5.2 `get<N>` 的原理

`get<N>` 要解决两个问题：**返回类型是什么**、**数据在哪一层**。两者都靠一个类型层面的 traits 回答：

```cpp
template <std::size_t N, typename TupleT>
struct TupleElement;

template <typename Head, typename... Tail>            // N 减到 0：就是这一层
struct TupleElement<0, Tuple<Head, Tail...> >
{
    typedef Head type;                                // 元素类型
    typedef Tuple<Head, Tail...> holder;              // 持有它的那一层基类
};

template <std::size_t N, typename Head, typename... Tail>   // N > 0：脱掉一层，N 减一
struct TupleElement<N, Tuple<Head, Tail...> > : TupleElement<N - 1, Tuple<Tail...> >
{
};
```

`TupleElement<2, Tuple<int, double, std::string> >` 的求解过程：

```
TupleElement<2, Tuple<int, double, string>>
    继承 TupleElement<1, Tuple<double, string>>
        继承 TupleElement<0, Tuple<string>>       ◄── 命中 N == 0 的偏特化
            type   = string
            holder = Tuple<string>
```

有了 `holder`，`get<N>` 只是一次向上转型：

```cpp
template <std::size_t N, typename... Ts>
typename TupleElement<N, Tuple<Ts...> >::type& get(Tuple<Ts...>& t)
{
    typedef typename TupleElement<N, Tuple<Ts...> >::holder Holder;
    return static_cast<Holder&>(t).head();     // 转到对应那层基类，取它的 head_
}
```

**零运行期开销**：`static_cast` 到基类只是一次编译期已知的偏移调整，`head()` 会被内联。`get<N>(t)` 编译后就是一条相对基址的访存指令。

递归继承链上不会出现重复类型（每层的 `Tail...` 长度都不同），所以即使 `Tuple<int, int, int>` 也不会有基类二义性。

### 5.3 内存布局

基类子对象排在派生类成员之前，所以**元素在内存里的顺序是反的**。实测 `Tuple<char, int, double>`：

```
sizeof(Tuple<char,int,double>) = 16
偏移:  0                       8       12   13        16
      ┌───────────────────────┬───────┬────┬─────────┐
      │  double (get<2>)      │ int   │char│ ▓填充3▓ │
      │  Tuple<double> 的成员  │get<1> │g<0>│         │
      └───────────────────────┴───────┴────┴─────────┘
      └─ Tuple<char,int,double> ────────────────────────┘
        └─ Tuple<int,double> ──────────────┘
          └─ Tuple<double> ───┘
```

配套示例直接打印了三个元素相对对象首地址的偏移：`char@12, int@8, double@0`。

这也解释了为什么标准明确规定 `std::tuple` 元素的**内存顺序未指定** —— libstdc++ 的实现和上面一样是反序的，MSVC 也是反序，但你不能依赖这一点。空的 `Tuple<>` 作为基类会被**空基类优化（EBO）**掉，不占空间。内存布局与对齐填充的细节见[内存对齐教程](../misc/alignof_alignas_tutorial.md)。

### 5.4 IndexSeq：编译期整数序列

有了 tuple 就会遇到一个问题：怎么把 `tuple` 的元素**一次性**摊开成函数实参？需要一个「编译期整数序列」`0, 1, 2, ..., N-1` 用来做包展开。C++14 提供 `std::index_sequence` / `std::make_index_sequence`，C++11 只能自己写：

```cpp
template <std::size_t... Is>
struct IndexSeq
{
};

template <std::size_t N, std::size_t... Is>
struct MakeIndexSeqHelper : MakeIndexSeqHelper<N - 1, N - 1, Is...>
{
};

template <std::size_t... Is>                    // N 减到 0：收工
struct MakeIndexSeqHelper<0, Is...>
{
    typedef IndexSeq<Is...> type;
};

template <std::size_t N>
struct MakeIndexSeq
{
    typedef typename MakeIndexSeqHelper<N>::type type;
};

static_assert(std::is_same<MakeIndexSeq<3>::type, IndexSeq<0, 1, 2> >::value, "");
```

关键在 `MakeIndexSeqHelper<N - 1, N - 1, Is...>` 这一行：每次递归把 `N-1` **插到包的最前面**，同时 `N` 自减。所以序列是从大到小往前塞、最终得到升序的：

```
MakeIndexSeq<4> 的展开过程（第一个参数是计数器，其余是已积累的索引）

MakeIndexSeqHelper<4>                 包 = {}
  └─ MakeIndexSeqHelper<3, 3>         包 = {3}
       └─ MakeIndexSeqHelper<2, 2, 3>      包 = {2,3}
            └─ MakeIndexSeqHelper<1, 1, 2, 3>   包 = {1,2,3}
                 └─ MakeIndexSeqHelper<0, 0, 1, 2, 3>   ◄── 命中特化
                      typedef IndexSeq<0, 1, 2, 3> type;
```

这是 \(O(N)\) 次实例化的朴素版本。标准库实现用二分拼接（把 `[0,N/2)` 和 `[N/2,N)` 两半分别生成再偏移拼起来）把实例化深度压到 \(O(\log N)\)，因为深度 500 以上的模板递归会撞上编译器上限。

**用 IndexSeq 实现 `apply`** —— 把索引包展开成 `get<0>(t), get<1>(t), ...`：

```cpp
template <typename F, typename... Ts, std::size_t... Is>
auto apply_impl(F f, const Tuple<Ts...>& t, IndexSeq<Is...>) -> decltype(f(get<Is>(t)...))
{
    return f(get<Is>(t)...);        // ◄── 这一行是全部的魔法
}

template <typename F, typename... Ts>
auto apply(F f, const Tuple<Ts...>& t)
    -> decltype(apply_impl(f, t, typename MakeIndexSeq<sizeof...(Ts)>::type()))
{
    return apply_impl(f, t, typename MakeIndexSeq<sizeof...(Ts)>::type());
}
```

`IndexSeq<Is...>` 形参是个**空对象**，唯一作用是把类型里的索引包带进函数、让编译器能推导出 `Is...`。这个「传一个空标签把编译期信息运进函数」的手法和 [6.8](#68-标签分派tag-dispatching) 的标签分派是同一个思路。

注意 `apply_impl` 的模板参数列表里有**两个包**（`Ts...` 和 `Is...`）—— 函数模板允许这样，因为两个包分别从两个形参里推导。`auto ... -> decltype(...)` 是 C++11 的尾置返回类型（不是 C++14 的返回类型推导），必须把表达式重写一遍。

**用 IndexSeq 做编译期查表** —— 把 `constexpr` 函数的结果铺进一个 `constexpr` 数组：

```cpp
constexpr int fib(int n) { return n < 2 ? n : fib(n - 1) + fib(n - 2); }

template <typename Seq>
struct FibTable;

template <std::size_t... Is>
struct FibTable<IndexSeq<Is...> >
{
    static constexpr int values[sizeof...(Is)] = {fib(static_cast<int>(Is))...};
};

template <std::size_t... Is>                     // C++11 仍需类外定义
constexpr int FibTable<IndexSeq<Is...> >::values[sizeof...(Is)];

typedef FibTable<MakeIndexSeq<16>::type> Fib16;
static_assert(Fib16::values[10] == 55, "查表结果在编译期就必须是对的");
```

`static_assert` 能通过，说明这 16 个值确实在编译期算完并写进了只读段；运行期访问 `Fib16::values[i]` 只有一次访存，没有任何计算。这就是「编译期查表」的完整形态 —— `constexpr` 负责算值，变参模板负责铺开。

---

## 6. 类型特征与 SFINAE

### 6.1 原理：traits 就是模板特化

类型特征（type traits）是「输入类型，输出编译期常量或类型」的模板。实现机制只有一个：**模板特化**。主模板给默认答案，特化给特殊答案。

```cpp
// 主模板说「不是指针」
template <typename T> struct IsPointer      { static const bool value = false; };
// 偏特化说「T* 是指针」
template <typename T> struct IsPointer<T*>  { static const bool value = true;  };

static_assert(IsPointer<int*>::value, "");
static_assert(!IsPointer<int>::value, "");
```

三个最基础的 traits，各自只有几行：

```cpp
// ① 类型分类：IsPointer（顶层 cv 限定要单独处理）
template <typename T> struct IsPointer                    : FalseType {};
template <typename T> struct IsPointer<T*>                : TrueType  {};
template <typename T> struct IsPointer<T* const>          : TrueType  {};
template <typename T> struct IsPointer<T* volatile>       : TrueType  {};
template <typename T> struct IsPointer<T* const volatile> : TrueType  {};

// ② 类型变换：输出 ::type
template <typename T> struct RemoveConst          { typedef T type; };
template <typename T> struct RemoveConst<const T> { typedef T type; };

// ③ 类型关系：靠「两个参数相同」这个偏特化
template <typename A, typename B> struct IsSame       : FalseType {};
template <typename T>             struct IsSame<T, T> : TrueType  {};
```

`IsPointer` 需要四个特化是因为 `int* const` 匹配不上 `T*`（顶层 `const` 让类型不同了）。这种「cv 组合爆炸」是手写 traits 的常见坑，标准库内部用 `remove_cv` 先归一化再判断。

值得注意的是：**`std::is_pointer` 之类可以纯库实现，但有些 traits 必须靠编译器内建**。`std::is_trivially_copyable`、`std::is_polymorphic`、`std::is_standard_layout`、`std::is_base_of` 用纯模板写不出来，libstdc++ 里它们直接映射到 `__is_trivially_copyable(T)` 这样的编译器扩展。

### 6.2 `std::integral_constant`：所有谓词型 traits 的基础

`integral_constant<T, v>` 把「一个编译期常量」包装成「一个类型」。完整实现就这么点：

```cpp
template <typename T, T v>
struct IntegralConstant
{
    static constexpr T value = v;
    typedef T value_type;
    typedef IntegralConstant<T, v> type;

    constexpr operator T() const { return v; }     // 隐式转换：对象本身能当值用
};

template <typename T, T v>
constexpr T IntegralConstant<T, v>::value;         // C++11 需要类外定义

typedef IntegralConstant<bool, true>  TrueType;    // std::true_type
typedef IntegralConstant<bool, false> FalseType;   // std::false_type
```

四个成员各有用途：

| 成员 | 用途 |
|------|------|
| `::value` | 取出常量值，用在 `static_assert`、`enable_if`、`if` 里 |
| `operator T()` | 让 `TrueType()` 这个**对象**能直接参与运算、作为函数实参 |
| `::type` | 让 traits 可以互相组合（`std::conditional` 等需要它） |
| `::value_type` | 泛型代码里查询常量的类型 |

`true_type` / `false_type` 是**两个不同的类型**，这才是它的价值所在：它把「布尔值」变成了「可以参与重载决议的类型」，这正是标签分派的基础。所有谓词型 traits（`is_integral`、`is_same`…）都继承自它们，所以自动获得上面四个成员。

### 6.3 `<type_traits>` 分类总表

C++11 的 `<type_traits>` 大约 50 个设施，按「输出什么」分成四类。**类型分类**回答「这个类型是什么」，**类型属性**回答「这个类型能干什么」，两者输出 `bool`；**类型变换**输出 `::type`；**类型关系**接受两个类型、输出 `bool`。

| 类别 | 名称 | 说明 |
|------|------|------|
| 分类 | `is_void`、`is_integral`、`is_floating_point` | 基本类型（`is_integral` 含 `bool` 和 `char`） |
| 分类 | `is_array`、`is_pointer`、`is_reference`、`is_lvalue_reference`、`is_rvalue_reference` | 复合类型 |
| 分类 | `is_enum`、`is_union`、`is_class`、`is_function` | 用户定义类型（`is_class` 不含 union） |
| 分类 | `is_member_object_pointer`、`is_member_function_pointer` | 成员指针 |
| 分类 | `is_arithmetic`、`is_fundamental`、`is_scalar`、`is_object`、`is_compound` | 组合分类 |
| 属性 | `is_const`、`is_volatile`、`is_signed`、`is_unsigned` | cv 限定（只看顶层）与符号性 |
| 属性 | `is_trivial`、`is_trivially_copyable`、`is_standard_layout`、`is_pod` | 布局与平凡性（`is_pod` 在 C++20 弃用） |
| 属性 | `is_empty`、`is_polymorphic`、`is_abstract`、`is_literal_type` | 类的性质（`is_literal_type` 在 C++17 弃用） |
| 属性 | `is_constructible`、`is_default_constructible`、`is_copy_constructible`、`is_move_constructible` | 能否这样构造 |
| 属性 | `is_assignable`、`is_copy_assignable`、`is_move_assignable`、`is_destructible` | 能否这样赋值 / 析构 |
| 属性 | 以上各组的 `is_trivially_*` / `is_nothrow_*` 变体 | 是否平凡 / 是否 `noexcept`（**这是 3.5 节 vector 优化的依据**） |
| 属性 | `alignment_of`、`rank`、`extent` | 对齐、数组维数、某维长度 |
| 变换 | `remove_cv` / `remove_const` / `remove_volatile` / `add_*` | 增删 cv 限定 |
| 变换 | `remove_reference`、`add_lvalue_reference`、`add_rvalue_reference` | 增删引用 |
| 变换 | `remove_pointer`、`add_pointer`、`remove_extent`、`remove_all_extents` | 增删指针、剥数组维度 |
| 变换 | `make_signed`、`make_unsigned`、`underlying_type` | 改符号性、取枚举底层整型 |
| 变换 | `decay` | 模拟按值传参：去引用、去 cv、数组/函数退化成指针 |
| 变换 | `conditional<B, T, F>` | 编译期三目运算符 |
| 变换 | `enable_if<B, T>` | SFINAE 开关，见 [6.6](#66-enable_if-的实现与三种用法) |
| 变换 | `common_type<Ts...>` | 一组类型的公共类型（三目运算符的结果类型） |
| 变换 | `result_of` | 可调用对象的返回类型（C++17 弃用，改用 `invoke_result`） |
| 变换 | `aligned_storage`、`aligned_union` | 满足对齐要求的原始存储（C++23 弃用） |
| 关系 | `is_same<A, B>` | 是否完全同一类型（cv 和引用都算） |
| 关系 | `is_base_of<B, D>` | `B` 是否 `D` 的基类（含自身、含私有继承） |
| 关系 | `is_convertible<F, T>` | 能否隐式转换 |

### 6.4 C++11 的书写负担

C++11 只有主模板，没有简写别名。所以每次用都要写全：

```cpp
typename std::remove_const<T>::type      // C++14 起简写为 std::remove_const_t<T>
std::is_same<A, B>::value                // C++17 起简写为 std::is_same_v<A, B>
```

`typename` 不能省 —— `std::remove_const<T>::type` 是依赖名，编译器不知道它是类型还是静态成员，必须显式告知。

C++11 项目里可以自己补 `_t` 别名（`_v` 需要 C++14 的变量模板，补不了）：

```cpp
template <typename T> using RemoveConstT = typename std::remove_const<T>::type;
template <typename T> using RemoveRefT   = typename std::remove_reference<T>::type;
template <typename T> using DecayT       = typename std::decay<T>::type;
template <bool B, typename T = void> using EnableIfT = typename std::enable_if<B, T>::type;
```

别名模板本身是 C++11 特性，详见[类型推导与别名模板](./cpp11_type_deduction_tutorial.md)。

### 6.5 SFINAE 原理

**SFINAE = Substitution Failure Is Not An Error**：把模板实参代入函数模板的**声明**（返回类型、形参类型、模板形参默认值）时，如果产生了无效类型或表达式，这个候选**只是被静默地从重载集里移除**，不是编译错误。

```cpp
template <typename T>
typename T::value_type first(const T& c) { return *c.begin(); }   // ① 需要 T::value_type

int first(int x) { return x; }                                    // ②

first(42);   // 代入 T = int，int::value_type 无效 → ① 被移除 → 选中 ②，不报错
```

**边界很重要**：只有「立即上下文（immediate context）」里的失败才是 SFINAE。如果替换本身成功、错误发生在**实例化函数体**的时候，那就是硬错误（hard error），编译直接失败：

```cpp
template <typename T>
void f(T t) { t.no_such_member(); }     // 函数体里的错误不是 SFINAE
f(42);                                  // 硬错误，无法被其他重载救回来
```

所以所有 SFINAE 技巧都必须把待检测的表达式放在**签名里**（返回类型、形参类型、模板实参），这解释了后面那些看起来古怪的写法。

### 6.6 `enable_if` 的实现与三种用法

`std::enable_if` 的全部实现就 5 行 —— 主模板故意**不提供** `type`，只有 `true` 的特化才有：

```cpp
template <bool B, typename T = void>
struct EnableIf
{
};                                    // 没有 ::type

template <typename T>
struct EnableIf<true, T>
{
    typedef T type;                   // 只有条件为真时才存在
};
```

于是 `typename EnableIf<false, int>::type` 是一个无效类型 → 触发 SFINAE → 该候选被移除。三种放置位置：

**① 放在返回类型里**（最常见）

```cpp
template <typename T>
typename EnableIf<std::is_integral<T>::value, std::string>::type kind_of(T v)
{
    return "整数 " + std::to_string(v);
}

template <typename T>
typename EnableIf<std::is_floating_point<T>::value, std::string>::type kind_of(T v)
{
    return "浮点 " + std::to_string(v);
}
```

**② 放在额外的模板参数上**（不污染返回类型，且**适用于构造函数**——构造函数没有返回类型）

```cpp
template <typename T, typename EnableIf<std::is_integral<T>::value>::type* = nullptr>
std::string only_integer(T v);
```

**③ 放在多出来的默认实参上**（老代码常见，缺点是污染了函数签名）

```cpp
template <typename T>
std::string only_pointer(T p, typename EnableIf<std::is_pointer<T>::value>::type* = nullptr);
```

| 位置 | 优点 | 缺点 |
|------|------|------|
| 返回类型 | 最紧凑、最常见 | 构造函数用不了；返回类型可读性差 |
| 额外模板参数 | 构造函数可用；返回类型干净 | 会改变模板参数个数，显式指定实参时要小心 |
| 默认实参 | C++03 时代就能用 | 污染函数签名；调用方可能误传 |

**典型应用：按类型特性选实现**

```cpp
template <typename T>
typename EnableIf<std::is_trivially_copyable<T>::value, const char*>::type copy_policy()
{
    return "memcpy 整块搬运";
}

template <typename T>
typename EnableIf<!std::is_trivially_copyable<T>::value, const char*>::type copy_policy()
{
    return "逐个调用拷贝构造";
}
```

两个重载的条件必须**互斥且完备**，否则要么二义性、要么无匹配。这个「条件必须手工保持互补」的负担是 `enable_if` 最被诟病的地方，C++20 的 concepts 用偏序关系彻底解决了它。

### 6.7 成员探测（detection idiom）

「这个类型有没有 `size()` 成员？」—— 这是 C++11 泛型库最常见的需求，也是 SFINAE 最精彩的应用。

**写法 A：`decltype` + 逗号表达式 + 重载优先级**

```cpp
template <typename T>
class HasSize
{
    // 能形成这个 decltype 的类型才匹配这个候选
    template <typename U>
    static auto probe(int) -> decltype(std::declval<const U&>().size(), std::true_type());

    // 兜底：省略号形参的转换序列最差
    template <typename U>
    static std::false_type probe(...);

public:
    static const bool value = decltype(probe<T>(0))::value;
};

static_assert( HasSize<std::string>::value,      "string 有 size()");
static_assert( HasSize<std::vector<int> >::value, "vector 有 size()");
static_assert(!HasSize<int>::value,               "int 没有成员");
```

逐个部件拆解：

| 部件 | 作用 |
|------|------|
| `std::declval<const U&>()` | 在**未求值语境**里造出一个 `const U&`，不需要 `U` 可默认构造 |
| `.size()` | 待检测的表达式；`U` 没有 `size()` 时这里替换失败 |
| `, std::true_type()` | 逗号表达式：丢掉 `.size()` 的结果，让 `decltype` 得到 `std::true_type` |
| `probe(int)` vs `probe(...)` | 两个重载都可行时，`int` 形参优于省略号，所以优先选第一个 |
| `probe<T>(0)` | 实参 `0` 是 `int`，同时也能匹配 `...` |
| `decltype(...)::value` | 从选中的那个重载的**返回类型**读出结论 |

整个过程**没有任何函数被调用**：`probe` 只有声明没有定义，全部发生在 `decltype` 的未求值语境里。用 `int` / `...` 制造优先级差异是 C++11 的经典手法（C++98 时代用的是 `char` / `long` 加 `sizeof`）。

**写法 B：手写 `void_t` + 偏特化**

```cpp
// C++11 没有 std::void_t；这里用 struct 而不是别名模板，可以绕开 CWG 1558 的实现差异
template <typename... Ts>
struct MakeVoid
{
    typedef void type;
};

template <typename T, typename = void>
struct HasValueType : std::false_type
{
};

template <typename T>
struct HasValueType<T, typename MakeVoid<typename T::value_type>::type> : std::true_type
{
};

static_assert( HasValueType<std::vector<double> >::value, "vector 有 value_type");
static_assert(!HasValueType<double>::value,               "double 没有 value_type");
```

原理：主模板的第二个参数默认是 `void`。偏特化的第二个参数是 `MakeVoid<T::value_type>::type` —— 当 `T::value_type` 存在时它就是 `void`，偏特化匹配成功（更特化，优先）；不存在时替换失败，回落到主模板。

`void_t` 直到 C++17 才进标准，但这个技巧在 C++11 就能用。注意必须用 `struct MakeVoid` 而不是 `template <typename...> using VoidT = void;` —— 后者在 C++11/14 的部分编译器上因为 CWG 1558（别名模板里未使用的模板实参是否参与 SFINAE）行为不一致。

### 6.8 标签分派（tag dispatching）

不用 `enable_if`，改用**空标签类型 + 普通重载决议**来分发。标准库的 `std::distance` 就是这么实现的：

```cpp
template <typename Iter>
typename std::iterator_traits<Iter>::difference_type
distance_impl(Iter first, Iter last, std::random_access_iterator_tag)
{
    return last - first;                             // O(1)
}

template <typename Iter>
typename std::iterator_traits<Iter>::difference_type
distance_impl(Iter first, Iter last, std::input_iterator_tag)
{
    typename std::iterator_traits<Iter>::difference_type n = 0;
    for (; first != last; ++first) { ++n; }
    return n;                                        // O(n)
}

template <typename Iter>
typename std::iterator_traits<Iter>::difference_type my_distance(Iter first, Iter last)
{
    return distance_impl(first, last, typename std::iterator_traits<Iter>::iterator_category());
}
```

妙处在于迭代器标签之间有**继承关系**：

```
input_iterator_tag
    ▲
forward_iterator_tag
    ▲
bidirectional_iterator_tag
    ▲
random_access_iterator_tag
```

传 `random_access_iterator_tag` 时，两个 `distance_impl` 都可行，但「精确匹配」优于「转换到基类」，所以选中 O(1) 版本；传 `bidirectional_iterator_tag` 时只有 `input_iterator_tag` 版本可行（基类转换），自动落到 O(n) 版本。**继承层次天然表达了「能力递增」，重载决议自动挑最合适的那个** —— 不需要写任何互斥条件。

`std::vector`（random access）和 `std::list`（bidirectional）实测走的正是这两条不同的路径。

| 维度 | 标签分派 | `enable_if` |
|------|---------|-------------|
| 条件是否需要互斥 | **不需要**（靠继承层次的偏序） | 需要手工保证互补 |
| 能表达「能力递进」 | 能（基类转换自动兜底） | 需要写 `A && !B` 这类条件 |
| 适用的判据 | 类型上已有标签（迭代器分类、`true_type/false_type`） | 任意布尔条件 |
| 报错可读性 | 较好（就是普通的重载失败） | 较差（「无匹配函数」，看不出为什么） |
| 需要额外实体 | 要多写 `_impl` 函数 | 不需要 |
| 二值判断的写法 | `dispatch(x, std::is_integral<T>())` | `enable_if<is_integral<T>::value>` |

实践建议：**判据是分类/层次时用标签分派，判据是任意布尔表达式时用 `enable_if`**。二值场景两者都行，标签分派的报错更友好。

### 6.9 使用场景

| 场景 | 做法 |
|------|------|
| 按类型特性选实现 | POD 用 `memcpy`，非 POD 逐个构造；有随机访问就用指针相减 |
| 约束模板参数 | `static_assert(std::is_arithmetic<T>::value, "...")`，见第 7 节 |
| 条件启用重载 / 构造函数 | `enable_if`（尤其防止转发构造函数抢走拷贝构造） |
| 推导返回类型 | `std::common_type`、`decltype` |
| 决定容器策略 | `is_nothrow_move_constructible` 决定扩容走移动还是拷贝 |
| 类型擦除容器的存储 | `aligned_storage` + `alignment_of` |
| 编译期分派到不同算法 | 标签分派 |

### 6.10 一句话预告 C++20 concepts

上面这一整套 `enable_if` / `void_t` / 标签分派，在 C++20 里被 concepts 压缩成一行可读的约束：

```cpp
// C++11
template <typename T>
typename std::enable_if<HasSize<T>::value, std::size_t>::type size_of(const T& c);

// C++20
template <typename T>
    requires requires(const T& c) { c.size(); }
std::size_t size_of(const T& c);
```

concepts 不只是语法糖：它带来了**约束之间的偏序关系**（编译器自动判断哪个约束更严格，不必手工写互斥条件）和**可读的报错信息**（直接说「不满足哪个约束」，而不是「无匹配函数」）。但 C++11/14/17 的代码库里 SFINAE 仍然无处不在，读懂它不是历史考古。

---

## 7. static_assert：把模板报错前移

### 7.1 C++11 之前的替代品

```cpp
// C++98 的两种 hack
#define STATIC_ASSERT(cond) typedef char static_assert_failed[(cond) ? 1 : -1]
template <bool> struct CompileTimeCheck;
template <>     struct CompileTimeCheck<true> {};
```

报错信息是 `size of array 'static_assert_failed' is negative` —— 你得自己猜发生了什么。`static_assert` 的核心价值就是**能带一句人话**。

### 7.2 语法与版本差异

```cpp
static_assert(常量表达式, "消息串");   // C++11：消息串必须有
static_assert(常量表达式);            // C++17 起：可省略
```

C++11 里消息串是**必需的**，而且必须是字符串字面量（不能拼接变量，C++26 才允许运行期构造的消息）。可以出现在命名空间作用域、类作用域、函数体内，也可以出现在 C++11 的 `constexpr` 函数体里（这是单 return 限制的少数例外之一）。

### 7.3 结合 traits 约束模板参数

对比「有约束」和「无约束」的报错质量。无约束版本：

```cpp
template <typename T>
T bad_average(const std::vector<T>& v)
{
    T total = T();
    for (std::size_t i = 0; i < v.size(); ++i) { total += v[i]; }
    return static_cast<T>(total / static_cast<T>(v.size()));
}

std::vector<std::string> v;
bad_average(v);     // g++ 13 吐出 79 行错误
```

真实报错的开头：

```
error: no matching function for call to 'std::__cxx11::basic_string<char>::basic_string(
        std::vector<std::__cxx11::basic_string<char> >::size_type)'
note: candidate: 'template<class _InputIterator, class> std::__cxx11::basic_string<...>
      ::basic_string(_InputIterator, _InputIterator, const _Alloc&) [with ...]'
...（继续列举 basic_string 的十几个构造函数候选）
```

错误指向的是 `std::string` 的构造函数，跟「我传错了类型」这件事隔了三层。加上约束：

```cpp
template <typename T>
T checked_average(const std::vector<T>& v)
{
    static_assert(std::is_arithmetic<T>::value, "checked_average 只接受算术类型");
    static_assert(!std::is_same<T, bool>::value, "bool 上求平均没有意义");
    // ...
}
```

报错第一行立刻变成：

```
error: static assertion failed: checked_average 只接受算术类型
note: 'std::integral_constant<bool, false>::value' evaluates to false
```

**关键点：`static_assert` 不会阻止后面的错误继续产生**（上例仍会输出后续 79 行），它的价值在于**把你要看的那一行放到最前面**。所以断言要放在函数体**最开头**。

配合第 6 节的探测器可以约束「结构」而不只是「类型」：

```cpp
template <typename T>
std::size_t checked_size(const T& c)
{
    static_assert(HasSize<T>::value, "checked_size 要求类型提供 size() 成员");
    return c.size();
}
```

### 7.4 其他用途

```cpp
static_assert(sizeof(int) >= 4, "本项目假定 int 至少 32 位");         // 平台假设
static_assert(sizeof(long long) >= 8, "long long 至少 64 位");
static_assert(std::is_nothrow_move_constructible<T>::value, "...");   // 自查 noexcept
static_assert(offsetof(Packet, payload) == 8, "协议布局不能变");        // 二进制兼容
static_assert(alignof(Buffer) % 64 == 0, "必须缓存行对齐");            // 对齐约束
static_assert(fib(20) == 6765, "constexpr 求值结果");                 // 编译期计算自测
```

最后一条尤其实用：`static_assert` 是**测试 `constexpr` 函数的零成本单元测试** —— 不需要测试框架、不需要运行，编译通过就是测试通过。配套示例里 20 多条 `static_assert` 全部承担这个角色。

`static_assert` 基础用法与 `= default` / `= delete` 一起讲的版本见[初始化与类特性](./cpp11_init_and_class_tutorial.md)。

---

## 8. 相关小特性

### 8.1 `long long`

C++99 时代 `long long` 只是各家编译器的扩展（C99 已标准化，C++ 迟到了 12 年）。C++11 正式纳入：`long long` 和 `unsigned long long` **至少 64 位**，字面量后缀 `LL` / `ULL`。

```cpp
static_assert(sizeof(long long) >= 8, "long long 至少 64 位");
long long          big  = 9223372036854775807LL;    // LLONG_MAX
unsigned long long ubig = 18446744073709551615ULL;   // ULLONG_MAX
```

配套的还有 `<cstdint>` 里的定宽整型（`int64_t`、`uint32_t`、`intptr_t`…）—— 这才是跨平台代码应该用的。C++11 同时补上了 `std::to_string`/`std::stoll` 对 `long long` 的重载，以及 `printf` 的 `%lld` 格式（后者来自 C99）。

注意标准只规定「至少」：`long` 在 LP64（Linux/macOS）是 64 位、在 LLP64（Windows）是 32 位，这是跨平台整型混乱的主要来源。写协议、写序列化就用定宽类型。

### 8.2 `>>` 不再需要空格

C++98 的词法分析在遇到 `>>` 时无条件当作右移运算符：

```cpp
std::vector<std::vector<int> > v;   // C++98：必须在两个 > 之间加空格
std::vector<std::vector<int>> v;    // C++98：error，> > 被解析成 operator>>
```

C++11 规定：在解析模板实参列表时，遇到 `>>` 优先当作两个模板结束符。所以现在两种写法完全等价（配套示例用 `std::is_same` 断言了这一点）。

代价是一个罕见的**破坏性变更** —— 下面这行在 C++98 和 C++11 里含义不同：

```cpp
template <int N> struct X {};
X<1 >> 2> x;   // C++98: X<0>；C++11: 解析错误，必须写 X<(1 >> 2)>
```

同理，`>=`、`>>=` 在模板实参里也需要括号。实践中几乎遇不到，因为很少有人在模板实参里直接写移位表达式。

### 8.3 `extern template`：显式实例化声明

**问题**：模板在每个用到它的 TU 里都会被实例化一次。10 个 `.cpp` 都用了 `std::vector<MyClass>`，编译器就把它的所有成员函数实例化 10 遍，链接器再把 9 份丢掉。这浪费的是编译时间和目标文件体积（链接前）。

**解决**：C++11 的显式实例化声明（explicit instantiation declaration）告诉编译器「别在这里实例化，别的地方会提供定义」：

```cpp
// widget.h
template <typename T>
struct Registry
{
    Registry() : value() { ++instances; }
    static int instances;
    T value;
};

template <typename T>
int Registry<T>::instances = 0;

extern template struct Registry<int>;   // 显式实例化声明：本 TU 不实例化 Registry<int>
```

```cpp
// registry.cpp（唯一一处）
#include "widget.h"
template struct Registry<int>;          // 显式实例化定义：在这里实例化一次
```

两种语法只差一个 `extern`：

| 语法 | 名称 | 效果 |
|------|------|------|
| `template struct X<int>;` | 显式实例化**定义** | 在此处实例化 `X<int>` 的所有成员，生成符号 |
| `extern template struct X<int>;` | 显式实例化**声明** | 抑制本 TU 的隐式实例化，符号靠外部提供 |

**原理**：显式实例化声明会让编译器把该模板的隐式实例化请求全部作废（除了内联函数和 `constexpr` 函数仍可能被内联）。代价是失去了跨 TU 的内联机会，所以性能敏感的小模板不该这么做。

标准库自己大量使用：libstdc++ 对 `std::basic_string<char>`、`std::basic_istream<char>` 等做了显式实例化定义并在头文件里放了声明，这是为什么 `#include <string>` 不会让你为 `std::string` 的每个成员付编译代价。

注意同一个 TU 里可以先声明后定义（配套示例就这么写的，为了在单文件里演示语法），但顺序不能反。

### 8.4 其他相关的编译期特性

| 特性 | 一句话 | 详见 |
|------|--------|------|
| `decltype` | 查询表达式类型，是所有 SFINAE 技巧的基础 | [类型推导教程](./cpp11_type_deduction_tutorial.md) |
| 别名模板 `using X = ...` | 可以带模板参数的 typedef，用来补 `_t` 简写 | 同上 |
| `alignof` / `alignas` | 编译期查询与指定对齐 | [内存对齐教程](../misc/alignof_alignas_tutorial.md) |
| 用户自定义字面量 | `constexpr` 的常见搭档，编译期做单位换算 | [UDL 教程](../misc/user_defined_literals_tutorial.md) |
| `std::tuple` | 变参模板最重要的产物 | [标准库教程](./cpp11_stdlib_tutorial.md) |
| 强类型枚举 `enum class` | 取代 enum hack 的另一半用途 | [初始化与类特性](./cpp11_init_and_class_tutorial.md) |

---

## 9. 代码示例

配套文件 [`cpp11_constexpr_template_demo.cpp`](./cpp11_constexpr_template_demo.cpp.html) 有 9 组可运行示例：

```bash
g++ -std=c++11 -Wall -Wextra cpp11_constexpr_template_demo.cpp -o /tmp/cpp11_ct_demo && /tmp/cpp11_ct_demo
```

| 命名空间 | 演示内容 |
|----------|---------|
| `demo1_constexpr` | 递归阶乘/斐波那契、TMP 对比、编译期泰勒展开 sin、字面量类型 `Point`、`constexpr` vs `const`、编译期与运行期调用同一函数 |
| `demo2_noexcept` | `noexcept` 运算符断言、条件式 noexcept 的完美传播、`move_if_noexcept`、`vector` 扩容时移动 vs 拷贝的实测计数 |
| `demo3_variadic` | 递归展开、初始化列表展开（两种写法）、模式展开、`sizeof...`、手写 `MakeUnique` 完美转发 |
| `demo4_tuple` | 递归继承的 `Tuple`、`TupleElement` 索引 traits、`get<N>`、实测内存布局偏移 |
| `demo5_indexseq` | 手写 `IndexSeq` / `MakeIndexSeq`、`apply` 的实现、`constexpr` 斐波那契查表 |
| `demo6_traits` | 手写 `IntegralConstant` / `IsPointer` / `RemoveConst` / `IsSame`、自定义 `_t` 别名 |
| `demo7_sfinae` | 手写 `EnableIf` + 三种用法、POD/非 POD 策略分派、`HasSize` 探测（两种写法）、标签分派版 `distance` |
| `demo8_static_assert` | 用 traits 约束模板参数、约束「必须有 size()」 |
| `demo9_misc` | `long long`、`>>`、`extern template` |

代码里有 **36 条 `static_assert`**，它们在编译期就证明了文档里的每个结论 —— 编译通过本身就是测试通过。

### 9.1 实测输出

```
--- 1. constexpr 编译期求值 ---
  int table[factorial(5)] 元素个数 = 120
  编译期：fib(20) = 6765（已由 static_assert 证明）
  运行期：fib(n)  = 6765，n = 20（同一函数，运行期调用）
  编译期构造 Point 并求距离平方：dist2 = 25
  编译期泰勒展开 sin(1.0) = 0.841471

--- 2. noexcept 说明符与运算符 ---
  move_if_noexcept(SafeMove)  产出右值引用: true
  move_if_noexcept(RiskyMove) 产出右值引用: false
  vector 扩容时的实际行为：
    SafeMove ：扩容后 拷贝构造 0 次，移动构造 3 次
    RiskyMove：扩容后 拷贝构造 1 次，移动构造 2 次

--- 3. 变参模板的三种展开技术 ---
  递归展开              : 1, hello, 2.5, z
  初始化列表展开        : 1 hello 2.5 z
  模式展开 sum3(twice(1),twice(2),twice(3)) = 12

--- 4. 手写 Tuple（递归继承 + get<N>）---
  get<0> = 42, get<1> = 3.14, get<2> = tuple
  sizeof(Tuple<char,int,double>) = 16
  元素相对偏移：char@12, int@8, double@0（基类子对象排在前面，所以顺序是反的）

--- 5. 手写 IndexSeq、apply 与编译期查表 ---
  apply(describe, tuple) = id=7 name=alice score=91.500000
  编译期斐波那契表 Fib16::values = 0 1 1 2 3 5 8 13 21 34 55 89 144 233 377 610

--- 7. SFINAE、enable_if 与成员探测 ---
  copy_policy<int>()          = memcpy 整块搬运
  copy_policy<std::string>()  = 逐个调用拷贝构造
  HasSize<std::string> = true，HasSize<int> = false
  my_distance(vector) = 1000（random_access_iterator_tag，走指针相减）
  my_distance(list)   = 1000（bidirectional 退化到 input_iterator_tag，走逐个递增）
```

---

## 10. 速查表

**constexpr**

```cpp
constexpr int f(int n) { return n < 2 ? 1 : n * f(n - 1); }  // C++11：单条 return
constexpr int v = f(5);                    // 强制编译期求值
static_assert(f(5) == 120, "消息必需");     // 最强的编译期验证
int a[f(5)];                               // 数组维度也是常量语境

class P { public: constexpr P(int x) : x_(x) {} constexpr int x() const { return x_; }
          private: int x_; };               // 字面量类型
```

| 规则 | 说明 |
|------|------|
| `constexpr` 是**许可**不是保证 | 非常量语境里就是普通函数，`-O0` 下真的会 `call` |
| C++11 函数体只能一条 `return` | 循环写成递归，`if` 写成 `?:`，可带 `static_assert` / `typedef` |
| `constexpr` 函数隐含 `inline` | 可以直接放头文件 |
| C++11 中 `constexpr` 成员函数隐含 `const` | C++14 移除；跨版本请显式写 `const` |
| `constexpr` 变量 ⊃ `const` 变量 | `const` 只保证不可改，可能运行期初始化 |
| 想验证是否真的编译期算了 | `static_assert` > `constexpr` 局部变量 > 看汇编 |
| 递归深度上限 | `-fconstexpr-depth=`（默认 512）、`-fconstexpr-ops-limit=` |
| 常量表达式禁止 | UB、`new`/`delete`、虚函数、非 constexpr 调用、读非 constexpr 变量、`reinterpret_cast`、`volatile` |

**noexcept**

```cpp
void f() noexcept;                                  // 说明符
bool b = noexcept(expr);                            // 运算符（不求值 expr）
void g() noexcept(std::is_nothrow_copy_constructible<T>::value);   // 条件式
void h() noexcept(noexcept(t.work()));              // 完美传播
static_assert(std::is_nothrow_move_constructible<T>::value, "");   // 自查
```

| 规则 | 说明 |
|------|------|
| 违约 → `std::terminate` | 不要求栈展开，所以代码更小更快 |
| 必标 | 移动构造、移动赋值、`swap` |
| 已隐式 | 析构函数、`operator delete` |
| 通常不能标 | 拷贝构造、返回容器的函数、可能分配内存的函数 |
| 不参与重载 | `void f(); void f() noexcept;` 是重定义 |
| C++11/14 不是函数类型的一部分 | C++17 起进入类型系统 |
| 取代了 `throw()` | C++11 弃用动态异常规格，C++17 移除 |

**变参模板**

```cpp
template <typename... Ts>            // 模板参数包
void f(Ts... args)                   // 函数参数包
{
    sizeof...(Ts);                   // 包长度（编译期常量）
    g(args...);                      // 展开成 g(a, b, c)
    int d[] = {0, (g(args), 0)...};  (void)d;              // 逐个执行，从左到右
    (void)std::initializer_list<int>{(g(args), 0)...};     // 同上，无需补 0
    h(std::forward<Ts>(args)...);    // 完美转发
}
```

| 写法 | 展开成 |
|------|--------|
| `args...` | `a, b, c` |
| `f(args...)` | `f(a, b, c)` —— 调用一次 |
| `f(args)...` | `f(a), f(b), f(c)` —— 调用三次 |
| `f(g(args)...)` | `f(g(a), g(b), g(c))` |
| `f(g(args))...` | `f(g(a)), f(g(b)), f(g(c))` |
| `std::forward<Ts>(args)...` | 两包同步展开 |

| 规则 | 说明 |
|------|------|
| 包只能 `sizeof...` 或展开 | 裸写 `args` 是语法错误 |
| 展开位置必须接受逗号列表 | 函数实参、模板实参、初始化列表、基类列表、捕获列表 |
| 递归需要终止重载 | 空包时必须有能匹配的重载 |
| 类模板的包必须在最后 | 函数模板可以不在最后（但成为非推导语境） |
| 初始化列表展开保证从左到右 | 逗号表达式技巧在 C++17 前顺序未指定 |
| 记得 `(void)` | `-Wall -Wextra` 会报 unused |

**类型特征与 SFINAE**

```cpp
typename std::remove_const<T>::type       // C++11 写法（C++14: remove_const_t）
std::is_same<A, B>::value                 // C++11 写法（C++17: is_same_v）

template <bool B, typename T = void> struct EnableIf {};
template <typename T> struct EnableIf<true, T> { typedef T type; };

template <typename T> struct MyTrait      : std::false_type {};   // 主模板给默认
template <typename T> struct MyTrait<T*>  : std::true_type  {};   // 特化给例外
```

| 技巧 | 用法 |
|------|------|
| `enable_if` 三处 | 返回类型 / 额外模板参数（构造函数用这个） / 默认实参 |
| 成员探测 A | `probe(int)` + `probe(...)` + `decltype(declval<U&>().m(), true_type())` |
| 成员探测 B | 手写 `MakeVoid<...>::type` + 偏特化（C++11 版 `void_t`） |
| 标签分派 | `impl(x, typename traits<T>::category())`，靠继承层次做偏序 |
| SFINAE 边界 | 只有**签名**里的替换失败才是 SFINAE，函数体里的错误是硬错误 |
| `_t` 简写 | C++11 自己补别名模板；`_v` 需要 C++14 变量模板 |

**编译诊断**

```bash
g++ -std=c++11 -Wall -Wextra ...           # 基础
g++ -fconstexpr-depth=1024 ...             # 提高 constexpr 递归深度（默认 512）
g++ -ftemplate-depth=2048 ...              # 提高模板实例化深度（默认 900）
g++ -ftemplate-backtrace-limit=0 ...       # 打印完整实例化链（默认只显示 10 层）
g++ -O0 -S -o - x.cpp | grep call          # 验证是否真的编译期算完
g++ -ftime-report ...                      # 看模板实例化耗了多少编译时间
g++ -fdump-lang-raw ...                    # 转储编译器内部表示
```

---

## 参考

- 本仓库示例：[`cpp11_constexpr_template_demo.cpp`](./cpp11_constexpr_template_demo.cpp.html)
- cppreference：[constexpr](https://en.cppreference.com/w/cpp/language/constexpr) · [noexcept 说明符](https://en.cppreference.com/w/cpp/language/noexcept_spec) · [参数包](https://en.cppreference.com/w/cpp/language/parameter_pack) · [SFINAE](https://en.cppreference.com/w/cpp/language/sfinae) · [`<type_traits>`](https://en.cppreference.com/w/cpp/header/type_traits)
- 本仓库 C++11 系列：[总览](./cpp11_overview.md) · [类型推导](./cpp11_type_deduction_tutorial.md) · [初始化与类特性](./cpp11_init_and_class_tutorial.md) · [移动语义](./cpp11_move_semantics_tutorial.md) · [并发](./cpp11_concurrency_tutorial.md) · [标准库](./cpp11_stdlib_tutorial.md)
- 相关教程：[Lambda 表达式](../misc/lambda_tutorial.md) · [用户自定义字面量](../misc/user_defined_literals_tutorial.md) · [内存对齐 alignof / alignas](../misc/alignof_alignas_tutorial.md)
