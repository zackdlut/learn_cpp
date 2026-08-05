# C++17 模板与编译期编程：折叠表达式、auto 模板参数、CTAD、if constexpr、constexpr lambda

> 如果说 C++17 有"重要"的新特性，那基本都集中在这一篇里。`if constexpr` 一个人就干掉了模板元编程里 80% 的 SFINAE 和 tag dispatch 样板代码；折叠表达式把递归展开变参包的套路变成了一行。
> 配套代码：[`cpp17_template_demo.cpp`](./cpp17_template_demo.cpp.html)（已用 `g++ 13.3 -std=c++17 -Wall -Wextra` 验证通过，零警告）

## 目录

- [1. 概述](#1-概述)
- [2. 折叠表达式](#2-折叠表达式)
- [3. auto 非类型模板参数](#3-auto-非类型模板参数)
- [4. 类模板参数推导（CTAD）](#4-类模板参数推导ctad)
- [5. 编译期 if（if constexpr）](#5-编译期-ifif-constexpr)
- [6. constexpr lambda 与 [*this] 捕获](#6-constexpr-lambda-与-this-捕获)
- [7. 代码示例](#7-代码示例)
- [8. 速查表](#8-速查表)

---

## 1. 概述

| 特性 | C++14 的痛点 | C++17 的做法 |
|------|-------------|-------------|
| 折叠表达式 | 展开变参包要写递归模板 + 终止特化，或者用数组初始化的奇技淫巧 | `(... + values)` |
| `auto` 非类型模板参数 | 值参数必须先写类型：`template <typename T, T V>` | `template <auto V>` |
| CTAD | 类模板必须写全实参，所以标准库满是 `make_pair` / `make_tuple` | `std::pair p{1, 2.5};` |
| `if constexpr` | 编译期分派要靠 SFINAE / tag dispatch / 偏特化 | `if constexpr (cond) {...} else {...}` |
| `constexpr` lambda | lambda 无法在编译期调用 | 满足条件的 lambda 隐式 `constexpr` |
| `[*this]` 捕获 | 异步回调里捕获 `this` 极易悬垂 | `[*this]` 拷贝整个对象 |

一条主线：**C++17 让"编译期编程"从"模板元编程专家的黑魔法"变回"普通的写代码"**。`if constexpr` 让你用 `if/else` 的语法写编译期分支，折叠表达式让你用 `+` 的语法展开参数包，CTAD 让类模板用起来像函数模板一样自动。

---

## 2. 折叠表达式

### 2.1 要解决的问题

C++11 有了变参模板，但**展开参数包并对它们做运算**一直很痛苦。求个和都要写两个函数：

```cpp
// C++14：递归 + 终止重载
int sum() { return 0; }                          // 终止
template <typename T, typename... Rest>
auto sum(T first, Rest... rest) {
    return first + sum(rest...);                 // 递归
}
```

对每个参数执行一个动作（比如全部打印）更离谱，要用"数组初始化的副作用"这种奇技淫巧：

```cpp
template <typename... Ts>
void print_all(const Ts&... args) {
    using expander = int[];
    (void)expander{0, ((std::cout << args << ' '), 0)...};   // 看懂需要三分钟
}
```

### 2.2 原理：四种折叠形式

折叠表达式把参数包和一个二元运算符组合，展开成一串运算。**外面的括号是语法的一部分，不能省。**

设参数包 `pack` 为 `a1, a2, a3, a4`：

| 形式 | 写法 | 展开结果 | 名称 |
|------|------|---------|------|
| 一元右折叠 | `(pack op ...)` | `a1 op (a2 op (a3 op a4))` | 从右往左结合 |
| 一元左折叠 | `(... op pack)` | `((a1 op a2) op a3) op a4` | 从左往右结合 |
| 二元右折叠 | `(pack op ... op init)` | `a1 op (a2 op (a3 op (a4 op init)))` | 带初值 |
| 二元左折叠 | `(init op ... op pack)` | `(((init op a1) op a2) op a3) op a4` | 带初值 |

记忆法：**省略号 `...` 在哪一边，就从哪一边开始结合**。

加法看不出左右的区别，减法一眼就能看出来：

```cpp
(... - values)   // sub_left(1,2,3,4)  = ((1-2)-3)-4 = -8
(values - ...)   // sub_right(1,2,3,4) = 1-(2-(3-4)) = -2
```

**实践建议：默认用左折叠**。`+`、`-`、`<<` 这些运算符在 C++ 里本来就是左结合的，左折叠和普通表达式的求值顺序一致，不容易出意外。

### 2.3 空参数包的规则（最容易踩的坑）

如果参数包是空的，一元折叠往往无法给出结果。C++ 只为三个运算符规定了默认值：

| 运算符 | 空包时的值 |
|--------|-----------|
| `&&` | `true` |
| `\|\|` | `false` |
| `,` | `void()` |

其他运算符的一元折叠遇到空包直接编译错误：

```cpp
template <typename... Ts> auto sum(Ts... v) { return (... + v); }
sum();   // error: fold of empty expansion over operator+
```

**所以变参工具函数应该优先用二元形式**，带上初值就永远安全：

```cpp
template <typename... Ts> auto sum(Ts... v) { return (0 + ... + v); }
sum();   // 0，没问题
```

### 2.4 常用套路

```cpp
// 求和 / 求积（带初值，空包安全）
(0 + ... + values)
(1 * ... * values)

// 全部为真 / 任一为真
(... && flags)
(... || flags)

// "value 是否等于任意一个候选"——变参版的 ==
template <typename T, typename... Cs>
constexpr bool is_one_of(const T& v, const Cs&... cs) { return ((v == cs) || ...); }

// 逗号折叠：对每个参数做一件事（取代那个数组初始化技巧）
((std::cout << args << ' '), ...);
(c.push_back(std::forward<Ts>(values)), ...);

// 二元左折叠输出到流：init 是流对象
template <typename... Ts>
std::string join(const Ts&... parts) {
    std::ostringstream oss;
    (oss << ... << parts);      // ((oss << p1) << p2) << p3
    return oss.str();
}

// 折叠 + if constexpr，判断包里是否都满足某个 trait
static_assert((std::is_integral_v<Ts> && ...));
```

### 2.5 使用场景

| 场景 | 折叠写法 |
|------|---------|
| 变参日志 / 拼接 | `(oss << ... << parts)` |
| 批量插入容器 | `(c.push_back(args), ...)` |
| 编译期约束检查 | `static_assert((std::is_copy_constructible_v<Ts> && ...))` |
| `std::apply` 里对 tuple 全部元素操作 | `std::apply([](auto&&... x){ (f(x), ...); }, t)` |
| 变参构造多个对象 | `(void(new (ptr++) T(args)), ...)` |

---

## 3. auto 非类型模板参数

### 3.1 原理

C++ 的模板参数有三类：类型参数、非类型参数（值）、模板模板参数。非类型参数以前必须**先声明类型**：

```cpp
template <typename T, T Value>     // 要用两个参数表达"一个常量"
struct Constant { static constexpr T value = Value; };

Constant<int, 42> c;               // 调用侧必须把 int 写出来，很啰嗦
```

C++17 允许写 `auto`，让编译器从模板实参推导出类型：

```cpp
template <auto Value>
struct Constant {
    static constexpr auto value = Value;
    using type = decltype(Value);
};

Constant<42>;              // type 是 int
Constant<'x'>;             // type 是 char
Constant<42U>;             // type 是 unsigned int
Constant<Backend::Gpu>;    // type 是枚举类型 Backend
```

推导规则和 `auto` 变量一样。也支持变参：`template <auto... Values>`，而且**各个值的类型可以不同**。

### 3.2 使用场景

**场景一：编译期常量的通用包装。** `std::integral_constant<T, v>` 在 C++17 里可以简化为只传值。

**场景二：把成员指针作为模板参数**——这是做编译期反射/序列化的常见手法：

```cpp
struct Record { int id; std::string name; };

template <auto MemberPtr>
auto get_field(const Record& r) { return r.*MemberPtr; }

get_field<&Record::id>(r);     // 7
get_field<&Record::name>(r);   // "zack"
```

C++14 要写 `template <typename T, T Ptr>` 再在调用侧写出 `int Record::*` 这一长串类型，基本没法用。

**场景三：编译期枚举分派**，配合 `if constexpr`：

```cpp
template <auto B>
std::string describe() {
    if constexpr (B == Backend::Cpu) return "在 CPU 上执行";
    else                             return "在 GPU 上执行";
}
```

### 3.3 限制

C++17 的非类型模板参数**仍然不能是**：

- 浮点数（`template <auto V>` 里传 `1.5` 不行）
- 字符串字面量
- 类类型对象

这些要到 C++20（浮点和"字面类类型"的非类型模板参数）才放开。

---

## 4. 类模板参数推导（CTAD）

### 4.1 要解决的问题

函数模板从实参推导模板参数已经三十年了，类模板却不行：

```cpp
std::pair<int, std::string> p(1, "one");       // 类型写两遍
auto p = std::make_pair(1, std::string{"one"}); // 所以标准库到处是 make_xxx 工厂函数
std::lock_guard<std::mutex> lock(m);            // 类型信息完全冗余
```

那些 `make_pair` / `make_tuple` / `make_shared` 之所以存在，很大程度上就是为了绕开这个限制。

### 4.2 原理：推导指引

C++17 允许在**声明变量**（以及 `new` 表达式）时省略类模板实参，编译器根据构造函数实参推导：

```cpp
std::pair   p{1, std::string{"one"}};   // pair<int, std::string>
std::tuple  t{1, 2.5, 'c'};             // tuple<int, double, char>
std::vector v{1, 2, 3};                 // vector<int>
std::lock_guard lock(m);                // lock_guard<std::mutex>
```

推导的机制是**推导指引（deduction guide）**——一组虚构的函数签名，编译器拿它们做重载决议，选中的那个的返回类型就是推导结果。

**隐式推导指引**由编译器从每个构造函数自动生成。`Box(T value)` 会生成 `template <typename T> Box(T) -> Box<T>;`。

**显式推导指引**由你手写，语法是 `模板头 构造签名 -> 目标类型;`，写在类外、同一命名空间里。两种情况需要它：

```cpp
// 情况一：构造参数类型和成员类型不是一回事（迭代器 -> 元素类型）
template <typename T>
class Buffer {
    template <typename Iter> Buffer(Iter first, Iter last) : data_(first, last) {}
    std::vector<T> data_;
};
template <typename Iter>
Buffer(Iter, Iter) -> Buffer<typename std::iterator_traits<Iter>::value_type>;

Buffer buf(std::begin(raw), std::end(raw));   // Buffer<int>

// 情况二：掰正推导结果，比如让 const char* 变成 std::string
template <typename T> struct Named { T value; };
Named(const char*) -> Named<std::string>;

Named n{"hello"};    // Named<std::string> 而不是 Named<const char*>
```

标准库大量使用了显式推导指引，`std::vector` 的迭代器构造、`std::function` 从函数指针推导都靠它。

### 4.3 四个坑

**坑一：`{}` 会优先匹配 `initializer_list` 构造函数。**

```cpp
std::vector v1{5};      // 1 个元素，值为 5
std::vector v2(5, 0);   // 5 个元素，全是 0
```

这个坑 C++11 就有，CTAD 只是让它更容易撞上（因为现在更倾向于省略类型）。

**坑二：拷贝优先于包裹。**

```cpp
std::vector<int> src{1, 2, 3};
std::vector copy{src};    // vector<int>（拷贝 src），不是 vector<vector<int>>
```

**坑三：CTAD 只在声明变量和 `new` 表达式里生效。** 函数参数类型、返回类型、成员变量类型都必须写完整实参：

```cpp
void f(std::vector v);        // 错误
std::vector g();              // 错误
```

**坑四：C++17 的别名模板和聚合类都不支持 CTAD。**

```cpp
template <typename T> using Vec = std::vector<T>;
Vec v{1, 2, 3};
// error: alias template deduction only available with '-std=c++20'

template <typename T> struct Agg { T a; int b; };
Agg x{1.5, 2};
// error: class template argument deduction failed
// （聚合类的 CTAD 是 C++20 的 P1816）
```

### 4.4 使用场景

| 场景 | 收益 |
|------|------|
| `std::lock_guard` / `scoped_lock` / `unique_lock` | 省掉冗余的 `<std::mutex>` |
| 局部 `pair` / `tuple` / `array` | 不再需要 `make_xxx` |
| 自己写的容器 / RAII 包装类 | 用起来像函数模板一样自然 |
| `std::function` 从 lambda 或函数指针构造 | `std::function f = [](int){...};` |

**注意**：CTAD 不能替代 `make_shared` / `make_unique`——那两个的价值在于**只分配一次内存**和**异常安全**，不只是省略类型。

---

## 5. 编译期 if（if constexpr）

### 5.1 要解决的问题

模板里"根据类型走不同代码路径"是家常便饭，但 C++14 只有三种笨办法：

```cpp
// 办法一：tag dispatch —— 要多写一层 _impl 函数和 tag 类型
template <typename T> std::string to_text(const T& v) {
    return to_text_impl(v, std::is_integral<T>{});
}

// 办法二：SFINAE / enable_if —— 条件必须严格互斥，多一个分支就要改所有条件
template <typename T>
typename std::enable_if<std::is_integral<T>::value, std::string>::type describe(T v);
template <typename T>
typename std::enable_if<!std::is_integral<T>::value, std::string>::type describe(T v);

// 办法三：类模板偏特化 —— 函数模板不能偏特化，只能包一层类
```

三种办法都有共同的毛病：**分支逻辑被拆散到多个实体里**，读代码要来回跳，加一个分支要改好几处。

而普通的 `if` 解决不了问题，因为**两个分支都必须能编译通过**：

```cpp
template <typename T> std::string to_text(const T& v) {
    if (std::is_pointer_v<T>) return to_text(*v);   // T = int 时 *v 编译失败
    return std::to_string(v);
}
```

### 5.2 原理：丢弃的分支不被实例化

`if constexpr (cond)` 要求 `cond` 是编译期常量。在**模板实例化时**，条件为假的那一支被"丢弃"，**不会被实例化**：

```cpp
template <typename T>
std::string to_text(const T& value) {
    if constexpr (std::is_integral_v<T>)             return "整数:" + std::to_string(value);
    else if constexpr (std::is_floating_point_v<T>)  return "浮点:" + std::to_string(value);
    else if constexpr (std::is_same_v<T, std::string>) return "字符串:" + value;
    else if constexpr (std::is_pointer_v<T>)         return "指针指向:" + to_text(*value);
    else static_assert(!sizeof(T*), "不支持的类型");
}
```

`T = int` 时，`*value` 那一行根本不会被检查，编译通过。所有分支写在**一个函数里**，一眼看全。

有两点必须分清：

- **"不实例化" ≠ "不解析"**。丢弃的分支仍然要**语法正确**，模板名字查找里的非依赖部分也照样检查。只有依赖模板参数的部分才被跳过。
- **在非模板函数里，`if constexpr` 的两个分支都要能编译**。丢弃只发生在模板实例化阶段。这是最常见的误解。

### 5.3 else 里想报错：不能直接写 static_assert(false)

```cpp
else {
    static_assert(false, "不支持的类型");   // 错！模板定义时就触发，一次都实例化不了
}
```

因为 `false` 不依赖模板参数，编译器在**解析模板定义**时就能求值，直接报错。必须让条件依赖 `T`：

```cpp
else { static_assert(!sizeof(T*), "不支持的类型"); }
```

或者更清晰的通用写法：

```cpp
template <typename...> inline constexpr bool always_false_v = false;
else { static_assert(always_false_v<T>, "不支持的类型"); }
```

（C++23 的 P2593 终于允许直接写 `static_assert(false)` 了。）

### 5.4 另一个大用途：简化递归

变参模板的递归展开以前必须有一个"终止特化"，`if constexpr` 让终止条件写在函数内部：

```cpp
template <std::size_t I = 0, typename... Ts>
void print_tuple(const std::tuple<Ts...>& t) {
    if constexpr (I < sizeof...(Ts)) {
        if constexpr (I > 0) std::cout << ", ";
        std::cout << std::get<I>(t);
        print_tuple<I + 1>(t);
    }
    // 不需要写 print_tuple<sizeof...(Ts)> 的终止特化了
}
```

### 5.5 使用场景

| 场景 | 说明 |
|------|------|
| 类型分派 | 取代 tag dispatch 和大部分 `enable_if` |
| 变参包递归 | 终止条件内联，不用写特化 |
| 检测成员是否存在 | 配合 `std::void_t` 写的 trait，然后 `if constexpr (has_size_v<T>)` |
| 序列化 / 反射 | 对不同类型的字段走不同分支 |
| 平台/配置分支 | 配合 `constexpr bool kEnableLog` 直接编译掉整段代码 |

**什么时候还是要用 SFINAE / `enable_if`？** 当你要控制的是**重载决议本身**（"这个重载对某些类型压根不该参与竞争"）而不是函数体内部的分支时。`if constexpr` 改不了函数签名。C++20 的 concepts 才彻底解决这一块。

---

## 6. constexpr lambda 与 [*this] 捕获

### 6.1 constexpr lambda

C++17 起，**只要 lambda 体满足 `constexpr` 函数的要求，它的 `operator()` 隐式就是 `constexpr`**。不需要写任何关键字（也可以显式写 `[](int x) constexpr { ... }` 表明意图，写了之后不满足要求就会报错）。

```cpp
constexpr auto square = [](int x) { return x * x; };
static_assert(square(5) == 25);       // 编译期求值
```

泛型 lambda 一样可以：

```cpp
constexpr auto add = [](auto a, auto b) { return a + b; };
static_assert(add(2, 3) == 5);
static_assert(add(2.5, 0.5) == 3.0);
```

最实用的场景是**编译期生成查找表**。以前要用递归模板或者一长串宏，现在就是普通的循环：

```cpp
template <std::size_t N, typename F>
constexpr std::array<int, N> make_table(F func) {
    std::array<int, N> table{};
    for (std::size_t i = 0; i < N; ++i) table[i] = func(static_cast<int>(i));
    return table;
}

constexpr auto squares = make_table<8>([](int i) { return i * i; });
static_assert(squares[7] == 49);
// 运行期：squares 就是一段常量数据，没有任何初始化开销
```

这里其实是三个特性合力：C++14 的宽松 `constexpr`（允许循环）、C++17 的 `constexpr` lambda、C++17 的 `std::array::operator[]` 为 `constexpr`。

### 6.2 [*this] 捕获

C++14 的 lambda 捕获成员变量时，实际捕获的是 `this` **指针**：

```cpp
class Task {
    std::string name_;
public:
    auto make_callback() const {
        return [this] { return name_; };    // 存的是 this 指针
    }
};
```

只要这个闭包活得比 `Task` 对象久（存进 `std::function`、投递到线程池、放进异步回调），调用时就是**悬垂指针**——而且 `[=]` 也救不了你，`[=]` 捕获成员时同样只捕获 `this`。这是 C++ 异步代码里最常见的一类崩溃。

C++17 加了 `[*this]`，**把整个对象拷贝进闭包**：

```cpp
auto make_safe_callback() const {
    return [*this] { return name_; };    // 闭包里有一份 Task 的完整副本
}
```

代价是一次对象拷贝，换来的是生命周期上的绝对安全。

| 捕获写法 | 捕获的东西 | 对象销毁后调用 |
|---------|-----------|--------------|
| `[this]` | `this` 指针 | 未定义行为 |
| `[=]`（捕获了成员） | `this` 指针（C++20 起弃用这种隐式捕获） | 未定义行为 |
| `[*this]` | 整个对象的副本 | 安全 |

**使用场景**：任何"闭包可能比对象活得久"的地方——`std::async`、线程池任务、事件回调、协程。如果对象很大或不可拷贝，替代方案是捕获 `shared_from_this()`。

---

## 7. 代码示例

完整可运行代码：[`cpp17_template_demo.cpp`](./cpp17_template_demo.cpp.html)

```bash
g++ -std=c++17 -Wall -Wextra docs/cpp17/cpp17_template_demo.cpp -o /tmp/cpp17_template_demo
/tmp/cpp17_template_demo
```

实际输出（g++ 13.3）：

```text
===== C++17 模板与编译期编程 =====

--- 1. 折叠表达式 ---
  (... + values) 一元左折叠 sum_left(1,2,3,4)   = 10
  (values + ...) 一元右折叠 sum_right(1,2,3,4)  = 10
  减法能看出结合方向的差别：
    sub_left(1,2,3,4)  = ((1-2)-3)-4 = -8
    sub_right(1,2,3,4) = 1-(2-(3-4)) = -2
  (0 + ... + values) 二元折叠，空包也安全: sum_with_init() = 0
  concat_right("a","b") = ab<end>
  空包默认值: (... && pack) -> true , (... || pack) -> false , (... , pack) -> void()
  其他运算符的一元折叠遇到空包是编译错误，所以变参求和要用二元形式
  逗号折叠 print_all(1, "two", 3.5): 1 two 3.5
  C++11 的等价老写法（数组初始化技巧）: 1 two 3.5
  push_all(v, 10,20,30) -> v.size() = 3 , 累加 = 60
  is_one_of(3, 1,2,3,4) = true   (变参版的 == 判断)
  join("id=", 42, " ok=", true) = id=42 ok=1

--- 2. auto 非类型模板参数 ---
  C++14 要写两个参数: ConstantCpp14<int, 42>::value = 42
  C++17 只写一个:     Constant<42>::value        = 42
  同一个模板可以吃不同类型: Constant<42> 是 int, Constant<'x'> 是 char, Constant<Backend::Gpu> 是枚举
  template <auto...> 变参: ValueList<1,2,3,4>::sum() = 10
  成员指针作模板参数: get_field<&Record::id>(r)   = 7
                      get_field<&Record::name>(r) = zack
  编译期枚举分派: describe_backend<Backend::Gpu>() = 在 GPU 上执行
  注意：C++17 的非类型模板参数仍不能是浮点数、字符串字面量、类类型
        （浮点与「字面类类型」要到 C++20）

--- 3. 类模板参数推导（CTAD） ---
  Box b(42) 推导为 Box<int>，值 = 42（旧写法 42）
  std::pair p{1, "one"s} 取代 make_pair -> (1, one)
  std::tuple t{1, 2.5, 'c'} 取代 make_tuple
  std::vector v{1,2,3} -> vector<int>，size = 3
  std::lock_guard lock(m) 不用再写 <std::mutex>
  显式推导指引: Buffer(first, last) -> Buffer<int>，size = 3 , front = 5
  推导指引掰正类型: Named{"hello"} -> Named<std::string>，值 = hello
  陷阱: vector v1{5} 是 1 个元素(size=1) , vector v2(5,0) 是 5 个元素(size=5)
  陷阱: vector copy{src} 推导为 vector<int>（拷贝），不是 vector<vector<int>>
  陷阱: CTAD 只在声明变量/new 表达式时生效，写函数参数类型或返回类型时仍要写完整实参
  陷阱: C++17 的别名模板和聚合类都不支持 CTAD（聚合 CTAD 是 C++20）

--- 4. 编译期 if（if constexpr） ---
  to_text(42)        = 整数:42
  to_text(3.5)       = 浮点:3.500000
  to_text("abc"s)    = 字符串:abc
  to_text(&n)        = 指针指向:整数:7   (递归展开指针)
  C++14 老办法对比: tag dispatch -> 整数:42 , enable_if -> integral 42
    两种老办法都要写多个函数，而且 SFINAE 的条件必须严格互斥
  递归打印 tuple: (1, two, 3.5)
    if constexpr 让递归终止不再需要额外的特化或重载
  丢弃分支不会被实例化的证明：
    size_or_zero(HasSize{}) = 99
    size_or_zero(NoSize{})  = 0   (NoSize 没有 size()，但因为分支被丢弃所以能编译)
  易错点：if constexpr 的丢弃只对「依赖模板参数」的分支成立。
          非模板函数里的 if constexpr，两个分支都要能编译通过。

--- 5. constexpr lambda 与 [*this] 捕获 ---
  constexpr auto square = [](int x){ return x*x; };  square(5) = 25   (static_assert 已在编译期验证)
  apply_twice(10, [](int x){return x+3;}) = 16   (编译期完成)
  编译期查找表 make_table<8>([](int i){return i*i;}) = 0 1 4 9 16 25 36 49
    (整张表在编译期算好，运行期是常量数据，不占初始化时间)
  泛型 lambda 同样可以 constexpr: add(2,3)=5 , add(2.5,0.5)=3
  对象存活时: this 捕获: 备份任务 / *this 捕获: 备份任务
  对象销毁后: *this 捕获: 备份任务   ([*this] 拷贝了整个对象，安全)
              [this] 版本此时已经悬垂，调用是未定义行为，故不演示
  典型场景：异步回调、把 lambda 存进 std::function 或投递到线程池

全部示例结束。
```

---

## 8. 速查表

| 需求 | 写法 |
|------|------|
| 变参求和（空包安全） | `(0 + ... + values)` |
| 变参判断全真 / 任一真 | `(... && flags)` / `(... \|\| flags)` |
| 对每个参数做一件事 | `(action(args), ...)` |
| 变参流输出 | `(oss << ... << parts)` |
| 检查包里所有类型满足 trait | `static_assert((std::is_integral_v<Ts> && ...))` |
| 常量模板参数不写类型 | `template <auto V>` |
| 成员指针作模板参数 | `template <auto MemberPtr>` + `obj.*MemberPtr` |
| 类模板省略实参 | `std::pair p{1, 2.5};` |
| 自定义推导规则 | `template <...> ClassName(Args) -> ClassName<T>;` |
| 编译期类型分派 | `if constexpr (std::is_xxx_v<T>) {...} else {...}` |
| `else` 分支报错 | `static_assert(always_false_v<T>, "...")`，不能写 `false` |
| 变参递归终止 | `if constexpr (I < sizeof...(Ts))` 内联终止 |
| lambda 编译期求值 | 直接 `constexpr auto f = [](int x){...};` |
| 编译期查找表 | `constexpr auto t = make_table<N>([](int i){...});` |
| 异步回调里安全捕获成员 | `[*this]`（不要用 `[this]` 或 `[=]`） |

---

## 延伸阅读

- [C++17 总览](./cpp17_overview.md)
- [语法简化](./cpp17_syntax_tutorial.md)——结构化绑定、带初始值的 `if`
- [词汇类型](./cpp17_vocabulary_types_tutorial.md)——`std::visit` + `overloaded` 惯用法用到了折叠与 CTAD
- [cppreference: 折叠表达式](https://en.cppreference.com/w/cpp/language/fold)
- [cppreference: 类模板参数推导](https://en.cppreference.com/w/cpp/language/class_template_argument_deduction)
