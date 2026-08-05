# C++14 新特性总览

> C++14 是一个 minor 版本，没有 C++11 那样的重量级新特性，主要在给 C++11 打补丁——把「明明能做到却漏了」的地方补齐，为使用者带来极大方便，也让这门语言对新手更友好。
> 本篇是 C++14 系列教程的地图：逐条索引全部语言特性与标准库特性，每条给一句话原理、最小示例和深入阅读入口。

## 目录

- [1. C++14 是什么](#1-c14-是什么)
- [2. 新的语言特性](#2-新的语言特性)
- [3. 新的标准库特性](#3-新的标准库特性)
- [4. 编译器支持与编译选项](#4-编译器支持与编译选项)
- [5. 从 C++11 迁移的替换清单](#5-从-c11-迁移的替换清单)
- [6. 学习路径建议](#6-学习路径建议)
- [7. 全特性速查索引](#7-全特性速查索引)

---

## 本系列文档

| 文档 | 覆盖内容 |
|------|---------|
| **本篇** | 总览、索引、迁移清单、学习路径 |
| [泛型 lambda 与类型推导](./cpp14_lambda_and_deduction_tutorial.md) | 泛型 lambda、初始化捕获、函数返回类型推导、`decltype(auto)` |
| [放松的 constexpr 与变量模板](./cpp14_constexpr_and_variable_template_tutorial.md) | 放松的 `constexpr` 限制、`constexpr` 成员函数不再隐式 `const`、变量模板 |
| [字面量与聚合初始化](./cpp14_literals_and_init_tutorial.md) | 二进制字面量、数字分位符、聚合类成员初始化、标准库 UDL、`[[deprecated]]` |
| [标准库新特性](./cpp14_stdlib_tutorial.md) | `make_unique`、`_t` 别名、异构查找、`get<T>`、`shared_timed_mutex`、`integer_sequence`、小设施与弃用清单 |

每篇都配一个**可独立编译运行**的示例文件，全部用 `g++ 13.3 -std=c++14 -Wall -Wextra` 验证过，零警告。

---

## 1. C++14 是什么

### 1.1 时间线

C++14 的正式编号是 **ISO/IEC 14882:2014**，2014 年 8 月 18 日投票通过、12 月 15 日发布。开发期间的代号是 **C++1y**（延续 C++0x 的命名玩笑，这次只差了一年就对上了）。

| 年份 | 事件 |
|------|------|
| 2011 | C++11 发布，距上一个实质版本 13 年 |
| 2012 | 委员会决定改用「**火车模型**」：每三年发一版，到点发车，没做完的特性等下一班 |
| 2014 | **C++14**，第一趟准点发车的「小修版本」 |
| 2017 / 2020 | C++17（中修）、C++20（第二次大版本） |

火车模型是理解 C++14 的钥匙。C++11 拖了 13 年，原因之一就是「等某个大特性做完」。改成定期发布后，**没做完的东西宁可撤下也不拖延**——C++14 原本计划里的 `std::optional`、`std::dynarray`、运行期定长数组全被撤到 TS 或下一版。所以 C++14 显得单薄，不是因为没人干活，而是因为发车规则变了。

### 1.2 设计目标

C++14 的定位在标准文档和委员会讨论里表述得很一致：**Complete C++11**（把 C++11 做完整）。具体分成三类工作：

| 目标 | 体现 |
|------|------|
| **补漏** | `make_unique`（有 `make_shared` 却漏了它）、`_t` 别名（有别名模板却没用它简化 traits） |
| **解除自我限制** | `constexpr` 的单 `return` 限制、聚合类不能有 NSDMI、lambda 参数不能是 `auto` |
| **让「以前做不到」变成能做** | 移动捕获、`decltype(auto)` 透明转发、异构查找 |

前两类是「方便」，第三类才是真的新能力。翻译成一句话：**C++11 给了新工具，C++14 让这些工具真的好用。**

一个具体的例子能说明这种「补完」的性质：C++11 引入了默认成员初始化器（NSDMI），也引入了统一初始化，但又规定「有 NSDMI 的类不是聚合类型」——两个新特性互相打架。C++14 只是删掉了这条限制。整个 C++14 里有大量这样「删一句话」式的改动。

### 1.3 破坏性改动

C++14 的兼容性极好，但有几处值得知道：

| 改动 | 说明 | 应对 |
|------|------|------|
| **`constexpr` 成员函数不再隐式 `const`**（N3598） | C++11 里 `constexpr int get() { return x; }` 隐式带 `const`，C++14 不带。在 `const` 对象上调用会编译失败 | 该 `const` 的地方显式写 `const`，两个标准下语义一致 |
| **`std::gets` 被移除** | C++11 就弃用了（它无法防缓冲区溢出） | 用 `std::fgets` 或 `std::getline` |
| **带大小的释放函数**（N3778） | 新增 `operator delete(void*, std::size_t)` 重载并优先选用 | 自定义 `operator delete` 时**必须同时提供带大小的版本**，否则释放走不到你的实现 |
| `auto x{1}` 的推导（N3922） | 从 `initializer_list<int>` 改成 `int` | 这是缺陷修复，GCC/Clang **回溯应用到 `-std=c++11`**。别写 `auto x{...}`，想要单值写 `auto x = 1` |
| `std::random_shuffle` 弃用 | 随机源实现定义、不可复现、非线程安全 | 换 `std::shuffle` + `<random>` 引擎 |

第三条最容易踩。配套示例 [`cpp14_stdlib_demo.cpp`](./cpp14_stdlib_demo.cpp.html) 里替换全局 `operator new`/`delete` 做分配计数，就必须把 `operator delete(void*, std::size_t)` 一起定义。

---

## 2. 新的语言特性

下面 10 条是 C++14 的语言层改动。每条给**一句话原理 + 最小示例 + 深入链接**。

### 2.1 泛型的 lambda

**是什么**：lambda 的参数可以写 `auto`。

**原理一句话**：闭包类的 `operator()` 从普通成员函数变成**成员函数模板**，每个 `auto` 是一个独立的隐式模板参数，推导规则与按值模板参数完全相同。

```cpp
auto add = [](auto a, auto b) { return a + b; };
add(1, 2);                              // int
add(std::string("cpp"), "14");          // std::string

// 一个比较器服务所有容器 —— C++11 只能手写带成员模板的类
auto by_size = [](const auto& a, const auto& b) { return a.size() < b.size(); };
std::sort(words.begin(), words.end(), by_size);
std::sort(rows.begin(),  rows.end(),  by_size);
```

它还让**递归 lambda** 摆脱了 `std::function` 的堆分配：`[](auto&& self, int n) -> long long { ... self(self, n - 1) ... }`。

深入：[泛型 lambda 与类型推导 · 第 2 节](./cpp14_lambda_and_deduction_tutorial.md)

### 2.2 Lambda 捕获部分中使用表达式

**是什么**：初始化捕获（generalized lambda capture），`[name = expr]` 直接在闭包类里声明一个成员并用 `expr` 初始化。

**为什么重要**：这不是便利，是**新能力**。C++11 的按值捕获走拷贝构造，所以 `unique_ptr`、`thread`、`promise` 这类只可移动的类型**根本进不了闭包**。

```cpp
auto payload = std::make_unique<std::string>("data");
// auto f = [payload] { ... };                  // C++11：编译错误，unique_ptr 不可拷贝
auto f = [p = std::move(payload)] { return *p; };   // C++14：OK，实测拷贝 0 次、移动 1 次

auto quota   = [half = compute() / 2] { return half; };   // 捕获算出来的值
auto ticket  = [n = 0]() mutable { return ++n; };         // 带私有状态的可调用对象
auto bump    = [&r = session.retries] { r += 1; };        // 引用一个成员
```

工程上最重要的用途是**在成员函数里避免捕获 `this`**：`[=]` 捕获的是 `this` 指针而非成员副本，闭包活得比对象久就是悬垂访问；写 `[ep = endpoint_, r = retries_]` 才是安全的。

深入：[泛型 lambda 与类型推导 · 第 3 节](./cpp14_lambda_and_deduction_tutorial.md)

### 2.3 函数返回类型推导

**是什么**：返回类型直接写 `auto`，编译器从 `return` 语句反推。

```cpp
// C++11：返回类型依赖参数时，表达式要写两遍
template <typename A, typename B>
auto sum(A a, B b) -> decltype(a + b) { return a + b; }

// C++14
template <typename A, typename B>
auto sum(A a, B b) { return a + b; }
```

规则：多个 `return` 必须推出**完全相同**的类型；没有 `return` 推成 `void`；递归合法，前提是递归调用之前已有一个 `return` 定下类型。

三条限制要记住：**不能用于虚函数**、**调用前必须看到定义**（所以不适合公开 API 的头文件声明）、**不参与 SFINAE**（推导返回类型要实例化函数体，体内错误是硬错误）。做类型探测仍要用 C++11 的尾置 `-> decltype(...)`。

注意 `auto` 走模板推导规则，会**剥掉引用**：想返回引用要写 `auto&` 或 `decltype(auto)`。

深入：[泛型 lambda 与类型推导 · 第 4 节](./cpp14_lambda_and_deduction_tutorial.md)

### 2.4 另一种类型推断：decltype(auto)

**是什么**：像 `auto` 一样从初始化式推导，但用 **`decltype` 的规则**——保留引用与 cv 限定。

**为什么需要它**：C++ 有两套推导规则，`auto` 一律剥引用（要「副本」），`decltype` 保留一切（要「原样」）。写透明转发层时必须要「原样」。

```cpp
// 核心用例：返回类型和被包装函数完全一致的包装器
template <typename F, typename... Args>
decltype(auto) transparent(F&& f, Args&&... args)
{
    return std::forward<F>(f)(std::forward<Args>(args)...);
}
// 被包装函数返回 int& → 包装器也返回 int&（用 auto 写就退化成 int，引用丢了）

int g = 0;
decltype(auto) a() { return  g;  }   // int   —— 未加括号的 id-expression
decltype(auto) b() { return (g); }   // int&  —— 加了括号是左值表达式
```

**括号有语义**是它最大的坑：`return (local);` 会返回指向局部变量的引用，直接悬垂。另外 `decltype(auto)` 必须独占整个声明类型，`decltype(auto)&` 是非法的。

深入：[泛型 lambda 与类型推导 · 第 5 节](./cpp14_lambda_and_deduction_tutorial.md)

### 2.5 放松的 constexpr 函数限制

**是什么**：`constexpr` 函数体可以写局部变量、`if`/`switch`、所有循环，并就地修改本次求值中创建的对象。

**C++11 有多紧**：函数体只能是**一条 `return` 语句**，于是循环写成递归、分支写成三目、需要循环变量就得额外造一个辅助函数。

```cpp
// C++11
constexpr long long factorial(int n) { return n <= 1 ? 1 : n * factorial(n - 1); }

// C++14：就是普通函数
constexpr long long factorial(int n)
{
    long long result = 1;
    for (int i = 2; i <= n; ++i) { result *= i; }
    return result;
}
```

这不只是好看。**递归在编译期有硬性深度上限**，实测 g++ 13.3 默认 `-fconstexpr-depth=512`：`static_assert(rec(2000) == ...)` 编译失败并刷屏展开轨迹，而循环版轻松通过。

C++14 仍不允许：未初始化的局部变量（C++20 放开）、`try`/`catch`（C++20）、`new`/`delete` 与 `std::string`/`std::vector`（C++20）、`static` 局部变量与 `goto`（C++23）。

一并要知道的破坏性改动：**`constexpr` 非静态成员函数不再隐式 `const`**（N3598），这让「编译期可用的修改器」成为可能。

深入：[放松的 constexpr 与变量模板 · 第 2、3 节](./cpp14_constexpr_and_variable_template_tutorial.md)

### 2.6 变量模板

**是什么**：变量也能有模板，和函数模板、类模板并列。

```cpp
template <typename T>
constexpr T pi = T(3.1415926535897932385L);

pi<float>;        // 3.14159274
pi<double>;       // 3.141592653589793
pi<long double>;  // 3.1415926535897932385
```

C++11 只能用函数模板（`pi_fn<double>()`，多一对括号且不是变量）或类模板静态成员（`PiHolder<double>::value`，要写类外定义且带 `::value` 噪音）模拟。

**最重要的用途**是给 traits 写 `_v` 简写。C++14 标准库只提供了 `_t`（类型别名），`_v` 要到 C++17，但自己写一行就有了：

```cpp
template <typename T> constexpr bool is_integral_v = std::is_integral<T>::value;
static_assert(is_integral_v<int>, "");   // 不用再写 ::value
```

变量模板可以特化（当「类型 → 常量」映射表用），可以带非类型参数，也可以是非 `constexpr` 的（此时每个实例化各有一份存储）。

深入：[放松的 constexpr 与变量模板 · 第 5 节](./cpp14_constexpr_and_variable_template_tutorial.md)

### 2.7 聚合类成员初始化

**是什么**：有默认成员初始化器（NSDMI）的类**仍然是聚合类型**，可以用 `{}` 聚合初始化。

C++11 里这两个特性互相排斥，只能二选一。C++14 删掉了这条限制：

```cpp
struct Config
{
    std::string host       = "127.0.0.1";
    int         port       = 8080;
    bool        tls        = false;
    int         timeout_ms = 3000;
};

Config c1{};                            // 全部默认
Config c2{"10.0.0.1"};                  // 只改第一个，其余走 NSDMI
Config c3{"10.0.0.1", 9090, true};
```

同样的代码在 `-std=c++11` 下报 `error: no matching function for call to ‘Config::Config(<brace-enclosed initializer list>)’`。

**这是本篇里工程价值最大的语言特性**：「带默认值的配置结构体」从此不用写构造函数。相比手写构造函数 + 默认参数，它的默认值只写一遍（加字段只改一处），而且**聚合初始化禁止窄化转换**（`Config{"h", 8080.5}` 是编译错误，构造函数默认参数会静默截断）。

C++14 里破坏聚合性的四种情况：用户提供的构造函数、非 public 的非静态数据成员、虚函数、有基类（C++17 放宽了最后一条）。跳过中间字段要等 C++20 的指派初始化器 `Config{.port = 9090}`。

深入：[字面量与聚合初始化 · 第 4 节](./cpp14_literals_and_init_tutorial.md)

### 2.8 二进制字面量：0b 或 0B 前缀

**是什么**：整数字面量的第四种进制前缀，纯词法特性，生成的代码与其他进制毫无差别。

```cpp
constexpr std::uint8_t kModeMask   = 0b0000'0111;   // 低 3 位
constexpr std::uint8_t kFlagEnable = 0b0010'0000;   // 第 5 位
static_assert(0b1010'0001 == 0241 && 0b1010'0001 == 0xA1, "四种进制同一个值");
```

十六进制的问题是**一个字符盖住四个位**：`0x18` 到底是「第 3、4 位」还是「第 4、5 位」要算一下，`0b0001'1000` 一眼可见。掩码之间有没有重叠、有没有漏位，用 `0b` 写法扫一眼就能看出来。

分界线：**关心单个位就用 `0b`，关心整个数值就用 `0x`**（`0xDEAD'BEEF` 比 32 位二进制好读得多）。

注意 C++ 没有二进制**输出**，要打印得用 `std::bitset<N>(v).to_string()` 或 C++20 的 `std::format("{:b}", v)`。

深入：[字面量与聚合初始化 · 第 2 节](./cpp14_literals_and_init_tutorial.md)

### 2.9 数字分位符

**是什么**：数字字面量里可以插单引号，编译器在词法阶段丢弃，不影响数值和类型。

```cpp
int    a = 1'234'567'890;
auto   b = 0xDEAD'BEEF;
auto   c = 0b1100'0011'1010'0101;
double d = 3.141'592'653'589'793;
double e = 1'000e1'0;                 // 指数部分也能分组
```

**为什么用单引号而不是下划线**：`_` 已经被用户定义字面量占用，`1_000` 会与 `operator"" _000` 二义。欧洲排版传统里 `'` 本来就是千分位符号。

唯一规则是**必须夹在两个数字之间**，实测的三种非法写法：`0x'FF`（`digit separator after base indicator`）、`1.'5`（`digit separator adjacent to decimal point`）、`1'000'`（不能结尾）。

这是整个 C++14 里**收益/成本比最高**的特性：零学习成本、零运行期代价，直接消灭「数零」这个动作。建议在代码规范里写死：四位以上的数字字面量一律加分位符。

深入：[字面量与聚合初始化 · 第 3 节](./cpp14_literals_and_init_tutorial.md)

### 2.10 deprecated 属性

**是什么**：`[[deprecated]]` 和 `[[deprecated("原因")]]`，标准化「这个 API 已弃用」，取代 `__attribute__((deprecated))` / `__declspec(deprecated)` 方言。

```cpp
[[deprecated("请改用 encode_v2(data, options)")]] std::string encode_v1(const std::string&);
[[deprecated]] typedef int LegacyHandle;
struct [[deprecated("请改用 NewCfg")]] LegacyCfg { int v = 1; };
namespace [[deprecated("将在 3.0 移除")]] legacy_api { /* 一次覆盖整个命名空间 */ }
```

语义：声明本身不产生诊断，**使用**时产生。GCC/Clang 走 `-Wdeprecated-declarations`（默认开启）。

**消息里一定要写替代方案**，否则使用者只知道「不该用」不知道「该用什么」，警告最终会被全局关掉。实测 g++ 13.3 对类、typedef、变量、函数、命名空间都能正确报出，但对**枚举项报 `attribute ignored`**（标准允许，GCC 未实现）。

迁移路径：`[[deprecated]]` → 下个版本 `= delete` → 再下个版本删除。

深入：[字面量与聚合初始化 · 第 6 节](./cpp14_literals_and_init_tutorial.md)

### 2.11 清单之外的语言改动

| 改动 | 一句话 |
|------|--------|
| **带大小的释放函数**（N3778） | 新增 `operator delete(void*, std::size_t)`，分配器可少存一份元数据。自定义 `operator delete` 时**必须一起提供** |
| **允许合并/省略内存分配**（N3664） | 明确允许编译器合并甚至删掉 `new` 表达式的分配，为优化器松绑 |
| `constexpr` 成员函数不再隐式 `const`（N3598） | 见 [2.5](#25-放松的-constexpr-函数限制)，唯一需要留意的破坏性改动 |
| 上下文转换的措辞澄清（N3323） | `if (x)` 之类语境里「转成 `bool`」的规则表述更精确 |
| `auto x{1}` 推导修正（N3922） | 推成 `int` 而非 `initializer_list<int>`，被 GCC/Clang 回溯到 C++11 |

---

## 3. 新的标准库特性

### 3.1 共享的互斥体和锁：std::shared_timed_mutex

**是什么**：读写锁。允许任意多个共享持有者（读者），或恰好一个独占持有者（写者）。

```cpp
class Registry
{
    mutable std::shared_timed_mutex     mutex_;      // const 成员函数里加锁 → mutable
    std::map<std::string, std::string>  data_;
public:
    std::string get(const std::string& k) const
    {
        std::shared_lock<std::shared_timed_mutex> lock(mutex_);   // 共享
        ...
    }
    void set(const std::string& k, std::string v)
    {
        std::unique_lock<std::shared_timed_mutex> lock(mutex_);   // 独占
        ...
    }
};
```

实测（每次读内部 sleep 40ms，4 个读线程并发）：读写锁总耗时 **40ms**，普通 `mutex` **161ms**。

三个必须知道的点：**C++14 只有带超时的 `shared_timed_mutex`**（不带超时的 `shared_mutex` 是 C++17）；**临界区很短时它比普通 `mutex` 更慢**（要维护读者计数）；**读锁无法升级为写锁**（必须先解锁、再加独占锁、再重新检查）。

深入：[标准库新特性 · 第 6 节](./cpp14_stdlib_tutorial.md)

### 3.2 元函数的别名

**是什么**：`<type_traits>` 里每个有 `::type` 的元函数都有了 `_t` 简写。

```cpp
// C++11
typename std::remove_reference<typename std::remove_cv<T>::type>::type
typename std::enable_if<std::is_integral<T>::value, T>::type

// C++14
std::remove_reference_t<std::remove_cv_t<T>>
std::enable_if_t<std::is_integral<T>::value, T>
```

实现只是一行别名模板：`template <typename T> using remove_reference_t = typename remove_reference<T>::type;`

规律：**凡是有 `::type` 的都有 `_t`**。`_v`（对应 `::value`）是 C++17 的，C++14 里用[变量模板](#26-变量模板)自己补一行即可。

深入：[标准库新特性 · 第 3 节](./cpp14_stdlib_tutorial.md)

### 3.3 关联容器中的异构查找

**是什么**：有序容器的查找函数接受「任意能与键比较的类型」，只要比较器声明自己是**透明的**（有 `is_transparent` 成员类型）。

```cpp
std::map<std::string, int, std::less<>> m;   // 注意是 std::less<> 而非 std::less<std::string>
m.find("a-very-long-lookup-key");            // 不构造临时 std::string
```

实测（键长 22 字节，超过 SSO）：普通 `map` 的 `find(const char*)` 有 **1 次堆分配**（构造临时 `std::string`），加了 `std::less<>` 后 **0 次**。

覆盖范围很具体：C++14 只支持**有序容器**（`map`/`set`/`multimap`/`multiset`）的 `find`/`count`/`lower_bound`/`upper_bound`/`equal_range`。`unordered_*` 要到 C++20，`erase`/`extract` 要到 C++23，`operator[]`/`at` 至今不支持。

**建议写进代码规范：以 `std::string` 为键的有序容器一律用 `std::less<>`。** 它没有任何代价，却顺手关掉了一类隐藏分配。

深入：[标准库新特性 · 第 4 节](./cpp14_stdlib_tutorial.md)

### 3.4 标准自定义字面量

**是什么**：C++11 引入了 UDL 机制，但标准库自己一个都没用。C++14 补上三组。

| 头文件 | 后缀 | 结果 |
|--------|------|------|
| `<string>` | `s` | `std::string` |
| `<chrono>` | `h` `min` `s` `ms` `us` `ns` | 对应的 `duration` |
| `<complex>` | `i` `if` `il` | `complex<double/float/long double>` |

```cpp
using namespace std::literals;

auto text    = "hello"s;              // std::string，不是 const char*
auto timeout = 250ms;                 // 对比 std::chrono::milliseconds(250)
auto span    = 2h + 30min;            // 单位换算在编译期完成，结果是 minutes(150)
auto z       = 1.0 + 2.0i;            // std::complex<double>

std::this_thread::sleep_for(250ms);   // 单位错误由类型系统拦住
```

`"..."s` 的三个具体好处：拼接不用先构造（`"a"s + "b" + "c"`，而 `"a" + "b"` 是指针相加）、能正确处理嵌入的 `'\0'`（`"ab\0cd"s.size()` 是 5，`const char*` 只看到 2）、重载决议更准。

命名规则：**标准占用了所有不以下划线开头的后缀**，用户代码必须写 `_km` 这种形式。

深入：[字面量与聚合初始化 · 第 5 节](./cpp14_literals_and_init_tutorial.md) · [用户自定义字面量专题](../misc/user_defined_literals_tutorial.md)

### 3.5 通过类型寻址多元组

**是什么**：`std::get<T>(tuple)` 用类型当索引，而不是数字。

```cpp
struct UserId { long value; };
struct UserName { std::string value; };
using Record = std::tuple<UserId, UserName, LoginCount>;

std::get<0>(rec).value;          // C++11：数字索引，改字段顺序就全得改
std::get<UserName>(rec).value;   // C++14：与顺序无关
```

**硬性限制：该类型在元组里必须恰好出现一次**，否则编译错误（`std::tuple<int, int>` 用不了）。所以它只适合「每个字段一个强类型」的设计。C++14 同时给 `std::pair` 加了这个重载。

真正的价值是**抗重构**：数字索引把字段位置硬编码进每个调用点，调顺序后可能类型仍兼容、编译通过、运行时出错。

深入：[标准库新特性 · 第 5 节](./cpp14_stdlib_tutorial.md)

### 3.6 较小的标准库特性

**`std::make_unique`** —— C++11 有 `make_shared` 却漏了它，委员会承认是疏漏。

```cpp
auto w = std::make_unique<Widget>(1, "alpha");
auto a = std::make_unique<int[]>(5);    // 元素值初始化为 0（new int[5] 不会）
```

关键认识：**它不省堆分配**（实测 `unique_ptr<W>(new W)` 和 `make_unique<W>()` 都是 1 次），赢的是**异常安全**——`f(unique_ptr<A>(new A), unique_ptr<B>(new B))` 在 C++14 及之前有实参求值交错造成的泄漏窗口。顺带的收益是「代码里不出现裸 `new`」这条规则终于可行。

对比：`shared_ptr<W>(new W)` 是 **2 次**分配（对象 + 控制块），`make_shared<W>()` 是 **1 次**（合并）。但 `make_shared` 合并的内存要等所有 `weak_ptr` 都消失才能归还。

**`std::is_final`** —— 判断类是否标了 `final`。

其余小设施（详见 [标准库新特性 · 第 8 节](./cpp14_stdlib_tutorial.md)）：

| 设施 | 作用 |
|------|------|
| `std::exchange` | 写入新值并返回旧值；移动构造里重置源对象的标准写法 |
| `std::integer_sequence` / `index_sequence` | 标准化的编译期索引包，催生了 C++17 的 `std::apply` |
| `std::quoted` | 带引号的字符串 I/O，含空格和转义也能正确往返 |
| `std::cbegin` / `cend` / `crbegin` / `crend` / `rbegin` / `rend` | 自由函数形式，**裸数组也能用** |
| `std::make_reverse_iterator` | 免写一长串 `reverse_iterator<...>` |
| `std::is_null_pointer` | 是否 `std::nullptr_t` |
| 四迭代器版 `equal` / `mismatch` / `is_permutation` | 显式给两个区间，长度不同不会读越界。**新代码一律用这个** |
| `std::less<>` 等透明比较器 | 异构查找的钥匙 |
| 大量 `constexpr` 化 | `<array>`、`<complex>`、`<utility>`、迭代器 |
| `std::result_of` 变 SFINAE 友好 | 推导失败不再是硬错误 |

**弃用清单**：`std::random_shuffle`（用 `std::shuffle`）、`std::auto_ptr`、`bind1st`/`bind2nd`/`ptr_fun`/`mem_fun`（用 lambda）；`std::gets` 直接移除。

**被撤下的**：`std::optional`、`std::dynarray`、运行期定长数组、`string_view`（当时叫 `string_ref`）原本都在 C++14 计划里，最终推迟到 TS 或 C++17。

---

## 4. 编译器支持与编译选项

### 4.1 编译器支持情况

| 编译器 | 完整支持 C++14 的版本 | 备注 |
|--------|---------------------|------|
| GCC | 5（2015） | 4.9 已支持绝大部分语言特性 |
| Clang | 3.4（2014） | 语言特性最早完成 |
| MSVC | VS 2017 | VS 2015 部分支持（缺放松的 `constexpr`、变量模板） |
| ICC | 17.0 | —— |

各编译器的默认标准在变：**GCC 6 起默认 `-std=gnu++14`**，GCC 11 起默认 `-std=gnu++17`。不要依赖默认值，构建脚本里显式写。

C++14 的支持普及度极高——今天几乎不存在「支持 C++11 但不支持 C++14」的工具链。**如果你的项目还锁在 `-std=c++11`，升到 `-std=c++14` 通常是零成本的**（唯一要检查的是 [1.3](#13-破坏性改动) 里那几条）。

### 4.2 常用编译选项

```bash
g++ -std=c++14 -Wall -Wextra demo.cpp -o demo             # 基础组合
g++ -std=c++14 -pthread stdlib_demo.cpp                    # 用到 <thread>/<shared_mutex> 必须加
g++ -std=c++14 -fconstexpr-depth=4096 ...                  # 递归式 constexpr 撞上限时
g++ -std=c++14 -fconstexpr-loop-limit=1000000 ...          # 编译期循环次数上限
g++ -std=c++14 -Winvalid-constexpr ...                     # 标了 constexpr 却不可能编译期求值
g++ -std=c++14 -Wdeprecated-declarations ...               # 抓弃用设施（默认已开）
g++ -std=c++14 -Werror=deprecated-declarations ...         # 迁移末期强制清理
g++ -std=c++14 -fsized-deallocation ...                    # 带大小的释放函数（C++14 默认开）
g++ -std=c++14 -Wmissing-field-initializers ...            # 聚合初始化漏字段（-Wextra 已含）
g++ -std=c++14 -ftime-report ...                           # 编译期计算拖慢构建时定位
```

本系列所有 demo 都用 `g++ 13.3 -std=c++14 -Wall -Wextra` 验证过（标准库篇额外加 `-pthread`），目标是零警告。

本仓库的 `cpp14/compile_flags.txt` 里就是 `-std=c++14`，clangd 会读它来做补全和诊断。

---

## 5. 从 C++11 迁移的替换清单

这张表可以当代码审查的检查项用。

| C++11 写法 | C++14 替代 | 收益 |
|-----------|-----------|------|
| `std::unique_ptr<T>(new T(args))` | `std::make_unique<T>(args)` | 异常安全，不写裸 `new` |
| 自己实现的 `make_unique` | 标准的 | 删掉自己的 |
| `typename std::X<T>::type` | `std::X_t<T>` | 少写 `typename` 和 `::type` |
| `typename std::enable_if<C, T>::type` | `std::enable_if_t<C, T>` | 同上 |
| 自己写的 `_t` 别名 | 标准的 | 删掉自己的 |
| 手写带成员模板的仿函数类 | 泛型 lambda `[](auto& a)` | 逻辑写在使用点 |
| 每个容器一个 lambda | 一个 `[](const auto& a, const auto& b)` | 一个对象服务所有容器 |
| `std::function` 实现递归 lambda | `[](auto&& self, ...) -> R` | 无堆分配，可内联 |
| 先建局部变量再 `[copy]` 捕获 | `[name = expr]` | 不污染外层作用域 |
| `shared_ptr` 包装只为进闭包 | `[p = std::move(p)]` | 去掉不必要的引用计数 |
| 成员函数里 `[=]` 捕获 | `[m = member_]` | **不捕获 `this`，消除悬垂风险** |
| 尾置返回类型 `-> decltype(a + b)` | `auto f(...)` | 表达式只写一遍 |
| 手写 `-> decltype(f(args...))` 转发 | `decltype(auto)` | 精确转发返回类型 |
| 递归 + 三目实现的 `constexpr` | 循环 + `if` | 可读，且不撞 `-fconstexpr-depth` |
| 只为携带循环变量的 `constexpr` 辅助函数 | 直接写循环 | 少一个函数 |
| `template <typename T> constexpr T pi_fn()` | `template <typename T> constexpr T pi = ...` | 是变量不是函数 |
| `PiHolder<T>::value` 式类模板常量 | 变量模板 | 少一个类、少一个类外定义 |
| 手写构造函数 + 默认参数的配置类 | 聚合 + NSDMI | 默认值只写一遍，且禁止窄化 |
| `0x18` 表示位掩码 | `0b0001'1000` | 位布局可见 |
| `1000000` | `1'000'000` | 不用数零 |
| `std::chrono::milliseconds(250)` | `250ms` | 短且不易错 |
| `std::string("x") + "y"` | `"x"s + "y"` | 少一次显式构造 |
| 注释里写「已废弃」 | `[[deprecated("改用 X")]]` | 编译器帮你提醒 |
| `__attribute__((deprecated))` | `[[deprecated]]` | 可移植 |
| `std::map<std::string, V>` | `std::map<std::string, V, std::less<>>` | **消除查找时的临时对象与堆分配** |
| `std::get<0>(tuple)` | `std::get<FieldType>(tuple)` | 抗重构 |
| 读多写少场景用 `std::mutex` | `shared_timed_mutex` + `shared_lock` | 并发读真正并行（实测 161ms → 40ms） |
| 手写 `index_sequence` | `std::index_sequence` | 标准化，且编译器内建更快 |
| `tmp = a; a = b; b = tmp;` | `b = std::exchange(a, b)` 式写法 | 一步完成 |
| `std::equal(a.begin(), a.end(), b.begin())` | 四迭代器版 | **不会读越界** |
| `std::random_shuffle(...)` | `std::shuffle(..., engine)` | 随机质量可控、可复现 |
| 成员函数写法 `c.begin()` 用于裸数组 | `std::cbegin(raw)` | 裸数组也能用 |

---

## 6. 学习路径建议

C++14 只有 16 条特性，全部学完的成本远低于 C++11。但使用频率差距依然很大。

### 第一梯队：立刻就能用上，改完代码就变短变安全

`std::make_unique` · 泛型 lambda · 初始化捕获（尤其是 `[m = member_]` 替代 `[=]`）· 数字分位符 · 二进制字面量 · 聚合类成员初始化 · `_t` 别名 · 标准 UDL（`250ms`、`"x"s`）

这一组没有任何理解门槛，**看一遍例子就能用**。对应文档：[字面量与聚合初始化](./cpp14_literals_and_init_tutorial.md) → [泛型 lambda 与类型推导 · 第 2、3 节](./cpp14_lambda_and_deduction_tutorial.md) → [标准库新特性 · 第 2、3 节](./cpp14_stdlib_tutorial.md)

### 第二梯队：写库、关心性能时必须懂

放松的 `constexpr` · `decltype(auto)` 与透明转发 · 函数返回类型推导的三条限制 · 异构查找 · 变量模板

这一组需要理解「为什么」。**`decltype(auto)` 和异构查找是其中最有价值的两个**：前者是写转发层的唯一正确工具，后者是能实测出性能差异的少数库改动之一。

对应文档：[放松的 constexpr 与变量模板](./cpp14_constexpr_and_variable_template_tutorial.md) → [泛型 lambda 与类型推导 · 第 4、5 节](./cpp14_lambda_and_deduction_tutorial.md) → [标准库新特性 · 第 4 节](./cpp14_stdlib_tutorial.md)

### 第三梯队：按需查阅

`shared_timed_mutex`（真的读多写少时才用）· `std::get<T>` · `std::integer_sequence` · `[[deprecated]]` · `exchange` / `quoted` / `cbegin` 等小设施 · 带大小的释放函数

### 一条经验

**C++14 的特性几乎没有「用错会变慢」的。** 和 C++11 不同（到处 `shared_ptr`、到处 `std::move` 都会有代价），C++14 这批特性绝大多数是零成本的语法改进。唯一需要判断的是 `shared_timed_mutex`——它在临界区很短时**比普通 `mutex` 更慢**，只在「读远多于写且每次读耗时不短」时才有收益。

另一条：**如果项目已经在 C++11 上，升到 C++14 应该尽早做。** 它几乎不破坏兼容（只有 `constexpr` 隐式 `const` 那一条要检查），而 `make_unique` + `_t` 别名 + 泛型 lambda 带来的代码质量提升是立竿见影的。

---

## 7. 全特性速查索引

### 语言特性

| # | 特性 | 优先级 | 一句话 | 深入 |
|---|------|--------|--------|------|
| 1 | 泛型 lambda | **一** | 参数写 `auto`，`operator()` 变模板 | [lambda 与推导](./cpp14_lambda_and_deduction_tutorial.md) |
| 2 | 初始化捕获 | **一** | `[n = expr]`；**移动捕获是 C++11 做不到的** | [lambda 与推导](./cpp14_lambda_and_deduction_tutorial.md) |
| 3 | 函数返回类型推导 | 二 | `auto f() { ... }`；虚函数不可用、不参与 SFINAE | [lambda 与推导](./cpp14_lambda_and_deduction_tutorial.md) |
| 4 | `decltype(auto)` | **二** | 用 `decltype` 规则推导，写透明转发层的唯一工具 | [lambda 与推导](./cpp14_lambda_and_deduction_tutorial.md) |
| 5 | 放松的 `constexpr` | **二** | 局部变量、循环、分支、就地修改 | [constexpr 与变量模板](./cpp14_constexpr_and_variable_template_tutorial.md) |
| 6 | 变量模板 | 二 | `template <typename T> constexpr T pi = ...` | [constexpr 与变量模板](./cpp14_constexpr_and_variable_template_tutorial.md) |
| 7 | 聚合类成员初始化 | **一** | 有 NSDMI 也仍是聚合类型 | [字面量与初始化](./cpp14_literals_and_init_tutorial.md) |
| 8 | 二进制字面量 | **一** | `0b1010'0001` | [字面量与初始化](./cpp14_literals_and_init_tutorial.md) |
| 9 | 数字分位符 | **一** | `1'000'000` | [字面量与初始化](./cpp14_literals_and_init_tutorial.md) |
| 10 | `[[deprecated]]` | 三 | 弃用标注 + 自定义消息 | [字面量与初始化](./cpp14_literals_and_init_tutorial.md) |
| + | 带大小的释放函数 | 三 | `operator delete(void*, size_t)` | [标准库](./cpp14_stdlib_tutorial.md) |
| + | `constexpr` 成员不再隐式 `const` | 二 | 唯一要留意的破坏性改动 | [constexpr 与变量模板](./cpp14_constexpr_and_variable_template_tutorial.md) |

### 标准库特性

| # | 特性 | 优先级 | 一句话 | 深入 |
|---|------|--------|--------|------|
| 1 | `std::shared_timed_mutex` | 三 | 读写锁；短临界区反而更慢 | [标准库](./cpp14_stdlib_tutorial.md) |
| 2 | 元函数别名 `_t` | **一** | `std::X_t<T>` 代替 `typename std::X<T>::type` | [标准库](./cpp14_stdlib_tutorial.md) |
| 3 | 关联容器异构查找 | **二** | `std::less<>` 消除查找时的临时对象 | [标准库](./cpp14_stdlib_tutorial.md) |
| 4 | 标准自定义字面量 | **一** | `"x"s`、`250ms`、`2.0i` | [字面量与初始化](./cpp14_literals_and_init_tutorial.md) |
| 5 | 按类型寻址元组 | 三 | `std::get<T>(tuple)`，类型必须唯一 | [标准库](./cpp14_stdlib_tutorial.md) |
| 6 | 较小的库特性 | **一** | `make_unique`、`is_final`、`exchange`、`integer_sequence`、`quoted`、`cbegin`… | [标准库](./cpp14_stdlib_tutorial.md) |

优先级：**一**=看一遍就能用、立刻改代码；二=写库/性能必备；三=按需查阅。

### 各标准的关键演进（快速定位「这个特性是哪个版本的」）

| 能力 | C++11 | **C++14** | C++17 | C++20 / 23 |
|------|-------|-----------|-------|-----------|
| lambda 参数 | 具体类型 | **泛型 `auto`** | —— | `[]<typename T>(T)` |
| lambda 捕获 | `x` / `&x` / `this` | **`[n = expr]` 初始化捕获** | `[*this]` | 包展开捕获 |
| lambda 其他 | 本体 | —— | 隐式 `constexpr` | `consteval`、C++23 `this` 推导 |
| 返回类型 | 尾置 `-> decltype(...)` | **`auto` / `decltype(auto)`** | —— | —— |
| `constexpr` | 单 `return` | **循环、分支、局部变量** | `if constexpr`、`constexpr` lambda | `try`、`virtual`、`new`、`consteval` |
| 编译期容器 | 无 | 自己包裸数组 | `array::operator[]` 变 `constexpr` | `constexpr` 的 `string`/`vector` |
| traits 写法 | `X<T>::value` / `::type` | **`X_t<T>`** | `X_v<T>` | concepts |
| 按类型的常量 | 函数模板 / 类静态成员 | **变量模板** | `inline` 变量 | —— |
| 智能指针工厂 | `make_shared` | **`make_unique`** | —— | `make_unique_for_overwrite` |
| 聚合 + 默认值 | 互斥 | **可共存** | 允许 public 基类、CTAD | 指派初始化器 |
| 参数包展开 | 手写递归 | **`index_sequence`** | 折叠表达式、`std::apply` | —— |
| 异构查找 | 无 | **有序容器** | —— | 无序容器 / `erase`（C++23） |
| tuple 访问 | `get<N>` | **`get<T>`** | 结构化绑定 | —— |
| 并发 | `thread`/`mutex`/`future` | **`shared_timed_mutex`** | `shared_mutex`、`scoped_lock`、并行算法 | `jthread`、`latch`、协程 |
| 属性 | `[[noreturn]]` | **`[[deprecated]]`** | `[[nodiscard]]` `[[maybe_unused]]` | `[[likely]]` / `[[assume]]` |
| 数字字面量 | 十/八/十六进制 | **`0b` + 分位符 `'`** | —— | —— |
| 标准 UDL | 无 | **`s` / `ms` / `i`** | `sv` | `y` / `d` |
| 字符串视图 | —— | ——（被撤下） | `string_view` | —— |
| 可选值 / 变体 | —— | ——（被撤下） | `optional`、`variant`、`any` | `expected` |

---

## 参考

- 本系列全部文档见[本页顶部的表格](#本系列文档)
- 上一版：[C++11 新特性总览](../cpp11/cpp11_overview.md)
- cppreference：[C++14 特性列表](https://en.cppreference.com/w/cpp/14) · [编译器支持矩阵](https://en.cppreference.com/w/cpp/compiler_support/14)
- 标准草案：N3936（最接近 C++14 正式版的免费草案）
- 语言特性提案：N3649（泛型 lambda）· N3648（初始化捕获）· N3638（返回类型推导与 `decltype(auto)`）· N3652（放松的 `constexpr`）· N3598（`constexpr` 成员不再隐式 `const`）· N3651（变量模板）· N3653（聚合类成员初始化）· N3472（二进制字面量）· N3781（数字分位符）· N3760（`[[deprecated]]`）· N3778（带大小的释放函数）· N3664（允许合并分配）
- 标准库提案：N3659（`shared_timed_mutex`）· N3655（`_t` 别名）· N3657（异构查找）· N3642（标准库 UDL）· N3670（`get<T>`）· N3656（`make_unique`）· N3658（`integer_sequence`）· N3668（`exchange`）· N3654（`quoted`）· N3671（四迭代器算法）
