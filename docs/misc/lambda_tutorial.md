# C++ Lambda 表达式教程

> 从「编译器到底生成了什么」讲起，覆盖完整语法、捕获语义、可运行示例、工程套路与踩坑清单。
> 配套代码：[`lambda_demo.cpp`](./lambda_demo.cpp.html)（已用 `g++ 13.3 -std=c++20 -Wall -Wextra` 验证通过，零警告）

## 目录

- [1. 概述](#1-概述)
- [2. 基本原理：闭包类](#2-基本原理闭包类)
- [3. 语法详解](#3-语法详解)
- [4. 捕获语义详解](#4-捕获语义详解)
- [5. 代码示例](#5-代码示例)
- [6. 常用用法](#6-常用用法)
- [7. 常见陷阱](#7-常见陷阱)
- [8. 标准演进](#8-标准演进)
- [9. 速查表](#9-速查表)

---

## 1. 概述

Lambda 表达式是 C++11 引入的**匿名函数对象**语法。它解决的问题很具体：在 C++11 之前，想给 `std::sort` 传一个自定义比较规则，必须离开当前函数去别处写一个函数或仿函数类。

```cpp
// C++98：逻辑和使用点被迫分离
struct ByLength
{
    bool operator()(const std::string& a, const std::string& b) const
    {
        return a.size() < b.size();
    }
};
std::sort(v.begin(), v.end(), ByLength());

// C++11 起：逻辑就写在用它的地方
std::sort(v.begin(), v.end(), [](const std::string& a, const std::string& b) {
    return a.size() < b.size();
});
```

**Lambda 带来的三件事：**

| 能力 | 说明 |
|------|------|
| **就地定义** | 行为写在使用点，可读性大幅提升 |
| **捕获上下文** | 能自动携带周围作用域的变量（这是普通函数做不到的） |
| **零抽象开销** | 每个 lambda 是独立类型，调用点可完全内联，通常比函数指针**更快** |

最后一点常被误解：lambda 不是「更慢的函数指针」。`std::sort` 传 lambda 比传函数指针快，因为函数指针无法内联，而 lambda 的 `operator()` 作为模板参数的一部分会被具体化并内联。

---

## 2. 基本原理：闭包类

### 2.1 lambda 表达式产生什么

一个 lambda 表达式在编译期做两件事：

1. 生成一个**独一无二的匿名类**（标准称为 *closure type*，闭包类）
2. 在表达式所在位置构造这个类的一个**对象**（*closure object*，闭包对象）

所以 lambda **不是函数**，而是一个重载了 `operator()` 的对象。这句话能解释后面几乎所有的行为。

```cpp
int x = 1;
int y = 100;
auto lam = [x, &y](int n) mutable
{
    x += n;
    y += n;
    return x;
};
```

编译器生成的等价代码大致是：

```cpp
class __lambda_7_12          // 名字由编译器生成，不可写出
{
public:
    __lambda_7_12(int x, int& y) : x_(x), y_(y) {}

    int operator()(int n)    // 写了 mutable，所以这里不是 const
    {
        x_ += n;
        y_ += n;
        return x_;
    }

private:
    int  x_;   // 按值捕获  -> 值成员
    int& y_;   // 按引用捕获 -> 引用成员（实现上就是指针）
};

__lambda_7_12 lam(x, y);     // lambda 表达式的值就是这个对象
```

配套示例 `demo3_closure` 里手写了这个类，两者行为完全一致。

### 2.2 由此推导出的关键结论

**捕获列表 = 成员变量列表**

闭包对象的大小完全由捕获内容决定：

```
[]{}          -> 空类，sizeof == 1（C++ 规定完整对象大小不能为 0）
[a]{}         -> int 成员，sizeof == 4
[&a]{}        -> 指针成员，sizeof == 8
[a, &b]{}     -> int + 4 字节填充 + 指针，sizeof == 16
```

```
[a, &b] 的内存布局（a 是 int，b 是 long long）
偏移: 0       4              8                    16
     ┌───────┬──────────────┬────────────────────┐
     │  a_   │ ▓▓ 填充 4 ▓▓ │      &b_ (指针)     │
     └───────┴──────────────┴────────────────────┘
                ↑ 指针要求 8 字节对齐
```

这也意味着：**捕获越多，闭包对象越大**，拷贝成本越高。热路径上传递 lambda 要注意这一点。

**`operator()` 默认是 `const` 成员函数**

所以默认不能修改按值捕获的成员，加 `mutable` 才能去掉这个 `const`。注意 `mutable` 修饰的是「能不能改闭包自己的副本」，**和外部变量无关**。

**每个 lambda 表达式都是不同的类型**

```cpp
auto f1 = [] {};
auto f2 = [] {};
static_assert(!std::is_same_v<decltype(f1), decltype(f2)>);  // 写法相同，类型不同
```

因此：

- lambda 必须用 `auto` 接收（或 `decltype`、模板参数、`std::function`）
- 不同 lambda 不能互相赋值
- 两个 lambda 不能放进同一个 `std::vector`，除非套上 `std::function`

**闭包类还带这些成员**

| 成员 | 状态 |
|------|------|
| 默认构造函数 | 无捕获时：C++20 起有；有捕获时：删除 |
| 拷贝构造 / 移动构造 | 有（按成员逐个拷贝/移动） |
| 拷贝赋值 / 移动赋值 | 无捕获时：C++20 起有；有捕获时：删除 |
| 析构函数 | 有 |
| 到函数指针的转换 | 仅无捕获时有 |

---

## 3. 语法详解

### 3.1 完整语法

```
[捕获列表] <模板参数> requires 约束 (参数列表) 说明符 异常规格 属性 -> 返回类型 requires 约束 { 函数体 }
  必需        C++20     C++20       可省略      可省略    可省略   可省略   可省略      C++20
```

只有**捕获列表**和**函数体**是必需的，`[]{}` 是合法的最小 lambda。

### 3.2 逐部分说明

**捕获列表 `[...]`** —— 详见[第 4 节](#4-捕获语义详解)。

**模板参数列表 `<...>`（C++20）**

C++14 的 `auto` 参数已经能做泛型，但拿不到类型本身。C++20 允许显式写模板参数：

```cpp
// C++14：能用，但要 decltype 才能拿到类型，且无法约束「同一个 T」
auto f14 = [](const auto& v, auto fallback) { /* ... */ };

// C++20：类型有名字，能约束、能在体内声明变量
auto f20 = []<typename T>(const std::vector<T>& v, T fallback) -> T
{
    return v.empty() ? fallback : v.front();
};

// 约束参数包
auto sum = []<std::integral... Ts>(Ts... xs) { return (xs + ...); };
```

**参数列表 `(...)`**

无参数时可以整个省略，但如果要写 `mutable`、`noexcept`、返回类型等，C++23 之前必须保留空括号：

```cpp
auto a = [] { return 1; };              // OK
auto b = [x]() mutable { return ++x; }; // C++11/14/17/20：括号不能省
auto c = [x] mutable { return ++x; };   // C++23 起才合法
```

参数还可以有默认值，也可以是 `auto`（C++14）。

**说明符**

| 说明符 | 版本 | 作用 |
|--------|------|------|
| `mutable` | C++11 | 去掉 `operator()` 的 `const`，可修改按值捕获的副本 |
| `constexpr` | C++17 | 显式要求满足 constexpr（满足条件时本来就隐式是） |
| `consteval` | C++20 | 强制只能在编译期求值 |
| `static` | C++23 | 无捕获时把 `operator()` 变成静态成员，省掉隐含的 this 参数 |

`mutable` 和 `static` 互斥（前者要改状态，后者根本没有状态）。

**异常规格与属性**

```cpp
auto f = [](int n) noexcept { return n * 2; };      // noexcept 在参数列表之后
auto g = [](int n) noexcept -> long { return n; };  // 顺序：说明符 -> 异常规格 -> 属性 -> 返回类型
```

属性的位置在 `->` 之前，但实际能写的属性很少：这里的属性附着在 `operator()` 的**函数类型**上，而 `[[nodiscard]]` 之类要求附着在函数**声明**上，GCC 会给出 `-Wattributes` 警告。日常基本只会用到 `noexcept`。

**返回类型 `-> T`**

省略时按 `auto` 规则推导：

```cpp
auto a = [](int x) { return x / 2; };            // int（整数除法！）
auto b = [](int x) { return x / 2.0; };          // double
auto c = [](int x) -> double { return x / 2; };  // 仍是 double(x/2)：c(1) 得到 0，不是 0.5

// 多条 return 类型不一致时必须显式写
auto d = [](bool flag) -> double { return flag ? 1 : 2.5; };  // 不写会报错
```

写 `-> double` 只改变**返回值的类型**，不会改变函数体里表达式的求值方式。想要真除法得改表达式本身（`x / 2.0`）。

推导按 `auto` 而非 `decltype(auto)`，所以**默认会去掉引用和 cv 限定**。要返回引用必须显式声明：

```cpp
auto get = [](std::vector<int>& v) -> int& { return v[0]; };  // 不写 -> int& 会返回拷贝
auto fwd = [](auto&& x) -> decltype(auto) { return std::forward<decltype(x)>(x); };
```

**尾置 `requires`（C++20）**

```cpp
auto f = []<typename T>(T v) requires std::integral<T> { return v * 2; };
```

---

## 4. 捕获语义详解

### 4.1 所有捕获写法

| 写法 | 版本 | 含义 |
|------|------|------|
| `[]` | C++11 | 不捕获任何东西 |
| `[x]` | C++11 | 按值捕获 `x`（创建时拷贝一份） |
| `[&x]` | C++11 | 按引用捕获 `x` |
| `[=]` | C++11 | 默认按值捕获所有**用到的**外部变量 |
| `[&]` | C++11 | 默认按引用捕获所有用到的外部变量 |
| `[=, &x]` | C++11 | 默认按值，`x` 例外走引用 |
| `[&, x]` | C++11 | 默认按引用，`x` 例外走值 |
| `[this]` | C++11 | 捕获 `this` **指针**，可访问所有成员 |
| `[*this]` | C++17 | 捕获当前对象的**副本** |
| `[x = expr]` | C++14 | 初始化捕获：用表达式结果初始化新成员 |
| `[&r = expr]` | C++14 | 引用形式的初始化捕获 |
| `[args...]` / `[&args...]` | C++11 | 捕获参数包 |
| `[...xs = expr]` | C++20 | 参数包的初始化捕获（可移动整个包） |

**规则约束：**

- `[=]` 和 `[&]` 最多出现一个，且必须在最前面
- 同一个变量不能捕获两次：`[x, x]`、`[=, x]`、`[&, &x]` 都是错误
- `[=]` 后面的例外必须带 `&`；`[&]` 后面的例外必须不带 `&`

### 4.2 值捕获 vs 引用捕获

核心区别是**求值时机**：

```cpp
int x = 10;
auto by_value = [x] { return x; };   // 现在就拷贝了 10
auto by_ref   = [&x] { return x; };  // 只记住「x 在哪」
x = 100;

by_value();  // 10  —— 冻结在创建时刻
by_ref();    // 100 —— 读的是当前值
```

| 维度 | 值捕获 `[x]` | 引用捕获 `[&x]` |
|------|-------------|----------------|
| 何时读取 | lambda **创建**时 | lambda **调用**时 |
| 修改外部变量 | 不能 | 能 |
| 能否修改自己的副本 | 需要 `mutable` | 不涉及（改的是原对象） |
| 拷贝成本 | 有（大对象要注意） | 无 |
| 生命周期风险 | 无 | **有**：外部对象先死就悬垂 |
| 适合场景 | 异步/延迟执行、返回 lambda | 同步的、立即用完的回调 |

选择的判断标准很简单：**lambda 的存活时间是否可能超过被捕获对象？** 会，就必须按值（或移动）捕获。

### 4.3 mutable 到底改的是什么

```cpp
int counter = 0;

auto bump_copy = [counter]() mutable { return ++counter; };  // 改副本
auto bump_ref  = [&counter] { return ++counter; };           // 改本体

bump_copy(); bump_copy(); bump_copy();   // 返回 1 2 3，外部 counter 仍是 0
bump_ref();  bump_ref();  bump_ref();    // 返回 1 2 3，外部 counter 变成 3
```

而且因为闭包是对象，**拷贝 lambda 就拷贝了它的状态**：

```cpp
auto another = bump_copy;   // 连带把内部的 3 一起拷走
another();                  // 4
```

这个特性经常带来意外，详见[陷阱 7.2](#72-算法按值接收函数对象mutable-状态会丢)。

### 4.4 初始化捕获（C++14）

`[名字 = 表达式]` 是最重要的捕获形式之一，解决三类问题：

**① 移动捕获**：C++11 无法把 `unique_ptr` 放进 lambda，C++14 可以。

```cpp
auto owned = std::make_unique<int>(42);
auto reader = [p = std::move(owned)] { return *p; };  // 所有权转入闭包
// 注意：这个 lambda 变成只能移动、不能拷贝
```

**② 只计算一次**：把预计算结果存进闭包，而不是每次调用都算。

```cpp
auto tagged = [prefix = std::string("id-")](int n) { return prefix + std::to_string(n); };
```

**③ 缩小捕获范围**：只捕获需要的成员，而不是整个 `this`。

```cpp
// 不好：捕获了整个对象，生命周期绑在 this 上
auto bad = [this](int n) { data_.push_back(n); };

// 好：只捕获真正需要的那个成员的引用
auto good = [&v = data_](int n) { v.push_back(n); };
```

### 4.5 捕获 this 与 *this

在成员函数里，lambda 访问成员的方式和你想的可能不一样：

```cpp
class Session
{
    int id_ = 7;
public:
    auto f1() { return [this] { return id_; }; }    // 存 this 指针，读的是实时值
    auto f2() { return [*this] { return id_; }; }   // C++17：拷贝整个对象，读的是快照
    auto f3() { return [id = id_] { return id; }; } // 只拷贝需要的成员（推荐）
};
```

**关键点：`[=]` 不会拷贝成员变量。** 它捕获的是 `this` 指针，成员访问实际是 `this->id_`。这是极其常见的误解来源，因此 C++20 **弃用**了 `[=]` 隐式捕获 `this`：

```cpp
auto lam = [=] { return id_; };        // C++20 起：-Wdeprecated 警告
auto lam = [=, this] { return id_; };  // 明确表达「我知道捕的是指针」
auto lam = [*this] { return id_; };    // 或者拷贝整个对象
```

### 4.6 哪些东西不需要（也不能）捕获

以下变量在 lambda 体内可以直接用，**写进捕获列表反而是不合法的**：

| 类别 | 例子 |
|------|------|
| 全局变量、命名空间作用域变量 | `g_count` |
| `static` 局部变量 | `static int calls;` |
| 静态数据成员 | `Class::kMax` |
| 编译期常量（未 odr-use 时） | `constexpr int kN = 8;` |
| 类型、模板参数、枚举值 | `MyEnum::kA` |

```cpp
int g = 1;
void f()
{
    static int s = 2;
    constexpr int c = 3;
    auto lam = [] { return g + s + c; };   // 全都不用捕获
    // auto bad = [g] { return g; };       // 标准规定非法
}
```

按标准这类捕获是 ill-formed，但 GCC 只给警告而非报错：

```
warning: capture of variable 'g' with non-automatic storage duration
```

所以不能指望编译器一定拦住你，写的时候自己注意。

另外注意 `[=]` / `[&]` **只捕获真正被用到的变量**，没用到的不会进闭包，不影响 `sizeof`。

---

## 5. 代码示例

配套文件 [`lambda_demo.cpp`](./lambda_demo.cpp.html) 有 11 组可运行示例：

```bash
g++ -std=c++20 -Wall -Wextra lambda_demo.cpp -o lambda_demo && ./lambda_demo
```

| 命名空间 | 演示内容 |
|----------|---------|
| `demo1_basic` | 各语法部件、返回类型推导、IIFE 初始化 `const` |
| `demo2_capture` | 值/引用/默认捕获对比、`mutable` 语义、闭包状态被拷贝 |
| `demo3_closure` | 手写等价闭包类、各种捕获下的 `sizeof`、类型唯一性 |
| `demo4_init_capture` | 移动捕获、表达式捕获、重命名捕获、`[this]` vs `[*this]`、包捕获 |
| `demo5_generic` | `auto` 参数、折叠表达式、C++20 模板参数列表、概念约束、完美转发 |
| `demo6_constexpr` | 编译期求值、`static_assert`、lambda 作模板默认参数、编译期查表 |
| `demo7_recursion` | 递归的三种写法及其取舍 |
| `demo8_algorithms` | `sort`/`count_if`/`transform`/`accumulate`、ranges 管道、lambda 作 `map` 比较器 |
| `demo9_function_pointer` | 无捕获 lambda 转函数指针对接 C API（`std::qsort`） |
| `demo10_pitfalls` | 悬垂捕获、`mutable` 状态丢失、`[=, this]`、`std::function` 开销 |
| `demo11_idioms` | 自定义 deleter、`Overloaded` 重载集 + `std::visit`、作用域守卫 |

### 5.1 部分实测输出

```
--- 2. 捕获方式 ---
by_value()   = 10       (冻结在创建时的 10)
by_ref()     = 100      (看到最新的 100)
mixed()      = 210      (10 + 200)
all_by_ref() = 300      (100 + 200)
bump_copy(): 1 2 3  -> 外部 counter = 0
bump_ref() : 1 2 3  -> 外部 counter = 3
拷贝出来的 bump_copy 继续调用: 4 (从副本的 3 继续)

--- 3. 闭包类等价展开 ---
sizeof([]{})        = 1  (无状态，空类占 1 字节)
sizeof([a]{})       = 4
sizeof([&a]{})      = 8  (引用按指针存)
sizeof([a, &b]{})   = 16  (4 字节 + 4 填充 + 8)
两个写法相同的 lambda 类型是否相同: 否

--- 4. 初始化捕获 ---
移动捕获 unique_ptr: 42，原指针是否已置空: 是
  快照里的 name = 原始名字      <- [*this]
  实时读取 name = 改过的名字    <- [this]

--- 10. 常见陷阱 ---
  for_each 后原 lambda 再调用一次得到: 1 (副本的计数丢了)
  用 for_each 返回值拿回状态: 5
  sizeof(lambda) = 1, sizeof(std::function) = 32
```

---

## 6. 常用用法

### 6.1 IIFE：复杂初始化 + const 正确性

想让变量是 `const`，但初始化需要多行逻辑时，用立即调用的 lambda：

```cpp
const auto config = [&]
{
    Config c = load_defaults();
    if (has_env_override())
    {
        c.merge(read_env());
    }
    return c;
}();   // 注意末尾的 ()
```

比「先声明非 const 变量，再一堆 if 赋值」更安全，也避免了为一次性逻辑单独开个函数。

### 6.2 递归 lambda 的三种写法

lambda 没有名字，所以不能直接递归调用自己。三个方案：

```cpp
// A. std::function：直观，但有类型擦除开销，不能 constexpr
std::function<int(int)> fact = [&fact](int n) { return n < 2 ? 1 : n * fact(n - 1); };

// B. 自己作为第一个参数：零开销，但调用处要多传一次自己
auto fact = [](auto&& self, int n) -> int { return n < 2 ? 1 : n * self(self, n - 1); };
fact(fact, 5);

// C. C++23 显式对象参数（deducing this）：最干净
auto fact = [](this auto const& self, int n) -> int { return n < 2 ? 1 : n * self(n - 1); };
fact(5);
```

写法 B 必须显式写 `-> int`：返回类型推导时函数体还没完成，无法递归推导。

### 6.3 泛型算法的谓词与投影

```cpp
// 多级排序：用 std::tie 组合，交换 a/b 位置即得降序
std::sort(v.begin(), v.end(), [](const Employee& a, const Employee& b) {
    return std::tie(b.age, b.salary) < std::tie(a.age, a.salary);
});

// 捕获运行期参数做条件筛选
const int threshold = 30;
auto n = std::count_if(v.begin(), v.end(),
                       [threshold](const Employee& e) { return e.age > threshold; });

// ranges 管道：谓词与变换都是 lambda
auto names = v | std::views::filter([](const auto& e) { return e.salary > 7000; })
               | std::views::transform([](const auto& e) { return e.name; });
```

**比较器必须是严格弱序**：`<=` 会让 `std::sort` 越界访问，这是真实存在的崩溃来源。

### 6.4 lambda 作为容器的比较器 / 哈希

C++20 起无捕获 lambda 可默认构造，所以可以直接当模板参数：

```cpp
auto by_length = [](const std::string& a, const std::string& b)
{
    return std::pair{a.size(), a} < std::pair{b.size(), b};
};
std::map<std::string, int, decltype(by_length)> m;   // C++20：不用传实例

// C++17 及之前必须把实例传进构造函数
std::map<std::string, int, decltype(by_length)> m17(by_length);
```

### 6.5 自定义 deleter

```cpp
auto closer = [](std::FILE* f) { if (f) std::fclose(f); };
std::unique_ptr<std::FILE, decltype(closer)> file(std::fopen(path, "r"), closer);
```

注意 `unique_ptr` 的 deleter 是类型的一部分，会占用 `unique_ptr` 的空间（无捕获时通常被空基类优化掉）；`shared_ptr` 的 deleter 存在控制块里，不进类型。

### 6.6 重载集：std::visit 访问 variant

```cpp
template <typename... Fs>
struct Overloaded : Fs...
{
    using Fs::operator()...;
};

std::visit(Overloaded{
              [](int v)                { /* ... */ },
              [](double v)             { /* ... */ },
              [](const std::string& v) { /* ... */ }},
           value);
```

C++17 起有类模板实参推导，`Overloaded{...}` 不需要显式写模板参数（C++17 早期需要额外的推导指引）。

### 6.7 作用域守卫

```cpp
template <typename F>
class ScopeGuard
{
public:
    explicit ScopeGuard(F f) : f_(std::move(f)) {}
    ~ScopeGuard() { f_(); }
    ScopeGuard(const ScopeGuard&) = delete;
    ScopeGuard& operator=(const ScopeGuard&) = delete;
private:
    F f_;
};

void work()
{
    auto* h = acquire();
    ScopeGuard guard([&] { release(h); });   // 无论怎么退出都会执行
    // ...
}
```

### 6.8 对接 C 风格回调

无捕获 lambda 有一个到函数指针的隐式转换：

```cpp
std::qsort(arr, n, sizeof(int), [](const void* a, const void* b) {
    int lhs = *static_cast<const int*>(a);
    int rhs = *static_cast<const int*>(b);
    return (lhs > rhs) - (lhs < rhs);
});
```

一旦有捕获就不行了。此时的标准做法是把状态放进 C API 的 `void* userdata` 参数，用无捕获 lambda 做转接层：

```cpp
api_register(
    [](void* ud) { (*static_cast<std::function<void()>*>(ud))(); },
    &my_callable);
```

### 6.9 该用 auto 还是 std::function

```cpp
auto f = [](int n) { return n * 2; };                     // 零开销，可内联
std::function<int(int)> g = [](int n) { return n * 2; };  // 32 字节 + 可能堆分配 + 间接调用
```

| 场景 | 选择 |
|------|------|
| 局部变量、立即传给算法 | `auto` |
| 函数参数（追求性能） | 模板参数 `template <typename F> void f(F&& cb)` |
| 需要存进容器 / 成员变量 / 跨编译单元 | `std::function`（或 C++23 `std::move_only_function`） |
| 只需要「引用一个可调用对象」，不拥有 | C++26 `std::function_ref`；或自己传 `F&&` |

---

## 7. 常见陷阱

### 7.1 悬垂引用：最危险的一个

```cpp
// 错误：返回捕获了局部变量引用的 lambda
auto make_bad()
{
    int local = 42;
    return [&local] { return local; };   // local 在函数返回时销毁
}
make_bad()();   // 未定义行为，可能「看起来」还能跑出 42

// 正确：按值捕获，闭包自带数据
auto make_good()
{
    int local = 42;
    return [local] { return local; };
}
```

异步场景是同一个坑的高发区：

```cpp
void submit()
{
    std::string msg = build();
    pool.post([&msg] { log(msg); });   // 错：submit 可能先返回
    pool.post([msg] { log(msg); });    // 对：拷贝
    pool.post([msg = std::move(msg)] { log(msg); });  // 更好：移动
}
```

`[&]` 引用捕获在 `std::thread`、`std::async`、事件队列、协程里几乎都是错的。**一条实用规则：lambda 只要会离开当前作用域，就不要用 `[&]`。**

### 7.2 算法按值接收函数对象，mutable 状态会丢

标准库算法**按值**接收函数对象，你的 `mutable` lambda 会被拷贝：

```cpp
auto counter = [n = 0](int) mutable { ++n; return n; };
std::for_each(v.begin(), v.end(), counter);   // 操作的是副本
counter(0);   // 返回 1，前面数的全丢了
```

三种解法：

```cpp
auto ret = std::for_each(v.begin(), v.end(), counter);  // for_each 会返回函数对象
std::for_each(v.begin(), v.end(), [&outside](int) { ++outside; });  // 捕获外部变量
std::for_each(v.begin(), v.end(), std::ref(counter));   // 传引用包装
```

### 7.3 [=] 不拷贝成员变量

前面 [4.5](#45-捕获-this-与-this) 已详述。危害在于：你以为对象被拷贝了，实际上闭包只持有 `this`，对象析构后回调就是悬垂访问。

```cpp
class Timer
{
    std::string name_;
public:
    void start()
    {
        // 错：Timer 析构后定时器回调仍会访问 name_
        scheduler.every(1s, [=] { log(name_); });
        // 对：
        scheduler.every(1s, [name = name_] { log(name); });
    }
};
```

打开 `-Wdeprecated`（C++20）能让编译器提醒你这个问题。

### 7.4 返回类型推导丢掉引用和 const

```cpp
std::vector<int> v{1, 2, 3};
auto get = [](std::vector<int>& c) { return c[0]; };   // 返回 int，是拷贝！
get(v) = 99;   // error: lvalue required as left operand of assignment

auto get2 = [](std::vector<int>& c) -> int& { return c[0]; };  // 返回引用
get2(v) = 99;  // OK
```

泛型转发场景用 `-> decltype(auto)` 配 `std::forward`。

### 7.5 循环里捕获循环变量

```cpp
std::vector<std::function<int()>> fs;
for (int i = 0; i < 3; ++i)
{
    fs.push_back([&i] { return i; });   // 错：三个 lambda 共享同一个 i，且循环结束后 i 已销毁
}
for (int i = 0; i < 3; ++i)
{
    fs.push_back([i] { return i; });    // 对：每个 lambda 拿到自己的 0/1/2
}
```

基于范围的 for 里对元素用 `[&]` 也要小心，尤其是配合会导致重新分配的容器操作。

### 7.6 悬垂在 lambda 里的引用捕获 + 容器扩容

```cpp
std::vector<int> v{1, 2, 3};
int& first = v[0];
auto reader = [&first] { return first; };
v.push_back(4);    // 可能触发重新分配
reader();          // 悬垂：first 指向已释放的内存
```

引用捕获的对象只要**可能被移动或重新分配**，就不安全。

### 7.7 递归 lambda 的返回类型必须显式写

```cpp
auto fact = [](auto&& self, int n) { return n < 2 ? 1 : n * self(self, n - 1); };
// error: use of 'operator()' before deduction of 'auto'
auto ok = [](auto&& self, int n) -> int { return n < 2 ? 1 : n * self(self, n - 1); };
```

### 7.8 std::function 的隐性开销

`std::function` 的三笔账：小对象优化容量之外要**堆分配**、调用是**间接调用**无法内联、赋值可能抛 `std::bad_alloc`。热路径、嵌入式、实时系统里应改用模板参数或 `function_ref` 风格。

另外 `std::function` 要求可调用对象**可拷贝**，所以移动捕获了 `unique_ptr` 的 lambda 放不进去（C++23 用 `std::move_only_function`）。

### 7.9 大对象的值捕获开销

```cpp
std::vector<Big> huge = load();
auto f = [huge] { /* 只读 */ };            // 整个 vector 被深拷贝
auto g = [&huge] { /* 只读 */ };           // 无拷贝，但要保证生命周期
auto h = [huge = std::move(huge)] { ... }; // 移动，无拷贝且自持所有权
auto k = [p = std::make_shared<std::vector<Big>>(std::move(huge))] { ... };  // 多处共享时
```

### 7.10 捕获的求值时机与顺序

初始化捕获在 lambda **创建时**求值，且多个捕获之间的求值顺序**未指定**。不要让捕获表达式互相依赖或有副作用依赖。

---

## 8. 标准演进

| 版本 | 新增能力 |
|------|---------|
| **C++11** | lambda 表达式本体：捕获列表、`mutable`、尾置返回类型、无捕获转函数指针 |
| **C++14** | 泛型 lambda（`auto` 参数）；初始化捕获 `[x = expr]`（支持移动捕获）；返回类型推导放宽 |
| **C++17** | 隐式 `constexpr`；`[*this]` 捕获对象副本；类模板实参推导让 `Overloaded{...}` 可用 |
| **C++20** | 模板参数列表 `<typename T>`；`requires` 约束；无捕获 lambda 可默认构造和赋值；lambda 可出现在未求值语境（`decltype([]{})`）并用作模板参数；包的初始化捕获 `[...xs = ...]`；可捕获结构化绑定；`[=]` 隐式捕获 `this` 被弃用 |
| **C++23** | `static operator()`（无捕获时省掉隐含 this）；显式对象参数 `[](this auto self, ...)` 让递归变简单；无参数时可省略 `()` 再写 `mutable` 等说明符 |

`g++ 13` / `clang 16` 对 C++20 的这些特性支持完整；C++23 的 deducing this 需要 `g++ 14+` 或 `clang 18+`。

---

## 9. 速查表

**完整语法**

```
[捕获] <模板参数> requires 约束 (参数) mutable/constexpr/consteval/static
       noexcept 属性 -> 返回类型 requires 约束 { 函数体 }
```

**捕获列表**

```cpp
[]              // 不捕获
[x]  [&x]       // 单个变量：值 / 引用
[=]  [&]        // 默认捕获（只捕获用到的）
[=, &x]         // 默认值捕获，x 例外
[&, x]          // 默认引用捕获，x 例外
[this]          // this 指针（成员是实时读取）
[*this]         // C++17：对象副本
[x = expr]      // C++14：初始化捕获
[&r = expr]     // C++14：引用初始化捕获
[p = std::move(p)]   // 移动捕获
[...xs = std::move(xs)]  // C++20：包的初始化捕获
```

**核心规则**

| 规则 | 说明 |
|------|------|
| lambda 是**对象**不是函数 | 编译器生成的闭包类的实例 |
| 捕获列表 = 成员变量 | 决定 `sizeof`，也决定拷贝成本 |
| 每个 lambda 类型唯一 | 必须用 `auto` / `decltype` / 模板接收 |
| `operator()` 默认 `const` | 加 `mutable` 才能改按值捕获的副本 |
| `mutable` 只影响自己的副本 | 与外部变量无关 |
| 值捕获在**创建**时求值 | 引用捕获在**调用**时读取 |
| `[=]` 不拷贝成员变量 | 捕的是 `this`，C++20 起弃用隐式形式 |
| 返回类型按 `auto` 推导 | 会丢引用和 cv，需要时显式写 `-> T&` |
| 全局 / `static` / 常量不用捕获 | 写了反而报错 |
| 只有无捕获 lambda 能转函数指针 | 有捕获需 `std::function` 或 `void*` 转接 |

**选型决策**

| 需求 | 写法 |
|------|------|
| 立即用完的谓词 | `[&]` 或按需引用捕获 |
| 异步 / 延迟执行 / 返回 lambda | 值捕获或移动捕获，绝不用 `[&]` |
| 成员函数里的异步回调 | `[name = name_]` 或 `[*this]`，不要 `[=]` |
| 大对象、只需读 | `[&obj]`（生命周期确定）或 `[p = shared_ptr]` |
| 只能移动的资源 | `[p = std::move(p)]` |
| 需要存起来 | `std::function`（可拷贝）/ `std::move_only_function`（C++23） |
| 需要递归 | 自传参 + 显式返回类型，或 C++23 `this auto self` |
| 对接 C API | 无捕获 lambda + `void* userdata` |

**编译诊断**

```bash
g++ -std=c++20 -Wall -Wextra ...        # 基础
g++ -Wdeprecated ...                    # 提示 [=] 隐式捕获 this
g++ -fsanitize=address ...              # 抓悬垂捕获（运行期）
g++ -Wdangling-reference ...            # GCC 13+，部分悬垂引用的静态检查
```

---

## 参考

- 本仓库示例：[`lambda_demo.cpp`](./lambda_demo.cpp.html)
- cppreference：[Lambda expressions](https://en.cppreference.com/w/cpp/language/lambda)
- 相关教程：[内存对齐 alignof / alignas](./alignof_alignas_tutorial.md) · [用户自定义字面量](./user_defined_literals_tutorial.md)
