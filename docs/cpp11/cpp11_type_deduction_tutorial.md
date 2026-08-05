# C++11 类型推导与语法简化：auto、decltype、范围 for

> 从「编译器如何推导类型」讲起，覆盖原理、规则表、可运行示例、工程套路与踩坑清单。
> 配套代码：[`cpp11_type_deduction_demo.cpp`](./cpp11_type_deduction_demo.cpp.html)（已用 `g++ 13.3 -std=c++11 -Wall -Wextra` 验证通过，零警告）

## 目录

- [1. 概述](#1-概述)
- [2. auto：把类型计算交给编译器](#2-auto把类型计算交给编译器)
- [3. decltype：在不求值语境里问类型](#3-decltype在不求值语境里问类型)
- [4. 范围 for：语法糖的真实展开](#4-范围-for语法糖的真实展开)
- [5. nullptr：一个真正的空指针类型](#5-nullptr一个真正的空指针类型)
- [6. 别名声明与别名模板](#6-别名声明与别名模板)
- [7. 原始字符串与新字符类型](#7-原始字符串与新字符类型)
- [8. long long 与定宽整数](#8-long-long-与定宽整数)
- [9. 属性 attribute](#9-属性-attribute)
- [10. 其他语法清理](#10-其他语法清理)
- [11. 代码示例](#11-代码示例)
- [12. 速查表](#12-速查表)

---

## 1. 概述

这批特性常被归成「语法糖」，这个说法低估了它们。`auto` 和 `decltype` 改变的是**类型信息的流向**：C++98 里类型由人写、编译器校验；C++11 起类型可以由编译器算、人只写意图。收益不是少敲字符，而是让「类型写错导致的隐式转换和静默拷贝」这一整类 bug 从源头消失。

| 特性 | C++98 的痛点 | C++11 的做法 |
|------|-------------|-------------|
| `auto` | 迭代器、仿函数、绑定器的类型名又长又易写错 | 编译器按模板实参推导规则算出类型 |
| `decltype` | 无法表达「和某个表达式同类型」 | 在不求值语境里查询表达式类型 |
| 尾置返回类型 | 返回类型依赖参数时根本写不出来 | `auto f(...) -> decltype(...)` |
| 范围 for | 遍历要写三段式 + 迭代器类型 | `for (const auto& e : c)` |
| `nullptr` | `NULL` 是整数，重载决议和模板推导都会出错 | 独立类型 `std::nullptr_t` |
| 别名模板 | 带参数的别名只能靠 traits 类 + 嵌套 `typedef` 模拟 | `template <typename T> using X = ...;` |
| 原始字符串 | 正则和路径里的反斜杠要翻倍 | `R"(...)"` |
| `char16_t`/`char32_t` | `wchar_t` 宽度平台相关，无法可移植地处理 Unicode | 宽度由标准保证的字符类型 |
| `long long` | 64 位整数要靠 `__int64` 之类的方言 | 标准类型 + `<cstdint>` 定宽别名 |
| 属性 | `__attribute__` / `__declspec` 各家一套 | 标准化的 `[[...]]` |

本篇只讲类型与语法层。初始化与类特性见 [`cpp11_init_and_class_tutorial.md`](./cpp11_init_and_class_tutorial.md)，右值引用与完美转发见 [`cpp11_move_semantics_tutorial.md`](./cpp11_move_semantics_tutorial.md)。

---

## 2. auto：把类型计算交给编译器

### 2.1 原理：auto 就是模板实参推导

`auto` **不是**新的推导算法。标准直接规定：把 `auto` 声明改写成一个虚构的函数模板调用，用初始化式当实参，推导出的 `T` 就是 `auto` 的结果。

```cpp
// 你写的三种声明
auto        x = expr;
const auto& y = expr;
auto&&      z = expr;

// 编译器等价的做法：为每种声明形态虚构一个函数模板，把 auto 换成模板参数 T，
// 用 expr 当实参做一次普通的模板实参推导，再把推出的 T 代回 auto 的位置。
template <typename T> void deduce_x(T        param);   // auto        -> ParamType = T
template <typename T> void deduce_y(const T& param);   // const auto& -> ParamType = const T&
template <typename T> void deduce_z(T&&      param);   // auto&&      -> ParamType = T&&

deduce_x(expr);   // x 的类型 = 推出的 T
deduce_y(expr);   // y 的类型 = const T&
deduce_z(expr);   // z 的类型 = T&& 经引用折叠后的结果
```

记住这个等价关系，「为什么 `auto` 会丢掉 `const`」就变成了「模板实参推导为什么会丢掉 `const`」——而后者是 C++98 就有的规则。唯一的例外是花括号初始化列表，见 [2.5](#25-auto-与-initializer_list)。

### 2.2 三种情形与推导步骤

**情形一：`auto x = expr`（ParamType 为 `T`，按值）** 三步走：① `expr` 是引用类型就去掉引用；② 结果带顶层 `const`/`volatile` 就去掉；③ 结果是数组或函数就退化（decay）成指针。剩下的就是 `T`。

第 ② 步的合理性：`x` 是**独立副本**，「源对象不可改」和「副本能不能改」是两件事。去掉的只是**顶层** const——`const char* p` 里 `const` 修饰的是被指对象（底层 const），`auto q = p;` 得到的仍是 `const char*`。

**情形二：`auto& x = expr`（ParamType 为 `T&`）** ① 同样先去掉引用（引用本身从不参与推导）；② **保留** `const`/`volatile`，因为 `x` 是源对象的别名，不能凭空放宽权限；③ **不做退化**，引用能直接绑到数组本身。

**情形三：`auto&& x = expr`（ParamType 为 `T&&`，转发引用）**

`T&&` 遇到左值实参会触发特殊规则：`T` 被推成左值引用类型，再靠**引用折叠**得到最终类型。

```
auto&& x = expr;   推导 T           代回 T&&        引用折叠       最终类型
--------------------------------------------------------------------------------------
expr 是左值 int    T = int&    ->   int& &&    ->   折叠      ->   int&   能读写原对象
expr 是右值 int    T = int     ->   int&&      ->   不变      ->   int&&  绑定到临时量
```

引用折叠只有四种组合，规律是「**只要出现一个左值引用，结果就是左值引用**」：

| 组合 | `T&` + `&` | `T&` + `&&` | `T&&` + `&` | `T&&` + `&&` |
|------|-----------|------------|------------|-------------|
| 折叠结果 | `T&` | `T&` | `T&` | `T&&` |

### 2.3 推导结果对照表

给定 `int i = 42; const int ci = i; const int& cr = ci;`，下表的每一行都由配套示例的 `static_assert` 在编译期证明：

| 声明 | 推导结果 | 原因 |
|------|---------|------|
| `auto a1 = i;` | `int` | 无引用无 const，原样 |
| `auto a2 = ci;` | `int` | 剥掉顶层 `const`，副本可改 |
| `auto a3 = cr;` | `int` | 先剥引用，再剥 `const` |
| `auto& b1 = i;` | `int&` | `T = int` |
| `auto& b2 = ci;` | `const int&` | `const` 必须保留，否则能通过 `b2` 改 `ci` |
| `auto& b3 = cr;` | `const int&` | 引用不参与推导，等同 `auto& = ci` |
| `const auto& d1 = i;` | `const int&` | 非 `const` 对象也能绑常引用 |
| `const auto& d2 = 42;` | `const int&` | 常引用可延长临时量寿命 |
| `auto&& c1 = i;` | `int&` | 左值：`T = int&`，`int& &&` 折叠成 `int&` |
| `auto&& c2 = ci;` | `const int&` | 左值：`T = const int&` |
| `auto&& c3 = 42;` | `int&&` | 纯右值：`T = int` |
| `auto&& c4 = std::move(i);` | `int&&` | 将亡值，同上 |

一句话：**`auto` 丢引用丢顶层 const，`auto&` 全保留，`auto&&` 随实参值类别变形。**

### 2.4 数组与函数的退化

按值推导做 array-to-pointer 和 function-to-pointer 转换（统称 decay），按引用推导不做：

```cpp
int arr[5] = {1, 2, 3, 4, 5};
void plain_function(int);

auto  e1 = arr;              // int*          —— 长度 5 丢失，sizeof(e1) == 8
auto& e2 = arr;              // int(&)[5]     —— 长度保住，sizeof(e2) == 20
auto  e3 = plain_function;   // void(*)(int)  —— 退化成函数指针
auto& e4 = plain_function;   // void(&)(int)  —— 函数引用

// 实用价值：想在模板里拿到数组长度，参数必须写成引用，N 才是可推导的
template <typename T, std::size_t N> std::size_t length_of(T (&)[N]) { return N; }
```

### 2.5 auto 与 initializer_list

这是 `auto` 与模板实参推导**唯一**不一致的地方。模板推导把花括号列表当作非推导语境：

```cpp
template <typename T> void f(T);
f({1, 2});                      // error: 无法从 {1,2} 推导 T

template <typename T> void g(std::initializer_list<T>);
g({1, 2});                      // OK: T = int（参数已写成 initializer_list）

auto x = {1, 2};                // OK: std::initializer_list<int>（auto 的特殊规定）
```

C++11 为 `auto` 专门开了后门：初始化式是花括号列表时，`auto` 推导为 `std::initializer_list<E>`，`E` 由所有元素统一推导（类型不一致就编译失败）。**直接**花括号初始化的形态后来被改掉了：

| 写法 | C++11 原文 | N3922（C++17 正式采纳） | GCC 13 / Clang 实测 |
|------|-----------|----------------------|--------------------|
| `auto a = {1, 2, 3};` | `initializer_list<int>` | 同左 | 同左 |
| `auto b = {1};` | `initializer_list<int>` | 同左 | 同左 |
| `auto c{1};` | `initializer_list<int>` | **`int`** | `int` |
| `auto d{1, 2};` | `initializer_list<int>` | **编译错误** | 编译错误 |
| `auto e = {1, 2.0};` | 编译错误（元素类型不统一） | 同左 | 同左 |

GCC 和 Clang 把 N3922 当**缺陷修复回溯应用**到 `-std=c++11`，所以配套示例在 `-std=c++11` 下 `auto f3{1}` 打印的是 `int`，而非标准原文规定的 `initializer_list<int>`。安全做法：**想要 `initializer_list` 就写 `= {...}`，想要单个值就写 `= value`，别用 `auto x{...}`。**

### 2.6 使用场景

| 场景 | 写法 | 收益 |
|------|------|------|
| 迭代器声明 | `for (auto it = m.begin(); ...)` | 类型名可能有几十字符 |
| 接收 lambda | `auto cmp = [](...){...};` | 闭包类无名，别无选择 |
| 表达式模板 / 绑定器 | `auto expr = a + b * c;`（Eigen 等） | 类型是库的实现细节 |
| 复杂模板返回值 | `auto r = factory.create();` | 返回类型改了不用改调用方 |
| 保证零拷贝的只读遍历 | `for (const auto& e : c)` | 见下 |
| 泛型代码承接任意值类别 | `auto&& v = f();` | 同时接住左值和右值 |

最实际的收益是**避免隐式转换导致的静默拷贝**。`std::map<K, V>::value_type` 是 `std::pair<const K, V>`，注意那个 `const`：

```cpp
std::map<Key, int> scores;                              // Key 内部是 std::string

for (const std::pair<Key, int>& kv : scores) { }        // 少一个 const -> 目标类型不匹配 ->
                                                        // 先构造临时 pair 再绑引用 -> 每轮一次拷贝
for (const std::pair<const Key, int>& kv : scores) { }  // 类型完全匹配，零拷贝，但要人肉写对
for (const auto& kv : scores) { }                       // 零拷贝，且不可能写错
```

配套示例用会记账的 `Key` 实测，三种写法的拷贝次数是 **3 / 0 / 0**。这个 bug 完全看不出来——类型「看着」是对的，只是每轮多一次堆分配。GCC 11 起的 `-Wrange-loop-construct`（**`-Wall` 已打开**，`-Wextra` 不含）会报 `loop variable ‘kv’ ... binds to a temporary constructed from type ‘std::pair<const Key, int>’`，但函数传参处的同类问题（`void f(const std::pair<Key, int>&)` 收到 `pair<const Key, int>`）依旧无人提醒。

### 2.7 陷阱

**① `std::vector<bool>` 的代理对象**

`std::vector<bool>` 不是真正的 `bool` 容器，它按位打包，`operator[]` 返回一个**代理对象**（proxy object）`std::vector<bool>::reference`，而不是 `bool&`：

```cpp
std::vector<bool> flags(4, false);

auto proxy = flags[0];   // std::vector<bool>::reference，不是 bool
bool copy  = flags[1];   // 这才是取值

proxy = true;            // 通过代理改写了 flags[0]！
copy  = true;            // 只改自己，flags[1] 不变
```

代理持有「哪个 word 的哪一位」，拷贝代理等于复制了这份引用语义。**规则：容器的 `reference` 不是 `T&` 时，别用 `auto` 接下标结果，显式写目标类型（`bool b = flags[0];`）。** 同类还有 `std::bitset::operator[]` 和 Eigen / Armadillo 的表达式模板。

**② `auto` 丢引用导致意外拷贝**

```cpp
Heavy& shared_instance();              // 返回引用

auto  by_value = shared_instance();    // 整份深拷贝！配套示例实测拷贝次数 1
auto& by_ref   = shared_instance();    // 零拷贝，实测 0
```

返回 `const std::string&` 的 getter 上最常见：`auto name = obj.name();` 悄悄多一次堆分配。**只读就写 `const auto&`，需要独立副本才写 `auto`。**

**③ `auto` 与 `const` 的交互**

| 写法（`cp` 是 `const char*`，`ci` 是 `const int`） | 变量本身可改 | 指向/引用的对象可改 |
|------------------------------------|-------------|------------------|
| `auto p = cp;` | 能（可重新指向） | 不能（底层 const 保留） |
| `const auto p = cp;` | 不能 | 不能 |
| `auto r = ci;` | 能（是副本） | —— |
| `auto& r = ci;` | —— | 不能（推成 `const int&`） |

顶层 const 被剥掉、底层 const 保留，是最容易记混的一条。

**④ `auto` 忠实反映表达式类型，不会替你修正表达式**：`auto ratio = 1 / 3;` 是 `int` 且值为 `0`；`auto n = v.size() - 1;` 是 `size_t`，`v` 为空时得到一个巨大的正数。问题出在表达式本身，`auto` 只是让它不那么显眼。

---

## 3. decltype：在不求值语境里问类型

### 3.1 与 auto 的分工

| 维度 | `auto` | `decltype` |
|------|--------|-----------|
| 输入 | 初始化式 | 任意表达式（不需要能求值） |
| 引用性 | 丢掉 | 保留 |
| 顶层 `const` | 丢掉（按值时） | 保留 |
| 数组 / 函数 | 退化成指针（按值时） | 不退化 |
| 用途 | 声明变量 | 声明「和某表达式同类型」的东西 |

`auto` 求的是「我该用什么类型装它」，`decltype` 求的是「它本来是什么类型」。

### 3.2 原理：不求值语境

`decltype(e)` 中的 `e` 处于**不求值语境**（unevaluated context，同类还有 `sizeof`、`noexcept`、`typeid` 的实参）。编译器只对 `e` 做名字查找、重载决议和类型分析，**不生成任何代码**：

```cpp
int  x = 0;
int& lvalue_ref();     // 只有声明，没有定义
int  prvalue();        // 只有声明，没有定义

decltype(lvalue_ref())   // int&  —— 不会链接错误，因为根本没调用
decltype(x = 1)          // int&  —— 赋值没有真的发生
decltype(++x)            // int&  —— x 的值仍然是 0
decltype(v.at(999999))   // 元素类型 —— 不会抛异常
```

配套示例在一整串 `decltype(x = 1)` / `decltype(++x)` 之后打印 `x`，值仍是 `0`，直接证明了这点。反过来说，写在 `decltype` 里的表达式**永远不会执行**，不能指望它产生副作用。

### 3.3 两条核心规则

标准把 `decltype(e)` 分成两种情况（[dcl.type.simple]）：

- **规则一**：`e` 是**未加括号**的 id-expression 或**未加括号**的类成员访问 → 结果是 `e` 所命名实体的**声明类型**，原封不动。
- **规则二**：其他所有表达式 → 按 `e` 的**值类别**决定：左值给 `T&`，将亡值（xvalue）给 `T&&`，纯右值给 `T`。

对照表（`int x; const int cx; int& rx = x;`，`Point` 有成员 `int x` 和 `const double y`）：

| 表达式 | 规则 | 结果 | 说明 |
|--------|-----|------|------|
| `decltype(x)` | 一 | `int` | 声明就是 `int` |
| `decltype(cx)` | 一 | `const int` | 顶层 `const` 保留（`auto` 会丢） |
| `decltype(rx)` | 一 | `int&` | 引用性保留（`auto` 会丢） |
| `decltype(p.x)` | 一 | `int` | 成员访问也走规则一 |
| `decltype(p.y)` | 一 | `const double` | 成员的声明类型 |
| `decltype((x))` | 二 | `int&` | 括号让它不再是 id-expression |
| `decltype((p.x))` | 二 | `int&` | 多一层括号就变引用 |
| `decltype(x + 1)` | 二 | `int` | 纯右值 |
| `decltype(x = 1)` | 二 | `int&` | 内建赋值返回左值 |
| `decltype(++x)` | 二 | `int&` | 前置 `++` 是左值 |
| `decltype(x++)` | 二 | `int` | 后置 `++` 是纯右值 |
| `decltype(*&x)` | 二 | `int&` | 解引用是左值 |
| `decltype(std::move(x))` | 二 | `int&&` | 将亡值 |

### 3.4 为什么 `decltype((x))` 多一个 `&`

原因只有一句：**规则一的前提是「未加括号」，加了括号就只能落到规则二**。

```
decltype(x)
   └─ x 是 id-expression，未加括号 -> 规则一 -> 取 x 的声明类型 -> int

decltype((x))
   └─ (x) 是 parenthesized expression，不是 id-expression -> 规则一不适用
       -> 落到规则二 -> (x) 命名了一个对象，是左值 -> T& -> int&
```

标准这样设计不是坑人：规则一为「查询声明」服务（`decltype` 的本意），规则二为「查询表达式」服务，括号是明确的开关。危险在于 C++14 的 `decltype(auto)` 返回类型：

```cpp
decltype(auto) f1() { int local = 0; return local;   }  // int   —— 正常
decltype(auto) f2() { int local = 0; return (local); }  // int&  —— 返回局部变量引用，悬垂！
```

多打一对括号就把返回值从值变成了悬垂引用，编译器不一定警告。

### 3.5 尾置返回类型

`decltype` 最主要的落地场景。问题很具体：返回类型依赖参数时，前置的返回类型位置**参数名还不可见**。

```cpp
// ✗ 解析到 decltype(a + b) 时，a 和 b 还没被声明
template <typename A, typename B>
decltype(a + b) add(const A& a, const B& b);        // error: 'a' was not declared

// △ C++98/03 的绕法：用空指针解引用伪造对象。能编，但极难读，
//   而且引用和 const 要自己处理，很容易和真实参数类型不一致
template <typename A, typename B>
decltype(*(A*) 0 + *(B*) 0) add(const A& a, const B& b);

// ✓ C++11：尾置返回类型。函数声明符从左往右解析，
//   走到 -> 的时候参数已经进入作用域了
template <typename A, typename B>
auto add(const A& a, const B& b) -> decltype(a + b)
{
    return a + b;
}
```

这里的 `auto` 只是占位符，表示「真正的返回类型写在后面」，与 [2.1](#21-原理auto-就是模板实参推导) 的类型推导无关。实测：`add(1, 2)` → `int`，`add(1, 2.5)` → `double`（走通常算术转换），`add(std::string("ab"), "cd")` → `std::string`。

第二个用途是省掉类外定义的一长串限定名——`->` 已经在类作用域内了：

```cpp
template <typename T> typename Matrix<T>::Row& Matrix<T>::row(int i);   // 前置：要写全 + typename
template <typename T> auto Matrix<T>::row(int i) -> Row&;               // 尾置：直接写 Row&
```

C++14 起可以直接写 `decltype(auto) add(...)` 让返回类型由 `return` 语句推导，尾置写法不再必需；但 C++11 只有这一条路。

### 3.6 std::declval

`decltype` 需要一个表达式，但很多类型**没有默认构造函数**，你无法在不求值语境里凭空写出一个对象。`std::declval<T>()` 为此存在：

```cpp
// <utility> 里的声明——注意只有声明，故意不给定义
template <typename T>
typename std::add_rvalue_reference<T>::type declval() noexcept;
```

它返回 `T&&`。不给定义是刻意的防护：一旦你在会被求值的地方用了它，链接期就报错。

```cpp
class NoDefaultCtor { public: explicit NoDefaultCtor(int seed); long scaled() const; };

// NoDefaultCtor() 写不出来（没有默认构造函数），declval 可以
typedef decltype(std::declval<NoDefaultCtor>().scaled()) ScaledType;   // long
```

需要左值时用 `std::declval<T&>()`（`T& &&` 折叠成 `T&`）。

### 3.7 使用场景与陷阱

| 场景 | 写法 |
|------|------|
| 「和某表达式同类型」的局部变量 | `decltype(c.begin()) it = c.begin();` |
| 依赖参数的返回类型 | `auto f(T t) -> decltype(t.get())` |
| 拿 lambda 的类型作模板参数 | `std::map<K, V, decltype(cmp)> m(cmp);` |
| SFINAE 探测成员是否存在 | 见下 |

`decltype` + 逗号表达式是 C++11 里做能力探测的标准手法：

```cpp
namespace detail
{
// 若 p->size() 合法，decltype(p->size(), std::true_type()) 就是 std::true_type。
// 逗号表达式丢弃左侧的值，只借它检查合法性。
template <typename U>
auto probe_size(U* p) -> decltype(p->size(), std::true_type());

// 不合法时上面的重载被 SFINAE 剔除，落到这个万能兜底版本
template <typename>
std::false_type probe_size(...);
}  // namespace detail

template <typename T>
struct HasSizeMember : decltype(detail::probe_size<T>(nullptr))
{
};

static_assert(HasSizeMember<std::vector<int>>::value, "");   // 实测 true
static_assert(!HasSizeMember<int>::value, "");               // 实测 false
```

C++20 有了 concepts 这套写法基本退休，但读老代码和写兼容 C++11 的库时绕不开。

陷阱：

- **多余括号改变类型**，见 [3.4](#34-为什么-decltypex-多一个-)。写 `decltype` 时括号数量要精确。
- **重载函数名不能直接问**：`decltype(overloaded_name)` 是 ill-formed（`error: decltype cannot resolve address of overloaded function`），因为它命名了一组函数而非一个实体，必须写成调用形式或强转到具体签名。
- **`decltype` 只做类型分析**，靠它「触发模板实例化」是不可靠的。

---

## 4. 范围 for：语法糖的真实展开

### 4.1 编译器等价展开

C++11 标准（[stmt.ranged]）规定 `for (decl : expr) stmt` 等价于：

```cpp
{
    auto&& __range = expr;                      // ① 绑定范围表达式

    for (auto __begin = begin-expr,             // ② 一条声明语句里两个变量
              __end   = end-expr;               //    所以 __begin 和 __end 必须同类型
         __begin != __end;                      // ③ 只要求 !=，不要求 ==
         ++__begin)                             // ④ 只要求前置 ++
    {
        decl = *__begin;                        // ⑤ 循环变量由 *__begin 初始化
        stmt
    }
}
```

五个细节都有实际后果：

- ① `auto&&` 是转发引用，`expr` 是临时对象时寿命被延长到整个循环——`for (int n : make_vector())` 是安全的。
- ② `__begin` 和 `__end` 在**同一条 `auto` 声明**里，因此 C++11 要求两者同类型。C++17（P0184R0）把它拆成两条独立声明，`__end` 才允许是不同类型的 **sentinel**——这是后来 Ranges 库的语法前提。
- ③ 迭代器只需要 `operator!=`，不需要 `operator==`。
- ④ 只需要前置 `++`，不需要后置 `++`。
- ⑤ 循环变量**每轮重新初始化**，所以 `auto e` 的修改影响不到容器。

配套示例把这段展开手写了一遍（避开 `__` 保留标识符），输出与范围 for 完全一致。

### 4.2 begin / end 的查找规则

按优先级依次尝试，**一旦命中就不再往下走**：

```
① __range 的类型是数组（完整类型、边界已知）
       -> begin-expr = __range,  end-expr = __range + N
       -> 完全不查找任何名叫 begin / end 的东西

② __range 是 class / struct / union，且类作用域里找到了名为
   begin 和 end 的成员（只看名字存在与否，签名完全不看）
       -> begin-expr = __range.begin(),  end-expr = __range.end()

③ 其他
       -> begin-expr = begin(__range),  end-expr = end(__range)
       -> 用 ADL 查找，且 namespace std 被视为关联命名空间
          （效果等同于作用域里有 using std::begin; using std::end;）
```

第 ② 条的措辞被改过一次，差异有实际后果：

| 标准 | 走成员路径的条件 |
|------|----------------|
| C++11 / 14 / 17 原文 | 找到 `begin` **或** `end` 中**任意一个**成员即可 |
| C++20（P0962R1） | 必须**两者都是**成员，否则回退到自由函数 |

GCC 13 把 P0962R1 当缺陷修复，在 `-std=c++11` 下也按新规则行事（实测：类里只有成员 `begin()` 时会正常回退到 ADL 自由函数）。

真正的坑是**成员路径一旦命中就绝不回退**。两个名字都存在但不可调用时，得到的是一句相当费解的硬错误：

```cpp
struct BadMembers { int* data; int begin; int end; };   // begin/end 是 int 数据成员
int* begin(BadMembers&);                                // 这两个自由函数永远不会被用到
int* end(BadMembers&);

for (int n : bad) { }   // error: expression cannot be used as a function
```

第 ③ 条让「给第三方类型加上范围 for 支持」成为可能——你不能往别人的类里加成员，但可以在它所在的命名空间里加自由函数（配套示例的 `RawBuffer` 演示了这一点）：

```cpp
namespace third_party
{
struct RawBuffer { int* data; std::size_t size; };
int* begin(RawBuffer& b) { return b.data; }              // 放在同一命名空间，ADL 就能找到
int* end(RawBuffer& b) { return b.data + b.size; }
}  // namespace third_party

for (int n : buf) { }   // 可以了
```

### 4.3 循环变量该怎么写

| 写法 | 元素类型（对 `vector<T>`） | 拷贝 | 能改容器 | 适用场景 |
|------|--------------------------|------|---------|---------|
| `auto e` | `T` | **有** | 否 | 元素是标量/指针，或确实要一份可改的副本 |
| `auto& e` | `T&` | 无 | **是** | 就地修改元素 |
| `const auto& e` | `const T&` | 无 | 否 | 只读遍历——**日常默认选这个** |
| `auto&& e` | `T&`（左值折叠） | 无 | 是（非 const 时） | 泛型代码、代理对象容器 |

泛型代码要用 `auto&&` 的理由：`*__begin` 可能是**右值**（代理对象、生成式视图），此时 `auto& e` 无法绑定，直接编译失败。

```cpp
std::vector<bool> flags(4, false);

// for (auto& bit : flags) { }
//   error: cannot bind non-const lvalue reference of type ‘std::_Bit_reference&’
//          to an rvalue of type ‘std::_Bit_iterator::reference’
for (auto&& bit : flags) { }       // ✓ 左值引用和右值都能接住
for (bool bit : flags) { }         // ✓ 只读时按值取也行
```

写模板 / 库代码统一用 `auto&&`（只读再加 `const auto&`）；写业务代码用 `const auto&` 表达意图更清楚。

### 4.4 让自定义类型支持范围 for

从 [4.1](#41-编译器等价展开) 的展开可以直接倒推出**最小**要求，比 `ForwardIterator` 概念宽松得多：

| 需要提供 | 用在展开后的哪一处 |
|---------|------------------|
| `begin()` / `end()` 成员（或 ADL 可见的自由函数） | `begin-expr` / `end-expr` |
| 迭代器可拷贝构造 | `auto __begin = begin-expr` |
| `operator*` | `decl = *__begin` |
| 前置 `operator++` | `++__begin` |
| `operator!=` | `__begin != __end` |

**不需要**：`operator==`、后置 `++`、`iterator_traits` 特化、`value_type` / `difference_type` 等 typedef、默认构造函数。（想让标准库算法也能用你的迭代器，那些就都要补上。）

配套示例里的斐波那契生成器是完整的最小实现——迭代器只存 `(a, b, 剩余个数)`，`operator!=` 只比较剩余计数：

```cpp
class Fib
{
public:
    class iterator
    {
    public:
        iterator(int a, int b, int left) : a_(a), b_(b), left_(left) {}
        int operator*() const { return a_; }
        iterator& operator++()
        {
            const int next = a_ + b_;
            a_ = b_;
            b_ = next;
            --left_;
            return *this;
        }
        bool operator!=(const iterator& other) const { return left_ != other.left_; }

    private:
        int a_, b_, left_;
    };

    explicit Fib(int count) : count_(count) {}
    iterator begin() const { return iterator(1, 1, count_); }
    iterator end() const { return iterator(0, 0, 0); }   // 「剩余 0」的哨兵

private:
    int count_;
};

for (int n : Fib(8)) { }   // 1 1 2 3 5 8 13 21
```

注意 `begin()` 和 `end()` 返回**同一个** `iterator` 类型——C++11 强制要求，无法像 C++20 那样用独立的 sentinel 类型。

### 4.5 陷阱

**① 循环体内修改容器 → 迭代器失效。** `__end` 在循环开始前算一次就固定了，容器一旦重新分配，`__begin` 和 `__end` 全部悬垂：

```cpp
for (int n : v)   { v.push_back(n); }     // 未定义行为：可能重新分配，也可能无限增长
for (auto& x : m) { m.erase(x.first); }   // 未定义行为：x 引用的节点已被销毁
```

正确做法：遍历时只读，改动收集到另一个容器；或用三段式循环手工管理（`it = v.erase(it)`）。

**② 范围表达式里的临时对象。** `auto&& __range` 只能延长**范围表达式本身**的寿命。一旦范围表达式是某个临时对象的成员或子对象，那个临时对象在 `__range` 初始化结束的分号处就被销毁：

```cpp
Config get_config();                      // 返回临时对象

for (auto&& e : get_config())          { } // ✓ 安全：整个临时 Config 就是范围表达式
for (auto&& e : get_config().items())  { } // ✗ 悬垂：临时 Config 已销毁
```

| 标准 | 解法 |
|------|------|
| C++11 / 14 / 17 | 手动把临时对象落到具名变量：`Config c = get_config(); for (auto&& e : c.items())` |
| C++20 | init-statement（P0614R1）：`for (auto c = get_config(); auto&& e : c.items())` |
| C++23 | P2718R0 自动延长范围表达式中**所有**临时量的寿命，上面的坏写法直接变合法 |

`-std=c++11` 下只有第一种解法。GCC 13 的 `-Wdangling-reference`（由 **`-Wextra`** 打开，`-Wall` 不含）能抓到上面这个例子，但覆盖不全。

**③ `std::vector<bool>` 下 `auto& e` 编译失败**（见 [4.3](#43-循环变量该怎么写)）。同类问题还有遍历 `map` 时想改 key：`for (auto& kv : m) { kv.first = "new"; }` 编译失败，因为 `first` 是 `const K`。

**④ 每轮拷贝大对象**：`for (auto e : big_objects)` 每轮一次深拷贝，没有任何警告。除了标量元素，默认都该写 `const auto&`。

---

## 5. nullptr：一个真正的空指针类型

### 5.1 原理

`nullptr` 是关键字，类型是 `std::nullptr_t`（定义在 `<cstddef>`，就是 `typedef decltype(nullptr) nullptr_t;`）。它是一个**独立的标量类型**，既不是指针也不是整数：

| 转换目标 | 允许吗 |
|---------|-------|
| 任意对象指针 `T*` | ✓ 隐式 |
| 函数指针 `R(*)(Args...)` | ✓ 隐式 |
| 数据成员指针 `T C::*` | ✓ 隐式 |
| 成员函数指针 `R (C::*)(Args...)` | ✓ 隐式 |
| `bool` | 仅**直接初始化**（`bool b(nullptr);` 可以，`bool b = nullptr;` 报错） |
| 任意整数类型 | ✗ **不允许** |

最后一行是整个特性的关键：`nullptr` 无法退化成整数，所以永远不会被误认为数字。配套示例用 `std::is_convertible` / `std::is_constructible` 在编译期证明了这张表的每一行。`sizeof(nullptr) == sizeof(void*)`（本机 8），但这只是实现选择。

### 5.2 NULL / 0 的两个真实问题

**问题一：重载决议选错。**

```cpp
void handle(int);
void handle(const char*);

handle(0);        // -> handle(int)          0 是 int 字面量
handle(NULL);     // -> handle(int)          仍走整数版本，并触发 GCC 默认开启的
                  //    warning: converting to non-pointer type ‘int’ from NULL
handle(nullptr);  // -> handle(const char*)  只能转成指针
```

`NULL` 在 C++ 里通常被定义成 `0`、`0L` 或 GCC 的 `__null`。无论哪种它都是**整数常量表达式**，`handle(NULL)` 的行为和 `handle(0)` 一致。更糟的是 `NULL` 若为 `0L` 而重载里同时有 `handle(int)` 和 `handle(long)`——那就是二义性编译错误。

**问题二：模板实参推导把它推成整数。**

```cpp
template <typename T> void forward_to_api(T value);

forward_to_api(0);           // T = int             —— 「空指针」语义彻底丢失
forward_to_api(NULL);        // T = long / __null   —— 同样丢失
forward_to_api(nullptr);     // T = std::nullptr_t  —— 类型本身携带语义
forward_to_api((char*) 0);   // T = char*           —— C++98 只能靠强转补救
```

这在包装层里特别致命：`std::bind`、日志封装、`std::async` 都会做一次转发，`NULL` 一进模板就变成整数，再往下传给期望指针的函数就是编译错误或误匹配。

### 5.3 迁移建议

| 场景 | 处理 |
|------|------|
| 所有 `NULL` / `0` 作空指针用 | 一律换成 `nullptr`，可用 clang-tidy 的 `modernize-use-nullptr` 批量改 |
| 与 C 头文件交互 | `NULL` 在 C 侧照旧，C++ 侧传 `nullptr` 即可，两者兼容 |
| 想彻底禁止旧写法 | 打开 `-Wzero-as-null-pointer-constant` |
| 判空写法 | `if (p)` 与 `if (p != nullptr)` 都行；后者在混杂整数逻辑的代码里更清楚 |

---

## 6. 别名声明与别名模板

### 6.1 using 与 typedef 的本质区别

对**不带参数**的别名，两者完全等价——声明的是同一个类型，不是新类型。差别在可读性：`typedef` 的语法是「像声明变量，只是前面加 `typedef`」，名字会被埋进类型中间。

```cpp
typedef int (*Handler98)(const char*, int);   // 名字夹在 * 和 ( 之间
using Handler11 = int (*)(const char*, int);  // 名字在最左边，= 右边是完整类型
static_assert(std::is_same<Handler98, Handler11>::value, "同一个类型");

typedef int Grid98[3][4];                     // 名字在维度前面
using Grid11 = int[3][4];                     // 一眼看出是数组
```

**真正的能力差异：`using` 可以带模板参数，`typedef` 不能。**

### 6.2 C++98 只能靠 traits 类模拟

```cpp
// C++98：把 typedef 塞进类模板
template <typename T>
struct StringMapTraits
{
    typedef std::map<std::string, T> type;
};

typename StringMapTraits<int>::type m;   // 使用处又长，又要写 typename
```

**为什么要写 `typename`？** 因为 `StringMapTraits<T>::type` 是**依赖名**（dependent name）——它依赖模板参数 `T`。解析模板定义时 `T` 还未知，编译器无法确定 `::type` 是类型还是静态成员变量，而两者的语法解析结果完全不同：

```cpp
template <typename T>
void f()
{
    StringMapTraits<T>::type * p;   // 是「声明指针 p」，还是「type 乘以 p」？
}
```

标准的裁决是：**依赖名默认当作非类型**，要当类型必须显式加 `typename`。这就是模板代码里 `typename` 满天飞的根源。（`T` 已确定时不需要，如 `StringMapTraits<int>::type`。）

### 6.3 别名模板

```cpp
template <typename T>
using StringMap = std::map<std::string, T>;

StringMap<int> m;   // 干净，没有 typename，没有 ::type
```

别名模板**不是新类型**，也**不引入新的实例化**——`StringMap<int>` 在使用处被立刻展开成 `std::map<std::string, int>`。由此带来一个容易被忽略的重要差别：**模板实参推导能穿透别名模板，穿不透嵌套 `typedef`。**

```cpp
template <typename T>
std::size_t via_alias(const StringMap<T>& m);                        // T 可推导

template <typename T>
std::size_t via_traits(const typename StringMapTraits<T>::type& m);  // T 不可推导

StringMap<int> m;
via_alias(m);         // ✓ 别名立刻展开成 std::map<std::string, T>，T = int
via_traits(m);        // ✗ error: no matching function for call to ‘via_traits(...)’
via_traits<int>(m);   // ✓ 必须显式给出
```

原因：`typename Traits<T>::type` 是**非推导语境**——编译器无法从 `std::map<std::string, int>` 反推「哪个 `T` 会让 `Traits<T>::type` 等于它」，那需要求解任意函数的反函数。别名模板在替换阶段就消失了，剩下的是普通的 `std::map<std::string, T>`，`T` 的位置明确。

### 6.4 别名模板不能特化，但能转发

别名模板**不允许**特化和偏特化（否则「立刻展开」的性质就不成立了）。标准套路是转发到一个可以特化的类模板：

```cpp
template <typename T>
struct BestContainerImpl { typedef std::vector<T> type; };

template <>
struct BestContainerImpl<bool> { typedef std::deque<bool> type; };  // 避开 vector<bool> 的代理

// 别名模板只负责去掉 typename ...::type 的噪音
template <typename T>
using BestContainer = typename BestContainerImpl<T>::type;

BestContainer<int>   // std::vector<int>
BestContainer<bool>  // std::deque<bool>
```

这正是标准库 `std::xxx_t` 的实现方式：`_t` 是别名模板，可特化的逻辑在 `std::xxx` 类模板里。

### 6.5 使用场景

| 场景 | 写法 |
|------|------|
| 函数指针 / 回调类型 | `using Handler = int (*)(const char*, int);` |
| 给容器绑定自定义分配器 | `template <typename T> using PoolVector = std::vector<T, PoolAlloc<T>>;` |
| 固定部分模板参数 | `template <typename V> using StringMap = std::map<std::string, V>;` |
| 简化嵌套依赖类型 | `template <typename C> using ValueOf = typename C::value_type;` |

`std::add_const_t` / `std::remove_reference_t` 这类 `_t` 后缀是 **C++14** 才加的（N3655），C++11 只有 `::type`。要在 C++11 项目里用上这种写法，自己补几行就够：

```cpp
template <typename T> using AddConst  = typename std::add_const<T>::type;
template <typename T> using RemoveRef = typename std::remove_reference<T>::type;
template <typename T> using Decay     = typename std::decay<T>::type;
```

同理 `std::is_same_v` 这类 `_v` 变量模板是 **C++17** 的，C++11 里必须写 `std::is_same<A, B>::value`。

---

## 7. 原始字符串与新字符类型

### 7.1 原始字符串字面量

普通字符串里反斜杠是转义引导符，写正则和 Windows 路径时要层层翻倍。原始字符串关掉了整个转义机制：

```cpp
const char* regex_old = "\\d+\\.\\d+";        // 想表达 \d+\.\d+
const char* regex_raw = R"(\d+\.\d+)";        // 内容完全一样，但看得懂
const char* win_path  = R"(C:\Users\zack\AppData\Local\Temp)";
```

语法是 `R"delimiter( 原始内容 )delimiter"`。`delimiter` 可为空（`R"(...)"`），也可以是最多 16 个字符（不含空格、括号、反斜杠）；内容以第一个 `)delimiter"` 结束，所以**正文里出现 `)"` 时必须用非空分隔符**：

```cpp
const char* sql = R"sql(SELECT json_extract(doc, '$.a')" AS x)sql";
```

原始字符串可以跨行，换行符和缩进原样进入内容（配套示例实测：两行各 3 个汉字的原始字符串长度是 `9 + 1 + 9 = 19` 字节），这让内嵌 SQL / JSON / shell 变得可读。前缀可与编码前缀组合：`u8R"(...)"`、`uR"(...)"`、`UR"(...)"`、`LR"(...)"`。

### 7.2 新字符类型

C++98 只有 `char` 和 `wchar_t`，而 `wchar_t` 的宽度**平台相关**（Linux 4 字节，Windows 2 字节），没法写可移植的 Unicode 代码。C++11 补上两个宽度由标准保证的类型：

| 类型 | 标准保证 | 用途 |
|------|---------|------|
| `char` | 至少 8 位，`sizeof(char) == 1` | 执行字符集 / UTF-8 字节 |
| `wchar_t` | 能表示实现定义的最大扩展字符集，**宽度平台相关** | 平台 API（Windows `wchar_t*`） |
| `char16_t` | 至少 16 位，与 `uint_least16_t` 同宽 | UTF-16 编码单元 |
| `char32_t` | 至少 32 位，与 `uint_least32_t` 同宽 | UTF-32，一个单元就是一个码点 |

`char16_t` / `char32_t` 是**独立类型**（不是 `typedef`），能参与重载决议和模板特化；`std::char_traits`、`std::u16string`、`std::u32string` 都有对应特化。

### 7.3 字符串字面量前缀总表

| 前缀 | 字面量类型 | 元素类型 | 编码 | 版本 |
|------|-----------|---------|------|------|
| 无 | `const char[N]` | `char` | 执行字符集 | C++98 |
| `L` | `const wchar_t[N]` | `wchar_t` | 宽执行字符集（平台相关） | C++98 |
| `u8` | `const char[N]`（C++20 起 `const char8_t[N]`） | `char` | **UTF-8** | C++11 |
| `u` | `const char16_t[N]` | `char16_t` | **UTF-16** | C++11 |
| `U` | `const char32_t[N]` | `char32_t` | **UTF-32** | C++11 |
| `R` | 同无前缀 | `char` | 关闭转义 | C++11 |
| `u8R` `uR` `UR` `LR` | 同对应编码前缀 | 同上 | 对应编码 + 关闭转义 | C++11 |

字符字面量（单引号）也有对应前缀：`L'x'`（C++98）、`u'x'` / `U'x'`（C++11）、`u8'x'`（**C++17**，C++11 没有）。

同一段文本在不同编码下的**编码单元个数**不同（配套示例实测，文本为 `中文abc`）：

| 写法 | 单元数 | 说明 |
|------|-------|------|
| `u8"中文abc"` | 9 | 每个汉字 3 字节 + 3 个 ASCII |
| `u"中文abc"` | 5 | 两个汉字在 BMP 内，各占 1 个 UTF-16 单元 |
| `U"中文abc"` | 5 | 等于码点数（`0x4e2d 0x6587 0x61 0x62 0x63`） |
| `L"中文abc"` | 5 | Linux 上 `wchar_t` 4 字节，等价 UTF-32 |

**`size()` 不等于「字符数」**：`u16string` 里 BMP 之外的字符（emoji 等）占 2 个单元；`u32string` 的单元数等于码点数，但一个用户感知的「字」可能由多个码点组合而成。真做文本处理还得用 ICU 之类的库——C++11 的 `<codecvt>` 在 C++17 已被弃用，不要用。

---

## 8. long long 与定宽整数

### 8.1 long long 与宽度保证

C++98 最宽只保证到 `long`（至少 32 位），64 位整数只能靠 `__int64`（MSVC）、`long long`（GCC 扩展）这类方言。C++11 把 `long long` / `unsigned long long` 收进标准，保证**至少 64 位**。

| 类型 | 标准保证的最小宽度 | Linux x86-64 (LP64) | Windows x64 (LLP64) |
|------|------------------|--------------------|--------------------|
| `char` | 8 位（`sizeof` 恒为 1） | 8 | 8 |
| `short` | 16 位 | 16 | 16 |
| `int` | 16 位 | 32 | 32 |
| `long` | 32 位 | **64** | **32** |
| `long long` | 64 位 | 64 | 64 |

标准另外保证 `sizeof(char) <= sizeof(short) <= sizeof(int) <= sizeof(long) <= sizeof(long long)`。注意 `long` 那一行：同一份代码在 Linux 和 Windows 上宽度不同，这是最经典的移植 bug 来源。**需要确定宽度时永远不要用 `long`。**

### 8.2 LL / ULL 后缀

后缀决定**字面量本身**的类型，而不是它被赋给谁：

```cpp
long long big  = 9223372036854775807LL;
unsigned long long ubig = 18446744073709551615ULL;

long long bad  = 1 << 40;      // ✗ 1 是 int，移位在 int 上做，未定义行为
long long good = 1LL << 40;    // ✓ 1099511627776
```

`1 << 40` 的错误极其常见：赋值目标是 `long long` 救不了，因为溢出发生在**赋值之前**的表达式求值阶段。

规则：`L`/`l` → `long`，`LL`/`ll` → `long long`，`U`/`u` → 无符号，可组合（`ULL`、`LLU`）。不写后缀时，十进制字面量的类型是 `int` / `long` / `long long` 中**第一个装得下它**的（不会自动变无符号）。

### 8.3 `<cstdint>` 与 `<cinttypes>`

`long long` 只解决「至少 64 位」，没解决「正好 N 位」。后者由 `<cstdint>`（C99 `<stdint.h>` 被纳入 C++）提供：

| 类别 | 名字 | 含义 |
|------|------|------|
| 精确宽度 | `int8_t` `int16_t` `int32_t` `int64_t`（及 `uint` 版） | **正好** N 位、二补码、无填充位。**可选**——平台没有对应类型就不提供 |
| 最小宽度 | `int_least8_t` … `int_least64_t` | 至少 N 位中最小的那个 |
| 最快 | `int_fast8_t` … `int_fast64_t` | 至少 N 位中运算最快的（可能宽得多） |
| 指针容纳 | `intptr_t` / `uintptr_t` | 能无损容纳 `void*` 的整数。**可选** |
| 最宽 | `intmax_t` / `uintmax_t` | 实现支持的最宽整数 |
| 极值宏 | `INT64_MIN` `INT64_MAX` `UINT64_MAX` … | 取值范围 |
| 字面量宏 | `INT64_C(x)` `UINT64_C(x)` | 生成对应类型的常量（自动加正确后缀） |

选择准则：二进制格式 / 网络协议 / 文件头用**精确宽度**（`int32_t`）；只关心「够大」且性能敏感用 `int_fast32_t`；存 size / 下标用 `std::size_t`；存指针差用 `std::ptrdiff_t`；把指针塞进整数用 `std::uintptr_t`。

注意 `int8_t` / `uint8_t` 在主流平台上就是 `signed char` / `unsigned char` 的别名，所以 `std::cout << int8_t(65)` 打印 `A` 而不是 `65`，要先 `static_cast<int>`。

`printf` 没有重载，格式串必须和实参类型精确对应，而 `int64_t` 在 LP64 上是 `long`（`%ld`）、在 Windows 上是 `long long`（`%lld`）。`<cinttypes>` 用宏隐藏这个差异：

```cpp
#include <cinttypes>
std::int64_t v = -9223372036854775807LL;
std::printf("%" PRId64 "\n", v);   // 相邻字符串字面量在编译期拼接
```

命名规则：`PRI`（printf）/ `SCN`（scanf）+ 转换符（`d` `i` `u` `o` `x` `X`）+ 宽度类别（`8` `16` `32` `64` `MAX` `PTR` `LEAST32` `FAST32` …），如 `PRId64` `PRIu64` `PRIx64` `SCNd64`。用 `<iostream>` 则完全没这个问题——`operator<<` 有重载，直接 `std::cout << v`。

---

## 9. 属性 attribute

### 9.1 原理

C++11 之前，「把额外信息附着到某个名字上」只有编译器方言，于是每个跨平台项目都要写一套 `#ifdef` 宏来抹平差异：

| 目的 | GCC / Clang | MSVC | C++ 标准 |
|------|------------|------|---------|
| 函数不返回 | `__attribute__((noreturn))` | `__declspec(noreturn)` | `[[noreturn]]`（C++11） |
| 已弃用 | `__attribute__((deprecated))` | `__declspec(deprecated)` | `[[deprecated]]`（C++14） |
| 强制内联 | `__attribute__((always_inline))` | `__forceinline` | 无（仍是方言） |

C++11 把语法标准化成 `[[...]]`，三条关键规则：**① 语法位置**——属性写在被修饰实体**之前**（`[[noreturn]] void f();`）；少量位置在后，如 `int f() [[...]]` 修饰的是函数类型而非声明。**② 未知属性必须被忽略**——编译器遇到不认识的属性**不能报错**，只能忽略（可以警告，GCC 给 `-Wattributes`），这让新属性天然向后兼容：用 C++17 的 `[[nodiscard]]` 写的代码在只支持 C++11 的编译器上照样能编。**③ 命名空间限定**——厂商扩展应写成 `[[gnu::...]]` / `[[clang::...]]` / `[[msvc::...]]`，不污染标准属性名。

### 9.2 C++11 的两个标准属性

**`[[noreturn]]`** —— 承诺这个函数永远不会正常返回到调用点（只会抛异常、`std::exit`、`std::abort` 或死循环）。

```cpp
[[noreturn]] void fail(const std::string& msg)
{
    throw std::runtime_error(msg);
}

int must_be_positive(long value)
{
    if (value > 0)
    {
        return static_cast<int>(value);
    }
    fail("需要正数");
    // 这里没有 return 语句：编译器知道控制流到不了这儿
}
```

**① 消除虚假的 `-Wreturn-type` 警告。** 把上面 `fail` 的 `[[noreturn]]` 去掉再编译，就会看到 `warning: control reaches end of non-void function`；标了属性的版本无警告。实测 g++ 13.3 在 `-O0` / `-O1` / `-O2` 三个等级下表现一致——这条警告不需要打开优化就能报出来。

**② 调用点之后被视为不可达，代码生成明显变好。** 下面两个函数逻辑完全相同，只差被调函数有没有标注（`sink` 是全局变量），GCC 13 `-O2` 的实测差异：

```cpp
int f1(int v) { if (v < 0) { plain_fail(); } sink = 1; return v * 2; }   // 未标注
int f2(int v) { if (v < 0) { nr_fail();    } sink = 1; return v * 2; }   // [[noreturn]]
```

| 生成的代码 | `f1` | `f2` |
|-----------|------|------|
| callee-saved 寄存器 | 需要 `push/pop %rbx`（`v` 要跨调用存活） | 不需要 |
| 调用之后的代码 | `sink = 1; return v*2` 被复制了一份 | 完全消失，函数在 `call` 处结束 |

**③ 静态分析更准**：分析器不会沿着「`fail` 返回了」这条不存在的路径误报未初始化变量。

标准库里 `std::terminate`、`std::abort`、`std::exit`、`std::rethrow_exception` 都标了 `[[noreturn]]`。**函数实际会返回却标了 `[[noreturn]]` 是未定义行为**——这是你对编译器的承诺，不是一个检查请求。

**`[[carries_dependency]]`** —— 只在 `std::memory_order_consume` 语境下有意义。consume 语义靠「依赖链」（dependency chain）替代内存栅栏，但依赖链默认在函数边界断裂，编译器只好在边界插保守的栅栏。这个属性标在参数或返回值上，告诉编译器依赖链穿过了边界、栅栏可以省掉，在 PowerPC / ARM 这类弱内存序架构上有实际意义。

```cpp
void consume_ptr(int* p [[carries_dependency]]);
```

实践中它基本是死条文：`memory_order_consume` 的规范无法被正确实现，所有主流编译器都把 consume 当 acquire 处理，这个属性因此被完全忽略。写并发代码不需要它（见 [`cpp11_concurrency_tutorial.md`](./cpp11_concurrency_tutorial.md)）。

### 9.3 后续标准新增的属性

| 属性 | 版本 | 作用 |
|------|------|------|
| `[[noreturn]]` | C++11 | 函数不会正常返回 |
| `[[carries_dependency]]` | C++11 | 依赖链穿过函数边界（实践中被忽略） |
| `[[deprecated]]` / `[[deprecated("原因")]]` | C++14 | 使用该实体时给出弃用警告 |
| `[[fallthrough]]` | C++17 | `switch` 中故意贯穿，抑制 `-Wimplicit-fallthrough` |
| `[[nodiscard]]` | C++17 | 返回值被忽略时警告（带原因的形式是 C++20） |
| `[[maybe_unused]]` | C++17 | 可能不被使用，抑制 `-Wunused` |
| `[[likely]]` / `[[unlikely]]` | C++20 | 分支概率提示，影响代码布局 |
| `[[no_unique_address]]` | C++20 | 允许空成员不占空间（空基类优化推广到成员） |
| `[[assume(expr)]]` | C++23 | 断言表达式为真供优化器利用（不检查） |

其中 `[[nodiscard]]` 实用价值最高：给返回错误码的函数、`std::async`、工厂函数标上它，能在编译期抓住「忘记检查返回值」。

---

## 10. 其他语法清理

### 10.1 `>>` 不再需要空格

C++98 的词法分析遇到 `>>` 一律当右移运算符，嵌套模板必须手动加空格：

```cpp
// C++98
std::vector<std::vector<int> > grid;
std::map<std::string, std::vector<std::pair<int, int> > > deep;

// C++11 起
std::vector<std::vector<int>> grid;
std::map<std::string, std::vector<std::pair<int, int>>> deep;
```

C++11（N1757）规定：解析模板实参列表时，遇到 `>>` 优先把第一个 `>` 当作参数列表的结束符。这不影响真正的右移——`1024 >> 3` 依旧是 `128`，因为那里不在模板实参列表的语境里。唯一的边界情况是非类型模板实参里的右移，必须自己加括号：`Buffer<1 >> 2>` 报 `error: expected unqualified-id before ‘>’ token`，写成 `Buffer<(1 >> 2)>` 才行。

### 10.2 static_assert

`static_assert(常量表达式, "消息")` 在编译期求值，为假就编译失败并打印消息。C++11 里消息**必须**给（C++17 起可省略）。它替代了 C++98 靠「数组维度为负」「特化未定义模板」等手法实现的编译期断言。本篇配套示例大量用它来「证明」类型推导结果——`static_assert(std::is_same<decltype(a2), int>::value, "...")` 通过编译本身就是结论。详见 [`cpp11_constexpr_template_tutorial.md`](./cpp11_constexpr_template_tutorial.md)。

---

## 11. 代码示例

配套文件 [`cpp11_type_deduction_demo.cpp`](./cpp11_type_deduction_demo.cpp.html)：

```bash
g++ -std=c++11 -Wall -Wextra docs/cpp11_type_deduction_demo.cpp -o /tmp/cpp11_td_demo
/tmp/cpp11_td_demo
```

| 命名空间 | 演示内容 |
|----------|---------|
| `tn`（工具） | 手写的「类型 → 名字」特化表，能区分 `int&` / `const int&` / `int&&`（`typeid` 做不到） |
| `demo1_auto` | 三种情形的推导结果、数组/函数退化、`initializer_list` 规则、`auto f3{1}` 实测行为 |
| `demo2_auto_pitfalls` | `map` 遍历的隐藏拷贝（带拷贝计数）、`auto` 丢引用、`vector<bool>` 代理对象 |
| `demo3_decltype` | 两条规则全部对照、`decltype((x))`、尾置返回类型、`declval`、SFINAE 探测 |
| `demo4_range_for` | 手写等价展开并对比、四种循环变量、自定义容器 `Fib`、ADL 找 `begin`/`end`、数组特例 |
| `demo5_nullptr` | 重载决议、模板推导、五类指针的初始化、`is_convertible` 编译期证明 |
| `demo6_alias` | `typedef` vs `using` 同类型、别名模板可推导 / traits 不可推导、转发特化、手写 `_t` |
| `demo7_literals` | 原始字符串、自定义分隔符、跨行、四种编码的单元数与码点 |
| `demo8_integers` | 各类型实际宽度、`LL`/`ULL` 后缀、`<cstdint>` 别名、`PRId64` 格式化 |
| `demo9_attributes` | `[[noreturn]]` 与 `-Wreturn-type` |
| `demo10_misc` | `>>` 闭合、右移仍正常、`static_assert` |

### 11.1 部分实测输出

```
--- 1. auto 类型推导 ---
  auto a3 = cr;             -> int                 (引用和 const 都被剥掉)
  auto& b2 = ci;            -> const int&          (T 推为 const int)
  auto&& c1 = i;            -> int&                (左值: T=int&, int& && -> int&)
  auto&& c3 = 42;           -> int&&               (纯右值: T=int, 得 int&&)
  int arr[5]; auto e1=arr;  -> int*                (数组退化成指针，长度信息丢失)
  auto& e2 = arr;           -> int(&)[5]           (引用保住了长度 5)
  auto e3 = plain_function; -> void(*)(int)        (函数退化成函数指针)
  auto f1 = {1, 2, 3};      -> std::initializer_list<int>
  auto f3{1};  在本编译器上推导为 -> int  (N3922 已回溯生效)

--- 2. auto 的陷阱 ---
  map<Key,int>::value_type = std::pair<const Key, int>  (注意 const)
  for (const std::pair<Key,int>& kv : scores)      拷贝次数 = 3  (每个元素一次)
  for (const auto& kv : scores)                    拷贝次数 = 0  (零拷贝，且写不错)
  auto  h = shared_instance();  拷贝次数 = 1  -> Heavy
  auto& h = shared_instance();  拷贝次数 = 0  -> Heavy&
  auto proxy = flags[0]; proxy = true;  -> flags[0] = true  (原容器被改了)

--- 3. decltype 类型查询 ---
  decltype(cx)              -> const int           (顶层 const 保留)
  decltype((x))             -> int&                (括号使其成为左值表达式 -> T&)
  decltype(x = 1)           -> int&                (赋值返回左值 -> T&（未真的赋值）)
  decltype(std::move(x))    -> int&&               (将亡值 -> T&&)
  x 的值仍是 0  (decltype 里的 x=1 和 ++x 都没有真的执行)
  declval<T>().scaled()     -> long                (T 无默认构造也能推)
  HasSizeMember<std::vector<int>>::value = true    HasSizeMember<int>::value = false

--- 4 ~ 8 摘录 ---
  手写展开结果 = 123    范围 for 结果 = 123  (完全一致)
  Fib(8): 1 1 2 3 5 8 13 21          RawBuffer: 7 8 9 10  <- ADL 找到自由函数
  overloaded(0) -> 命中 overloaded(int)   overloaded(nullptr) -> 命中 overloaded(const char*)
  deduced(0) -> int                       deduced(nullptr) -> std::nullptr_t
  via_alias(m) = 2 (T 由实参推导)          via_traits<int>(m) = 2 (必须显式给 T)
  BestContainer<bool> = std::deque<bool>  (特化后换成 deque)
  u8"" 长度 = 9   U"" 长度 = 5   码点: 0x4e2d 0x6587 0x61 0x62 0x63
  char 1 / short 2 / int 4 / long 8 / long long 8
  1 << 40 用 int 会溢出，1LL << 40 = 1099511627776
```

---

## 12. 速查表

**auto 推导三情形**

| 声明形态 | 等价的虚构模板参数 | 引用 | 顶层 const | 数组/函数退化 |
|---------|------------------|------|-----------|-------------|
| `auto x` | `T` | 丢 | 丢 | 退化 |
| `auto& x` / `const auto& x` | `T&` / `const T&` | 保留 | 保留 | 不退化 |
| `auto&& x` | `T&&`（转发引用） | 按值类别折叠 | 保留 | 不退化 |

**decltype 两条规则**

```cpp
decltype(未加括号的名字或成员)  -> 该实体的声明类型（保留引用与 const）
decltype(其他表达式)           -> 左值给 T&，将亡值给 T&&，纯右值给 T
decltype((x))                  -> 括号强制走第二条 -> int&
```

**范围 for**（完整展开见 [4.1](#41-编译器等价展开)）

```cpp
auto&& __range = expr;                                   // 转发引用，可延长临时量寿命
auto __begin = begin-expr, __end = end-expr;             // 同一条声明 -> C++11 要求同类型
for (; __begin != __end; ++__begin) { decl = *__begin; } // 只要 != 和前置 ++
```

begin/end 查找顺序：**数组特例 → 成员 `begin`/`end`（只看名字不看签名，命中后绝不回退）→ ADL 自由函数（`std` 算关联命名空间）**。循环变量选型：只读遍历用 `const auto& e`，就地修改用 `auto& e`，泛型代码 / 代理对象容器用 `auto&& e`，标量元素要可改副本才用 `auto e`。

**其他特性一行速记**

| 特性 | 记住这一句 |
|------|-----------|
| `nullptr` | 唯一不会退化成整数的空指针；`NULL` 会 |
| `using X = ...` | 与 `typedef` 同类型，但名字在左边，且能带模板参数 |
| 别名模板 | 立刻展开 → 实参可推导；不能特化 → 转发给类模板 |
| `typename T::type` | 依赖名默认当非类型，必须加 `typename` |
| `R"(...)"` | 关闭转义；正文含 `)"` 时用 `R"tag(...)tag"` |
| `char16_t` / `char32_t` | 宽度由标准固定，`wchar_t` 不是 |
| `u8` / `u` / `U` | UTF-8 / UTF-16 / UTF-32；C++11 里 `u8""` 是 `const char[]` |
| `long long` | 至少 64 位；要精确宽度用 `<cstdint>`；别信 `long` |
| `1LL << 40` | 后缀决定表达式类型，赋值目标救不了溢出 |
| `[[noreturn]]` | 承诺不返回，换来无虚假警告 + 更好的代码生成 |
| 未知属性 | 必须被忽略，所以属性天然向后兼容 |
| `>>` | 模板实参列表里优先当闭合符；非类型实参里的右移要加括号 |

**编译诊断**（括号内为实测的启用方式）

```bash
g++ -std=c++11 -Wall -Wextra ...        # 基础
-Wrange-loop-construct                  # 范围 for 里的隐藏拷贝（GCC 11+，-Wall 已含）
-Wdangling-reference                    # 部分悬垂引用（GCC 13+，-Wextra 已含）
-Wconversion-null                       # NULL 被转成非指针类型（GCC 默认就开）
-Wreturn-type                           # 「控制流到达非 void 函数末尾」（-Wall 已含，任何 -O 等级都报）
-Wzero-as-null-pointer-constant         # 把 0/NULL 当空指针用时警告（需手动打开）
```

**版本演进**

| 能力 | C++11 | C++14 | C++17 | C++20 / 23 |
|------|-------|-------|-------|-----------|
| 类型推导 | `auto` 变量、`decltype` | `decltype(auto)`、函数返回类型推导 | `auto x{1}` 推为 `int`、CTAD | 概念约束的 `auto` |
| 返回类型 | 尾置 `-> decltype(...)` | 可直接 `auto` / `decltype(auto)` | —— | —— |
| 范围 for | 本体（`__begin`/`__end` 同类型） | —— | `__end` 可为 sentinel | C++20 init-statement；C++23 临时量延寿 |
| traits 写法 | `std::X<T>::type` | `std::X_t<T>` | `std::X_v<T>` | concepts |
| 字符类型 | `char16_t` `char32_t` `u8""` | —— | `u8'x'`、`string_view` | `char8_t`、`u8""` 类型改变 |
| 属性 | `[[noreturn]]` `[[carries_dependency]]` | `[[deprecated]]` | `[[nodiscard]]` `[[maybe_unused]]` `[[fallthrough]]` | `[[likely]]` `[[no_unique_address]]` / `[[assume]]` |

---

## 参考

- 本仓库示例：[`cpp11_type_deduction_demo.cpp`](./cpp11_type_deduction_demo.cpp.html)
- 本仓库 C++11 系列：[总览](./cpp11_overview.md) · [统一初始化与类特性](./cpp11_init_and_class_tutorial.md) · [移动语义](./cpp11_move_semantics_tutorial.md) · [constexpr 与变参模板](./cpp11_constexpr_template_tutorial.md) · [并发](./cpp11_concurrency_tutorial.md) · [标准库](./cpp11_stdlib_tutorial.md)
- 相关专题：[Lambda 表达式](../misc/lambda_tutorial.md) · [用户自定义字面量](../misc/user_defined_literals_tutorial.md) · [内存对齐 alignof / alignas](../misc/alignof_alignas_tutorial.md)
- cppreference：[`auto`](https://en.cppreference.com/w/cpp/language/auto) · [`decltype`](https://en.cppreference.com/w/cpp/language/decltype) · [Range-based for](https://en.cppreference.com/w/cpp/language/range-for) · [`nullptr`](https://en.cppreference.com/w/cpp/language/nullptr) · [Type alias](https://en.cppreference.com/w/cpp/language/type_alias) · [String literal](https://en.cppreference.com/w/cpp/language/string_literal) · [Attributes](https://en.cppreference.com/w/cpp/language/attributes)
- 标准提案：N1757（`>>` 闭合）· N2431（`nullptr`）· N2930（范围 for）· N3922（`auto x{1}` 推导修正）· P0184R0（范围 for 的 sentinel）· P0962R1（`begin`/`end` 查找放宽）· P0614R1（范围 for 的 init-statement）· P2718R0（范围 for 的临时量延寿）
