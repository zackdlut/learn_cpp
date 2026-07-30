# C++11 新特性总览

> 从「C++11 为什么被称为一门新语言」讲起，逐条索引全部语言特性与标准库特性，每条给出一句话原理、最小示例和深入阅读入口。
> 本篇是 C++11 系列教程的地图，具体原理与实验在各专题文档中展开。

## 目录

- [1. C++11 是什么](#1-c11-是什么)
- [2. 新的语言特性](#2-新的语言特性)
- [3. 新的标准库特性](#3-新的标准库特性)
- [4. 编译器支持与编译选项](#4-编译器支持与编译选项)
- [5. 从 C++98 迁移的替换清单](#5-从-c98-迁移的替换清单)
- [6. 学习路径建议](#6-学习路径建议)
- [7. 全特性速查索引](#7-全特性速查索引)

---

## 本系列文档

| 文档 | 覆盖内容 |
|------|---------|
| **本篇** | 总览、索引、迁移清单、学习路径 |
| [类型推导与语法简化](./cpp11_type_deduction_tutorial.md) | `auto`、`decltype`、范围 for、`nullptr`、别名模板、原始字符串字面量、属性、`long long` |
| [统一初始化与类特性](./cpp11_init_and_class_tutorial.md) | `{}` 初始化、`initializer_list`、默认成员初始化器、委托/继承构造、`= default`/`= delete`、`enum class`、`override`/`final`、`static_assert` |
| [移动语义与右值引用](./cpp11_move_semantics_tutorial.md) | 值类别、右值引用、移动构造/赋值、`std::move`/`std::forward`、完美转发、RVO、五法则 |
| [编译期计算与变参模板](./cpp11_constexpr_template_tutorial.md) | `constexpr`、`noexcept`、参数包、类型特征、SFINAE、`extern template` |
| [内存模型与并发](./cpp11_concurrency_tutorial.md) | 内存模型、`atomic`、`memory_order`、`thread`、`mutex`、`condition_variable`、`future`/`promise`、`exception_ptr` |
| [标准库新设施](./cpp11_stdlib_tutorial.md) | 智能指针、`array`/`unordered_*`/`forward_list`、`emplace`、`tuple`、`function`/`bind`、`chrono`、`random`、`regex` |
| [Lambda 表达式](../misc/lambda_tutorial.md) | Lambda 专题（闭包类原理、捕获语义、工程套路） |
| [用户自定义字面量](../misc/user_defined_literals_tutorial.md) | UDL 专题 |
| [内存对齐 alignof / alignas](../misc/alignof_alignas_tutorial.md) | 对齐专题 |

---

## 1. C++11 是什么

### 1.1 时间线

C++11 的正式编号是 **ISO/IEC 14882:2011**，2011 年 8 月投票通过、9 月发布。在此之前它一直被叫做 **C++0x**——委员会原本以为能在 200x 年完成，`x` 最后变成了 11，这个玩笑在社区里流传了很久。

| 年份 | 事件 |
|------|------|
| 1998 | C++98（ISO/IEC 14882:1998），第一个 ISO C++ 标准 |
| 2003 | C++03，只做缺陷修订，没有新特性 |
| 2005–2007 | **TR1**（Technical Report 1）：把 Boost 里最成熟的库搬进标准库草案——`shared_ptr`、`tuple`、`unordered_map`、`regex`、`random`、`function`、`bind`、`type_traits` |
| 2011 | **C++11**，距上一个实质性版本 13 年 |
| 2014 / 2017 / 2020 | C++14（小修）、C++17（中修）、C++20（第二次大版本） |

C++11 的标准库有很大一部分是「TR1 转正」，所以在老代码里能看到 `std::tr1::shared_ptr` 这样的写法。这也解释了为什么这些设施的接口带着明显的 Boost 味道。

Stroustrup 对 C++11 的评价是：

> C++11 feels like a new language.（C++11 感觉像一门新语言。）

这句话的意思不是「语法变了」，而是**写法的默认选择全变了**：以前要手写的东西现在交给编译器，以前要绕开的开销现在没有了，以前只能靠约定的东西现在能让编译器检查。

### 1.2 设计目标

理解这几条目标，能解释 C++11 的很多设计取舍：

| 目标 | 体现 |
|------|------|
| **优先扩展标准库，而非扩展语言** | 线程、智能指针、正则都是库设施；只有语言层做不到的（移动语义、变参模板）才动语法 |
| **让 C++ 更适合系统编程与库构建** | 内存模型、`atomic`、`constexpr`、完美转发，都是为了让库作者能写出零开销抽象 |
| **让 C++ 更易学易用** | 统一初始化、范围 for、`auto`、`nullptr`、`enum class`，都是降低「初学者踩坑率」的改动 |
| **零开销原则（zero-overhead）** | 不用的特性不付代价；`std::array`、`unique_ptr`、`atomic` 在不需要时都能编译成与手写 C 等价的代码 |
| **兼容性** | 绝大多数 C++98 代码仍然合法；破坏性改动只在必要处（`auto` 的含义、`>>` 的解析、`string` 禁止 COW） |

**零开销原则值得特别强调**，它是理解 C++11 库设计的钥匙。例如 `std::unique_ptr` 的删除器（deleter）是模板参数而不是运行期成员，就是为了让无状态删除器不占空间；`std::array<int,4>` 的 `sizeof` 就是 16，一个字节都不多。

### 1.3 破坏性改动（C++98 代码可能不再合法）

| 改动 | 说明 |
|------|------|
| `auto` 换了含义 | C++98 里 `auto int x;` 表示自动存储期（几乎没人写），C++11 改成类型推导 |
| `>>` 的解析 | `vector<vector<int>>` 现在合法，同时 `x >> y` 在模板实参语境下的解析规则变了 |
| `std::string` 禁止 COW | 要求元素连续且 `operator[]` 不能触发拷贝，导致 libstdc++ 在 GCC 5 引入双 ABI（见 [4.3](#43-gcc-5-的-abi-问题)） |
| 关键字新增 | `alignas`、`alignof`、`char16_t`、`char32_t`、`constexpr`、`decltype`、`noexcept`、`nullptr`、`static_assert`、`thread_local` 变成保留字 |
| `throw()` 弃用 | 动态异常规格被 `noexcept` 取代，C++17 正式移除 |
| 隐式移动可能改变行为 | 依赖拷贝副作用的类在 C++11 中可能走了移动路径 |

---

## 2. 新的语言特性

下面 19 条对应标准委员会常引用的 C++11 语言特性清单。每条给出**一句话原理 + 最小示例 + 深入链接**。

### 2.1 内存模型（memory model）

**是什么**：给「多个线程同时访问内存」定义了精确的语义——什么算数据竞争（data race）、一个线程的写何时对另一个线程可见。它不是一个能写出来的语法，而是整个并发库的地基。

**为什么重要**：C++98 标准里**没有线程的概念**，编译器可以合法地按「单线程」假设做优化（比如把循环里的变量读取提到循环外）。这意味着 C++98 的多线程程序在标准层面是**没有定义的**，只能依赖平台和编译器的善意。C++11 第一次给出了契约：**无数据竞争的程序表现为顺序一致**（SC-DRF），有数据竞争则是未定义行为。

```cpp
// C++11 之后，这段代码的行为有了标准定义：它是数据竞争，即未定义行为
int shared = 0;
void t1() { shared = 1; }   // 两个线程同时跑 t1 和 t2 → UB
void t2() { shared = 2; }
```

深入：[内存模型与并发 · 第 1 节](./cpp11_concurrency_tutorial.md)

### 2.2 auto 与 decltype

**是什么**：`auto` 让编译器从初始化表达式推导变量类型；`decltype(expr)` 在**不求值语境**下取出表达式的声明类型。

**原理一句话**：`auto` 复用的是模板实参推导规则（因此会剥离引用和顶层 `const`）；`decltype` 保留引用与 cv 限定，并按值类别决定结果。

```cpp
std::map<std::string, int> m;
// C++98：类型名比逻辑还长
for (std::map<std::string, int>::const_iterator it = m.begin(); it != m.end(); ++it) {}
// C++11
for (auto it = m.begin(); it != m.end(); ++it) {}

int i = 0;
decltype(i)   a = i;     // int
decltype((i)) b = i;     // int&  —— 多一层括号就变引用
```

深入：[类型推导与语法简化 · 第 1、2 节](./cpp11_type_deduction_tutorial.md)

### 2.3 范围 for（range-based for）

**是什么**：遍历一个「范围」的简写语法。

**原理一句话**：编译器把它展开成一个用 `begin()`/`end()` 的普通 for 循环，因此任何提供了这两个函数的类型都能用。

```cpp
for (const auto& e : container) { use(e); }   // 只读
for (auto& e : container)       { e *= 2; }   // 就地修改
```

深入：[类型推导与语法简化 · 第 3 节](./cpp11_type_deduction_tutorial.md)

### 2.4 移动语义与右值引用

**是什么**：`T&&` 类型的引用只绑定右值，因此可以安全地把资源从一个对象「偷」到另一个对象，而不是深拷贝。

**为什么是 C++11 最重要的特性**：它让「按值返回大对象」从性能灾难变成正确写法，让 `std::unique_ptr`、`std::thread` 这类**只可移动类型**成为可能，也让容器扩容和 `std::swap` 变快。

```cpp
std::vector<std::string> make();          // C++98：返回时深拷贝整个 vector
std::vector<std::string> v = make();      // C++11：移动（甚至被 RVO 完全省掉）

std::string s = "long text...";
std::vector<std::string> vs;
vs.push_back(std::move(s));               // 不拷贝，s 之后处于有效但未指定状态
```

深入：[移动语义与右值引用](./cpp11_move_semantics_tutorial.md)

### 2.5 统一初始化（uniform initialization）

**是什么**：用 `{}` 初始化几乎所有类型，语法和语义尽可能一致。

**附带的两个好处**：禁止窄化转换（narrowing conversion），以及绕开「最令人烦恼的解析」（most vexing parse）。

```cpp
int         a{42};
int         arr[]{1, 2, 3};
std::vector<int> v{1, 2, 3};              // C++98 做不到：只能 push_back 三次
Point       p{1, 2};

int bad{3.5};       // 编译错误：窄化转换（用 () 则静默截断）
Widget w();         // 声明了一个函数！
Widget w{};         // 这才是对象
```

深入：[统一初始化与类特性 · 第 1、2 节](./cpp11_init_and_class_tutorial.md)

### 2.6 nullptr

**是什么**：空指针字面量，类型是 `std::nullptr_t`。它能隐式转换成任何指针和成员指针，但**不能**转成整数。

**解决的问题**：`NULL` 通常就是 `0`，在重载决议和模板推导里会被当整数处理。

```cpp
void f(int);
void f(char*);
f(NULL);      // C++98：调用 f(int)，几乎肯定不是你的本意
f(nullptr);   // 调用 f(char*)
```

深入：[类型推导与语法简化 · 第 4 节](./cpp11_type_deduction_tutorial.md)

### 2.7 constexpr 函数

**是什么**：声明「这个函数**可能**在编译期求值」。在常量表达式语境中它编译期算完，在运行期语境中它就是普通函数。

**C++11 的限制很严**：函数体基本只能是一条 `return` 语句，所以循环要写成递归、分支要写成三目。C++14 才放宽。

```cpp
constexpr int factorial(int n)
{
    return n <= 1 ? 1 : n * factorial(n - 1);   // C++11：只能这样写
}
int arr[factorial(5)];                          // 编译期就是 120
static_assert(factorial(5) == 120, "编译期求值");
```

它取代了 C++98 的两类 hack：宏常量，以及 `enum { value = ... }` 式的模板元编程。

深入：[编译期计算与变参模板 · 第 1 节](./cpp11_constexpr_template_tutorial.md)

### 2.8 用户定义字面量（user-defined literal）

**是什么**：让自定义类型也能有字面量语法，编译器把 `1.5_km` 解析成对 `operator"" _km(1.5)` 的调用。

```cpp
constexpr Length operator"" _km(long double v) { return Length{v * 1000.0}; }
auto d = 42.0_km;
```

深入：[用户自定义字面量教程](../misc/user_defined_literals_tutorial.md)

### 2.9 原始字符串字面量（raw string literal）

**是什么**：`R"(...)"` 里的反斜杠不再是转义符，写正则和路径时不用「双写反斜杠」。

```cpp
std::regex re1("\\d{4}-\\d{2}-\\d{2}");     // 传统写法：每个 \ 都要写两遍
std::regex re2(R"(\d{4}-\d{2}-\d{2})");     // 原始字符串：所见即所得
auto path = R"(C:\Users\name\file.txt)";
```

深入：[类型推导与语法简化 · 第 6 节](./cpp11_type_deduction_tutorial.md)

### 2.10 属性（attribute）

**是什么**：`[[...]]` 是标准化的「把任意附加信息关联到一个名字」的语法，用来取代 `__attribute__((...))`（GCC）和 `__declspec(...)`（MSVC）这类编译器方言。

C++11 只标准化了两个：`[[noreturn]]` 和 `[[carries_dependency]]`。

```cpp
[[noreturn]] void fatal(const char* msg);   // 告诉编译器此函数不返回
```

深入：[类型推导与语法简化 · 第 8 节](./cpp11_type_deduction_tutorial.md)

### 2.11 Lambda 表达式

**是什么**：匿名函数对象的语法糖。编译器为每个 lambda 生成一个独一无二的闭包类，捕获列表就是它的成员变量。

```cpp
std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.size() < b.size(); });
```

深入：[Lambda 表达式教程](../misc/lambda_tutorial.md)（本仓库最详细的一篇）

### 2.12 变参模板（variadic template）

**是什么**：模板可以接受任意数量、任意类型的参数（参数包 parameter pack）。

**它撑起了什么**：`std::tuple`、`emplace_back`、`make_shared`、`std::thread` 的构造、类型安全的日志——所有「转发任意参数」的设施都靠它。

```cpp
void log() {}                                     // 递归终止
template <typename T, typename... Rest>
void log(const T& first, const Rest&... rest)
{
    std::cout << first;
    log(rest...);                                 // 包展开
}
log("x=", 1, " y=", 2.5, '\n');
```

C++98 的替代方案是 `va_list`（不类型安全、不能传非 POD）或者穷举重载（Boost.Tuple 因此有 10 个参数上限）。

深入：[编译期计算与变参模板 · 第 3 节](./cpp11_constexpr_template_tutorial.md)

### 2.13 模板别名（alias template）

**是什么**：`using` 不仅能替代 `typedef`，还能给**带模板参数的类型**起名字——这是 `typedef` 做不到的。

```cpp
// C++98：只能靠一层 traits 类模拟，用的时候还得写 typename
template <typename T> struct MyAlloc { typedef std::vector<T, Pool<T>> type; };
typename MyAlloc<int>::type v1;

// C++11
template <typename T> using PoolVector = std::vector<T, Pool<T>>;
PoolVector<int> v2;

using Handler = void (*)(int, const char*);   // 函数指针可读性提升明显
```

深入：[类型推导与语法简化 · 第 5 节](./cpp11_type_deduction_tutorial.md)

### 2.14 noexcept

**是什么**：既是说明符（`void f() noexcept;` 承诺不抛异常，违约直接 `std::terminate`），也是运算符（`noexcept(expr)` 编译期判断表达式是否可能抛）。

**为什么不只是文档**：`std::vector` 扩容时会检查元素的移动构造是否 `noexcept`，不是的话就退化成拷贝来保证强异常安全。给移动构造标 `noexcept` 是有实测性能差异的。

```cpp
struct Buf
{
    Buf(Buf&& o) noexcept;                        // 少了 noexcept，vector 扩容会走拷贝
};
static_assert(noexcept(Buf(std::declval<Buf>())), "移动必须是 noexcept");
```

深入：[编译期计算与变参模板 · 第 2 节](./cpp11_constexpr_template_tutorial.md)

### 2.15 override 与 final

**是什么**：`override` 让编译器验证「这个函数确实覆盖了某个基类虚函数」；`final` 禁止继续覆盖（用在虚函数上）或禁止继承（用在类上）。

**解决的 C++98 经典 bug**：签名差一个 `const` 或参数类型，你以为覆盖了，实际上定义了一个全新的虚函数，运行时调用的还是基类版本，而编译器一声不吭。

```cpp
struct Base { virtual void f(int) const; virtual ~Base() = default; };
struct D : Base
{
    void f(int) override;         // 编译错误：少了 const，没覆盖成功 —— 正是我们要的
};
```

`final` 还能让编译器做**去虚拟化**（devirtualization），把虚调用变成直接调用。

深入：[统一初始化与类特性 · 第 8 节](./cpp11_init_and_class_tutorial.md)

### 2.16 static_assert

**是什么**：编译期断言，条件必须是常量表达式。

```cpp
static_assert(sizeof(void*) == 8, "本模块只支持 64 位平台");
template <typename T> void f() { static_assert(std::is_integral<T>::value, "T 必须是整数类型"); }
```

C++98 的做法是 `typedef char check[cond ? 1 : -1];`，报错信息是「数组大小为负」，读者完全不知道发生了什么。C++11 起消息串是**必需**的（C++17 才允许省略）。

深入：[统一初始化与类特性 · 第 9 节](./cpp11_init_and_class_tutorial.md)

### 2.17 long long

**是什么**：`long long` / `unsigned long long` 成为标准整数类型，保证至少 64 位。配套的 `<cstdint>` 提供了 `int64_t`、`uint32_t`、`intptr_t` 这些定宽类型。

```cpp
long long big = 9'000'000'000LL;     // 数字分隔符 ' 是 C++14，这里仅示意后缀
std::int64_t n = 1LL << 40;
```

深入：[类型推导与语法简化 · 第 7 节](./cpp11_type_deduction_tutorial.md)

### 2.18 默认成员初始化器（NSDMI）

**是什么**：直接在类定义里给数据成员写默认值。

**原理**：编译器把它插入到每个构造函数的成员初始化列表；构造函数里显式写了的话，就用构造函数的。

```cpp
class Config
{
    int         retries_  = 3;        // 不管走哪个构造函数，都不会漏掉初始化
    bool        verbose_  = false;
    std::string name_{"default"};
public:
    Config() = default;
    Config(int r) : retries_(r) {}    // verbose_ / name_ 仍走 NSDMI
};
```

注意 C++11 的一个限制：有 NSDMI 的类**不是聚合类型**，所以不能聚合初始化（C++14 放宽了）。

深入：[统一初始化与类特性 · 第 3 节](./cpp11_init_and_class_tutorial.md)

### 2.19 enum class

**是什么**：强类型、带作用域的枚举。

**解决 unscoped enum 的三个问题**：枚举值泄漏到外层作用域造成名字冲突、隐式转换成 `int`、底层类型由实现决定因而无法前向声明。

```cpp
enum class Color : std::uint8_t { Red, Green, Blue };
Color c = Color::Red;
// int n = c;                       // 错误：不隐式转换（这是好事）
int n = static_cast<int>(c);
static_assert(sizeof(Color) == 1, "底层类型已指定为 uint8_t");
```

深入：[统一初始化与类特性 · 第 7 节](./cpp11_init_and_class_tutorial.md)

### 2.20 清单之外但同样重要的语言特性

上面的清单是委员会常引用的版本，实际 C++11 的语言改动还有这些，日常使用频率并不低：

| 特性 | 一句话 | 深入 |
|------|--------|------|
| `= default` / `= delete` | 显式请求或禁止编译器生成的函数 | [初始化与类特性](./cpp11_init_and_class_tutorial.md) |
| 委托构造函数 | 一个构造函数调用同类的另一个 | [初始化与类特性](./cpp11_init_and_class_tutorial.md) |
| 继承构造函数 | `using Base::Base;` | [初始化与类特性](./cpp11_init_and_class_tutorial.md) |
| `alignof` / `alignas` | 查询与指定对齐 | [对齐教程](../misc/alignof_alignas_tutorial.md) |
| `thread_local` | 每线程一份的存储期 | [并发](./cpp11_concurrency_tutorial.md) |
| `char16_t` / `char32_t` / `u8""` | 明确宽度的字符类型与编码前缀 | [类型推导](./cpp11_type_deduction_tutorial.md) |
| 尾置返回类型 `-> T` | 返回类型里能用参数名 | [类型推导](./cpp11_type_deduction_tutorial.md) |
| 局部/匿名类型可作模板实参 | C++98 禁止 | — |
| `extern template` | 抑制重复实例化，缩短编译时间 | [编译期计算](./cpp11_constexpr_template_tutorial.md) |
| `>>` 不再需要空格 | `vector<vector<int>>` 合法 | [类型推导](./cpp11_type_deduction_tutorial.md) |
| 局部 static 初始化线程安全 | 「magic static」，单例的正确写法 | [并发](./cpp11_concurrency_tutorial.md) |
| 引用限定成员函数 `f() &&` | 按 `*this` 的值类别重载 | [移动语义](./cpp11_move_semantics_tutorial.md) |
| `sizeof` 可用于非静态成员 | `sizeof(T::member)` | — |

---

## 3. 新的标准库特性

### 3.1 unique_ptr 与 shared_ptr

**是什么**：用 RAII 表达所有权的指针。`unique_ptr` 独占（只可移动），`shared_ptr` 共享（引用计数），配套的 `weak_ptr` 用来观察而不延长寿命。

**为什么 `auto_ptr` 必须被废弃**：它的「拷贝构造函数改变源对象」是在没有移动语义的年代不得不做的妥协，放进容器会造成灾难。

```cpp
std::unique_ptr<Widget> u(new Widget);          // C++11 没有 make_unique（C++14 才有）
auto s = std::make_shared<Widget>();            // 一次分配，同时建对象和控制块
std::weak_ptr<Widget> w = s;                    // 不影响存活
if (auto locked = w.lock()) { use(*locked); }
```

`sizeof(unique_ptr<T>)` 等于一个裸指针（零开销），`sizeof(shared_ptr<T>)` 是两个指针（对象 + 控制块）。

深入：[标准库新设施 · 第 1 节](./cpp11_stdlib_tutorial.md)

### 3.2 内存模型与 atomic 变量

**是什么**：`std::atomic<T>` 提供**不可分割**的读写与 RMW 操作，并通过 `memory_order` 参数指定顺序约束。

```cpp
std::atomic<int>  counter(0);
counter.fetch_add(1, std::memory_order_relaxed);   // 只要计数正确，不需要顺序保证

std::atomic<bool> ready(false);
data = compute();                                   // 写线程
ready.store(true, std::memory_order_release);       // 之前的写对 acquire 侧可见
if (ready.load(std::memory_order_acquire)) { use(data); }   // 读线程
```

深入：[内存模型与并发 · 第 2 节](./cpp11_concurrency_tutorial.md)

### 3.3 thread、mutex、condition_variable

**是什么**：可移植、类型安全的基础并发设施，取代 pthread / Win32 API 的平台方言。

```cpp
std::mutex              mtx;
std::condition_variable cv;
std::queue<Task>        q;

// 生产者
{
    std::lock_guard<std::mutex> lk(mtx);
    q.push(task);
}
cv.notify_one();

// 消费者：谓词版 wait 同时解决虚假唤醒和丢失唤醒
std::unique_lock<std::mutex> lk(mtx);
cv.wait(lk, [&] { return !q.empty() || stop; });
```

两个必须记住的坑：`std::thread` 析构时既没 `join` 也没 `detach` 会直接 `std::terminate`；线程函数抛出的未捕获异常不会传给创建者，而是 `std::terminate`。

深入：[内存模型与并发 · 第 3、4 节](./cpp11_concurrency_tutorial.md)

### 3.4 future、promise、packaged_task、async

**是什么**：比裸线程更高一层的「异步结果」抽象。一端设值、一端取值，异常也能跨线程传递。

```cpp
std::future<int> f = std::async(std::launch::async, []{ return compute(); });
int v = f.get();                                 // 等待并取结果，异常会在这里重新抛出
```

反直觉但必须知道：`std::async` 的默认启动策略是**实现自选**（可能延迟执行），而且它返回的 `future` 析构时会**阻塞等待**——因此 `std::async(f); std::async(g);` 实际上是串行的。

深入：[内存模型与并发 · 第 5 节](./cpp11_concurrency_tutorial.md)

### 3.5 tuple

**是什么**：任意数量、任意类型元素的匿名复合类型，靠变参模板实现。

```cpp
auto t = std::make_tuple(1, "two", 3.0);
std::cout << std::get<0>(t);                     // 索引必须是编译期常量

int a; std::string b;
std::tie(a, b) = get_pair();                     // C++17 结构化绑定之前的解包方式

// 一行实现多字段比较
bool operator<(const Rec& l, const Rec& r)
{
    return std::tie(l.x, l.y) < std::tie(r.x, r.y);
}
```

深入：[标准库新设施 · 第 3 节](./cpp11_stdlib_tutorial.md)

### 3.6 类型特征（type trait）

**是什么**：`<type_traits>` 里一批「输入类型、输出编译期常量或类型」的模板，是元编程的基础工具箱。

```cpp
static_assert(std::is_integral<int>::value, "");             // C++11 要写 ::value
typename std::remove_reference<T>::type copy = x;            // C++11 要写 typename ::type
template <typename T>
typename std::enable_if<std::is_integral<T>::value, T>::type f(T v);   // SFINAE 约束
```

`_t` 简写是 C++14、`_v` 是 C++17，在纯 C++11 里这些 `typename ...::type` 只能自己写别名模板缓解。

深入：[编译期计算与变参模板 · 第 4 节](./cpp11_constexpr_template_tutorial.md)

### 3.7 正则表达式

**是什么**：`std::regex` 及三大算法 `regex_match`（整串）、`regex_search`（找子串）、`regex_replace`（替换）。

```cpp
std::regex  re(R"((\d{4})-(\d{2})-(\d{2}))");
std::smatch m;
if (std::regex_search(line, m, re)) { std::cout << m[1] << '/' << m[2]; }
```

要有心理准备：libstdc++ 的 `std::regex` 是递归回溯实现，性能比 RE2/PCRE 差一个数量级，复杂正则还可能爆栈。热路径和不可信输入建议用专用库。

深入：[标准库新设施 · 第 7 节](./cpp11_stdlib_tutorial.md)

### 3.8 随机数

**是什么**：**引擎 + 分布**分离的设计。引擎产生均匀原始位（`mt19937` 等），分布把它映射成需要的形状。

```cpp
std::mt19937                       gen(std::random_device{}());
std::uniform_int_distribution<int> dice(1, 6);      // 闭区间，无模偏
int v = dice(gen);
```

`rand() % n` 的问题不只是「不够随机」：它有**模偏**（modulo bias，某些值出现概率更高）、`RAND_MAX` 可能只有 32767、且不是线程安全的。

深入：[标准库新设施 · 第 6 节](./cpp11_stdlib_tutorial.md)

### 3.9 时间：time_point 与 duration

**是什么**：`<chrono>` 把时间做成**带编译期单位**的类型。`duration<Rep, Period>` 的单位是一个 `std::ratio`，转换在编译期完成，零运行期开销。

```cpp
auto t0 = std::chrono::steady_clock::now();        // 测耗时必须用 steady_clock
work();
auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
    std::chrono::steady_clock::now() - t0).count();
```

它消灭了 `void wait(int timeout)` 这种「不知道单位是秒还是毫秒」的接口——类型系统会替你检查。注意 `100ms` 这样的字面量是 C++14 才有的。

深入：[标准库新设施 · 第 5 节](./cpp11_stdlib_tutorial.md)

### 3.10 unordered_map 等哈希容器

**是什么**：`unordered_map` / `unordered_set` / `unordered_multimap` / `unordered_multiset`，开链哈希表实现，平均 O(1) 查找。

```cpp
std::unordered_map<std::string, int> m;
m.reserve(1000);                      // 预留桶，避免多次 rehash
m["key"] = 1;
```

与 `map`（红黑树）的取舍：哈希表平均更快、缓存更友好，但**不保证顺序**、无法做范围查询、最坏情况退化。一个容易忽略的差异：rehash 会让**迭代器失效，但元素的引用和指针仍然有效**（和 `vector` 相反）。

深入：[标准库新设施 · 第 2 节](./cpp11_stdlib_tutorial.md)

### 3.11 forward_list

**是什么**：单向链表。每个节点只有一个 `next` 指针，比 `std::list` 每节点省一个指针，并且**故意不提供 `size()`**（保持 O(1) 的 `splice_after`）。

它的 API 是「前向操作」风格：`insert_after`、`erase_after`、`before_begin`。

深入：[标准库新设施 · 第 2 节](./cpp11_stdlib_tutorial.md)

### 3.12 array

**是什么**：固定大小的数组，但它是一个真正的类——知道自己的长度、可以赋值、可以按值返回、传参不退化成指针、支持迭代器和范围 for。

```cpp
std::array<int, 4> a{1, 2, 3, 4};
static_assert(sizeof(a) == 4 * sizeof(int), "无额外开销，栈上分配");
```

深入：[标准库新设施 · 第 2 节](./cpp11_stdlib_tutorial.md)

### 3.13 emplace 运算

**是什么**：`emplace_back`、`emplace`、`emplace_front` 等，用完美转发把**构造参数**传到容器内部，在容器已分配的内存上直接构造对象（placement new），省掉「构造临时对象 → 移动 → 析构临时对象」。

```cpp
v.push_back(Widget(1, 2));     // 构造临时 + 移动 + 析构临时
v.emplace_back(1, 2);          // 原地构造，一步到位
```

深入：[标准库新设施 · 第 2.4 节](./cpp11_stdlib_tutorial.md)

### 3.14 exception_ptr

**是什么**：把异常对象的所有权装进一个可拷贝的句柄，从而能**跨线程传递异常**。`std::future` 内部就靠它工作。

```cpp
std::exception_ptr err;
// 工作线程
try { risky(); } catch (...) { err = std::current_exception(); }
// 主线程
if (err) { std::rethrow_exception(err); }
```

深入：[内存模型与并发 · 第 5.6 节](./cpp11_concurrency_tutorial.md)

### 3.15 清单之外的常用标准库改进

| 设施 | 取代了什么 |
|------|-----------|
| `std::to_string` / `std::stoi` 家族 | `sprintf` / `atoi`（`stoi` 会抛异常，`atoi` 静默返回 0） |
| `std::function` / `std::bind` / `std::mem_fn` | `bind1st` / `bind2nd` / `mem_fun`（不过日常应优先用 lambda） |
| `std::ref` / `std::cref` | 给默认拷贝参数的设施（`thread`、`bind`、`make_tuple`）传引用 |
| `std::all_of` / `any_of` / `none_of` / `copy_n` / `iota` / `minmax_element` / `is_sorted` | 手写循环 |
| `std::shuffle` | `std::random_shuffle`（依赖 `rand()`，C++14 弃用、C++17 移除） |
| `std::begin` / `std::end` / `std::next` / `std::prev` | 成员函数写法，无法用于裸数组 |
| `std::error_code` / `std::system_error` | `errno` 与整数错误码 |
| `std::declval` / `std::addressof` | 元编程与重载了 `operator&` 时取地址 |

深入：[标准库新设施 · 第 8 节](./cpp11_stdlib_tutorial.md)

---

## 4. 编译器支持与编译选项

### 4.1 编译器支持情况

| 编译器 | 完整支持 C++11 语言特性的版本 | 备注 |
|--------|------------------------------|------|
| GCC | 4.8.1（2013） | 标准库与 ABI 到 GCC 5 才完备 |
| Clang | 3.3（2013） | 语言特性最早完成的一家 |
| MSVC | VS 2015（部分要到 VS 2017） | 长期缺 `constexpr`、变参模板 |
| ICC | 15.0 | — |

各编译器的默认标准也在变：GCC 6 起默认 `-std=gnu++14`，GCC 11 起默认 `-std=gnu++17`。**不要依赖默认值**，构建脚本里显式写标准。

### 4.2 常用编译选项

```bash
g++ -std=c++11 -Wall -Wextra demo.cpp -o demo        # 基础组合
g++ -std=gnu++11 ...                                 # 允许 GNU 扩展（不推荐用于可移植代码）
g++ -std=c++11 -pthread concurrency_demo.cpp         # 用到 <thread> 必须加 -pthread
g++ -std=c++11 -fno-elide-constructors ...           # 关掉 RVO，观察真实的拷贝/移动次数
g++ -std=c++11 -fsanitize=address,undefined ...      # 运行期抓内存错误与 UB
g++ -std=c++11 -fsanitize=thread ...                 # 抓数据竞争
g++ -std=c++11 -D_GLIBCXX_ASSERTIONS ...             # 打开 libstdc++ 的边界检查
g++ -std=c++11 -Wdeprecated ...                      # 提示被弃用的用法
```

本系列所有 demo 都用 `g++ 13.3 -std=c++11 -Wall -Wextra` 验证过（并发篇额外加 `-pthread`），目标是零警告。

本仓库的 `cpp11/compile_flags.txt` 里就是 `-std=c++11`，clangd 会读它来做补全和诊断。

### 4.3 GCC 5 的 ABI 问题

C++11 要求 `std::string` 的元素连续存储、且 `operator[]` 不能触发拷贝，这直接**禁掉了写时复制（COW）**。libstdc++ 原来的 `std::string` 是 COW 实现，因此 GCC 5 引入了双 ABI：

```bash
g++ -D_GLIBCXX_USE_CXX11_ABI=1 ...    # 新 ABI（GCC 5+ 默认）
g++ -D_GLIBCXX_USE_CXX11_ABI=0 ...    # 老 COW ABI，与 GCC 4.x 编译的库链接时可能需要
```

链接第三方预编译库时报 `undefined reference to ...__cxx11::basic_string...`，基本都是这个宏对不上。

---

## 5. 从 C++98 迁移的替换清单

这张表可以当代码审查的检查项用。

| C++98 写法 | C++11 替代 | 收益 |
|-----------|-----------|------|
| `NULL` / `0` 作空指针 | `nullptr` | 重载决议与模板推导不再出错 |
| `typedef` | `using`（尤其带模板参数时） | 可读性；别名模板 |
| `throw()` 异常规格 | `noexcept` | 更快的代码；`throw()` 已弃用 |
| `std::auto_ptr` | `std::unique_ptr` | 语义正确，可放进容器 |
| 裸 `new`/`delete` | 智能指针 | 异常安全，无泄漏 |
| 手写仿函数类 | lambda | 逻辑写在使用点 |
| `bind1st`/`bind2nd`/`mem_fun` | lambda（优先）或 `std::bind`/`mem_fn` | 可读、可内联 |
| 显式写迭代器类型 | `auto` | 少写、少错、少隐式转换 |
| `for (it = c.begin(); it != c.end(); ++it)` | 范围 for | 不会写错边界 |
| 私有且不定义拷贝构造 | `= delete` | 错误在编译期而非链接期，信息清晰 |
| 手写空构造/析构 | `= default` | 保持 trivial，利于优化 |
| 多个构造函数间靠 `init()` 函数复用 | 委托构造函数 | 能初始化 `const` 和引用成员 |
| 手写一堆转发构造函数 | `using Base::Base;` | 少写样板 |
| `enum` | `enum class` | 无名字污染、无隐式转换、可指定底层类型 |
| `#define PI 3.14` | `constexpr double kPi = 3.14;` | 有类型、有作用域、可调试 |
| `enum { value = ... }` 模板元编程 | `constexpr` 函数 | 可读性天差地别 |
| `typedef char check[cond?1:-1]` | `static_assert` | 报错信息可读 |
| 返回指针/输出参数避免拷贝 | 按值返回 + 移动语义 | 接口清晰且不慢 |
| `swap` 技巧优化赋值 | 移动赋值 | 语义明确 |
| `push_back(T(args))` | `emplace_back(args)` | 少一次构造+移动+析构 |
| 覆盖虚函数靠人眼检查 | `override` | 编译器帮你验证 |
| pthread / Win32 线程 API | `<thread>` `<mutex>` `<atomic>` | 可移植、类型安全、有内存模型保证 |
| 手写 double-checked locking 单例 | 局部 static（magic static）或 `std::call_once` | 线程安全且简单 |
| `rand() % n` | `<random>` 引擎 + 分布 | 无模偏、质量可控、可复现 |
| `clock()` / `time()` | `<chrono>` `steady_clock` | 单位安全、单调 |
| `sprintf` / `atoi` | `std::to_string` / `std::stoi` | 无缓冲区溢出、错误可感知 |
| Boost / 手写哈希表 | `std::unordered_map` | 标准化 |
| 裸数组 | `std::array` | 知道长度、能赋值、能返回 |
| `vector<vector<int> >`（要空格） | `vector<vector<int>>` | 少一个坑 |
| Boost.TypeTraits | `<type_traits>` | 标准化 |
| `va_list` 变参函数 | 变参模板 | 类型安全，支持非 POD |

---

## 6. 学习路径建议

C++11 的特性数量足以让人望而生畏，但它们的**使用频率差距非常大**。按下面的顺序学，投入产出比最高。

### 第一梯队：每天都会写（先掌握这些就能写现代 C++）

`auto` · 范围 for · `nullptr` · 统一初始化 · `enum class` · `override` · lambda · `unique_ptr` / `shared_ptr` · `unordered_map` · `std::array` · `to_string` / `stoi` · `= default` / `= delete`

对应文档：[类型推导](./cpp11_type_deduction_tutorial.md) → [初始化与类特性](./cpp11_init_and_class_tutorial.md) → [Lambda](../misc/lambda_tutorial.md) → [标准库](./cpp11_stdlib_tutorial.md)

### 第二梯队：写库、关心性能时必须懂

移动语义与右值引用 · 完美转发 · `emplace` · `noexcept` · `constexpr` · 委托/继承构造 · NSDMI · RVO

对应文档：[移动语义](./cpp11_move_semantics_tutorial.md) → [编译期计算](./cpp11_constexpr_template_tutorial.md)

**移动语义是这一梯队的核心**，不理解值类别就无法真正读懂现代 C++ 库代码。

### 第三梯队：泛型编程与并发

变参模板 · 类型特征 · SFINAE / `enable_if` · 内存模型 · `atomic` 与 `memory_order` · `thread` / `mutex` / `condition_variable` · `future` / `promise` / `async`

对应文档：[编译期计算](./cpp11_constexpr_template_tutorial.md) → [内存模型与并发](./cpp11_concurrency_tutorial.md)

### 第四梯队：按需查阅

`<regex>` · `<random>` · `<chrono>` 细节 · `tuple` · `forward_list` · 用户定义字面量 · 属性 · `exception_ptr` · `alignas` / `alignof` · `extern template`

### 一条经验

**不要为了用新特性而用新特性。** C++11 的每个特性都是为了解决一个具体的老问题，先理解它解决的痛点，再决定要不要用。典型的过度使用：到处 `std::shared_ptr`（多数场合 `unique_ptr` 就够）、到处 `auto`（有时明确写类型更清楚）、到处 `std::move`（对返回局部对象反而抑制 RVO）。

---

## 7. 全特性速查索引

### 语言特性

| # | 特性 | 优先级 | 一句话 | 深入 |
|---|------|--------|--------|------|
| 1 | 内存模型 | 三 | 并发的语义地基，定义数据竞争与可见性 | [并发](./cpp11_concurrency_tutorial.md) |
| 2 | `auto` / `decltype` | **一** | 让编译器推导类型 | [类型推导](./cpp11_type_deduction_tutorial.md) |
| 3 | 范围 for | **一** | 展开成 begin/end 循环的遍历语法 | [类型推导](./cpp11_type_deduction_tutorial.md) |
| 4 | 移动语义 / 右值引用 | **二** | 偷资源而不深拷贝 | [移动语义](./cpp11_move_semantics_tutorial.md) |
| 5 | 统一初始化 | **一** | 用 `{}` 初始化一切，禁止窄化 | [初始化与类](./cpp11_init_and_class_tutorial.md) |
| 6 | `nullptr` | **一** | 类型正确的空指针 | [类型推导](./cpp11_type_deduction_tutorial.md) |
| 7 | `constexpr` 函数 | 二 | 可能在编译期求值的函数 | [编译期计算](./cpp11_constexpr_template_tutorial.md) |
| 8 | 用户定义字面量 | 四 | `1.5_km` 变成函数调用 | [UDL](../misc/user_defined_literals_tutorial.md) |
| 9 | 原始字符串字面量 | 四 | `R"(\d+)"` 不用转义 | [类型推导](./cpp11_type_deduction_tutorial.md) |
| 10 | 属性 `[[...]]` | 四 | 标准化的编译器提示语法 | [类型推导](./cpp11_type_deduction_tutorial.md) |
| 11 | lambda 表达式 | **一** | 匿名函数对象 | [Lambda](../misc/lambda_tutorial.md) |
| 12 | 变参模板 | 三 | 任意个任意类型的模板参数 | [编译期计算](./cpp11_constexpr_template_tutorial.md) |
| 13 | 模板别名 | 二 | `using` 能给模板起名字 | [类型推导](./cpp11_type_deduction_tutorial.md) |
| 14 | `noexcept` | 二 | 承诺不抛异常，影响优化 | [编译期计算](./cpp11_constexpr_template_tutorial.md) |
| 15 | `override` / `final` | **一** | 让编译器验证覆盖关系 | [初始化与类](./cpp11_init_and_class_tutorial.md) |
| 16 | `static_assert` | 二 | 编译期断言 | [初始化与类](./cpp11_init_and_class_tutorial.md) |
| 17 | `long long` | 一 | 至少 64 位的标准整数类型 | [类型推导](./cpp11_type_deduction_tutorial.md) |
| 18 | 默认成员初始化器 | **一** | 在类里直接给成员默认值 | [初始化与类](./cpp11_init_and_class_tutorial.md) |
| 19 | `enum class` | **一** | 带作用域的强类型枚举 | [初始化与类](./cpp11_init_and_class_tutorial.md) |

### 标准库特性

| # | 特性 | 优先级 | 一句话 | 深入 |
|---|------|--------|--------|------|
| 1 | `unique_ptr` / `shared_ptr` | **一** | 用 RAII 表达所有权 | [标准库](./cpp11_stdlib_tutorial.md) |
| 2 | `atomic` | 三 | 不可分割的操作 + 顺序约束 | [并发](./cpp11_concurrency_tutorial.md) |
| 3 | `thread` / `mutex` / `condition_variable` | 三 | 可移植的基础并发设施 | [并发](./cpp11_concurrency_tutorial.md) |
| 4 | `future` / `promise` / `packaged_task` | 三 | 异步结果与任务 | [并发](./cpp11_concurrency_tutorial.md) |
| 5 | `tuple` | 四 | 匿名复合类型 | [标准库](./cpp11_stdlib_tutorial.md) |
| 6 | 类型特征 | 三 | 编译期可测的类型属性 | [编译期计算](./cpp11_constexpr_template_tutorial.md) |
| 7 | `regex` | 四 | 正则匹配、搜索、替换 | [标准库](./cpp11_stdlib_tutorial.md) |
| 8 | `random` | 四 | 引擎 + 分布 | [标准库](./cpp11_stdlib_tutorial.md) |
| 9 | `chrono` | 四 | 带编译期单位的时间 | [标准库](./cpp11_stdlib_tutorial.md) |
| 10 | `unordered_*` | **一** | 哈希容器 | [标准库](./cpp11_stdlib_tutorial.md) |
| 11 | `forward_list` | 四 | 单向链表 | [标准库](./cpp11_stdlib_tutorial.md) |
| 12 | `array` | **一** | 记得自己长度的定长数组 | [标准库](./cpp11_stdlib_tutorial.md) |
| 13 | `emplace` 系列 | 二 | 容器内原地构造 | [标准库](./cpp11_stdlib_tutorial.md) |
| 14 | `exception_ptr` | 四 | 跨线程传递异常 | [并发](./cpp11_concurrency_tutorial.md) |

优先级列的含义见[第 6 节](#6-学习路径建议)：**一**=每天都用，二=写库/性能必备，三=泛型与并发，四=按需查阅。

### 各标准的关键演进（快速定位「这个特性是哪个版本的」）

| 能力 | C++11 | C++14 | C++17 | C++20 |
|------|-------|-------|-------|-------|
| lambda | 本体 | 泛型 lambda、初始化捕获 | 隐式 `constexpr`、`[*this]` | 模板参数、`requires` |
| `constexpr` | 单 return | 放开循环与多语句 | `if constexpr`、lambda | `constexpr` 的 `new`/容器、`consteval` |
| 智能指针 | `unique_ptr`/`shared_ptr` | `make_unique` | — | `atomic<shared_ptr>` |
| traits 写法 | `::value` / `::type` | `_t` 别名 | `_v` 变量模板 | concepts |
| 参数包展开 | 递归 / 初始化列表技巧 | `index_sequence` | 折叠表达式、`apply` | — |
| 并发 | `thread`/`mutex`/`future` | `shared_timed_mutex` | `scoped_lock`、并行算法 | `jthread`、`latch`/`barrier`/`semaphore`、协程 |
| 字符串视图 | — | — | `string_view` | — |
| 可选值 / 变体 | — | — | `optional`、`variant`、`any` | — |
| 文件系统 | — | — | `filesystem` | — |
| 格式化 | — | — | — | `std::format` |
| 结构化绑定 | `std::tie` | — | `auto [a, b] = ...` | — |
| 时间字面量 | 无 | `100ms` | — | 日历与时区 |

---

## 参考

- 本系列全部文档见[本页顶部的表格](#本系列文档)
- cppreference：[C++11 特性列表](https://en.cppreference.com/w/cpp/11)
- Bjarne Stroustrup：[C++11 FAQ](https://www.stroustrup.com/C++11FAQ.html)（本文特性清单的来源）
- 标准草案：N3337（最接近 C++11 正式版的免费草案）
- 编译器支持矩阵：[cppreference Compiler support](https://en.cppreference.com/w/cpp/compiler_support/11)
