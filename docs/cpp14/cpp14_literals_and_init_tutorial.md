# C++14 字面量与聚合初始化：0b、数字分位符、标准 UDL、NSDMI 聚合、[[deprecated]]

> 这一篇里的五个特性都不难，但每一个都在补 C++11 的一个具体窟窿。其中「聚合类成员初始化」的影响最大——它让「带默认值的配置结构体」终于不用写构造函数了。
> 配套代码：[`cpp14_literals_and_init_demo.cpp`](./cpp14_literals_and_init_demo.cpp.html)（已用 `g++ 13.3 -std=c++14 -Wall -Wextra -pthread` 验证通过，零警告）

## 目录

- [1. 概述](#1-概述)
- [2. 二进制字面量 0b / 0B](#2-二进制字面量-0b--0b)
- [3. 数字分位符 '](#3-数字分位符-)
- [4. 聚合类成员初始化](#4-聚合类成员初始化)
- [5. 标准库自定义字面量](#5-标准库自定义字面量)
- [6. [[deprecated]] 属性](#6-deprecated-属性)
- [7. 代码示例](#7-代码示例)
- [8. 速查表](#8-速查表)

---

## 1. 概述

| 特性 | C++11 的痛点 | C++14 的做法 |
|------|-------------|-------------|
| 二进制字面量 | 位模式只能写成 `0x` 或 `0`（八进制），要在脑子里换算；`0b` 是编译器扩展 | `0b1010'0001` 标准化 |
| 数字分位符 | `1000000` 要用眼睛数零 | `1'000'000` |
| 聚合类成员初始化 | 类里写了 `= 默认值` 就不再是聚合类型，无法 `{}` 初始化 | 有 NSDMI 也仍是聚合类型 |
| 标准库 UDL | `std::chrono::milliseconds(250)`、`std::string("x")` 到处写 | `250ms`、`"x"s`、`2.0i` |
| `[[deprecated]]` | 弃用只能写注释，或者用 `__attribute__((deprecated))` 方言 | 标准属性 + 自定义消息 |

前两个是纯粹的可读性改进（编译出来的代码一个字节都不差），后三个有实质语义。**五个特性有一条共同逻辑：把「程序员脑子里的信息」变成「编译器能看见的信息」。** 位布局、数字量级、字段默认值、时间单位、弃用意图，以前全靠注释和约定，现在写进了语法。

---

## 2. 二进制字面量 0b / 0B

### 2.1 原理

C++14 给整数字面量加了第四种进制前缀，和已有的三种并列：

| 前缀 | 进制 | 示例 | 值 |
|------|------|------|-----|
| 无 | 十进制 | `161` | 161 |
| `0` | 八进制 | `0241` | 161 |
| `0x` / `0X` | 十六进制 | `0xA1` | 161 |
| **`0b` / `0B`** | **二进制** | **`0b1010'0001`** | **161** |

它纯粹是**词法层面**的事：编译器把字符序列转成同一个整数值，类型推导、后缀（`U`/`L`/`LL`）、常量折叠都和其他进制完全一样。生成的机器码没有任何区别。

`0b` 长期是 GCC / Clang 的扩展（用 `-std=c++11` 加 `-pedantic` 会警告 `binary constants are a C++14 feature`），C++14 只是把它收进标准。

### 2.2 为什么值得用：位布局变成可见的

十六进制的问题是**一个字符盖住四个位**。写硬件寄存器或权限位时，`0x18` 这个值到底是「第 3、4 位」还是「第 4、5 位」，得算一下才知道；`0b0001'1000` 直接看得出来。

```cpp
// 用 0x：哪几位是掩码，要靠注释和心算
constexpr std::uint8_t kModeMask   = 0x07;
constexpr std::uint8_t kSpeedMask  = 0x18;
constexpr std::uint8_t kFlagEnable = 0x20;

// 用 0b + 分位符：位布局就是字面上的样子
constexpr std::uint8_t kModeMask    = 0b0000'0111;   // 低 3 位是工作模式
constexpr std::uint8_t kSpeedMask   = 0b0001'1000;   // 第 3~4 位是速率
constexpr std::uint8_t kFlagEnable  = 0b0010'0000;   // 第 5 位：使能
constexpr std::uint8_t kFlagVerbose = 0b0100'0000;   // 第 6 位：详细日志
constexpr std::uint8_t kFlagReset   = 0b1000'0000;   // 第 7 位：复位
```

对齐之后，掩码之间有没有重叠、有没有漏掉某一位，扫一眼就能看出来——这类 bug 用 `0x` 写法非常容易漏。

### 2.3 使用场景

| 场景 | 例子 |
|------|------|
| 硬件寄存器位域 | `0b0001'1000`（第 3~4 位） |
| 标志位枚举 | `enum Flags { A = 0b0001, B = 0b0010, C = 0b0100 };` |
| 位掩码与提取 | `(reg & kSpeedMask) >> 3` |
| 权限位 | `0b111'101'101`（rwx r-x r-x） |
| 通信协议帧格式 | 起始位、校验位的位置直接可读 |
| 位图/像素掩码 | `0b0101'0101` 交替模式 |
| 测试用的位模式 | 边界值 `0b1000'0000`、`0b0111'1111` |

**什么时候仍然用 `0x`**：位数多且不关心单个位的时候。`0xDEAD'BEEF` 比 32 位二进制好读得多；地址、魔数、哈希值都该用十六进制。分界线是「你关心的是单个位，还是整个数值」。

### 2.4 注意

| 注意点 | 说明 |
|-------|------|
| 没有二进制**输出** | `std::cout` 没有 `std::binary` 操纵符。要打印二进制用 `std::bitset<N>(v).to_string()`（配套示例的做法）或 C++20 的 `std::format("{:b}", v)` |
| 位数不影响类型 | `0b1` 和 `0b0000'0001` 都是 `int`。要窄类型得自己 `static_cast` 或加后缀 |
| 长字面量仍需后缀 | `0b1111'0000'1111'0000ULL`，否则 32 位以上会溢出 `int` |
| 移位后要小心提升 | `mode << 3` 的结果是 `int`，赋回 `std::uint8_t` 需要显式转换（`-Wconversion` 会提醒） |

---

## 3. 数字分位符 '

### 3.1 原理与规则

C++14 允许在数字字面量的**数字之间**插入单引号，编译器在词法分析阶段直接丢弃它：

```cpp
int    a = 1'000'000;                  // 1000000
auto   b = 0b1100'0011'1010'0101;      // 二进制按 4 位分组
auto   c = 0xDEAD'BEEF;                // 十六进制按 4 位分组
int    d = 0'644;                      // 八进制，前导 0 之后再分
double e = 3.141'592'653'589'793;      // 小数部分也能分
double f = 6.022'140'76e23;
double g = 1'000e1'0;                  // 指数部分也能分（= 1000e10）
```

**为什么选单引号**，而不是更直觉的下划线？因为 `_` 已经被用户定义字面量占了：`1_km` 是调用 `operator"" _km`，如果 `_` 又能当分隔符，`1_000` 就有二义性。欧洲的排版传统里 `'` 本来就是千分位符号，于是委员会选了它（提案 N3781 详细讨论了这个取舍）。

规则只有一条：**必须夹在两个数字之间**。实测的三种非法写法（g++ 13.3 的原始报错）：

| 写法 | 错误 |
|------|------|
| `0x'FF` | `error: digit separator after base indicator` |
| `1.'5` | `error: digit separator adjacent to decimal point` |
| `1'000'` | 分隔符不能结尾 |

分隔符**完全不影响数值和类型**：

```cpp
static_assert(1'000'000 == 1000000, "");
static_assert(std::is_same<decltype(1'000u), unsigned int>::value, "");
```

### 3.2 分组约定

分组方式标准不管，但社区有相当一致的惯例：

| 进制 | 分组 | 例子 | 理由 |
|------|------|------|------|
| 十进制 | 3 位 | `1'234'567'890` | 与日常的千分位一致 |
| 十六进制 | 4 位 | `0xDEAD'BEEF` | 4 个十六进制位 = 16 位 = 半个字 |
| 二进制 | 4 位 | `0b1010'0001` | 对应一个十六进制位 |
| 二进制（按字节） | 8 位 | `0b11000011'10100101` | 强调字节边界 |

### 3.3 使用场景

| 场景 | 收益 |
|------|------|
| 大常量：超时、容量、限额 | `1'500'000'000` 不用数零 |
| 内存/文件大小 | `64'000'000` vs `64000000` |
| 位模式 | 配合 `0b`，分组即语义 |
| 高精度浮点常量 | `3.141'592'653'589'793` 便于核对 |
| 单位换算系数 | `1'000'000`（微秒/秒）一眼看出量级 |
| 代码审查 | 「少写/多写一个零」这类 bug 靠肉眼就能拦住 |

这是本篇里**收益/成本比最高**的特性：零学习成本、零运行期代价，直接消灭「数零」这个动作。建议在代码规范里写死：**四位以上的数字字面量一律加分位符。**

---

## 4. 聚合类成员初始化

这是本篇里最有实质影响的特性。

### 4.1 C++11 的窟窿

C++11 引入了默认成员初始化器（NSDMI），可以在类里直接给成员写默认值：

```cpp
struct Config
{
    std::string host = "127.0.0.1";
    int         port = 8080;
};
```

同时 C++11 又规定：**聚合类型不能有 NSDMI**。两个特性互相排斥，于是上面这个类不是聚合类型，`Config c{"10.0.0.1"}` 编译失败。实测 g++ `-std=c++11` 的报错：

```
error: no matching function for call to ‘Config::Config(<brace-enclosed initializer list>)’
```

也就是说，C++11 里你只能二选一：**要么有默认值，要么能 `{}` 初始化。**

想同时得到两者，只能自己写构造函数：

```cpp
struct ConfigCpp11
{
    std::string host;
    int         port;
    bool        tls;
    int         timeout_ms;

    explicit ConfigCpp11(std::string h = "127.0.0.1", int p = 8080,
                         bool t = false, int tout = 3000)
        : host(std::move(h)), port(p), tls(t), timeout_ms(tout) {}
};
```

代价：默认值在声明和参数列表里各写一遍（改一处忘一处就是 bug）、多了一个构造函数要维护、类不再是 trivial、加字段要改三个地方。

### 4.2 C++14 的修正

N3653 直接删掉了「聚合类型不能有 NSDMI」这条限制。于是：

```cpp
struct Config
{
    std::string host       = "127.0.0.1";
    int         port       = 8080;
    bool        tls        = false;
    int         timeout_ms = 3'000;
};

Config c1{};                              // 全部默认
Config c2{"10.0.0.1"};                    // 只改第一个
Config c3{"10.0.0.1", 9090};              // 改前两个
Config c4{"10.0.0.1", 9090, true};
Config c5{"10.0.0.1", 9090, true, 500};
```

**规则：从前往后逐个匹配初始化器；没被列到的成员，有 NSDMI 就用 NSDMI，没有就值初始化（内置类型置零）。**

```cpp
struct Mixed { int a; int b = 7; int c; };
Mixed m{1};        // a = 1（显式）, b = 7（NSDMI）, c = 0（值初始化）
```

一个有意思的实测细节：`-Wmissing-field-initializers`（`-Wextra` 的一部分）对上面这行**只警告 `c`，不警告 `b`**。编译器的判断很合理——省略一个有默认值的成员是设计意图，省略一个没有默认值的成员可能是忘了。

### 4.3 什么会破坏聚合性

C++14 的聚合类型定义：**没有用户提供的构造函数、没有非 public 的非静态数据成员、没有虚函数、没有基类。**

```cpp
struct NotAggregate1 { int x; NotAggregate1() {} };            // 用户提供的构造函数
struct NotAggregate2 { int x; private: int hidden = 0; };       // 非 public 数据成员
struct NotAggregate3 { int x; virtual ~NotAggregate3() = default; };  // 虚函数
struct Base { int b = 1; };
struct Derived : Base { int d = 2; };                           // C++14：有基类 -> 不是聚合
```

最后一条 C++17 放宽了：允许有 **public 非虚基类**，并且能写嵌套的 `{{1}, 2}`。在 C++14 里 `Derived` 只能 `{}` 值初始化（走 NSDMI）。

另外注意 `= default` 和 `= delete` 的区别：

```cpp
struct A { int x; A() = default; };    // 仍是聚合（= default 不算「用户提供」）
struct B { int x; B(); };              // 不是聚合（声明了就算用户提供，哪怕定义在别处 = default）
```

### 4.4 为什么这比构造函数更好

| 维度 | 聚合 + NSDMI | 手写构造函数 |
|------|-------------|-------------|
| 默认值写几遍 | 1 遍 | 2 遍（成员声明 + 参数默认值） |
| 加一个字段 | 改 1 处 | 改 3 处 |
| 窄化转换 | **编译错误**（`Config{"h", 8080.5}` 被拒） | 静默截断（默认参数走隐式转换） |
| 是否 trivial | 可以是，利于优化和 `memcpy` | 不是 |
| 能否做常量初始化 | 可以（成员都是字面类型时能 `constexpr`） | 需要 `constexpr` 构造函数 |
| 代码量 | 0 行额外代码 | 4~8 行 |

第三行值得强调：**聚合初始化禁止窄化转换**，这是 `{}` 相对 `()` 的核心安全优势。

```cpp
Config bad{"h", 8080.5};   // error: narrowing conversion of ‘8.0805e+3’ from ‘double’ to ‘int’
```

用构造函数默认参数的版本会静默把 `8080.5` 截成 `8080`。

### 4.5 使用场景与局限

| 场景 | 写法 |
|------|------|
| 选项/配置结构体 | 全 NSDMI 的聚合，调用方只写要改的字段 |
| 函数的「命名参数」 | `connect(Options{.../*前几个*/})`，替代一长串位置参数 |
| POD 风格的数据传输对象 | 保持 trivial，可 `memcpy`、可放共享内存 |
| 测试数据构造 | `Config{"h", 1}` 一行造一个用例 |
| 常量表 | `constexpr Config kDefaults{};` |

局限（都是 C++14 的，后续标准解决了）：

| 局限 | 解决版本 |
|------|---------|
| 只能按**声明顺序**从前往后填，不能跳过中间的 | C++20 的指派初始化器 `Config{.port = 9090}` |
| 有基类就不是聚合 | C++17 |
| 无法从 `{}` 推导类模板实参 | C++17 的 CTAD |
| `-Wmissing-field-initializers` 可能刷警告 | 给所有成员都写 NSDMI 即可 |

C++20 的指派初始化器是这条演进线的终点，值得知道它长什么样：

```cpp
Config c{.host = "10.0.0.1", .timeout_ms = 500};   // C++20：跳过中间字段，且字段名可见
```

---

## 5. 标准库自定义字面量

C++11 引入了用户定义字面量（UDL）机制，但**标准库自己一个都没用**。C++14 补上了三组。

### 5.1 三组后缀

| 头文件 | 命名空间 | 后缀 | 结果类型 |
|--------|---------|------|---------|
| `<string>` | `std::literals::string_literals` | `s` | `std::string` |
| `<chrono>` | `std::literals::chrono_literals` | `h` `min` `s` `ms` `us` `ns` | 对应的 `std::chrono::duration` |
| `<complex>` | `std::literals::complex_literals` | `i` `if` `il` | `complex<double>` / `complex<float>` / `complex<long double>` |

这些命名空间都是 **inline 命名空间**，嵌在 `std::literals` 里，所以有三种引入方式：

```cpp
using namespace std::literals;                     // 全部
using namespace std::literals::chrono_literals;    // 只要 chrono 的
using namespace std::chrono_literals;              // 简写（chrono 的也直接挂在 std 下）
```

**为什么要放在命名空间里**：UDL 是靠名字查找找到的，如果直接放 `std`，那么任何 `using namespace std;` 都会让 `s` 后缀突然可用，可能和用户自己的 `operator"" s` 冲突。分开放让你能精确控制引入哪一组。

注意 `s` 后缀**重载了两次**：`"x"s` 是字符串，`1s` 是一秒钟。它们参数类型不同（`const char*, size_t` vs `unsigned long long`），所以能共存。

### 5.2 `"..."s` 解决了什么

```cpp
auto plain = "hello";    // const char*  —— auto 推导的经典陷阱
auto real  = "hello"s;   // std::string
```

三个具体好处：

**① 拼接不再需要显式构造。** `"a" + "b"` 是两个指针相加，编译错误：

```cpp
std::string bad = "a" + "b";                       // error
std::string ok1 = std::string("a") + "b" + "c";    // C++11 写法
std::string ok2 = "a"s + "b" + "c";                // C++14
```

**② 能正确处理嵌入的 `'\0'`。** `operator"" s` 拿到的是「指针 + 长度」，而 `const char*` 到第一个 `\0` 就断了：

```cpp
"ab\0cd"s.size()                      // 5
std::string("ab\0cd").size()          // 2
```

**③ 重载决议与模板推导更准。** 传 `"x"` 给 `void f(std::string)` / `void f(const char*)` 的重载集会选后者；`"x"s` 明确选前者。往容器里 `emplace_back("x")` 时也能少一次转换。

### 5.3 chrono 字面量解决了什么

C++11 的 `<chrono>` 类型安全，但写起来太长，导致大家宁可用 `int timeout_ms`：

```cpp
// C++11
std::this_thread::sleep_for(std::chrono::milliseconds(250));
cv.wait_for(lk, std::chrono::seconds(3));

// C++14
std::this_thread::sleep_for(250ms);
cv.wait_for(lk, 3s);
```

单位混合运算在**编译期**完成，结果类型由 `std::common_type` 推出来：

```cpp
auto interval = 2h + 30min;     // 类型是 minutes，值 150
static_assert(1s  == 1000ms, "");
static_assert(1h  == 3600s,  "");
```

这条链上唯一需要显式动作的是**会丢精度的转换**（大单位 ← 小单位），必须写 `duration_cast`：

```cpp
auto tiny = 500ns;
std::chrono::duration_cast<std::chrono::microseconds>(tiny).count();   // 0，截断
```

这个「精度损失必须显式」的设计正是 `<chrono>` 的价值所在——`void wait(int timeout)` 那种「不知道单位是秒还是毫秒」的接口从此可以彻底避免。

### 5.4 complex 字面量

```cpp
auto z  = 1.0 + 2.0i;     // std::complex<double>
auto zf = 3.0f + 4.0if;   // std::complex<float>
auto zl = 5.0 + 6.0il;    // std::complex<long double>
std::abs(z);              // 2.23607
```

注意 `if` 这个后缀：它和关键字 `if` 长得一样，但因为是紧跟数字的后缀，词法上不冲突。

### 5.5 命名保留规则

标准占用了**所有不以下划线开头**的后缀。用户代码必须用 `_` 开头：

```cpp
constexpr Length operator"" _km(long double v) { return Length{v * 1000.0}; }   // 正确
constexpr Length operator"" km(long double v);                                  // 保留给标准，UB
```

用不带下划线的后缀不一定立刻报错，但那是标准保留的名字，将来的标准版本可能占用它。UDL 的完整机制见[用户自定义字面量专题](../misc/user_defined_literals_tutorial.md)。

后续标准继续加了后缀：C++17 的 `sv`（`string_view`），C++20 的 `y` / `d`（年、日）和 `1.0if` 之类的补充。

---

## 6. [[deprecated]] 属性

### 6.1 原理

C++11 标准化了 `[[...]]` 属性语法，但只定义了两个属性（`[[noreturn]]`、`[[carries_dependency]]`）。「这个 API 已弃用」这个最常见的需求还得用编译器方言：`__attribute__((deprecated))`（GCC/Clang）或 `__declspec(deprecated)`（MSVC）。

C++14 加入 `[[deprecated]]`，可选带一条消息：

```cpp
[[deprecated]] void old_api();
[[deprecated("请改用 encode_v2(data, options)")]] std::string encode_v1(const std::string& data);
```

语义是：**声明本身不产生诊断，使用被标注的实体时产生诊断。** 具体给警告还是错误由实现决定，GCC/Clang 走 `-Wdeprecated-declarations`（默认开启）。

### 6.2 能标在哪些实体上

标准允许：类、typedef 名、变量、非静态数据成员、函数、命名空间、枚举、枚举项、模板特化。

实测 g++ 13.3 的表现：

```cpp
[[deprecated("请改用 encode_v2")]] std::string encode_v1(const std::string&);
[[deprecated]] typedef int LegacyHandle;
struct [[deprecated("请改用 NewCfg")]] LegacyCfg { int value = 1; };
[[deprecated("全局开关即将移除")]] int g_legacy_switch = 0;
namespace [[deprecated("整个命名空间将在 3.0 移除")]] legacy_api { int ping(); }
enum class Mode { [[deprecated("已下线")]] Legacy, Modern };
```

使用它们时得到：

```
warning: ‘LegacyHandle’ is deprecated [-Wdeprecated-declarations]
warning: ‘std::string encode_v1(...)’ is deprecated: 请改用 encode_v2(data, options)
warning: ‘LegacyCfg’ is deprecated: 请改用 NewCfg
warning: ‘g_legacy_switch’ is deprecated: 全局开关即将移除
warning: ‘legacy_api’ is deprecated: 整个命名空间将在 3.0 移除
```

**枚举项是个例外**：g++ 13.3 对 `enum class Mode { [[deprecated]] Legacy, ... }` 报 `warning: attribute ignored [-Wattributes]`，即标准允许但 GCC 未实现。别指望它。

### 6.3 使用场景与工程套路

| 场景 | 写法 |
|------|------|
| API 迁移期 | `[[deprecated("请改用 X")]]`，消息里写清替代品 |
| 标注下线时间 | `[[deprecated("将在 3.0 移除，请改用 X")]]` |
| 弃用整个模块 | 标在命名空间上，一次覆盖全部成员 |
| 弃用一个类型别名 | `[[deprecated]] typedef ...`，引导迁移到新名字 |
| 禁止使用某个全局状态 | 标在变量上 |

**消息里一定要写替代方案。** `[[deprecated]]` 光秃秃地标上去，使用者只知道「不该用」，不知道「该用什么」，警告最终会被忽略或用 `-Wno-deprecated-declarations` 全局关掉。

配套的工程实践：

```bash
g++ -std=c++14 -Wdeprecated-declarations ...      # 默认已开
g++ -Werror=deprecated-declarations ...           # 迁移末期：把警告升级为错误，强制清理
g++ -Wno-deprecated-declarations ...              # 过渡期：临时关掉（应有清理计划）
```

在**弃用函数自己的实现里**调用其他弃用实体时，为了不刷警告可以局部压制：

```cpp
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    // 老实现内部还得调老 API
#pragma GCC diagnostic pop
```

配套示例正是用这个办法在演示 `[[deprecated]]` 的同时保持零警告编译。

### 6.4 与 `= delete` 的分工

| 目的 | 手段 | 效果 |
|------|------|------|
| 「还能用，但请迁移」 | `[[deprecated]]` | 警告，代码仍能编译 |
| 「彻底不许用」 | `= delete` | 编译错误，且错误信息清晰 |
| 「不许用，且要说明原因」 | `= delete`（C++26 起可带消息） | C++14 里只能靠命名和注释表达原因 |

典型的迁移路径是：`[[deprecated]]` → 一个版本后 `= delete` → 再一个版本后彻底删除。

---

## 7. 代码示例

配套文件 [`cpp14_literals_and_init_demo.cpp`](./cpp14_literals_and_init_demo.cpp.html)：

```bash
g++ -std=c++14 -Wall -Wextra -pthread docs/cpp14/cpp14_literals_and_init_demo.cpp -o /tmp/cpp14_lit_demo
/tmp/cpp14_lit_demo
```

| 命名空间 | 演示内容 |
|----------|---------|
| `demo1_binary` | 四种进制写同一个值、寄存器位域掩码、位段打包与提取、`std::bitset` 打印二进制 |
| `demo2_separator` | 十进制/十六进制/二进制/八进制/浮点/指数各处的分组、分隔符不影响值与类型的 `static_assert`、三种非法写法 |
| `demo3_aggregate` | `Config` 的五种聚合初始化、C++11 的报错原文、手写构造函数版对比、数组与嵌套、`Mixed{1}` 的 NSDMI/值初始化分工、四种破坏聚合性的写法 |
| `demo4_std_udl` | `"..."s` 的类型与嵌入 `\0`、拼接、`chrono` 字面量的编译期换算与 `sleep_for(2ms)`、`complex` 的 `i`/`if`/`il`、三种命名空间引入方式 |
| `demo5_deprecated` | 六类实体上的 `[[deprecated]]`、GCC 实际报出的警告原文、枚举项被忽略的实测行为、用 `pragma` 局部压制 |

### 7.1 实测输出

```
--- 1. 二进制字面量 0b / 0B ---
  0b1010'0001 = 161 , 0241 = 161 , 0xA1 = 161   (同一个值)
  kModeMask    = 00000111  (低 3 位)
  kSpeedMask   = 00011000  (第 3~4 位)
  configure(mode=0b101, speed=0b10, verbose) = 01110101 (0x75)
    -> 使能位 = true , 复位位 = false

--- 2. 数字分位符 ' ---
  1'234'567'890 = 1234567890
  0xDEAD'BEEF = DEADBEEF (十进制 3735928559)
  0'644（八进制文件权限） = 420
  3.141'592'653'589'793 = 3.141592653589793
  1'000e1'0（指数里也能分组） = 1e+13
  非法写法（本文件未包含，会编译失败）：
    0x'FF   -> error: digit separator after base indicator
    1.'5    -> error: digit separator adjacent to decimal point

--- 3. 聚合类成员初始化 ---
  Config{}                          -> 127.0.0.1:8080 plain timeout=3000ms
  Config{"10.0.0.1"}                -> 10.0.0.1:8080 plain timeout=3000ms
  Config{"10.0.0.1", 9090, true, 500} -> 10.0.0.1:9090 tls timeout=500ms
  同样的写法在 -std=c++11 下编译失败：
    error: no matching function for call to 'Config::Config(<brace-enclosed initializer list>)'
  Config{"h", 8080.5} 会编译失败：narrowing conversion from double to int
  struct Mixed{int a; int b = 7; int c;}; Mixed{1} -> a=1 b=7 c=0   (b 走 NSDMI, c 被值初始化为 0)
    -Wmissing-field-initializers 只对没有 NSDMI 的 c 报警，对 b 不报

--- 4. 标准库自定义字面量 ---
  auto real  = "hello"s; 类型是 std::string，size = 5
  "a"s + "b" + "c" = abc   （"a" + "b" 是指针相加，编译错误）
  "ab\0cd"s 的 size = 5   (const char* 版本只会看到 2)
  2h + 30min = 150 min   (单位换算在编译期完成)
  500ns 转成 microseconds（会截断，需要显式 duration_cast） = 0 us
  sleep_for(2ms) 实际耗时 >= 2ms: true
  1.0 + 2.0i = (1,2) , 模 = 2.23607
  3.0f + 4.0if = (3,4) , 模 = 5

--- 5. [[deprecated]] 属性 ---
  去掉 #pragma 后，g++ 13.3 会报出这些警告：
    warning: 'LegacyHandle' is deprecated [-Wdeprecated-declarations]
    warning: 'std::string encode_v1(...)' is deprecated: 请改用 encode_v2(data, options)
    warning: 'legacy_api' is deprecated: 整个命名空间将在 3.0 移除
  注意：标准允许标注枚举项，但 g++ 13.3 对枚举项报 'attribute ignored [-Wattributes]'
```

---

## 8. 速查表

**字面量写法**

```cpp
0b1010'0001   // 二进制（C++14），= 0241 = 161 = 0xA1
0xDEAD'BEEF   // 十六进制按 4 位分组
1'234'567     // 十进制按 3 位分组
0'644         // 八进制，前导 0 之后分
3.141'592'653 // 浮点，整数/小数/指数部分都能分
1'000e1'0     // = 1000e10
0b1111'0000ULL // 分隔符与后缀自由组合

// 非法：0x'FF（紧跟进制前缀）、1.'5（紧邻小数点）、1'000'（结尾）
```

**标准 UDL**

| 后缀 | 头文件 | 结果 | 例子 |
|------|--------|------|------|
| `s` | `<string>` | `std::string` | `"hello"s` |
| `h` `min` `s` `ms` `us` `ns` | `<chrono>` | `duration` | `250ms`、`2h + 30min` |
| `i` `if` `il` | `<complex>` | `complex<double/float/long double>` | `1.0 + 2.0i` |

```cpp
using namespace std::literals;                    // 全部三组
using namespace std::literals::chrono_literals;   // 只要时间
// 用户自己的 UDL 必须以 _ 开头：operator"" _km
```

**聚合初始化**

```cpp
struct Config { std::string host = "127.0.0.1"; int port = 8080; };   // C++14 起仍是聚合
Config c{"10.0.0.1"};   // port 走 NSDMI

// 不是聚合的四种情况（C++14）
struct A { int x; A() {} };                     // 用户提供的构造函数（= default 不算）
struct B { int x; private: int y; };            // 非 public 数据成员
struct C { int x; virtual void f(); };          // 虚函数
struct D : Base { int x; };                     // 有基类（C++17 放宽）
```

| 记住这一句 |
|-----------|
| 未列出的成员：有 NSDMI 用 NSDMI，否则值初始化 |
| 聚合初始化**禁止窄化转换**，构造函数默认参数会静默截断 |
| 只能按声明顺序从前往后填；跳过中间字段要等 C++20 指派初始化器 |
| `= default` 不破坏聚合性，`B();` 这样只声明就破坏 |
| `-Wmissing-field-initializers` 只对没有 NSDMI 的成员报警 |

**[[deprecated]]**

```cpp
[[deprecated]]                     void f();
[[deprecated("请改用 g()")]]        void f2();      // 消息里一定写替代方案
[[deprecated]] typedef int Old;
struct [[deprecated]] OldCfg {};
namespace [[deprecated]] old_ns {}                  // 一次覆盖整个命名空间
```

```bash
-Wdeprecated-declarations        # 默认开启
-Werror=deprecated-declarations  # 迁移末期强制清理
-Wno-deprecated-declarations     # 过渡期临时关闭
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"   # 局部压制
```

**版本演进**

| 能力 | C++11 | C++14 | C++17 | C++20 / 23 |
|------|-------|-------|-------|-----------|
| 整数字面量 | 十/八/十六进制 | **二进制 `0b`** | —— | —— |
| 数字可读性 | 无 | **分位符 `'`** | —— | —— |
| 聚合 + 默认值 | 互斥 | **可共存** | 允许 public 基类、CTAD | 指派初始化器 `.field = v` |
| 标准 UDL | 无（只有机制） | `s` / `ms` / `i` 等 | `sv` | `y` / `d`、日历字面量 |
| 属性 | `[[noreturn]]` `[[carries_dependency]]` | **`[[deprecated]]`** | `[[nodiscard]]` `[[maybe_unused]]` `[[fallthrough]]` | `[[likely]]` `[[no_unique_address]]` / `[[assume]]` |
| 二进制格式化输出 | 手写 / `bitset` | 同左 | 同左 | `std::format("{:b}", v)` |

---

## 参考

- 本仓库示例：[`cpp14_literals_and_init_demo.cpp`](./cpp14_literals_and_init_demo.cpp.html)
- 本仓库 C++14 系列：[总览](./cpp14_overview.md) · [泛型 lambda 与类型推导](./cpp14_lambda_and_deduction_tutorial.md) · [放松的 constexpr 与变量模板](./cpp14_constexpr_and_variable_template_tutorial.md) · [标准库新特性](./cpp14_stdlib_tutorial.md)
- 前置知识：[C++11 统一初始化与类特性](../cpp11/cpp11_init_and_class_tutorial.md) · [用户自定义字面量专题](../misc/user_defined_literals_tutorial.md) · [C++11 标准库新设施（`<chrono>`）](../cpp11/cpp11_stdlib_tutorial.md)
- cppreference：[Integer literal](https://en.cppreference.com/w/cpp/language/integer_literal) · [Aggregate initialization](https://en.cppreference.com/w/cpp/language/aggregate_initialization) · [`[[deprecated]]`](https://en.cppreference.com/w/cpp/language/attributes/deprecated) · [`operator""s`](https://en.cppreference.com/w/cpp/string/basic_string/operator%22%22s) · [chrono literals](https://en.cppreference.com/w/cpp/chrono/duration)
- 标准提案：N3472（二进制字面量）· N3781（数字分位符）· N3653（聚合类成员初始化）· N3642（标准库 UDL）· N3760（`[[deprecated]]`）· P0017R1（C++17 聚合允许基类）· P0329R4（C++20 指派初始化器）
