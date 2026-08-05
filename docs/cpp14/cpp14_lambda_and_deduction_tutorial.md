# C++14 泛型 lambda 与类型推导：auto 参数、初始化捕获、返回类型推导、decltype(auto)

> C++14 在类型推导上做的四件事，本质是同一件事：**把 C++11 里「编译器明明能算出来、却必须由人写出来」的类型补齐**。
> 配套代码：[`cpp14_lambda_and_deduction_demo.cpp`](./cpp14_lambda_and_deduction_demo.cpp.html)（已用 `g++ 13.3 -std=c++14 -Wall -Wextra` 验证通过，零警告）

## 目录

- [1. 概述](#1-概述)
- [2. 泛型 lambda：参数写 auto](#2-泛型-lambda参数写-auto)
- [3. 初始化捕获：捕获列表里可以写表达式](#3-初始化捕获捕获列表里可以写表达式)
- [4. 函数返回类型推导](#4-函数返回类型推导)
- [5. decltype(auto)](#5-decltypeauto)
- [6. 四个特性怎么配合：选型决策表](#6-四个特性怎么配合选型决策表)
- [7. 代码示例](#7-代码示例)
- [8. 速查表](#8-速查表)

---

## 1. 概述

C++11 引入 `auto` 和 `decltype` 之后，留下了四个明显的缺口。C++14 把它们逐个补上，代码量的减少只是表象，真正的收益是**有些东西在 C++11 里根本写不出来**——比如「把 `unique_ptr` 移动进 lambda」和「返回类型和被包装函数完全一致的转发包装器」。

| 特性 | C++11 的缺口 | C++14 的做法 | 属于「方便」还是「以前做不到」 |
|------|-------------|-------------|------------------------------|
| 泛型 lambda | lambda 参数必须写具体类型；想泛型只能手写类模板 | `[](auto x)` → `operator()` 变成模板 | 方便（但省掉的样板代码极多） |
| 初始化捕获 | 捕获列表只能写变量名，只能拷贝或引用 | `[name = expr]` 直接声明闭包成员 | **以前做不到**（移动捕获） |
| 函数返回类型推导 | 返回类型必须写出来，依赖参数时要用尾置 `-> decltype(...)` 把表达式写两遍 | `auto f() { ... }` | 方便 |
| `decltype(auto)` | `auto` 一律剥引用，无法「原样返回」 | 用 `decltype` 规则代替模板推导规则 | **以前做不到**（透明转发） |

这四个特性有一条共同的暗线：**C++ 里有两套类型推导规则**，用错就出错。

```cpp
auto           x = expr;   // 规则一：模板实参推导 —— 剥引用、剥顶层 const、数组/函数退化
decltype(auto) y = expr;   // 规则二：decltype 规则 —— 保留引用与 cv，按值类别决定结果
```

规则一的细节（三种情形、引用折叠、退化）见 C++11 篇 [类型推导与语法简化](../cpp11/cpp11_type_deduction_tutorial.md)，本篇只讲 C++14 新增的用法。**记住一句话：`auto` 要副本，`decltype(auto)` 要原样。**

---

## 2. 泛型 lambda：参数写 auto

### 2.1 原理：闭包类的 operator() 变成成员模板

C++11 的 lambda 会被编译器翻译成一个匿名类（闭包类），捕获是成员变量，函数体是 `operator()`。C++14 只改了一处：**参数里写 `auto`，`operator()` 就变成成员函数模板**，每个 `auto` 对应一个独立的、隐式的模板参数。

```cpp
// 你写的
auto add = [](auto a, auto b) { return a + b; };

// 编译器大致生成的（名字是编译器内部的，不可访问）
class __lambda_add
{
public:
    template <typename T1, typename T2>
    auto operator()(T1 a, T2 b) const   // 注意：默认是 const 成员函数
    {
        return a + b;
    }
};
auto add = __lambda_add{};
```

三个推论直接来自这个翻译：

1. **`add` 是一个对象，不是模板。** 所以它能被当作参数传递、能存进变量、能放进容器；而「函数模板」不能。这正是泛型 lambda 比函数模板好用的地方——它把「泛型」和「值」这两件事合并了。
2. **实例化发生在调用处**，一个 lambda 对象可以服务于任意多组类型，每组生成一份 `operator()`。
3. **默认 `const`**，所以不加 `mutable` 就不能改捕获的成员（见 [3.4](#34-非-mutable-lambda-的-body-里成员多一层-const)）。

### 2.2 auto 参数的推导规则：和按值模板参数完全一样

`auto` 参数没有自己的规则，它就是模板实参推导。因此下面这张表和「`auto x = expr;`」的表是同一张：

| 参数写法 | 等价模板参数 | 引用 | 顶层 const | 数组/函数 | 实测（配套示例） |
|---------|------------|------|-----------|----------|----------------|
| `auto x` | `T` | 丢 | 丢 | 退化 | `const int&` → `int`，`int[3]` → `int*` |
| `auto& x` | `T&` | 保留 | 保留 | 不退化 | `const int` → `const int&` |
| `const auto& x` | `const T&` | 保留 | 保留 | 不退化 | 任何实参都能绑 |
| `auto&& x` | `T&&`（转发引用） | 按值类别折叠 | 保留 | 不退化 | 左值 `const int` → `const int&`；右值 `int` → `int&&` |

```cpp
const int  ci = 42;
const int& cr = ci;
int        arr[3] = {1, 2, 3};

auto by_val = [](auto  x) { return tn::name<decltype(x)>(); };
auto by_fwd = [](auto&& x) { return tn::name<decltype(x)>(); };

by_val(cr);    // "int"          —— 引用和 const 都被剥掉，发生拷贝
by_val(arr);   // "int*"         —— 数组退化，长度信息丢失
by_fwd(cr);    // "const int&"   —— 转发引用全保留
by_fwd(7);     // "int&&"
```

**选型只有三条**：只读且可能是大对象 → `const auto&`；要就地改实参 → `auto&`；要写通用的转发/包装层 → `auto&&`。标量元素想要可改副本才用 `auto`。

`auto` 还可以带修饰：`auto*`、`const auto*`、`auto* const`、`const auto&` 都合法，写成 `auto*` 就等于给实参加了「必须是指针」的约束。

### 2.3 与 C++11 的对比：省掉的不是几个字符

C++11 想要同样的效果，必须手写一个带成员模板的类：

```cpp
// C++11：逻辑被推到远离使用点的地方，还得自己写尾置返回类型和 forward
struct AddFunctor
{
    template <typename A, typename B>
    auto operator()(A&& a, B&& b) const -> decltype(std::forward<A>(a) + std::forward<B>(b))
    {
        return std::forward<A>(a) + std::forward<B>(b);
    }
};
AddFunctor legacy;
legacy(1, 2);

// C++14
auto add = [](auto&& a, auto&& b) { return std::forward<decltype(a)>(a) + std::forward<decltype(b)>(b); };
add(1, 2);
```

更常见的收益是**一个比较器服务于多个容器**——C++11 里要么写死类型（于是每个容器一个 lambda），要么就得写上面那种类：

```cpp
auto by_size = [](const auto& lhs, const auto& rhs) { return lhs.size() < rhs.size(); };

std::sort(words.begin(), words.end(), by_size);   // vector<string>
std::sort(rows.begin(),  rows.end(),  by_size);   // vector<vector<int>>
```

### 2.4 无捕获的泛型 lambda 仍可转成函数指针

C++11 规定无捕获 lambda 有一个到函数指针的隐式转换。C++14 把这个转换函数也变成了模板，所以泛型 lambda 照样能转：

```cpp
int (*fp)(int, int) = [](auto a, auto b) { return a + b; };   // OK
fp(20, 22);                                                    // 42
```

原理：目标函数指针类型 `int(*)(int, int)` 反过来确定了 `T1 = T2 = int`，于是实例化出对应的 `operator()`，转换函数返回它的地址。这让泛型 lambda 能传给 C 风格回调 API。**有任何捕获就不行**——函数指针没地方存状态。

### 2.5 变参泛型 lambda：C++14 才写得出的透明包装器

`auto...` 参数包 + `decltype(args)` 是 C++14 泛型 lambda 最有价值的组合：

```cpp
auto forward_to = [](auto&& callable, auto&&... args) -> decltype(auto) {
    return std::forward<decltype(callable)>(callable)(std::forward<decltype(args)>(args)...);
};
```

注意 `std::forward` 的写法：lambda 里拿不到模板参数的名字（C++20 才能写 `[]<typename T>`），所以只能用 `std::forward<decltype(args)>(args)...`。这是等价的——`decltype(args)` 对转发引用参数正好给出「左值实参得 `T&`、右值实参得 `T&&`」，与 `std::forward<T>` 需要的实参一致。

`-> decltype(auto)` 不能省：不写就是 `auto`，返回值的引用性会被吃掉（见 [5.4](#54-核心用例透明转发包装器)）。

### 2.6 递归 lambda：把自己当参数传进去

lambda 没有名字，函数体里无法引用自身。C++11 的通行做法是 `std::function`，代价是堆分配 + 类型擦除的间接调用：

```cpp
std::function<long long(int)> fact = [&fact](int n) { return n <= 1 ? 1 : n * fact(n - 1); };
```

C++14 有了泛型 lambda，可以把「自己」作为第一个参数传进去，全程无堆分配、可内联：

```cpp
auto factorial = [](auto&& self, int n) -> long long {
    return n <= 1 ? 1 : n * self(self, n - 1);
};
factorial(factorial, 10);   // 3628800
```

两个细节：**返回类型必须显式写**（推导返回类型时递归调用处类型还未确定，见 [4.1](#41-原理与规则)）；调用时要重复传 `self`，这个丑陋之处到 C++23 的 `this` 推导（`[](this auto&& self, int n)`）才彻底解决。

### 2.7 使用场景

| 场景 | 写法 | 收益 |
|------|------|------|
| 通用比较器 / 谓词 | `[](const auto& a, const auto& b) { ... }` | 一个对象服务所有容器 |
| 遍历类型未知的容器 | `for_each(c.begin(), c.end(), [](const auto& e) { ... })` | 不必写出 `value_type` |
| `map` 遍历 | `[](const auto& kv) { use(kv.first, kv.second); }` | 避开 `pair<const K, V>` 的 `const` 坑 |
| 包装 / 装饰任意可调用对象 | `[](auto&&... a) -> decltype(auto) { ... }` | 打日志、计时、重试的通用中间层 |
| 递归算法就地定义 | `[](auto&& self, ...) -> R { ... }` | 无堆分配，可内联 |
| 传给 C 回调 | 无捕获泛型 lambda → 函数指针 | 免写自由函数 |
| 编译期分派 | 泛型 lambda + `std::is_same` / tag | 逻辑写在使用点 |

### 2.8 踩坑清单

| 坑 | 说明 |
|----|------|
| 不能显式指定模板实参 | `add<int>(1, 2)` 非法；C++14 无语法表达。需要就写函数模板，或升级到 C++20 的 `[]<typename T>(T x)` |
| `auto` 默认按值 → 意外拷贝 | `[](auto s)` 收到 `std::string` 会拷贝。只读一律 `const auto&` |
| `auto&&` 之后忘了 `forward` | 直接传 `args...` 会把右值当左值，退化成拷贝 |
| `forward<decltype(args)>` 写成 `forward<decltype(args)&&>` | 后者恒为右值引用，破坏转发语义 |
| 代码膨胀 | 每组实参类型实例化一份 `operator()`。热路径上类型很多时留意二进制体积 |
| 错误信息变长 | 类型错误从「调用点不匹配」变成「模板实例化失败」，报错位置在 lambda 体内 |
| 以为 `auto` 参数会「统一类型」 | `[](auto a, auto b)` 的两个 `auto` 完全独立；要求同类型得写函数模板 `template <typename T> ... (T a, T b)` |

---

## 3. 初始化捕获：捕获列表里可以写表达式

### 3.1 原理：捕获列表变成「声明闭包成员」

C++11 的捕获列表只有三种元素：`x`（按值）、`&x`（按引用）、`this`。每一种都要求 `x` 是外层作用域**已存在的变量名**，且按值捕获一定是**拷贝构造**。

C++14 允许写 `[name = expr]`：直接在闭包类里声明一个名叫 `name` 的成员，用 `expr` 初始化它。

```cpp
auto lam = [n = compute()] { return n; };

// 大致等价于
class __lambda
{
    decltype(auto_deduce(compute())) n;   // 类型按 auto 规则推导
public:
    explicit __lambda(...) : n(compute()) {}
    auto operator()() const { return n; }
};
```

三条关键规则：

1. **成员类型按 `auto x = expr` 的规则推导**（模板推导规则），所以会剥引用、剥顶层 const、数组退化。想要引用就写 `[&name = expr]`。
2. **`expr` 在外层作用域求值**，且只在 lambda **创建时**求值一次，不是每次调用。
3. **`expr` 里的名字是外层的名字**，所以 `[x = x + 1]` 完全合法：右边的 `x` 是外层变量，左边的 `x` 是新的闭包成员。

### 3.2 解决的四类问题

**① 移动捕获——C++11 根本做不到。** 只可移动类型（`unique_ptr`、`std::thread`、`std::promise`、`std::future`）在 C++11 里无法进入闭包，因为按值捕获走的是拷贝构造：

```cpp
auto payload = std::make_unique<std::string>("only-movable-payload");
// auto owner = [payload] { ... };            // C++11：编译错误，unique_ptr 不可拷贝
auto owner = [p = std::move(payload)] { return *p; };   // C++14：OK
```

C++11 的变通办法是把对象包进 `shared_ptr`（引入不必要的引用计数），或者用 `std::bind` 配合 `std::move`（可读性极差）。

实测的性能含义（配套示例带拷贝/移动计数）：

| 捕获写法 | 拷贝次数 | 移动次数 |
|---------|---------|---------|
| `[t = std::move(heavy)]` | 0 | 1 |
| `[heavy]`（C++11 唯一选择） | 1 | 0 |

**② 捕获「算出来的值」。** C++11 必须在外层先建一个临时变量，污染作用域：

```cpp
// C++11
int half = compute_budget() / 2;
auto quota = [half] { return half; };
// C++14
auto quota = [half = compute_budget() / 2] { return half; };
```

**③ 重命名与降维。** 把长表达式的结果捕获成短名字：

```cpp
auto lam = [n = obj.config().limits().max_retries] { return n; };
```

**④ 引用一个表达式的结果。** C++11 的 `[&x]` 只能是变量名，无法引用成员或元素：

```cpp
auto bump = [&r = session.retries] { r += 1; };   // 引用一个成员
```

### 3.3 在成员函数里避免捕获 this

这是初始化捕获最重要的工程价值。成员函数里写 `[=]` **不会**拷贝成员——它捕获的是 `this` 指针，成员访问全部经由 `this`。一旦闭包活得比对象久，就是悬垂访问：

```cpp
struct Session
{
    std::string endpoint;
    int         retries;

    // C++11：要按值捕获成员，只能先在外面复制一份局部变量
    std::function<std::string()> make_describer_cpp11() const
    {
        std::string endpoint_copy = endpoint;
        int         retries_copy  = retries;
        return [endpoint_copy, retries_copy] { ... };
    }

    // C++14：捕获列表里直接算，不污染外层作用域，也不捕获 this
    std::function<std::string()> make_describer_cpp14() const
    {
        return [ep = endpoint, r = retries] { return ep + " x" + std::to_string(r); };
    }
};
```

配套示例验证了 C++14 版本在**对象已析构后**仍然能安全调用。

想整体拷贝 `*this` 要等 C++17 的 `[*this]`；在 C++14 里可以写 `[self = *this]` 达到同样效果（多一次拷贝构造，语义等价）。

### 3.4 非 mutable lambda 的 body 里，成员多一层 const

一个容易困惑的实测现象。`operator()` 默认是 `const` 成员函数，因此在 body 里通过 `decltype` 看捕获成员，会多一层 const：

```cpp
int  raw[4] = {9, 8, 7, 6};
auto a1 = [a = raw]           { return tn::name<decltype(a)>(); };   // "int* const"
auto a2 = [a = raw]() mutable { return tn::name<decltype(a)>(); };   // "int*"
```

成员本身的类型是 `int*`（数组退化）；`int* const` 里的 `const` 来自 `operator() const`。这也解释了为什么不加 `mutable` 就改不了捕获的值——不是捕获成员被声明成 const，而是**访问它的那个函数是 const 的**。

### 3.5 使用场景

| 场景 | 写法 |
|------|------|
| 把资源的所有权交给闭包 | `[p = std::move(ptr)]` |
| 异步任务持有数据 | `pool.post([data = std::move(buffer)] { ... })` |
| 成员函数返回长寿命回调 | `[ep = endpoint_, r = retries_]` 而不是 `[=]` |
| 带私有状态的可调用对象 | `[n = 0]() mutable { return ++n; }` |
| 缓存昂贵计算结果 | `[table = build_table()]` |
| 只读引用某个成员/元素 | `[&r = container[i]]` |
| C++14 里模拟 `[*this]` | `[self = *this]` |

### 3.6 踩坑清单

| 坑 | 说明 |
|----|------|
| `expr` 只求值一次 | 在 lambda **创建时**，不是调用时。想每次调用都算就把它放进 body |
| 忘了 `mutable` | 初始化捕获的成员默认改不了（`operator()` 是 const） |
| `[p = std::move(p)]` 之后用了原变量 | 原对象处于「有效但未指定」状态，`unique_ptr` 会变成 `nullptr` |
| 以为 `[=]` 会拷贝成员 | 它捕获 `this`；对象析构后闭包悬垂。这是异步代码最常见的 UAF 来源 |
| 数组被静默退化 | `[a = arr]` 得到指针，`sizeof` 不再是数组大小。要长度就写 `[&a = arr]` |
| `[&r = expr]` 绑到临时量 | 引用捕获不延长寿命，`[&r = make_temp()]` 立刻悬垂 |
| 移动捕获的闭包不可拷贝 | 装进 `std::function` 需要可拷贝：`std::function` 要求 CopyConstructible，移动捕获了 `unique_ptr` 的闭包放不进去（C++23 有 `move_only_function`） |

---

## 4. 函数返回类型推导

### 4.1 原理与规则

写 `auto` 当返回类型，编译器从 `return` 语句反推：

```cpp
auto pick(bool flag)
{
    if (flag) { return 1; }
    return 2;          // 两个 return 都是 int，推导成功
}
```

规则清单：

| 规则 | 说明 |
|------|------|
| 用哪套推导 | `auto` 用模板推导规则（**剥引用、剥顶层 const、退化**）；`decltype(auto)` 用 decltype 规则 |
| 多个 `return` | 必须推出**完全相同**的类型，`return 1;` 与 `return 1.0;` 是错误 |
| 没有 `return` | 推成 `void` |
| `return;` | 也推成 `void`，可以和 `auto` 混用 |
| 递归 | 合法，前提是**递归调用之前已有一个 return 定下类型** |
| 可加修饰 | `auto&`、`const auto&`、`auto*`、`decltype(auto)` 都行 |
| 前向声明 | `auto f();` 合法，但**在看到定义之前不能调用** |
| 重声明 | 必须用同样的占位符：`auto f(); int f();` 非法 |

```cpp
// 递归：n <= 1 那条 return 先把类型定成 long long
auto factorial(int n)
{
    if (n <= 1) { return 1LL; }
    return n * factorial(n - 1);
}
// 反过来写就编译失败：递归调用出现在类型确定之前
auto bad(int n)
{
    if (n > 1) { return n * bad(n - 1); }   // error: 'bad' 的返回类型此时未知
    return 1LL;
}
```

**注意 `auto` 会剥掉引用**，这是最容易出的错：

```cpp
const std::string& shared_text();

auto           by_value = shared_text_wrapper();   // std::string        —— 拷贝了！
decltype(auto) exact    = shared_text_wrapper();   // const std::string& —— 原样
```

想返回引用必须显式写：`auto&`、`const auto&` 或 `decltype(auto)`。

### 4.2 限制

| 限制 | 原因 |
|------|------|
| **不能用于虚函数** | 虚函数要参与覆盖匹配和 vtable 布局，返回类型必须在声明处确定 |
| **调用前必须可见定义** | 编译器要看函数体才知道类型，所以不能只在头文件放声明。这直接限制了它在公开 API 上的使用 |
| **不参与 SFINAE** | 推导返回类型必须实例化函数体，体内的错误是**硬错误**，不会被「静默丢弃」。要做 SFINAE 探测仍需 C++11 的尾置 `-> decltype(...)` |
| 显式实例化/特化要写一致 | 模板的显式特化必须同样使用 `auto` |
| 影响 ABI 稳定性 | 改动函数体可能悄悄改变返回类型，从而改变符号与调用约定 |

第三条值得展开——这是「什么时候仍然要写尾置返回类型」的答案：

```cpp
// 要做「这个类型有没有 size() 成员」的探测，必须让替换失败发生在函数签名里
template <typename T>
auto has_size(const T& t) -> decltype(t.size(), std::true_type{});   // C++11 写法，仍然必需
std::false_type has_size(...);

// 写成 auto 返回类型就没用了：签名里没有可失败的地方，t.size() 的错误变成硬错误
template <typename T>
auto has_size_broken(const T& t) { return t.size(), std::true_type{}; }
```

### 4.3 与 C++11 尾置返回类型的对比

C++11 里返回类型依赖参数时，只能把表达式写两遍：

```cpp
// C++11
template <typename A, typename B>
auto sum(A a, B b) -> decltype(a + b) { return a + b; }

// C++14
template <typename A, typename B>
auto sum(A a, B b) { return a + b; }
```

两者推出同一类型（配套示例用 `static_assert` 证明）。表达式复杂时差距悬殊，而且 C++11 版本有个隐蔽问题：`decltype(a + b)` 和 `return a + b;` 是两处独立的代码，改一处忘另一处，编译器只会给出难懂的错误。

尾置返回类型本身**没有被淘汰**，它在两种情况下仍是唯一选择：需要 SFINAE（见上），以及需要在头文件里只放声明。

### 4.4 什么时候不要用

推导返回类型让「读接口」变成「读实现」。建议：

| 情形 | 建议 |
|------|------|
| 模板里返回类型依赖参数 | **用** `auto` / `decltype(auto)` |
| 转发/包装层 | **用** `decltype(auto)` |
| 短小的私有辅助函数、lambda | **用** `auto` |
| 库的公开 API、头文件声明 | **不用**，显式写类型（也是文档） |
| 虚函数 | 不能用 |
| 跨 ABI 边界（动态库导出） | 不用 |
| 返回引用的访问器 | 用 `auto&` 或 `decltype(auto)`，别用裸 `auto` |

---

## 5. decltype(auto)

### 5.1 原理：换一套推导规则

`decltype(auto)` 的意思是「像 `auto` 一样从初始化式推导，但用 `decltype` 的规则」。`decltype` 的两条规则（C++11 就有）是：

```cpp
decltype(未加括号的名字或成员)  -> 该实体的声明类型（保留引用与 const）
decltype(其他表达式)           -> 左值给 T&，将亡值给 T&&，纯右值给 T
```

于是 `decltype(auto)` 成了「原样保留」的工具。语法上有一条硬性要求：**`decltype(auto)` 必须是整个声明类型，不能再加修饰**——`decltype(auto)&`、`const decltype(auto)`、`decltype(auto)*` 全部非法。因为「要不要引用」已经由推导结果决定了。

### 5.2 三者对照

给定 `int v = 1; int& r = v;`：

| 声明 | 结果类型 | 说明 |
|------|---------|------|
| `auto a = r;` | `int` | 剥引用，独立副本 |
| `auto& b = r;` | `int&` | 显式要引用 |
| `decltype(auto) c = r;` | `int&` | `r` 的声明类型就是 `int&` |
| `decltype(auto) d = (v);` | `int&` | 括号 → 走第二条规则 → 左值 → `int&` |
| `decltype(auto) e = v;` | `int` | 未加括号的 id-expression → 声明类型 `int` |
| `decltype(auto) f = 42;` | `int` | 纯右值 |
| `decltype(auto) g = std::move(v);` | `int&&` | 将亡值 |

### 5.3 括号陷阱

同一个 `return` 语句，只差一对括号，返回类型就变了。配套示例用一个全局变量做了安全的演示：

```cpp
int g_counter = 0;

decltype(auto) without_parens() { return  g_counter;  }   // int   —— id-expression
decltype(auto) with_parens()    { return (g_counter); }   // int&  —— 左值表达式
```

对全局变量这只是「要不要引用」的选择，对**局部变量就是悬垂引用**：

```cpp
decltype(auto) danger()
{
    int x = 42;
    return (x);      // 返回 int&，指向已销毁的局部变量 —— 未定义行为
}
```

GCC 会给 `-Wreturn-local-addr` 警告，但这条警告只在直白的情况下报得出来，稍微绕一点就漏。**规则：用 `decltype(auto)` 做返回类型时，`return` 后面不要无端加括号。**

### 5.4 核心用例：透明转发包装器

这是 `decltype(auto)` 的存在理由。要写一个「除了加点日志/计时/加锁，其他行为和被包装函数完全一致」的包装器，返回类型必须**精确复制**被包装函数的返回类型——包括它是不是引用。

```cpp
template <typename F, typename... Args>
decltype(auto) transparent(F&& f, Args&&... args)
{
    return std::forward<F>(f)(std::forward<Args>(args)...);
}

// 用 auto 写就不透明了
template <typename F, typename... Args>
auto decaying(F&& f, Args&&... args)
{
    return std::forward<F>(f)(std::forward<Args>(args)...);
}
```

实测（`ref_to_counter` 返回 `int&`）：

| 包装器 | 返回类型 | 后果 |
|-------|---------|------|
| `transparent(ref_to_counter)` | `int&` | `transparent(ref_to_counter) = 123;` 能改到原变量 |
| `decaying(ref_to_counter)` | `int` | 引用被吃掉，赋值改的是临时副本（甚至编译不过） |

C++11 能写出等价物，但要把调用表达式写两遍，还要小心 `decltype` 的括号：

```cpp
// C++11
template <typename F, typename... Args>
auto transparent(F&& f, Args&&... args)
    -> decltype(std::forward<F>(f)(std::forward<Args>(args)...))
{
    return std::forward<F>(f)(std::forward<Args>(args)...);
}
```

同样的道理适用于**容器/包装类的转发访问器**：

```cpp
template <typename Container>
class Logged
{
    Container c_;
public:
    template <typename Key>
    decltype(auto) operator[](Key&& k)          // 精确复制底层容器的 reference 类型
    {
        log("access");
        return c_[std::forward<Key>(k)];
    }
};
```

### 5.5 踩坑清单

| 坑 | 说明 |
|----|------|
| `return (local);` | 返回悬垂引用。`decltype(auto)` 下括号有语义 |
| 加修饰 | `decltype(auto)&` 非法，必须单独使用 |
| 误以为「总是引用」 | 它只是**原样**：被包装函数返回值类型时，它也返回值类型 |
| 用在 `auto` 就够的地方 | 普通函数返回局部计算结果时 `auto` 更清晰，`decltype(auto)` 只在转发场合有意义 |
| 转发包装器忘了 `forward` | 参数的值类别丢掉，`decltype(auto)` 也救不回来 |
| 想在 lambda 里用 | 合法：`[](auto&&... a) -> decltype(auto) { ... }`，但**必须显式写出来**，不写就是 `auto` |

---

## 6. 四个特性怎么配合：选型决策表

**我要写一个返回类型：**

| 需求 | 写法 |
|------|------|
| 返回局部算出来的值 | `auto` |
| 返回引用（访问器） | `auto&` / `const auto&` |
| 精确复制被调函数的返回类型（转发/包装） | `decltype(auto)` |
| 需要 SFINAE 探测 | C++11 尾置 `-> decltype(expr)` |
| 公开 API / 虚函数 / 头文件只放声明 | 显式写出类型 |

**我要捕获一个东西进 lambda：**

| 需求 | 写法 |
|------|------|
| 只读小对象 | `[x]` |
| 只读大对象且闭包不会活过它 | `[&x]` |
| 转移所有权 / 只可移动类型 | `[x = std::move(x)]` |
| 成员函数里按值拿成员 | `[m = member_]`（**不要** `[=]`） |
| 需要私有可变状态 | `[n = init]() mutable` |
| 拷贝整个 `*this` | `[self = *this]`（C++17 起可写 `[*this]`） |

**我要写一个泛型可调用对象：**

| 需求 | 写法 |
|------|------|
| 通用谓词 / 比较器 | `[](const auto& a, const auto& b)` |
| 通用转发层 | `[](auto&&... a) -> decltype(auto)` |
| 要求多个参数同类型 | 函数模板，不用 lambda |
| 要能显式指定类型实参 | 函数模板，或升级 C++20 |

---

## 7. 代码示例

配套文件 [`cpp14_lambda_and_deduction_demo.cpp`](./cpp14_lambda_and_deduction_demo.cpp.html)：

```bash
g++ -std=c++14 -Wall -Wextra docs/cpp14/cpp14_lambda_and_deduction_demo.cpp -o /tmp/cpp14_ld_demo
/tmp/cpp14_ld_demo
```

| 命名空间 | 演示内容 |
|----------|---------|
| `tn`（工具） | 手写「类型 → 名字」特化表，能区分 `int&` / `const int&` / `int* const`（`typeid` 全都做不到） |
| `demo1_generic_lambda` | 一个 lambda 服务多种类型、两个 `auto` 独立推导、`auto` vs `auto&&` 的推导差异、转函数指针、变参转发、递归 lambda、跨容器比较器 |
| `demo2_init_capture` | 移动捕获 `unique_ptr`、拷贝/移动次数计数、捕获计算结果、`[x = x]`、数组退化、`mutable` 计数器、`[&r = expr]`、对象析构后闭包仍可用 |
| `demo3_return_deduction` | `auto` 剥引用、多 `return` 一致、递归、`auto&` 访问器、无 `return` 推 `void`、前向声明、与 C++11 尾置返回类型的等价性 |
| `demo4_decltype_auto` | 括号造成的 `int` / `int&` 差异、透明包装器 vs 退化包装器（含 `static_assert` 证明）、变量声明处的三种写法 |

### 7.1 实测输出

```
--- 1. 泛型 lambda ---
  add(1, 2)                = 3
  add(std::string, const char*) = cpp14
  probe_two(1, 2.5):
    a -> int , b -> double
  [](auto x)  收到 int arr[3] -> int*   (数组退化)
  [](auto x)  收到 const int& -> int   (引用也被剥)
  [](auto&& x) 收到 const int& -> const int&   (转发引用全保留)
  [](auto&& x) 收到 右值 int   -> int&&
  转成 int(*)(int,int) 后调用 = 42   (无捕获才可以)
  递归 lambda factorial(10) = 3628800
  同一个 by_size 排 vector<string>: a beta gamma
  同一个 by_size 排 vector<vector<int>>: 长度 1 2 3

--- 2. 初始化捕获 [name = expr] ---
  移动捕获 unique_ptr 后调用 = only-movable-payload
  原 unique_ptr 是否已被掏空 = 是
  [t = std::move(heavy)] -> 拷贝 0 次, 移动 1 次, 值 = heavy
  [again]（C++11 唯一选择） -> 拷贝 1 次, 移动 0 次, 值 = again
  外层 x = 10 , [x = x + 1] 内部 x = 11
  [a = raw] 在非 mutable lambda 里 = int* const   (数组退化成指针，且 operator() const 又加了一层 const)
  [a = raw] 在 mutable lambda 里   = int*   (成员本身的类型)
  [n = 0]() mutable 连续调用: 1 2 3
  对象已析构，闭包仍可用 = tcp://127.0.0.1:9000 x3

--- 3. 函数返回类型推导 auto f() ---
  auto by_value_return()   -> std::string   (const 与引用都被剥掉，发生拷贝)
  decltype(auto) exact_return() -> const std::string&   (原样保留)
  递归函数 factorial(20) = 2432902008176640000
  auto& first_of(data) = 99 后，data[0] = 99
  sum_cpp11(1, 2.5) = 3.5 , sum_cpp14(1, 2.5) = 3.5   (结果相同，写法省一半)

--- 4. decltype(auto) ---
  decltype(auto) 不加括号 return g_counter;  -> int
  decltype(auto) 加括号   return (g_counter); -> int&   <- 只差一对括号
  transparent(ref_to_counter) 返回 -> int&
  decaying(ref_to_counter)    返回 -> int   (引用丢了)
  transparent(ref_to_counter) = 123 之后 g_counter = 123
  decltype(auto) b = r;  -> int& , b = 55 使 v = 55
```

---

## 8. 速查表

**两套推导规则**

```cpp
auto           x = expr;   // 模板推导：剥引用、剥顶层 const、数组/函数退化  -> 要「副本」
decltype(auto) y = expr;   // decltype 规则：保留引用与 cv，按值类别决定    -> 要「原样」
```

**泛型 lambda**

| 写法 | 含义 |
|------|------|
| `[](auto x)` | `operator()` 变模板，按值推导 |
| `[](auto& x)` / `[](const auto& x)` | 保留引用与 const，不退化 |
| `[](auto&& x)` | 转发引用，配 `std::forward<decltype(x)>(x)` |
| `[](auto&&... a)` | 变参，配 `std::forward<decltype(a)>(a)...` |
| `-> decltype(auto)` | 透明返回；不写就是 `auto`（引用被吃掉） |
| `[](auto&& self, ...) -> R` | 递归 lambda，返回类型必须显式写 |
| 无捕获 → 函数指针 | 转换函数也是模板，可以转 |
| 不能 | 显式指定模板实参（C++20 才行） |

**初始化捕获**

| 写法 | 含义 |
|------|------|
| `[n = expr]` | 新成员，类型按 `auto` 规则推导，`expr` 在外层求值一次 |
| `[&r = expr]` | 引用成员，不延长临时量寿命 |
| `[p = std::move(p)]` | 移动捕获，C++11 做不到 |
| `[m = member_]` | 成员函数里按值拿成员，**不捕获 this** |
| `[n = 0]() mutable` | 带私有状态的可调用对象 |
| `[self = *this]` | C++14 里模拟 C++17 的 `[*this]` |

**返回类型推导**

| 记住这一句 |
|-----------|
| `auto` 剥引用；要引用写 `auto&` / `decltype(auto)` |
| 多个 `return` 必须推出同一类型 |
| 递归合法，但递归调用前得先有一个 `return` |
| 虚函数不能用；调用前必须看到定义 |
| 不参与 SFINAE —— 探测仍要用尾置 `-> decltype(...)` |
| `decltype(auto)` 下 `return (x);` 返回引用，局部变量即悬垂 |
| `decltype(auto)` 不能加修饰，必须独占整个返回类型 |

**编译诊断**

```bash
g++ -std=c++14 -Wall -Wextra ...       # 基础组合
-Wreturn-local-addr                    # return (local) 造成的悬垂引用（-Wall 已含，只在直白情形有效）
-Wdangling-reference                    # 部分悬垂引用（GCC 13+，-Wextra 已含）
-Wunused-lambda-capture                 # 捕获了却没用（Clang 有，GCC 无）
-fsanitize=address                      # 运行期抓闭包悬垂
```

**版本演进**

| 能力 | C++11 | C++14 | C++17 | C++20 / 23 |
|------|-------|-------|-------|-----------|
| lambda 参数 | 具体类型 | `auto`（泛型 lambda） | —— | `[]<typename T>(T)` 显式模板参数 |
| lambda 捕获 | `x` / `&x` / `this` | `[n = expr]` 初始化捕获 | `[*this]` | `[...args = std::move(args)]` 包展开捕获 |
| lambda 其他 | —— | —— | 隐式 `constexpr`、`constexpr` lambda | `consteval`、无捕获 lambda 可默认构造、`static operator()` |
| 递归 lambda | `std::function` | `[](auto&& self, ...)` | —— | C++23 `[](this auto&& self, ...)` |
| 返回类型 | 尾置 `-> decltype(...)` | `auto` / `decltype(auto)` | —— | —— |
| 变量推导 | `auto` | `decltype(auto)` | `auto x{1}` 推为 `int`、CTAD、结构化绑定 | 概念约束的 `auto` |

---

## 参考

- 本仓库示例：[`cpp14_lambda_and_deduction_demo.cpp`](./cpp14_lambda_and_deduction_demo.cpp.html)
- 本仓库 C++14 系列：[总览](./cpp14_overview.md) · [放松的 constexpr 与变量模板](./cpp14_constexpr_and_variable_template_tutorial.md) · [字面量与聚合初始化](./cpp14_literals_and_init_tutorial.md) · [标准库新特性](./cpp14_stdlib_tutorial.md)
- 前置知识：[C++11 类型推导与语法简化](../cpp11/cpp11_type_deduction_tutorial.md) · [C++11 移动语义与右值引用](../cpp11/cpp11_move_semantics_tutorial.md) · [Lambda 表达式专题](../misc/lambda_tutorial.md)
- cppreference：[Lambda expression](https://en.cppreference.com/w/cpp/language/lambda) · [`auto`](https://en.cppreference.com/w/cpp/language/auto) · [`decltype`](https://en.cppreference.com/w/cpp/language/decltype) · [Function declaration · 返回类型推导](https://en.cppreference.com/w/cpp/language/function)
- 标准提案：N3649（泛型 lambda）· N3648（初始化捕获）· N3638（返回类型推导与 `decltype(auto)`）· P0018R3（C++20 包展开捕获）· P0847R7（C++23 `this` 推导）
