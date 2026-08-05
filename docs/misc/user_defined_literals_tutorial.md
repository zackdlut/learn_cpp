# C++ 用户自定义字面量（User-Defined Literals）教程

> 从编译器如何解析 `1_km` 讲起，覆盖原理、完整语法、可运行示例与工程常用套路。
> 配套代码：[`udl_demo.cpp`](./udl_demo.cpp.html)（已用 `g++ 13.3 -std=c++20 -Wall -Wextra` 验证通过）

## 目录

- [1. 概述](#1-概述)
- [2. 基本原理](#2-基本原理)
- [3. 语法详解](#3-语法详解)
- [4. 代码示例](#4-代码示例)
- [5. 标准库自带的字面量](#5-标准库自带的字面量)
- [6. 常用用法与工程实践](#6-常用用法与工程实践)
- [7. 常见陷阱](#7-常见陷阱)
- [8. 速查表](#8-速查表)

---

## 1. 概述

C++ 内置了一批字面量后缀：`123u`、`3.14f`、`100LL`、`L"wide"`。C++11 起，**你可以自己定义后缀**，让编译器把 `1_km`、`"ff8800"_rgb` 这样的写法转换成任意类型的对象。

这个特性叫 **用户自定义字面量（UDL）**，实现它的函数叫 **字面量运算符（literal operator）**。

**它解决什么问题：**

| 痛点 | 没有 UDL | 有 UDL |
|------|----------|--------|
| 单位混淆 | `move(1000)` 到底是米还是毫米？ | `move(1_km)`，类型系统保证 |
| 构造啰嗦 | `std::string("abc")` | `"abc"s` |
| 时间可读性 | `sleep_for(milliseconds(1500))` | `sleep_for(1500ms)` |
| 编译期校验 | 运行时才发现颜色串写错 | `"ff88"_rgb` 直接编译失败 |
| 领域专用写法 | `Complex(0, 2)` | `2.0i` |

**核心价值：把「值 + 含义」绑定在一起，并且绑定动作发生在编译期，零运行时开销。**

---

## 2. 基本原理

### 2.1 编译器看到 `1_km` 时发生了什么

预处理阶段，`1_km` 不是「数字 1 后面跟标识符 `_km`」，而是被词法分析器当作**一个完整的 token**：`user-defined-literal`，它由两部分构成：

```
1_km
│└┬┘
│ └── ud-suffix（用户定义后缀）
└──── 字面量本体（pp-number / 字符串 / 字符）
```

然后编译器把这个 token **改写成一次函数调用**：

```cpp
1_km        →  operator""_km(1ULL)
1.5_km      →  operator""_km(1.5L)
"abc"_tag   →  operator""_tag("abc", 3)
'A'_tag     →  operator""_tag('A')
```

所以 UDL 本质上就是**语法糖 + 一次普通的函数调用**。函数如果是 `constexpr`，整个转换就在编译期完成，运行时什么都不剩。

### 2.2 熟（cooked）与生（raw）两条路

对**数字**字面量，编译器有两种传参方式：

```
        1011'0001_bin
              │
     ┌────────┴────────┐
     │                 │
  cooked 形式       raw 形式
     │                 │
先由编译器把数字     不做任何解析，
解析成数值，再传入   把源码里的原始字符
                     "1011'0001" 传入
operator""_bin(       operator""_bin(
   10110001ULL)          "1011'0001")
```

- **cooked（熟）**：编译器已经"煮熟"了——数字已经变成 `unsigned long long` 或 `long double`。方便，但会丢信息（丢掉进制写法、数字分隔符，超范围会溢出）。
- **raw（生）**：拿到的是**源码中原封不动的字符序列**，包括数字分隔符 `'`。适合自己定义进制、处理超大数、做编译期格式校验。

> 示例验证：`1011'0001_bin` 传给 raw 运算符的字符串是 `"1011'0001"`（含单引号），所以解析时必须跳过 `'`。

**字符串和字符字面量只有 cooked 形式**，没有 raw 形式。

### 2.3 查找规则：只按名字查，不做 ADL

字面量运算符**必须定义在命名空间作用域**（不能是类成员），查找时走的是**普通的非限定名字查找**，**不触发 ADL（实参依赖查找）**。

这意味着：定义在 `namespace lib` 里的 `operator""_v`，在外面直接写 `5_v` 会报错：

```
error: unable to find numeric literal operator 'operator""_v'
```

必须先 `using namespace lib;` 或 `using lib::operator""_v;` 把它引入当前作用域。这也是标准库把所有 UDL 塞进 `std::literals` 系列命名空间的原因。

### 2.4 重载决议的优先顺序

对整数/浮点字面量，编译器按这个顺序找：

1. 先找 **cooked 形式**（`unsigned long long` / `long double`）——找到就用；
2. 找不到，再找 **raw 形式**（`const char*`）**或 字面量运算符模板**（`template<char...>`）。

关键点：**raw 形式和模板形式只能二选一**，同时定义会编译报错：

```
error: literal operator 'template<char ...> ... operator""_x()' conflicts with raw literal operator
```

---

## 3. 语法详解

### 3.1 声明形式

```cpp
返回类型 operator""后缀(参数列表) { ... }
```

返回类型**任意**（可以是自定义类、`void` 也合法但没意义），没有任何限制。

两种写法：

```cpp
std::string operator"" _km(unsigned long long v);   // C++11 写法，中间有空格
std::string operator""_km(unsigned long long v);    // C++14 起允许，推荐
```

> C++11 只允许带空格的形式；C++14 起允许紧贴写法，且 **C++23 已将带空格的写法标记为弃用（deprecated）**。新代码一律用 `operator""_km`。
> （注：GCC 13 目前对带空格写法还没有发出弃用警告，但不代表可以继续用。）

### 3.2 后缀命名规则（重要）

| 后缀形式 | 归属 | 能不能用 |
|----------|------|----------|
| `_km`、`_rgb`（下划线 + 小写开头） | 用户 | ✅ 唯一推荐 |
| `km`、`s`、`ms`（不带下划线） | **保留给标准库** | ❌ 未定义行为 |
| `_Km`、`_KM`（下划线 + 大写） | **保留给编译器实现** | ❌ 全局保留标识符 |

GCC 会对不带下划线的后缀发出警告：

```
warning: literal operator suffixes not preceded by '_' are reserved
         for future standardization [-Wliteral-suffix]
```

后缀**区分大小写**，`_km` 和 `_KM` 是两个不同的运算符。

### 3.3 cooked 形式：合法参数列表是一张封闭清单

**只有下面这些签名合法，写别的直接编译错误**（比如用 `int`、`double`、`float` 会报 `has invalid argument list`）：

```cpp
// —— 整数字面量：只能是 unsigned long long ——
T operator""_x(unsigned long long);

// —— 浮点字面量：只能是 long double ——
T operator""_x(long double);

// —— 字符字面量 ——
T operator""_x(char);
T operator""_x(wchar_t);
T operator""_x(char8_t);      // C++20
T operator""_x(char16_t);
T operator""_x(char32_t);

// —— 字符串字面量：必须是「指针 + 长度」两个参数 ——
T operator""_x(const char*,     std::size_t);
T operator""_x(const wchar_t*,  std::size_t);
T operator""_x(const char8_t*,  std::size_t);   // C++20
T operator""_x(const char16_t*, std::size_t);
T operator""_x(const char32_t*, std::size_t);
```

同一个后缀可以同时定义上面多个重载，编译器按字面量的种类挑。

### 3.4 raw 形式

```cpp
T operator""_x(const char* text);   // 只有这一种签名，仅对数字字面量生效
```

`text` 是以 `\0` 结尾的 C 字符串，内容是源码中的原始拼写（`"0x1F"`、`"1'000"`、`"3.14e2"` 等）。

### 3.5 字面量运算符模板

```cpp
template <char... Cs>
T operator""_x();               // 无参数，字符全在模板参数包里
```

`1010_b` 会实例化成 `operator""_b<'1','0','1','0'>()`。

比 raw 形式强在：**字符是模板参数（编译期常量）**，可以用 `static_assert` 做校验，错误信息更友好，并且天然只能编译期使用。

### 3.6 C++20：字符串字面量作为非类型模板参数

C++20 允许「字面量类类型」作模板参数，于是字符串字面量也能进模板：

```cpp
template <FixedString S>
constexpr auto operator""_fixed();   // "abc"_fixed → S = FixedString{"abc"}
```

这让**整个字符串内容在编译期可见**，可用于编译期解析格式串、生成类型等高级用法。

### 3.7 与 constexpr / consteval 搭配

| 修饰 | 效果 |
|------|------|
| 无 | 运行时调用，能力最弱 |
| `constexpr` | 编译期常量上下文里求值，也可运行时用 —— **默认选它** |
| `consteval` | **只能**编译期求值；内部 `throw` 就等价于「编译失败并附带错误信息」 |

---

## 4. 代码示例

完整可运行代码见 [`udl_demo.cpp`](./udl_demo.cpp.html)：

```bash
cd docs
g++ -std=c++20 -Wall -Wextra udl_demo.cpp -o udl_demo && ./udl_demo
```

### 4.1 入门：四类 cooked 字面量

```cpp
#include <string>

std::string operator""_tag(unsigned long long v) {          // 整数
    return "int:" + std::to_string(v);
}
std::string operator""_tag(long double v) {                  // 浮点
    return "float:" + std::to_string(static_cast<double>(v));
}
std::string operator""_tag(const char* s, std::size_t len) { // 字符串
    return "str(" + std::to_string(len) + "):" + std::string(s, len);
}
std::string operator""_tag(char c) {                         // 字符
    return std::string("char:") + c;
}

int main() {
    std::cout << 42_tag << '\n';       // int:42
    std::cout << 3.14_tag << '\n';     // float:3.140000
    std::cout << "hello"_tag << '\n';  // str(5):hello
    std::cout << 'A'_tag << '\n';      // char:A
}
```

### 4.2 最经典用途：带单位的强类型

```cpp
class Length {
public:
    constexpr explicit Length(long double meters) : meters_(meters) {}
    constexpr long double meters() const { return meters_; }
private:
    long double meters_;
};

constexpr Length operator+(Length a, Length b) { return Length(a.meters() + b.meters()); }
constexpr bool   operator<(Length a, Length b) { return a.meters() < b.meters(); }

inline namespace literals {
// 每个后缀通常要写「整数 + 浮点」两个重载，否则 1_km 与 1.0_km 只有一个能用
constexpr Length operator""_m (long double v)        { return Length(v); }
constexpr Length operator""_m (unsigned long long v) { return Length(static_cast<long double>(v)); }
constexpr Length operator""_km(long double v)        { return Length(v * 1000.0L); }
constexpr Length operator""_km(unsigned long long v) { return Length(static_cast<long double>(v) * 1000.0L); }
constexpr Length operator""_cm(long double v)        { return Length(v / 100.0L); }
constexpr Length operator""_cm(unsigned long long v) { return Length(static_cast<long double>(v) / 100.0L); }
}

constexpr Length total = 1_km + 250_m + 30.5_cm;   // 1250.305 米，编译期算完
static_assert(1_km < 2_km);
static_assert((100_cm).meters() == 1.0L);
```

好处有三个：调用点自带单位说明；不同单位自动换算；`Length` 和 `double` 无法互相误传。

### 4.3 raw 字面量：自定义进制 / 超大数

```cpp
// 参数只有 const char*，内容是源码中的原始拼写
constexpr unsigned long long operator""_bin(const char* text) {
    unsigned long long result = 0;
    for (; *text != '\0'; ++text) {
        if (*text == '\'') continue;          // 数字分隔符会原样传进来，必须跳过
        result = result * 2 + static_cast<unsigned long long>(*text - '0');
    }
    return result;
}

// raw 形式可以接收超出 unsigned long long 范围的数字而不溢出
std::string operator""_bignum(const char* text) { return std::string("big:") + text; }

std::cout << 1011'0001_bin << '\n';                  // 177
static_assert(1111_bin == 15);
std::cout << 123456789012345678901234567890_bignum;  // big:1234...890
```

### 4.4 字面量运算符模板：带编译期校验

```cpp
template <char... Cs>
constexpr unsigned long long operator""_b() {
    static_assert(((Cs == '0' || Cs == '1' || Cs == '\'') && ...),
                  "二进制字面量只能包含 0 和 1");
    unsigned long long result = 0;
    auto push = [&result](char c) {
        if (c != '\'') result = result * 2 + static_cast<unsigned long long>(c - '0');
    };
    (push(Cs), ...);                                   // C++17 折叠表达式
    return result;
}

static_assert(1000'0000_b == 128);
// auto bad = 1012_b;   // 编译失败：二进制字面量只能包含 0 和 1
```

### 4.5 consteval：把格式错误变成编译错误

```cpp
constexpr std::uint8_t hex_value(char c) {
    if (c >= '0' && c <= '9') return static_cast<std::uint8_t>(c - '0');
    if (c >= 'a' && c <= 'f') return static_cast<std::uint8_t>(c - 'a' + 10);
    if (c >= 'A' && c <= 'F') return static_cast<std::uint8_t>(c - 'A' + 10);
    throw "非法的十六进制字符";        // 编译期抛异常 = 编译失败
}

consteval std::uint32_t operator""_rgb(const char* s, std::size_t len) {
    if (len != 6) throw "颜色必须是 6 位十六进制，如 \"ff8800\"_rgb";
    std::uint32_t v = 0;
    for (std::size_t i = 0; i < len; ++i) v = (v << 4) | hex_value(s[i]);
    return v;
}

constexpr std::uint32_t orange = "ff8800"_rgb;   // 0xff8800
// constexpr auto bad  = "ff88"_rgb;             // 编译失败：位数不对
// constexpr auto bad2 = "ffzz00"_rgb;           // 编译失败：非法字符
```

`consteval` 函数一定在编译期求值，因此 `throw` 永远不会真的抛出，只会让编译停下并打印出这条字符串——相当于**免费获得一个格式检查器**。

### 4.6 C++20：字符串内容进入模板参数

```cpp
template <std::size_t N>
struct FixedString {
    char data[N]{};
    constexpr FixedString(const char (&s)[N]) {
        for (std::size_t i = 0; i < N; ++i) data[i] = s[i];
    }
    constexpr std::string_view view() const { return {data, N - 1}; }
};

template <FixedString S>
constexpr std::string_view operator""_fixed() { return S.view(); }

constexpr std::string_view name = "user-defined-literal"_fixed;   // 长度 20
```

---

## 5. 标准库自带的字面量

标准库的 UDL 后缀**不带下划线**（这是标准库的特权），全部放在 `std::literals` 的子命名空间里，且这些子命名空间都是 `inline` 的，所以 `using namespace std::literals;` 一次就能全部引入。

| 后缀 | 头文件 | 命名空间 | 含义 | 示例 |
|------|--------|----------|------|------|
| `s` | `<string>` | `std::string_literals` | `std::string` | `"abc"s` |
| `sv` | `<string_view>` | `std::string_view_literals` | `std::string_view` | `"abc"sv` |
| `h` `min` `s` `ms` `us` `ns` | `<chrono>` | `std::chrono_literals` | `std::chrono::duration` | `1500ms + 2s` |
| `y` `d` | `<chrono>` | `std::chrono_literals` | 年 / 日（C++20） | `2026y/7/28d` |
| `i` `if` `il` | `<complex>` | `std::complex_literals` | 虚数单位 | `1.0 + 2.0i` |

```cpp
using namespace std::string_literals;
using namespace std::chrono_literals;

auto s       = "abc"s + "def";      // 直接拼接，不用 std::string(...)
auto with_nul = "a\0b"s;            // 长度 3！const char* 会在 \0 处截断
auto timeout = 1500ms + 2s;         // 3500ms，不同精度自动统一
```

> 注意 `s` 后缀在 `<string>` 和 `<chrono>` 里都有：`"abc"s` 是字符串，`2s` 是秒，编译器按字面量类型区分，不会冲突。

---

## 6. 常用用法与工程实践

### 6.1 用 `inline namespace` 组织自己的字面量

推荐照抄标准库的做法，把 UDL 单独放进一个 `literals` 命名空间：

```cpp
namespace mylib {

class Length { /* ... */ };

inline namespace literals {          // inline：mylib::Length 直接可见
inline namespace length_literals {   // 再分一层，允许用户只引入某一组
    constexpr Length operator""_m(long double v) { return Length(v); }
    constexpr Length operator""_km(long double v) { return Length(v * 1000.0L); }
}
}

}  // namespace mylib
```

使用方按需引入，作用域可控：

```cpp
void f() {
    using namespace mylib::literals;     // 只在这个函数里生效
    auto d = 1.5_km;
}
```

**不要在头文件的全局作用域写 `using namespace ...::literals;`**——那会把后缀强塞给所有包含者，容易撞名。

### 6.2 放在头文件里必须 `constexpr` 或 `inline`

字面量运算符是普通函数，头文件里定义会违反 ODR：

```cpp
// header.hpp
constexpr Length operator""_km(long double v) { ... }   // ✅ constexpr 隐含 inline
inline    Length operator""_km(long double v) { ... }   // ✅ 显式 inline
          Length operator""_km(long double v) { ... }   // ❌ 多个 .cpp 包含即重定义
```

### 6.3 常见落地场景

| 场景 | 写法 | 收益 |
|------|------|------|
| 物理单位 / 金额 | `1_km`、`199_cny` | 单位安全，杜绝量纲错误 |
| 时间与超时 | `500ms`、`3s` | 可读，且精度自动换算 |
| 网络字节数 | `4_KiB`、`2_MiB` | 免去 `4*1024` 这类魔数 |
| 字符串构造 | `"x"s`、`"x"sv` | 少写 `std::string(...)`，支持内嵌 `\0` |
| 颜色 / IP / UUID | `"ff8800"_rgb`、`"192.168.1.1"_ip` | 编译期校验格式 |
| 编译期哈希 | `"config.key"_hash` | switch/查表用整数，零运行时开销 |
| 单元测试 DSL | `3_times`、`"json"_parse` | 表达力强 |

比如字节大小，是最省事也最实用的一组：

```cpp
constexpr unsigned long long operator""_KiB(unsigned long long v) { return v * 1024; }
constexpr unsigned long long operator""_MiB(unsigned long long v) { return v * 1024 * 1024; }
constexpr unsigned long long operator""_GiB(unsigned long long v) { return v * 1024 * 1024 * 1024; }

char buffer[4_KiB];
static_assert(1_MiB == 1024_KiB);
```

### 6.4 什么时候**不该**用 UDL

- 后缀含义不够自明（`3_x` 谁也看不懂）——不如老老实实写函数名；
- 只用一两次的一次性转换——定义一个 UDL 的成本高于收益；
- 团队里同一后缀可能有多种含义（`_t`、`_s`）——容易撞名，改用带命名空间的工厂函数。

---

## 7. 常见陷阱

### 7.1 后缀忘了加下划线

```cpp
std::string operator""zack01(const char*, std::size_t);   // ⚠️ 保留给标准库
```

GCC 只给警告不给错误，但这是**未定义行为**——将来标准若启用同名后缀，代码就炸了。加下划线写成 `_zack01`。

### 7.2 整数只能收 `unsigned long long`，溢出只是警告

```cpp
constexpr unsigned long long operator""_v(unsigned long long v) { return v; }
auto x = 99999999999999999999999_v;
// warning: integer literal exceeds range of 'long long unsigned int' [-Woverflow]
```

**只有警告，值已经错了。** 需要处理超大数就必须改用 raw 形式或模板形式。

### 7.3 用 `int` / `double` 当参数会直接编译失败

```cpp
constexpr int operator""_bad(int v) { return v; }
// error: 'constexpr int operator""_bad(int)' has invalid argument list
```

参数列表是[封闭清单](#33-cooked-形式合法参数列表是一张封闭清单)，没有任何隐式转换的余地。

### 7.4 整数和浮点重载要各写一份

只定义了 `long double` 版本，写 `1_m`（没有小数点）就会失败：

```
error: unable to find numeric literal operator 'operator""_m'
```

要么两个重载都写，要么强制用户写 `1.0_m`。

### 7.5 raw 形式和模板形式不能共存

```cpp
constexpr int operator""_x(const char*);          // raw
template<char...> constexpr int operator""_x();   // 模板
// error: literal operator template ... conflicts with raw literal operator
```

二选一。需要编译期校验就选模板，需要简单解析就选 raw。

### 7.6 不 `using` 就找不到（没有 ADL）

```cpp
namespace lib { constexpr int operator""_v(unsigned long long x) { return (int)x; } }
int main() { return 5_v; }
// error: unable to find numeric literal operator 'operator""_v'
```

字面量运算符**不参与 ADL**，必须显式 `using namespace lib;`。

### 7.7 负号不属于字面量

`-5_km` 的解析是 `-(5_km)`，即先构造 `Length(5000)` 再取负。所以自定义类型需要额外提供 `operator-`，否则编译失败。

### 7.8 带空格的旧写法已被 C++23 弃用

```cpp
std::string operator"" _km(unsigned long long);   // C++23 起 deprecated
std::string operator""_km(unsigned long long);    // ✅
```

---

## 8. 速查表

**声明模板**

```cpp
返回类型 operator""_后缀(参数列表);      // 必须在命名空间作用域，加 constexpr
```

**六种形态**

| 形态 | 签名 | 适用字面量 |
|------|------|-----------|
| cooked 整数 | `T operator""_x(unsigned long long)` | `42_x` |
| cooked 浮点 | `T operator""_x(long double)` | `3.14_x` |
| cooked 字符 | `T operator""_x(char)`（及 `wchar_t`/`char8_t`/`char16_t`/`char32_t`） | `'A'_x` |
| cooked 字符串 | `T operator""_x(const char*, std::size_t)`（及各宽字符版本） | `"abc"_x` |
| raw | `T operator""_x(const char*)` | 仅数字，`0x1F_x` |
| 模板 | `template<char...> T operator""_x()` | 仅数字，`1010_x` |
| C++20 字符串模板 | `template<FixedString S> T operator""_x()` | `"abc"_x` |

**必记规则**

| 规则 | 说明 |
|------|------|
| 后缀以 `_` + 小写开头 | 其余形式都被标准库或编译器保留 |
| 只能在命名空间作用域 | 不能做类成员 |
| 不参与 ADL | 使用前必须 `using namespace` |
| 优先 cooked，其次 raw/模板 | raw 与模板互斥 |
| 头文件里加 `constexpr`/`inline` | 否则 ODR 冲突 |
| 整数只有 `unsigned long long` | 溢出只警告不报错 |
| 大小写敏感 | `_km` ≠ `_KM` |

**编译**

```bash
g++ -std=c++11 ...   # 基础 UDL
g++ -std=c++14 ...   # 允许 operator""_x 紧贴写法
g++ -std=c++17 ...   # 折叠表达式，模板形态更好写
g++ -std=c++20 ...   # consteval、char8_t、字符串类型模板参数
```

---

## 参考

- 本仓库示例：[`udl_demo.cpp`](./udl_demo.cpp.html)、[`cpp20/literal_test.cpp`](https://github.com/zackdlut/learn_cpp/blob/main/cpp20/literal_test.cpp)
- cppreference：[User-defined literals](https://en.cppreference.com/w/cpp/language/user_literal)
