# C++20 核心语言特性：指定初始化、`<=>`、constexpr 三兄弟与新属性

> 这一篇收的是四大特性之外的语言改动。它们单个看都不大，但合起来显著改变了日常写法：`<=>` 一行代替六个比较运算符，`consteval` / `constinit` 补齐了编译期计算的语义空缺，`[[no_unique_address]]` 让"空成员不占空间"从模板技巧变成一个属性。
> 配套代码：[`cpp20_core_language_demo.cpp`](./cpp20_core_language_demo.cpp.html)（已用 `g++ 13.3 -std=c++20 -Wall -Wextra` 验证通过，零警告）

## 目录

- [1. 指定初始化器](#1-指定初始化器)
- [2. 三路比较运算符 `<=>`](#2-三路比较运算符)
- [3. constexpr 的大幅放宽](#3-constexpr-的大幅放宽)
- [4. consteval 与 constinit](#4-consteval-与-constinit)
- [5. 新的标准属性](#5-新的标准属性)
- [6. using enum](#6-using-enum)
- [7. lambda 的变化](#7-lambda-的变化)
- [8. 其他小扩展](#8-其他小扩展)
- [9. 代码示例](#9-代码示例)
- [10. 速查表](#10-速查表)

---

## 1. 指定初始化器

### 1.1 要解决的问题

聚合初始化按位置写，参数一多就没法读：

```cpp
Config c{8080, 3000, false, "localhost"};   // 这四个数分别是什么？
```

C++20 允许按名字写：

```cpp
Config c{.port = 8080, .timeout_ms = 3000, .verbose = false, .host = "localhost"};
```

更有价值的是**只写关心的字段，其余走默认值**：

```cpp
struct Config {
    int         port       = 8080;
    int         timeout_ms = 3000;
    bool        verbose    = false;
    const char* host       = "localhost";
};

Config c{.port = 9090};                            // 其余三个保持默认
Config c2{.timeout_ms = 500, .host = "example.com"};
```

实测（示例第 1 节）：

```text
  Config{}                           host=localhost  port=8080   timeout=3000   verbose=false
  {.port = 9090}                     host=localhost  port=9090   timeout=3000   verbose=false
  {.port=443, .verbose=true}         host=localhost  port=443    timeout=3000   verbose=true
  {.timeout_ms=500, .host=...}       host=example.com port=8080   timeout=500    verbose=false
```

用在函数实参上，调用点自解释：

```cpp
connect({.port = 6379, .host = "redis.local"});
```

这是"具名参数"在 C++ 里最接近的实现。

### 1.2 C++20 的限制比 C 严格

指定初始化器来自 C99，但 C++20 只取了受限的一个子集。四条限制，实测报错原文：

**顺序必须与成员声明顺序一致：**

```cpp
P p{.y = 2, .x = 1};
// error: designator order for field 'P::x' does not match declaration order in 'P'
```

C 允许乱序，C++ 不允许——因为 C++ 的成员有构造和析构顺序，乱序初始化会让求值顺序变得难以推理。

**不能与位置初始化混用：**

```cpp
P p{1, .y = 2};
// error: either all initializer clauses should be designated or none of them should be
```

**不支持数组的指定初始化：**

```cpp
int a[3] = {[1] = 5};   // C 可以，C++20 不行
```

**不支持嵌套和范围语法**：`.a.b = 1`、`[0 ... 9] = 0` 都是 C 或 GNU 扩展，不是 C++20。

另外，**只能用于聚合类型**——没有用户声明的构造函数、没有私有/保护的非静态数据成员、没有虚函数、没有虚基类。

---

## 2. 三路比较运算符 `<=>`

### 2.1 一行换六个

C++17 想让类型支持全部比较，得写六个运算符：

```cpp
bool operator==(const V& a, const V& b);
bool operator!=(const V& a, const V& b);
bool operator< (const V& a, const V& b);
bool operator<=(const V& a, const V& b);
bool operator> (const V& a, const V& b);
bool operator>=(const V& a, const V& b);
```

六份几乎重复的代码，而且**极易出现 `<` 和 `==` 逻辑不一致**这种隐蔽 bug。

C++20：

```cpp
struct Version {
    int major = 0, minor = 0, patch = 0;
    auto operator<=>(const Version&) const = default;
};
```

实测这一行就得到了全部六个（示例第 2 节）：

```text
  Version{1,2,3} vs {1,3,0}:  <  true >  false == false != true <= true >= false
```

`= default` 生成的是**字典序比较**：按成员声明顺序逐个比，第一个不等的成员决定结果。

### 2.2 编译器的重写规则

`<=>` 本身返回的不是 `bool`，而是一个"比较结果"对象，和 `0` 比较才得到布尔值：

```cpp
(a <=> b) < 0     // a < b
(a <=> b) == 0    // 等价
(a <=> b) > 0     // a > b
```

写 `a < b` 时，如果没有直接的 `operator<`，编译器会**重写**成 `(a <=> b) < 0`。同理 `a > b`、`a <= b`、`a >= b`。

!!! warning "`==` 和 `!=` 不走 `<=>`"
    这是最容易搞错的一点。`==` 有**独立**的重写规则，走的是 `operator==`，不是 `<=>`。
    原因是性能：判断两个字符串相等只要先比长度，而 `<=>` 必须逐字符比到出结果。让 `==` 独立可以走快路径。
    写 `auto operator<=>(...) const = default;` 时，编译器会**同时**隐式生成默认的 `operator==`。但如果你**自定义**了 `<=>`（不是 `= default`），就必须自己再写一个 `operator==`，否则 `a == b` 编译不过。

### 2.3 三种比较类别

`<=>` 的返回类型有三种，表达的"序"的强度不同：

| 类别 | 含义 | 例子 |
|------|------|------|
| `std::strong_ordering` | 等价即相同，可互相替换 | `int`、`std::string` |
| `std::weak_ordering` | 等价但不一定相同 | 忽略大小写比较的字符串 |
| `std::partial_ordering` | 可能不可比 | 浮点数（`NaN`） |

**strong vs weak 的区别**：`"ABC"` 和 `"abc"` 在忽略大小写的比较下**等价**，但它们不是**同一个值**——把其中一个换成另一个，程序行为会变。这种"等价但不相同"就是 weak。

**partial 的必要性**：浮点数有 `NaN`，它和任何数比较都返回 false——既不小于、不等于、也不大于。三个结果不够用，需要第四种"不可比"。实测：

```text
  NaN <=> 1.0 : (<0)=false (>0)=false (==0)=false unordered=true
```

选择规则：默认用 `strong_ordering`；只有当"等价的对象在某些方面仍有区别"时用 `weak_ordering`；只有涉及浮点或确实存在不可比的情况时用 `partial_ordering`。

### 2.4 自定义 `<=>`

按字段优先级比较是最常见的需求：

```cpp
struct Employee {
    std::string name;
    int level = 0;

    // 先按 level 降序，再按 name 升序
    std::strong_ordering operator<=>(const Employee& o) const {
        if (auto c = o.level <=> level; c != 0) return c;   // o 在左侧 = 降序
        return name <=> o.name;
    }
    bool operator==(const Employee& o) const = default;      // 自定义 <=> 后必须补这个
};
```

实测排序结果：

```text
  按 level 降序 + name 升序（自定义 <=>）:
    Bob(L5) Alice(L3) Carol(L3) Dave(L1)
```

注意 `if (auto c = ...; c != 0)` 这个惯用法：`<=>` 的结果不为 0 就说明这一级已经分出胜负，直接返回；为 0 才继续比下一级。

---

## 3. constexpr 的大幅放宽

C++20 让 `constexpr` 函数里能做的事情大幅增加：

| 能力 | C++17 | C++20 |
|------|-------|-------|
| `new` / `delete` | 禁止 | 允许（有"瞬时分配"约束） |
| `std::vector` / `std::string` | 不可用 | 可用 |
| `try` / `catch` | 禁止 | 允许（但不能真的抛出） |
| 虚函数调用 | 禁止 | 允许 |
| `dynamic_cast` / `typeid` | 禁止 | 允许 |
| 改变 union 的活跃成员 | 禁止 | 允许 |

实测全部可用（示例第 3 节）：

```text
  constexpr 里用 std::vector : sum_via_vector(100) = 5050（编译期算出）
  constexpr 里用 new/delete  : raw_new_demo(5)     = 30
  constexpr 里用 try/catch   : with_try(21)        = 42
  constexpr 里的虚函数分派   : virtual_in_constexpr() = 42
  constexpr 里切换 union 成员: union_switch()      = 2.5
```

### "瞬时分配"是关键约束

`constexpr` 里 `new` 出来的内存，**必须在同一次常量求值结束前 `delete` 掉**。编译期分配的内存不能"泄漏"到运行期。

所以这样可以：

```cpp
constexpr int sum_via_vector(int n) {
    std::vector<int> v;              // 编译期分配
    for (int i = 1; i <= n; ++i) v.push_back(i);
    int s = 0;
    for (int x : v) s += x;
    return s;                        // v 在此析构，内存释放干净
}
constexpr int a = sum_via_vector(100);   // OK
```

但这样不行：

```cpp
constexpr std::vector<int> v{1, 2, 3};   // 编译错误
```

实测报错说得很清楚：

```text
error: '...' is not a constant expression because it refers to a result of 'operator new'
```

`vector` 作为 `constexpr` 变量意味着它的堆内存要活到运行期，违反了瞬时分配规则。

**实际意义**：可以用 `vector`/`string` 作为编译期计算的**中间容器**，但最终结果必须是能"落地"的东西——标量、`std::array`、聚合类型等。这已经足够让编译期计算的写法从"模板元编程"回归到"普通代码"了。

---

## 4. consteval 与 constinit

### 4.1 三个关键字的分工

`constexpr` 一直有个语义上的含糊：它表示"**可以**在编译期求值"，但不保证真的会。C++20 补了两个更精确的关键字：

| 关键字 | 用于 | 含义 |
|--------|------|------|
| `constexpr` | 函数/变量 | **可以**编译期求值；函数在参数非常量时退化为运行期调用 |
| `consteval` | 函数 | **必须**编译期求值；否则编译错误（也叫"立即函数"） |
| `constinit` | 变量 | **必须**编译期完成初始化；但变量本身**可变**、不是 const |

### 4.2 consteval：强制编译期

```cpp
consteval int must_be_compile_time(int x) { return x * x; }
constexpr int maybe_compile_time(int x) { return x * x; }

int runtime_x = 9;
maybe_compile_time(runtime_x);   // OK，退化为运行期调用
must_be_compile_time(runtime_x); // 编译错误
```

实测报错：

```text
error: 'runtime_x' is not a constant expression
```

**用途**：确保某个计算绝不泄漏到运行期。典型场景是编译期校验的工厂函数——比如一个 `consteval` 的格式串解析器，保证格式错误在编译期就被发现，且解析代码一行都不进最终二进制。

### 4.3 constinit：杜绝静态初始化顺序灾难

"静态初始化顺序灾难"（static initialization order fiasco）是 C++ 的经典陷阱：不同翻译单元里的全局对象，初始化顺序未定义。A 的构造函数用到了 B，而 B 还没构造，就是未定义行为。

`constinit` 保证变量在**程序启动之前**就已经有值（静态初始化，写死在二进制的数据段里），不参与运行期的动态初始化：

```cpp
constexpr int compute_seed() { return 7 * 13; }
constinit int g_seed = compute_seed();     // 编译期初始化
```

关键区别是**它不是 const**：

```text
  g_seed 初值 = 91（编译期完成初始化）
  g_seed 可以改 = 100（这点和 constexpr 不同）
```

| | 编译期初始化 | 运行期可修改 |
|---|---|---|
| `const int x = f();` | 不保证 | 否 |
| `constexpr int x = f();` | 保证 | 否 |
| `constinit int x = f();` | 保证 | **是** |

所以 `constinit` 填的是"我要一个可变的全局变量，但它的初值必须编译期确定"这个空缺。

---

## 5. 新的标准属性

### 5.1 `[[no_unique_address]]`：空成员不占空间

C++ 规定空类的 `sizeof` 至少是 1（保证不同对象有不同地址）。这导致把空的分配器/比较器/删除器作为**成员**时会白白浪费空间（还有对齐填充）。

标准库过去的解决办法是**私有继承空基类**（EBO，empty base optimization）——一个纯粹为了省空间的丑陋技巧。C++20 给了正规方案：

```cpp
struct WithoutAttr { Empty e; int v; };
struct WithAttr    { [[no_unique_address]] Empty e; int v; };
```

实测（示例第 4 节）：

```text
    sizeof(Empty)        = 1（空类至少占 1 字节）
    sizeof(WithoutAttr)  = 8（1 字节成员 + 3 字节填充 + 4 字节 int）
    sizeof(WithAttr)     = 4（空成员被折叠掉了）

    容器场景（Alloc 是空的无状态分配器）：
      sizeof(MyVectorOld<int, std::allocator<int>>) = 24
      sizeof(MyVectorNew<int, std::allocator<int>>) = 16
```

自己写容器、包装器、策略类时，把可能为空的策略成员标上这个属性，是零成本的收益。

!!! note "它是"允许"而不是"要求""
    标准说编译器**可以**让这个成员不占独立地址，不是必须。实践中主流编译器都做了。另外 MSVC 因 ABI 兼容原因用的是 `[[msvc::no_unique_address]]`。

### 5.2 `[[likely]]` / `[[unlikely]]`

给编译器的分支概率提示，影响代码布局（把热路径的指令排在一起，减少分支预测失败和指令缓存未命中）：

```cpp
if (x > 0) [[likely]] {
    return 1;
} else if (x == 0) [[unlikely]] {
    return 0;
}
```

注意语法：属性标注在**语句**上，写在条件之后、语句块之前。

**它不改变语义**——标错了只是慢一点，不会出错。但也别滥用：现代 CPU 的分支预测器通常比人的直觉准得多，只在有 profile 数据支撑时才标。真正适合的场景是错误处理分支（`[[unlikely]]`）和已知的快路径。

### 5.3 `[[nodiscard("原因")]]`

C++17 的 `[[nodiscard]]` 只能标记，C++20 允许附带说明：

```cpp
[[nodiscard("忽略返回值会导致资源泄漏")]] int* acquire();
```

实测警告：

```text
warning: ignoring return value of 'int* acquire()', declared with attribute 'nodiscard':
         '忽略返回值会导致资源泄漏' [-Wunused-result]
```

原因字符串直接出现在警告里，比让人去翻文档强得多。

---

## 6. using enum

`enum class` 解决了枚举项污染外层作用域的问题，代价是到处都要写 `Color::`。在 `switch` 里尤其啰嗦：

```cpp
switch (c) {
    case Color::Red:    return "Red";
    case Color::Green:  return "Green";
    case Color::Blue:   return "Blue";
    case Color::Yellow: return "Yellow";
}
```

C++20：

```cpp
switch (c) {
    using enum Color;           // 把所有枚举项引入当前作用域
    case Red:    return "Red";
    case Green:  return "Green";
    case Blue:   return "Blue";
    case Yellow: return "Yellow";
}
```

也可以只引入单个：

```cpp
using Color::Red;
using Color::Yellow;
return c == Red || c == Yellow;
```

**关键在于作用域可控**：`using enum` 写在 `switch` 的复合语句里，就只在这个 `switch` 内生效，不会污染外层。这正是它比"干脆用非限定 enum"更安全的地方——你在需要的地方临时打开，用完就关。

---

## 7. lambda 的变化

### 7.1 `[*this]` 其实是 C++17

不少资料把 `[*this]`（按值捕获整个对象）列在 C++20 下，这是**错的**——它是 C++17 的特性（P0018R3）。本系列在 [C++17 模板篇](../cpp17/cpp17_template_tutorial.md) 已经讲过。

实测对比（示例第 6 节）：

```text
  改 w.value=99 之后：
    [=, this] 捕获（存的是 this 指针）-> 99
    [*this]   捕获（存的是对象副本）  -> 10
```

### 7.2 C++20 真正的 lambda 改动

**一、模板 lambda（显式模板参数列表）**

C++14 的泛型 lambda 用 `auto` 参数，但拿不到类型本身。C++20 可以：

```cpp
auto first_of = []<typename T>(const std::vector<T>& v) -> T {
    return v.empty() ? T{} : v.front();
};

auto count_args = []<typename... Ts>(Ts&&... ts) { return sizeof...(ts); };
```

这在需要 `T{}`、`sizeof(T)` 或约束参数包时是刚需。

**二、无状态 lambda 可默认构造、可赋值**

```cpp
auto cmp = [](int a, int b) { return a > b; };
std::set<int, decltype(cmp)> s;      // C++17 里必须把 cmp 实例传进构造函数
```

C++17 里无捕获 lambda 的闭包类没有默认构造函数，所以只能写 `std::set<int, decltype(cmp)> s(cmp);`。C++20 起可以直接当模板参数用。

**三、初始化捕获里展开参数包**

```cpp
auto make_sum = [](auto... args) {
    return [... xs = args] { return (xs + ... + 0); };
};
make_sum(1, 2, 3, 4)();    // 10
```

C++17 里要把参数包按值捕获进嵌套 lambda，只能先打包成 `tuple` 再 `apply`。

**四、`[=]` 隐式捕获 `this` 被弃用**

```cpp
struct W {
    int value = 1;
    auto f() { return [=] { return value; }; }   // C++20 起警告
};
```

实测：

```text
warning: implicit capture of 'this' via '[=]' is deprecated in C++20 [-Wdeprecated]
```

`[=]` 看起来是"全部按值捕获"，实际上 `value` 是通过**捕获 `this` 指针**间接访问的。对象销毁后闭包就悬垂了，而字面意思完全看不出来。C++20 要求显式写 `[=, this]`（明确是指针）或 `[*this]`（真的按值拷贝对象）。

---

## 8. 其他小扩展

### `char8_t`：一个破坏性改动

C++20 给 UTF-8 引入了独立类型 `char8_t`，`u8"..."` 字面量的类型从 `const char*` 变成了 `const char8_t*`。

**这会破坏现有代码**：

```cpp
std::cout << u8"你好";     // C++17 可以，C++20 编译失败
const char* p = u8"abc";   // C++17 可以，C++20 编译失败
```

理由是类型安全——`char` 的编码是平台相关的，`char8_t` 明确表示 UTF-8。代价是 `std::cout` 至今没有 `char8_t` 的重载，输出得 `reinterpret_cast`。迁移时要留意。

### 聚合类型的括号初始化

```cpp
struct Agg { int a; double b; };
Agg a2(3, 4.5);      // C++20 起允许（以前只能用花括号）
```

看起来只是语法糖，实际意义在于**`make_unique` / `emplace_back` 内部用的是 `T(args...)`**，以前对聚合类型完全不 work：

```cpp
auto p = std::make_unique<Agg>(5, 6.5);   // C++17 编译失败，C++20 可以
```

这解决了一个长期的痛点。

### `explicit(bool)`：条件性 explicit

```cpp
template <typename T>
struct Wrapper {
    explicit(!std::is_convertible_v<T, int>) Wrapper(T v) : value(v) {}
    T value;
};
```

`T` 能隐式转成 `int` 时构造函数是隐式的，否则是 `explicit` 的。标准库用它把 `pair`/`tuple`/`optional` 里一大堆"explicit 版 + 非 explicit 版"的重载对合并成了一个。

### 范围 for 带初始化语句

```cpp
for (std::vector<int> tmp{1, 2, 3}; int x : tmp) { ... }
```

`tmp` 的作用域限制在循环内。这也是"对函数返回的临时容器做范围 for"这个经典悬垂陷阱的解法：

```cpp
for (auto v = get_vector(); const auto& x : v) { ... }   // 安全
for (const auto& x : get_vector().items()) { ... }        // C++20 之前的悬垂陷阱
```

### 位域的默认成员初始值

```cpp
struct Flags {
    unsigned ready : 1 = 1;
    unsigned error : 1 = 0;
    unsigned count : 6 = 12;
};
```

### 其余零碎

- `constexpr` 上下文中可以用 `dynamic_cast` / `typeid`
- `typename` 在更多位置可省略
- 结构化绑定可以加 `static` / `thread_local`，**也能被 lambda 捕获**（C++17 技术上禁止，是个缺陷，C++20 修正）
- `new` 表达式可推导数组长度：`new int[]{1, 2, 3}`

---

## 9. 代码示例

完整可运行代码见 [`cpp20_core_language_demo.cpp`](./cpp20_core_language_demo.cpp.html)：

```bash
g++ -std=c++20 -Wall -Wextra cpp20_core_language_demo.cpp -o demo && ./demo
```

示例包含 7 个小节：指定初始化器及其四条限制、`<=>` 的三种比较类别与自定义、`constexpr` 五项新能力、`consteval`/`constinit` 对比、`[[no_unique_address]]` 的 sizeof 实测、`using enum`、lambda 的四项改动、其他小扩展。

---

## 10. 速查表

**指定初始化器**

```cpp
Config c{.port = 9090, .verbose = true};    // 顺序须同声明顺序，不能与位置初始化混用
connect({.port = 6379, .host = "redis"});   // 用在实参上
```

**三路比较**

```cpp
auto operator<=>(const T&) const = default;   // 一行得到全部 6 个运算符 + ==

std::strong_ordering    // 等价即相同
std::weak_ordering      // 等价但不相同
std::partial_ordering   // 可能不可比（NaN）

if (auto c = a.x <=> b.x; c != 0) return c;   // 多级比较惯用法
```

**编译期三兄弟**

| | 编译期求值 | 可变 | 参数非常量时 |
|---|---|---|---|
| `constexpr` 函数 | 可以 | — | 退化为运行期调用 |
| `consteval` 函数 | 必须 | — | 编译错误 |
| `constexpr` 变量 | 必须 | 否 | — |
| `constinit` 变量 | 必须 | **是** | — |

**新属性**

```cpp
[[no_unique_address]] Alloc alloc;              // 空成员不占空间
if (cond) [[likely]] { ... }                    // 分支提示（标在语句上）
[[nodiscard("原因")]] int* acquire();           // 带说明的 nodiscard
```

**lambda**

```cpp
[]<typename T>(std::vector<T>& v) { ... }       // 模板 lambda
[... xs = args] { return (xs + ... + 0); }      // 初始化捕获展开包
[=, this]  /  [*this]                           // [=] 隐式捕获 this 已弃用
std::set<int, decltype(cmp)> s;                 // 无状态 lambda 可默认构造
```

**常见坑**

| 坑 | 后果 | 对策 |
|----|------|------|
| 自定义 `<=>` 后没写 `operator==` | `a == b` 编译失败 | 补 `bool operator==(...) const = default;` |
| 以为 `==` 会走 `<=>` | 行为不符预期 | `==` 有独立重写规则 |
| `constexpr std::vector<int> v{...}` | 编译错误 | 只能当中间容器，结果要能"落地" |
| 把运行期变量传给 `consteval` 函数 | 编译错误 | 改用 `constexpr` |
| 指定初始化器乱序 | 编译错误 | 按成员声明顺序写 |
| `std::cout << u8"..."` | C++20 编译失败 | `reinterpret_cast<const char*>` |
| `[=]` 捕获成员变量 | 弃用警告 + 悬垂风险 | 写 `[=, this]` 或 `[*this]` |

**与其他 C++20 特性的关系**

- `<=>` 对应[概念](./cpp20_concepts_tutorial.md) `std::three_way_comparable`，标准库容器和 [`std::ranges`](./cpp20_ranges_tutorial.md) 广泛使用
- `constexpr` 放宽让[编译期字符串处理](./cpp20_format_chrono_tutorial.md)成为可能
- `[*this]` 属于 C++17，见 [C++17 模板篇](../cpp17/cpp17_template_tutorial.md)
