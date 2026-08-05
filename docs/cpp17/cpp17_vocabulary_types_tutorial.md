# C++17 词汇类型：string_view、optional、variant、any

> "词汇类型（vocabulary type）"指的是那些应该出现在**接口签名**里、让不同库之间能互相说话的通用类型。C++17 一口气补齐了四个长期只能靠 Boost 或自己造轮子的空缺，它们改变的是你**设计函数签名**的方式。
> 配套代码：[`cpp17_vocabulary_types_demo.cpp`](./cpp17_vocabulary_types_demo.cpp.html)（已用 `g++ 13.3 -std=c++17 -Wall -Wextra` 验证通过，零警告；内含全局 `operator new` 计数器，堆分配次数是实测值）

## 目录

- [1. 概述](#1-概述)
- [2. std::string_view](#2-stdstring_view)
- [3. std::optional](#3-stdoptional)
- [4. std::variant](#4-stdvariant)
- [5. std::any](#5-stdany)
- [6. 四者怎么选](#6-四者怎么选)
- [7. 代码示例](#7-代码示例)
- [8. 速查表](#8-速查表)

---

## 1. 概述

| 类型 | 一句话 | 解决的问题 | 堆分配 |
|------|--------|-----------|-------|
| `string_view` | 只读的字符串视图 | 传字符串参数时的多余拷贝 | 从不 |
| `optional<T>` | 可能没有值的 T | "查不到"如何表达 | 从不 |
| `variant<Ts...>` | 类型安全的 union | "是 A 或 B 或 C 之一"如何表达 | 从不 |
| `any` | 能装任意类型的盒子 | 完全动态的类型 | 大对象会分配 |

前三个都**不做堆分配**，这是它们能被广泛用在接口上的前提。四个类型都在 `<string_view>` / `<optional>` / `<variant>` / `<any>` 里。

---

## 2. std::string_view

### 2.1 要解决的问题

一个只读取字符串内容的函数，参数该写成什么？C++14 的三个选项都不理想：

| 参数类型 | 问题 |
|---------|------|
| `const std::string&` | 传 `const char*` 或字符串字面量时会**构造一个临时 `string`**，可能触发堆分配 |
| `const char*` | 丢了长度信息，每次都要 `strlen`；不能传含 `\0` 的数据；`std::string` 要 `.c_str()` |
| 模板 | 要放进头文件，编译变慢，还得约束类型 |

第一个的代价是实测可见的：

```
用 const char* 调用：
  const std::string& 版本 -> 堆分配 1 次（构造了临时 string）
  string_view      版本 -> 堆分配 0 次
```

### 2.2 原理

`std::string_view` 就是**一个指针加一个长度**，仅此而已：

```cpp
class string_view {
    const char* data_;
    size_t      size_;
};
```

实测 `sizeof(std::string_view) == 16`，而 `sizeof(std::string) == 32`。它**不拥有**所指的内存，拷贝一个 `string_view` 只是拷贝 16 字节，永远不分配。

它提供了 `std::string` 的绝大部分只读接口：`size()`、`empty()`、`find()`、`substr()`、`compare()`、`front()`、`back()`、迭代器、`operator[]`。另外多了两个 `string` 没有的：

```cpp
sv.remove_prefix(n);   // 把起点往后挪 n 个字符
sv.remove_suffix(n);   // 把长度减少 n
```

这两个是 O(1) 的纯指针运算，所以 `trim` 这类操作可以做到完全零拷贝：

```cpp
std::string_view trim(std::string_view text) {
    while (!text.empty() && text.front() == ' ') text.remove_prefix(1);
    while (!text.empty() && text.back()  == ' ') text.remove_suffix(1);
    return text;
}
```

`substr` 也是 O(1)（`string::substr` 是 O(n) 且可能分配）：

```
取一段 27 字节的子串（超过 SSO 的 15 字节）：
  string::substr      -> 堆分配 1 次
  string_view::substr -> 堆分配 0 次（只是挪指针）
```

### 2.3 三个必须记住的陷阱

**陷阱一：悬垂。** 这是 `string_view` 唯一的、但很致命的风险。

```cpp
std::string_view bad1 = std::string{"temp"};      // 临时 string 语句结束就没了
std::string_view bad2 = obj.name() + "!";         // 右边是临时对象，同样悬垂

std::string_view get_name() {                     // 返回值悬垂
    std::string local = compute();
    return local;
}
```

**经验规则：`string_view` 只适合做函数参数和短命的局部变量。不要做类成员，不要做返回值，不要存进容器长期持有**——除非你能完全确定被指向的字符串活得更久。

**陷阱二：不保证以 `\0` 结尾。**

`string_view` 只是"某段内存的一个窗口"，窗口右边可能还有别的内容：

```cpp
std::string log = "2024-05-01T12:30:45 ERROR disk full";
auto prefix = std::string_view{log}.substr(0, 10);   // "2024-05-01"
// prefix.data() 指向 log 的开头，后面紧跟着 "T12:30:45 ..."

printf("%s", prefix.data());   // 会一路打印到 log 结尾！
fopen(prefix.data(), "r");     // 同样的问题
```

所以 `string_view` **没有 `c_str()`**——这是故意的。要传给 C API 必须先做一次拷贝：`std::string{prefix}.c_str()`。

**陷阱三：只读。** 不能通过 `string_view` 修改内容（`data()` 返回 `const char*`）。想要可写的视图，C++20 有 `std::span<char>`。

### 2.4 使用场景

| 场景 | 说明 |
|------|------|
| 只读字符串参数 | 把 `const std::string&` 换成 `std::string_view`，调用侧传什么都不拷贝 |
| 解析器 / 分词器 | 所有的 token 都是原串上的视图，全程零拷贝 |
| 查表的 key | 配合[异构查找](../cpp14/cpp14_stdlib_tutorial.md)避免构造临时 string |
| 日志、格式化 | 只需读内容，不需要拥有 |

**什么时候不要用？** 函数需要**保存**这个字符串时（存进成员、放进容器、异步使用），应该老老实实收 `std::string`（按值 + `std::move`）。`string_view` 表达的语义是"我只在调用期间看一眼"。

---

## 3. std::optional

### 3.1 要解决的问题

"这个函数可能没有结果"在 C++14 里有三种表达方式，全都不好：

```cpp
// 方式一：返回特殊值
int find_index(const std::vector<int>& v, int target);   // 找不到返回 -1
// 问题：调用者可能忘了检查；而且如果 -1 本身是合法结果呢？

// 方式二：bool 返回 + 输出参数
bool find_index(const std::vector<int>& v, int target, size_t& out);
// 问题：变量必须提前声明，不能是 const，也不能用于不可默认构造的类型

// 方式三：返回指针
const Value* find(Key k);
// 问题：调用者搞不清这个指针要不要 delete，也无法返回按值计算的结果
```

三种方式的共同问题：**"可能没有值"这件事没有写在类型里**，只存在于文档和注释中。

### 3.2 原理

`std::optional<T>` 在自己内部留一块**足够放下 T 的对齐存储**，外加一个 `bool` 标志：

```cpp
template <typename T>
class optional {
    alignas(T) unsigned char storage_[sizeof(T)];
    bool has_value_;
};
```

所以它**从不做堆分配**，`sizeof(std::optional<int>) == 8`（4 字节 int + 1 字节 bool + 3 字节对齐填充）。代价是 `optional<大对象>` 本身也很大。

有值时，`T` 被就地构造在 `storage_` 里；`reset()` 会调用析构函数。

### 3.3 用法

```cpp
std::optional<int> parse_port(std::string_view text);

// 返回值
return 8080;              // 隐式构造成有值的 optional
return std::nullopt;      // 空
return {};                // 空

// 判断
if (opt)                  { ... }       // 最常用
if (opt.has_value())      { ... }       // 等价，更显式

// 取值——四种方式，选择取决于"空了怎么办"
*opt                      // 不检查，空则未定义行为（确定非空时用，最快）
opt.value()               // 空则抛 std::bad_optional_access
opt.value_or(80)          // 空则返回默认值（最常用）
opt->member               // 等价于 (*opt).member

// 修改
opt.emplace(args...);     // 就地构造，不产生临时对象
opt.reset();              // 变空，析构原有的值
opt = std::nullopt;       // 同上
```

和[带初始值的 `if`](./cpp17_syntax_tutorial.md#3-带初始值设定项的-if--switch) 是绝配：

```cpp
if (const auto idx = find_index(data, 30); idx.has_value()) {
    use(*idx);
}
```

### 3.4 一个重要用途：延迟初始化的成员

某些类没有默认构造函数（比如需要在运行期才知道参数的连接对象），却又要做别人的成员。C++14 只能用 `unique_ptr`（多一次堆分配）或者 `aligned_storage` + placement new（自己管生命周期）。

```cpp
class Service {
    std::optional<Connection> conn_;   // 先空着，不需要 Connection 可默认构造
public:
    void start(std::string host, int port) {
        conn_.emplace(std::move(host), port);   // 就地构造，无堆分配
    }
};
```

### 3.5 四个陷阱

**陷阱一：`optional<bool>` 有三态。** 空、`true`、`false`。`if (opt)` 判的是"有没有值"而**不是值本身**——一个空的和一个装着 `false` 的，`if (opt)` 结果不同，但你想问的可能是后者。要写 `if (opt && *opt)`。同理 `optional<T*>` 也很容易混淆。

**陷阱二：不支持 `optional<T&>`。** 标准委员会至今没能就引用语义达成一致。要"可选的引用"，用 `optional<std::reference_wrapper<T>>` 或者干脆用指针（`T*` 本身就能表达"可能没有"）。

**陷阱三：不省空间。** `optional<T>` 至少是 `sizeof(T) + 1` 并向上对齐。存大对象时要考虑这一点。

**陷阱四：C++17 没有链式操作。** `and_then` / `transform` / `or_else` 是 C++23 才加的。C++17 里连续的可失败操作只能一层层 `if` 下去。

### 3.6 使用场景

| 场景 | 例子 |
|------|------|
| 可能失败的查找 | `optional<size_t> find_index(...)` |
| 解析函数 | `optional<int> parse_port(string_view)` |
| 可选的配置项 | `optional<string> proxy_url` —— "没设置"和"设成空串"是两回事 |
| 延迟初始化的成员 | `optional<Connection>` |
| 可选的函数参数 | `void draw(Shape s, optional<Color> override = std::nullopt)` |

---

## 4. std::variant

### 4.1 要解决的问题

"这个值是 A、B、C 三者之一"在 C++14 里只能用 `union` 或继承，两条路都不好走：

**裸 `union`**：不知道当前装的是哪个成员（要自己额外存一个 tag），不能装有构造/析构函数的类型（`std::string` 就不行），取错成员是未定义行为。

**基类 + 虚函数**：需要堆分配和指针，丢失值语义，而且"加一个新操作"要改所有派生类。

### 4.2 原理

`std::variant<Ts...>` 是一个**带标签的联合体（tagged union）**：一块能装下最大候选类型的对齐存储，加一个记录"当前是第几个类型"的下标。

```
sizeof(variant<char,int,double>) = 16 字节 = 最大成员(8) + 下标标签 + 对齐
```

**不做堆分配**，所有内容都在 variant 自己身上，可以按值拷贝、放进容器、直接返回。

### 4.3 三种取值方式

```cpp
std::variant<int, std::string> v = 42;

v.index()                          // 0，当前是第几个候选类型
std::holds_alternative<int>(v)     // true

std::get<int>(v)                   // 42；类型不符抛 std::bad_variant_access
std::get<0>(v)                     // 按下标取，候选类型重复时只能这么取

if (int* p = std::get_if<int>(&v)) // 类型不符返回 nullptr，不抛异常
    use(*p);
```

### 4.4 std::visit 与 overloaded 惯用法

`std::get_if` 一个个试很啰嗦，而且**漏掉一个类型编译器不会提醒**。`std::visit` 才是 variant 的正确用法：它要求你提供的可调用对象能处理**所有**候选类型，漏一个就编译报错。

问题是"一个能处理所有类型的可调用对象"不好写。标准做法是 **overloaded 惯用法**——把若干个 lambda 合成一个多重载的函数对象：

```cpp
template <typename... Ts>
struct overloaded : Ts... { using Ts::operator()...; };      // C++17 的 using 包展开
template <typename... Ts>
overloaded(Ts...) -> overloaded<Ts...>;                       // C++17 的推导指引
```

这七行代码同时用到了 C++17 的两个特性（[using 声明的包展开](./cpp17_syntax_tutorial.md#65-using-声明的包展开)和[类模板参数推导](./cpp17_template_tutorial.md#4-类模板参数推导ctad)）。用起来：

```cpp
using JsonValue = std::variant<std::nullptr_t, bool, double, std::string>;

std::string describe(const JsonValue& value) {
    return std::visit(overloaded{
        [](std::nullptr_t)       { return std::string{"null"}; },
        [](bool b)               { return std::string{b ? "bool:true" : "bool:false"}; },
        [](double d)             { return "number:" + std::to_string(d); },
        [](const std::string& s) { return "string:" + s; },
    }, value);
}
```

**注意所有分支的返回类型必须一致**（这里都是 `std::string`），否则编译报错。

`std::visit` 也支持同时访问多个 variant（多重分派），这是虚函数做不到的。

### 4.5 三个典型模式

**模式一：错误处理。** 比异常轻量，比错误码类型安全：

```cpp
struct ParseError { std::string message; size_t position; };
using ParseResult = std::variant<int, ParseError>;

ParseResult parse_int(std::string_view text);
```

（这就是 C++23 `std::expected` 的雏形。）

**模式二：状态机。** 每个状态可以带自己的数据，全部在栈上：

```cpp
struct Idle {};
struct Connecting { int attempt; };
struct Connected  { std::string session_id; };
struct Failed     { std::string reason; };
using State = std::variant<Idle, Connecting, Connected, Failed>;
```

比"一个枚举 + 一堆可能没用的成员"干净得多——`Connecting` 的 `attempt` 只在连接中状态下存在。

**模式三：递归数据结构**（JSON、表达式树）。注意 variant 不能直接包含自己，要通过 `unique_ptr` 或 `std::vector` 间接引用。

### 4.6 variant 还是虚函数？

| | `std::variant` | 基类 + 虚函数 |
|---|---------------|--------------|
| 候选类型集合 | **封闭**，编译期完全已知 | **开放**，第三方可扩展 |
| 内存 | 栈上，无分配 | 堆分配 + 指针 |
| 语义 | 值语义，可拷贝可比较 | 引用语义 |
| 加一个新**类型** | 改 variant 定义 + 所有 visit（编译器会逐个报错） | 加一个派生类即可 |
| 加一个新**操作** | 写一个新的 visitor 即可 | 改基类 + 所有派生类 |
| 漏处理某个类型 | **编译期报错** | 运行期才发现 |

判断依据：**类型集合固定就用 variant，需要让第三方扩展就用虚函数**。变化频繁的一侧决定选择——这就是经典的"表达式问题"。

### 4.7 陷阱

- **重复的候选类型**：`variant<int, int>` 只能用 `std::get<0>` / `std::get<1>` 下标访问。
- **`valueless_by_exception`**：候选类型的构造函数在赋值途中抛异常时，variant 可能进入这个"什么都没装"的状态。正常情况下不会发生，但访问它会抛异常。
- **构造时的重载决议曾经很诡异**：`variant<int, bool> v = "hi";` 一度会选中 `bool`（因为 `const char*` 能隐式转 `bool`）。这个坑已被后期的缺陷报告修正。
- **`std::visit` 的所有分支返回类型必须相同**。

---

## 5. std::any

### 5.1 原理

`std::any` 用**类型擦除**装任意类型：内部存一个指向"具体类型操作表"的指针（怎么拷贝、怎么析构、`typeid` 是什么）加上值本身。

实现通常带**小对象优化（SBO）**：足够小的类型直接放在 `any` 内部，大的才上堆。实测：

```
sizeof(std::any) = 16 字节
std::any small = 42;    -> 堆分配 0 次（走了 SBO）
std::any big = Big{};   -> 堆分配 1 次（128 字节装不下）
```

SBO 的具体门槛是实现细节，标准只要求"足够小且可平凡移动的类型"尽量不分配。

### 5.2 用法

```cpp
std::any value = 42;
value.type();               // typeid(int)
value.has_value();          // true
value.reset();              // 清空

// 三种 any_cast
std::any_cast<int>(value);          // 返回副本，类型不符抛 std::bad_any_cast
std::any_cast<int&>(value);         // 返回引用，避免拷贝
std::any_cast<int>(&value);         // 返回 int*，类型不符返回 nullptr（不抛异常）
```

**指针形式是最安全的**，因为不需要 try/catch 就能试探类型。

### 5.3 使用场景与警告

典型用法是**异构容器**：

```cpp
std::map<std::string, std::any> config;
config["host"]  = std::string{"127.0.0.1"};
config["port"]  = 8080;
config["debug"] = true;
```

但取值端很难看——只能一个个 `if` 试：

```cpp
if (const auto* s = std::any_cast<std::string>(&raw))      { ... }
else if (const auto* i = std::any_cast<int>(&raw))         { ... }
else if (const auto* b = std::any_cast<bool>(&raw))        { ... }
```

**建议：能用 `variant` 就别用 `any`。** 只有当类型集合真的**无法在编译期枚举**时，`any` 才是对的选择：

| 适合 any | 说明 |
|---------|------|
| 插件系统 | 宿主不知道插件会传什么类型 |
| 脚本语言绑定 | 类型在运行期才确定 |
| 框架的用户数据槽 | 框架自己不理解这份数据，只负责保管 |

对比三种"能装不同东西"的方案：

| | 记录类型？ | 类型集合 | 分配 | 取值安全性 |
|---|---------|---------|------|-----------|
| `void*` | 否 | 任意 | 自己管 | 取错就是 UB，还要自己管生命周期 |
| `variant` | 是（下标） | 封闭 | 无 | `visit` 可穷尽检查 |
| `any` | 是（`typeid`） | 开放 | 大对象会分配 | 取错抛异常或返回 nullptr |

---

## 6. 四者怎么选

一张决策表：

| 你想表达 | 用什么 |
|---------|-------|
| "我只读这段字符串，不拥有它" | `string_view` |
| "可能有一个 T，也可能没有" | `optional<T>` |
| "是 A、B、C 中的某一个"（集合固定） | `variant<A,B,C>` |
| "是任意类型"（集合不固定） | `any` |
| "成功返回 T，失败返回错误信息" | `variant<T, Error>`（C++23 用 `expected`） |
| "可能有，且需要拥有" | `optional<T>` 或 `unique_ptr<T>`（大对象用后者） |
| "可能有，不需要拥有" | `T*`（裸指针天然表达"可能为空"） |

**共同的设计价值**：这些类型让"可能没有"、"是几种之一"从注释里的约定变成了**编译器能检查的类型信息**。函数签名 `std::optional<int> parse(std::string_view)` 一眼就说清了输入是只读字符串、输出可能失败，不用看一行文档。

---

## 7. 代码示例

完整可运行代码：[`cpp17_vocabulary_types_demo.cpp`](./cpp17_vocabulary_types_demo.cpp.html)

```bash
g++ -std=c++17 -Wall -Wextra docs/cpp17/cpp17_vocabulary_types_demo.cpp -o /tmp/cpp17_vocab
/tmp/cpp17_vocab
```

实际输出（g++ 13.3，堆分配次数由全局 `operator new` 计数器实测）：

```text
===== C++17 词汇类型 =====

--- 1. std::string_view ---
  sizeof(std::string_view) = 16 字节（一个指针 + 一个长度），sizeof(std::string) = 32 字节
  用 const char* 调用：
    const std::string& 版本 -> 元音 14 个，堆分配 1 次（构造了临时 string）
    string_view      版本 -> 元音 14 个，堆分配 0 次
  取一段 27 字节的子串（超过 SSO 的 15 字节）：
    string::substr      -> "ERROR disk full on /dev/sda"，堆分配 1 次
    string_view::substr -> "ERROR disk full on /dev/sda"，堆分配 0 次（只是挪指针）
  分词 "id,name,score,rank,city" -> 5 段，共 4 次堆分配（只有装结果的 vector 分配了，每段子串都是零拷贝）：[id][name][score][rank][city]
  trim("   hello   ") = [hello]   (remove_prefix / remove_suffix 只改指针和长度)
  陷阱一：悬垂视图
    std::string_view bad = std::string{"temp"};  // 临时 string 立刻销毁
    std::string_view bad = obj.name() + "!";     // 同理，右边是临时对象
    规则：string_view 只适合做「函数参数」和「短命的局部变量」，不要做类成员或返回值
  陷阱二：不保证以 '\0' 结尾
    prefix = [2024-05-01] , prefix.data() 指向的是原串中间，后面还有内容
    直接把 prefix.data() 传给 printf("%s") 或 fopen 会读过头，必须先 std::string{prefix}
    实测：std::string{prefix}.c_str() = 2024-05-01
  陷阱三：string_view 没有 c_str()，也不能修改所指内容
  典型场景：只读的字符串参数、解析器、分词、配置项查找

--- 2. std::optional ---
  sizeof(std::optional<int>) = 8 字节 = sizeof(int) + 一个 bool 标志 + 对齐填充（无堆分配）
  老写法一（返回 -1）: find_index_old(data, 99) = -1   <- 调用者可能忘了判断，而且 -1 有时是合法值
  老写法二（bool + 出参）: 返回 false   <- 变量要提前声明，不能是 const
  find_index(data, 30) -> 找到，下标 2
  find_index(data, 99) -> 没找到（optional 为空，转 bool 为 false）
  取值方式：
    *port                    = 8080        （不检查，空则 UB）
    port.value()             = 8080        （空则抛 std::bad_optional_access）
    bad.value_or(80)         = 80          （空则用默认值，最常用）
    port.has_value()         = true      （或者直接 if (port)）
    bad.value() 抛出异常: bad optional access
  emplace 就地构造（不产生临时对象）：
    构造前 conn.has_value() = false
    Connection 构造: db.internal:5432
    emplace 后 conn->host = db.internal:5432
    reset() 后 conn.has_value() = false
  延迟初始化: Connection 没有默认构造函数，但 optional<Connection> 可以先空着，之后再 emplace
  陷阱：
    optional<bool> 有三态（空 / true / false），if (opt) 判的是「有没有值」而不是值本身
    不支持 optional<T&>（引用），要存引用得用 optional<reference_wrapper<T>> 或指针
    optional 不做堆分配，所以 optional<大对象> 本身就很大
    C++17 没有 and_then / transform（那是 C++23），链式处理要自己写
  典型场景：可能失败的查找、可选的配置项、延迟初始化的成员、解析函数的返回值

--- 3. std::variant ---
  sizeof(variant<char,int,double>) = 16 字节 = 最大成员 + 一个下标标签（无堆分配）
  v = 42 后 v.index() = 0（第 0 个候选类型）
    std::holds_alternative<int>(v) = true
    std::get<int>(v) = 42（类型不符会抛异常）
    std::get_if<int>(&v) 返回非空指针，值 = 42（不抛异常）
  赋值切换类型后 v.index() = 1 , 值 = 现在装的是字符串
    此时 std::get<int>(v) 抛出: std::get: wrong index for variant
  std::visit + overloaded 惯用法（穷尽处理所有候选类型）：
    null
    bool:true
    number:3.140000
    string:hello
    好处：漏写任何一个候选类型，编译期就报错（不像 switch 漏 case 那样静默）
  用 variant 表达「成功或失败」：
    parse_int("1234") -> 成功: 1234
    parse_int("12a4") -> 失败: 非法字符 @ 2
    parse_int("") -> 失败: 输入为空 @ 0
  状态机（每个状态带自己的数据，全部在栈上）：
    空闲
    连接中(第 2 次)
    已连接(sess-8f3a)
    失败(超时)
  与「基类指针 + 虚函数」的对比：
    variant  : 候选类型封闭（编译期已知），无堆分配，可值语义拷贝，漏处理会编译报错
    虚函数   : 候选类型开放（可后续扩展），需要堆分配 + 指针，加新操作要改所有类
    选择依据：类型集合固定就用 variant，需要第三方扩展就用虚函数
  陷阱：
    variant<int, bool> v = "hi";  // 曾经会诡异地选中 bool（指针转 bool），C++17 后期的缺陷报告已修正
    重复的候选类型（variant<int,int>）只能用下标 std::get<0> 访问
    候选类型的构造函数抛异常时，variant 可能进入 valueless_by_exception 状态
    当前 machine.valueless_by_exception() = false

--- 4. std::any ---
  sizeof(std::any) = 16 字节。小对象可能存在内部缓冲区（SBO），大对象走堆分配
  std::any small = 42;      -> 堆分配 0 次（走了 SBO）
  std::any big = Big{};     -> 堆分配 1 次（128 字节装不下，只能上堆）
  注意：SBO 是实现细节，标准只保证「足够小且可平凡拷贝的类型」尽量不分配
  value = 42 , type().name() = i
    std::any_cast<int>(value) = 42
  重新赋值后 type() == typeid(std::string) 为 true , 值 = 改存字符串
  三种 any_cast：
    any_cast<T>(a)   -> 返回副本，类型不符抛 std::bad_any_cast
    any_cast<T&>(a)  -> 返回引用，避免拷贝
    any_cast<T*>(&a) -> 返回指针，类型不符返回 nullptr（不抛异常）
    指针形式取值成功: 改存字符串
    以错误类型取值返回 nullptr（不抛异常）
    值形式取错类型抛出: bad any_cast
  reset() 后 has_value() = false
  典型场景——异构配置表：
    debug = true (bool)
    host = 127.0.0.1 (string)
    port = 8080 (int)
    timeout = 2.5 (double)
  三者的区别：
    void*   : 不记类型，取错类型是未定义行为，还要自己管生命周期
    variant : 候选类型「封闭」，编译期已知，无堆分配，visit 可穷尽检查
    any     : 候选类型「开放」，任意类型都能装，代价是每次取值都要猜类型
  建议：能用 variant 就别用 any。any 的取值端只能一个个 if 试，既啰嗦又容易漏
  真正适合 any 的场合：插件系统、脚本绑定、框架里传递「框架自己不理解」的用户数据

全部示例结束。
```

---

## 8. 速查表

| 需求 | 写法 |
|------|------|
| 只读字符串参数 | `void f(std::string_view s)` |
| 零拷贝取子串 | `sv.substr(pos, n)` |
| 零拷贝去首尾 | `sv.remove_prefix(n)` / `sv.remove_suffix(n)` |
| string_view 转 string | `std::string{sv}` |
| 传给 C API | 必须先 `std::string{sv}.c_str()`（sv 没有 c_str） |
| 表示"可能没有值" | `std::optional<T>` |
| 返回空 | `return std::nullopt;` 或 `return {};` |
| 取值带默认 | `opt.value_or(fallback)` |
| 取值带检查 | `opt.value()`（空则抛 `bad_optional_access`） |
| 就地构造 | `opt.emplace(args...)` |
| 表示"几种类型之一" | `std::variant<A, B, C>` |
| 判断当前类型 | `std::holds_alternative<A>(v)` / `v.index()` |
| 安全取值 | `if (A* p = std::get_if<A>(&v))` |
| 穷尽处理所有类型 | `std::visit(overloaded{...}, v)` |
| overloaded 惯用法 | `struct overloaded : Ts... { using Ts::operator()...; };` + 推导指引 |
| 表示"任意类型" | `std::any` |
| 安全取值 | `if (auto* p = std::any_cast<T>(&a))` |
| 查类型 | `a.type() == typeid(T)` |

---

## 延伸阅读

- [C++17 总览](./cpp17_overview.md)
- [语法简化](./cpp17_syntax_tutorial.md)——`optional` 与带初始值 `if` 的配合
- [模板与编译期编程](./cpp17_template_tutorial.md)——overloaded 惯用法用到的 CTAD
- [标准库其他新特性](./cpp17_stdlib_tutorial.md)
- [cppreference: std::variant](https://en.cppreference.com/w/cpp/utility/variant)
