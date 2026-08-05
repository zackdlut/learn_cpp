# C++17 核心语义变化：保证拷贝省略、求值顺序、超对齐 new、std::byte

> 这一篇的特性有个共同点：**你不改一行代码，行为就变了**。它们修的是语言底层长期存在的漏洞——某些"编译器应该做但标准没要求"的事，现在成了强制要求；某些"写起来很自然但其实是未定义行为"的表达式，现在有了确定含义。
> 配套代码：[`cpp17_core_semantics_demo.cpp`](./cpp17_core_semantics_demo.cpp.html)（已用 `g++ 13.3 -std=c++17 -Wall -Wextra` 验证通过，零警告）

## 目录

- [1. 概述](#1-概述)
- [2. 保证拷贝省略](#2-保证拷贝省略)
- [3. 严格指定的求值顺序](#3-严格指定的求值顺序)
- [4. 超对齐类型的动态分配](#4-超对齐类型的动态分配)
- [5. std::byte](#5-stdbyte)
- [6. 用底层类型的值初始化 enum](#6-用底层类型的值初始化-enum)
- [7. 新的字面量与 noexcept 进入类型系统](#7-新的字面量与-noexcept-进入类型系统)
- [8. 代码示例](#8-代码示例)
- [9. 速查表](#9-速查表)

---

## 1. 概述

| 特性 | C++14 的问题 | C++17 的做法 |
|------|-------------|-------------|
| 保证拷贝省略 | 省略是"允许"而非"要求"；即使省略了，拷贝/移动构造函数也必须可访问 | prvalue 初始化对象时**不存在**要省略的拷贝 |
| 求值顺序 | `f(g(), h())`、`a[i] = i++` 之类顺序未定义甚至 UB | 一批表达式的子表达式顺序被明确规定 |
| 超对齐 `new` | `new alignas(64) T` 返回的地址**根本不满足对齐要求** | `operator new(size, align_val_t)` |
| `std::byte` | 表示"一个字节"只能用 `char` / `unsigned char`，语义混乱 | 独立类型，只支持位运算 |
| enum 初始化 | 强类型 ID 无法从底层类型的值构造 | `UserId id{1001};` |
| `u8'x'` / `0x1.8p3` | 缺少 UTF-8 字符字面量和十六进制浮点字面量 | 补齐 |
| `noexcept` | 不属于函数类型的一部分 | 进入类型系统 |

---

## 2. 保证拷贝省略

### 2.1 C++14 的问题：省略只是"允许"

```cpp
Widget make() { return Widget{}; }
Widget w = make();
```

C++14 允许编译器把中间的临时对象省掉，所有主流编译器也确实这么做。但标准的措辞是"**允许**"，这带来两个真实后果：

**后果一：拷贝/移动构造函数必须可访问，哪怕它一次都不会被调用。**

```cpp
class Immovable {
public:
    explicit Immovable(int v) : value_(v) {}
    Immovable(const Immovable&) = delete;
    Immovable(Immovable&&)      = delete;
private:
    int value_;
};

Immovable make() { return Immovable{42}; }
// C++14 编译错误：use of deleted function 'Immovable::Immovable(Immovable&&)'
```

编译器实际上一次移动都不会做，但标准要求这个移动构造函数**存在且可访问**。这就是为什么 C++14 里工厂函数无法返回 `std::mutex`、`std::atomic` 这类不可移动的类型。

**后果二：行为不可移植。** 省略与否会影响构造/析构的次数，而这些函数可能有副作用（计数、日志、注册）。同一段代码在不同编译器、不同优化级别下可能给出不同的输出。

### 2.2 C++17 的做法：重新定义 prvalue

C++17 没有说"必须省略拷贝"，而是从根上改了 **prvalue（纯右值）的含义**：

> **prvalue 不再是"一个临时对象"，而是"如何初始化一个对象的配方"。**

只有当这个 prvalue 真的需要变成一个对象时（叫做**物化 / materialization**），才产生对象。所以：

```cpp
Widget w = Widget{};   // 这里从头到尾只有一个对象 w
```

不是"临时对象被省略了"，而是**压根没有过临时对象**。既然不存在拷贝，自然也就不需要拷贝构造函数存在。

于是上面的 `Immovable` 例子在 C++17 下编译通过，而且层层包裹也只构造一次：

```
Tracked(Tracked(Tracked{99})) 构造 1 次，拷贝 0 次，移动 0 次
Tracked a = make_prvalue();   构造 1 次，拷贝 0 次，移动 0 次
```

### 2.3 保证的边界：哪些省略仍然只是优化

**只有 prvalue 初始化同类型对象时才有保证。** 具名返回值优化（NRVO）**不在保证范围内**：

```cpp
Tracked make_prvalue() { return Tracked{7}; }   // ✅ 保证零拷贝

Tracked make_named()   { Tracked t{8}; return t; }   // ❌ 只是允许的优化（NRVO）
```

`make_named` 里 `t` 是一个具名的局部变量（lvalue），返回它在概念上是一次移动。GCC/Clang 在 `-O0` 下也会做 NRVO（示例输出里可以看到确实是 0 次移动），但**标准不保证**——移动构造函数必须可访问，某些复杂控制流下也可能真的发生移动。

| 场景 | C++17 |
|------|-------|
| `return Widget{};`（返回 prvalue） | 保证零拷贝，不需要拷贝/移动构造函数 |
| `Widget w = f();`（用 prvalue 初始化） | 保证零拷贝 |
| `f(Widget{})`（prvalue 传值参数） | 保证零拷贝 |
| `Widget t; return t;`（NRVO） | 仅优化，需要可访问的移动构造函数 |
| `return std::move(t);` | **反而阻止优化**，强制一次移动 |

最后一行是常见错误：在 `return` 语句里写 `std::move` 通常是有害的，它把 prvalue/NRVO 的机会变成了强制移动。

### 2.4 使用场景

| 收益 | 说明 |
|------|------|
| 工厂函数返回不可移动类型 | `std::mutex`、`std::atomic`、含引用成员的类、`std::lock_guard` |
| 明确禁止拷贝的类型也能有工厂函数 | 把拷贝/移动都 `= delete`，仍可 `return T{...};` |
| 性能可预测 | 不用再担心某个编译器/优化级别下多一次拷贝 |
| 有副作用的构造函数行为确定 | 计数、日志、RAII 注册不会因编译器而异 |

---

## 3. 严格指定的求值顺序

### 3.1 C++14 的问题

C++ 长期把大量子表达式的求值顺序留作"未指定"，理由是给编译器优化空间。代价是一批看起来完全正常的代码其实有坑：

```cpp
// 坑一：链式调用的顺序不定
s.replace(0, 8, "").replace(s.find("even"), 4, "sometimes")
 .replace(s.find("you don't"), 9, "we");
// s.find(...) 什么时候求值？C++14 里不确定，结果可能完全错乱

// 坑二：经典的资源泄漏
process(std::unique_ptr<Widget>(new Widget), may_throw());
// 允许的求值顺序之一：
//   1. new Widget          <- 分配了内存
//   2. may_throw()         <- 抛异常
//   3. unique_ptr 构造     <- 永远执行不到
// 结果：Widget 泄漏

// 坑三：直接的 UB
arr[i] = i++;
```

### 3.2 C++17 规定了什么

C++17 明确了下面这些顺序（`A` 表示"先求值"）：

| 表达式 | 规定的顺序 |
|--------|-----------|
| `a.b` | `a` 先于 `b` |
| `a->b` | `a` 先于 `b` |
| `a[b]` | `a` 先于 `b` |
| `a << b`、`a >> b` | `a` 先于 `b` |
| `a = b`、`a += b` 等所有赋值 | **`b` 先于 `a`**（右先于左） |
| `new T(expr)` | 分配内存先于 `expr` 求值 |
| 函数调用 `f(a, b)` | **函数表达式 `f` 先于所有实参** |

注意赋值那一条是**右先于左**，和其他几条相反。这正好符合直觉——先算出要赋的值，再确定往哪里赋。示例输出验证了这一点：

```
arr[i] = i++  ->  i = 1 , arr = [-1 0 -1 -1]
```

写入的是 `arr[1]` 而不是 `arr[0]`：`i++` 先求值（返回 0，同时 `i` 变成 1），然后左边的 `arr[i]` 用新的 `i` 算出下标 1。这个表达式在 C++14 里是未定义行为，在 C++17 里有确定含义。

（不过 GCC 13.3 对这类写法仍然保守地报 `-Wsequence-point` 警告，它的判据比 C++17 的规则旧。就算有定义，也别真这么写。）

### 3.3 没有规定什么：函数实参之间

**函数实参的求值顺序仍然是未指定的**：

```cpp
two_args(mark("arg1"), mark("arg2"));
// g++ 实测输出：arg21 arg12   —— 从右往左
```

但 C++17 加了一条关键约束：**实参的求值互不交错（indeterminately sequenced）**。也就是说编译器可以先算完 `b` 再算 `a`，但不能算一半 `a` 跑去算 `b`。

这一条正好堵住了那个经典的泄漏：

```cpp
process(std::unique_ptr<Widget>(new Widget), may_throw());
```

`new Widget` 和 `unique_ptr` 的构造属于同一个实参的求值，中间不会插进 `may_throw()`。所以要么先完整构造好 `unique_ptr`（此时资源已被接管），要么先完整执行 `may_throw()`（此时还没 `new`）。两种情况都不泄漏。

顺带一提，`f(i++, i++)` 在 C++17 里也不再是 UB 了（两次自增不交错），但**结果仍然是未指定的**，依旧不该这么写。

### 3.4 使用场景

这个特性不需要你"用"它，它是被动生效的。实际影响是：

| 影响 | 说明 |
|------|------|
| 流式 / 链式 API 变安全 | `builder.set(f()).set(g())` 的顺序现在确定 |
| `f(unique_ptr<T>(new T), g())` 不再泄漏 | 但仍推荐 `make_unique`，它在 C++14 下也安全 |
| `std::cout << f() << g()` 有序 | 日志里的副作用顺序可预测 |
| 跨编译器行为一致 | 减少"换个编译器就出 bug"的情况 |

**不要因此放松警惕**：函数实参之间的顺序仍未指定，依赖它就是 bug。

---

## 4. 超对齐类型的动态分配

### 4.1 C++14 的问题：alignas 遇上 new 就失效

C++11 有了 `alignas`，可以要求类型按更大的边界对齐：

```cpp
struct alignas(64) CacheLine { std::int64_t counter; char padding[56]; };
```

栈上的对象、全局对象都会被正确对齐。但 `new` 不管：

```cpp
auto* p = new CacheLine;   // 地址不保证满足 64 字节对齐
```

因为 `operator new` 只有一个 `size_t` 参数，它对对齐要求一无所知，只能保证满足 `alignof(std::max_align_t)`（本机是 16 字节）。**这在 C++14 里是彻头彻尾的未定义行为**，而且是静默的。

实测（`g++ -std=c++14`）：

```
new CacheLine (alignas 64) -> 地址 % 64 = 48   未对齐!
```

要求 64 字节对齐，实际拿到的地址偏移 48。如果你把 SIMD 指令用在这块内存上，就是一个段错误或者静默的错误结果。

C++14 的变通做法是 `posix_memalign` / `_aligned_malloc` / `std::aligned_storage` + placement new——平台相关，而且要自己管释放。

### 4.2 C++17 的做法

C++17 给 `operator new` / `operator delete` 加了一组带对齐参数的重载：

```cpp
void* operator new  (std::size_t size, std::align_val_t align);
void* operator new[](std::size_t size, std::align_val_t align);
void  operator delete  (void* ptr, std::align_val_t align);
void  operator delete[](void* ptr, std::align_val_t align);
```

编译器会自动判断：**类型的对齐要求超过 `__STDCPP_DEFAULT_NEW_ALIGNMENT__` 时，就调用带对齐参数的版本**。你什么都不用改：

```cpp
auto* p = new CacheLine;   // C++17：自动走 operator new(size, align_val_t{64})
delete p;                  // 自动走 operator delete(ptr, align_val_t{64})
```

实测：

```
__STDCPP_DEFAULT_NEW_ALIGNMENT__ = 16 字节
new CacheLine (alignas 64) -> 地址 % 64 = 0   对齐
new CacheLine[4]           -> 地址 % 64 = 0   对齐（数组形式同样受保护）
```

需要自己管理内存时，也可以重载对齐版本：

```cpp
struct Traced {
    alignas(128) char storage[128];
    static void* operator new(std::size_t size, std::align_val_t align) {
        return ::operator new(size, align);
    }
    static void operator delete(void* ptr, std::align_val_t align) {
        ::operator delete(ptr, align);
    }
};
```

### 4.3 使用场景

| 场景 | 对齐要求 |
|------|---------|
| SSE / AVX / AVX-512 向量 | 16 / 32 / 64 字节 |
| 避免伪共享（false sharing） | 一个 cache line，通常 64 字节 |
| DMA 缓冲区、页对齐的内存 | 4096 字节 |
| 无锁数据结构里的原子变量 | cache line，防止相邻原子量互相干扰 |

**兼容性提醒**：GCC 在 `-std=c++14` 下用 `-Waligned-new=` 警告这个问题，也可以用 `-faligned-new` 手动打开 C++17 行为。如果你的项目里有 `alignas` 超过 16 字节的类型又走 `new`，升级到 C++17 会**默默修掉一个潜在的严重 bug**。

---

## 5. std::byte

### 5.1 要解决的问题

C++ 里"一个原始字节"长期没有专门的类型，只能用 `char` / `unsigned char` / `signed char`，三个都有问题：

| 问题 | 说明 |
|------|------|
| `char` 的符号性由实现决定 | x86 上有符号，ARM 上通常无符号。`(char)0x80` 提升为 `int` 得到 `-128`，右移会做符号扩展——经典 bug |
| 会被当成字符打印 | `std::cout << buf[0]` 输出的是乱码而不是数值 |
| 支持算术运算 | `buf[0] + 1` 能编译，但对"字节"来说没有意义，掩盖了逻辑错误 |
| 看不出意图 | 函数签名 `void send(const char* data)` 到底是字符串还是二进制？ |

### 5.2 原理

`std::byte` 定义在 `<cstddef>`，是一个**枚举类**：

```cpp
enum class byte : unsigned char {};
```

正因为是 `enum class`：

- 不会隐式转换成整数，所以**不支持 `+ - * /`**；
- 标准库为它重载了**位运算符** `& | ^ ~ << >>` 和对应的复合赋值；
- 要拿到数值必须显式调用 `std::to_integer<T>(b)`；
- 构造必须用 `{}` 直接初始化（正是靠[第 6 节](#6-用底层类型的值初始化-enum)那个 enum 初始化特性）。

```cpp
std::byte b{0b0011'1100};        // 0x3C
b <<= 1;                          // 0x78
b |= std::byte{0x01};             // 0x79
b &= std::byte{0xF0};             // 0x70
int v = std::to_integer<int>(b);  // 112

std::byte bad = 0x3F;   // 编译错误：不能隐式转换
b + 1;                  // 编译错误：不支持算术
```

底层类型是 `unsigned char`，所以 `sizeof(std::byte) == 1`，而且**保留了 `unsigned char` 的别名特权**——可以合法地用 `std::byte*` 检视任意对象的表示，不违反严格别名规则。

### 5.3 使用场景

```cpp
// 二进制协议头：类型本身就说明了"这是原始字节，不是文本"
struct PacketHeader {
    std::byte version;
    std::byte flags;
    std::byte length_hi;
    std::byte length_lo;
};

std::uint16_t decode_length(const PacketHeader& h) {
    return static_cast<std::uint16_t>(
        (std::to_integer<std::uint16_t>(h.length_hi) << 8) |
         std::to_integer<std::uint16_t>(h.length_lo));
}
```

| 场景 | 为什么用 std::byte |
|------|------------------|
| 二进制协议解析 | 类型即文档；误用算术运算编译不过 |
| 序列化缓冲区 | `std::vector<std::byte>` 比 `vector<char>` 意图明确 |
| 内存池 / 分配器 | 原始存储，不是字符 |
| 加密、哈希、压缩 | 处理的是字节而非文本 |

**什么时候还用 `char`？** 真的在处理文本时。`std::string`、文件路径、日志消息——那些确实是字符。

---

## 6. 用底层类型的值初始化 enum

### 6.1 原理

带**固定底层类型**的枚举（`enum class E : T` 或 `enum E : T`），C++17 起可以用**直接列表初始化**从底层类型的值构造：

```cpp
enum class UserId : std::uint64_t {};   // 注意：一个枚举项都没有

UserId id{1001};    // ✅ C++17
UserId a = 1001;    // ❌ 不允许隐式转换
UserId b = {1001};  // ❌ 拷贝列表初始化也不行
UserId c{-1};       // ❌ narrowing（底层类型无符号）
```

只开放"直接列表初始化"这一个口子，是刻意的：既能构造，又不会让枚举退化成可以随便和整数互换的弱类型。

### 6.2 使用场景：不透明的强类型 ID

这是这个特性最重要的用途。业务代码里到处是 `uint64_t` 类型的 ID，编译器分不清哪个是用户 ID 哪个是订单 ID：

```cpp
void process_user(std::uint64_t user_id);
void process_order(std::uint64_t order_id);

process_user(order_id);   // 传错了，编译器一声不吭
```

用没有枚举项的 `enum class` 做强类型别名：

```cpp
enum class UserId  : std::uint64_t {};
enum class OrderId : std::uint64_t {};

void process_user(UserId id);

UserId  user{1001};
OrderId order{2002};
process_user(user);    // ✅
process_user(order);   // ❌ 编译错误——正是我们要的
```

零运行期开销（底层就是一个 `uint64_t`），却拿到了完整的类型隔离。C++14 下做不到这一点，因为构造不出 `UserId` 的值（只能 `static_cast`，那就绕过了所有检查）。

其他用途：

| 场景 | 例子 |
|------|------|
| 位标志集合 | `Permission{3}` 表示 `Read \| Write` 这种不在枚举项列表里的组合 |
| 句柄封装 | `enum class FileHandle : int {};` |
| `std::byte` 本身 | 标准库正是靠这个特性让 `std::byte b{0x3F}` 能工作 |

---

## 7. 新的字面量与 noexcept 进入类型系统

### 7.1 UTF-8 字符字面量 u8'x'

C++11 加了 `u8"..."` 字符串字面量，却漏了单字符版本。C++17 补上：

```cpp
auto c = u8'A';   // C++17 里类型是 char，值 65
```

只能写**基本字符集里的单个字符**——`u8'中'` 是编译错误，因为它的 UTF-8 编码占 3 个字节，装不进一个码元。

注意 C++20 把 `u8` 字面量的类型从 `char` 改成了 `char8_t`，这是个**破坏性改动**。跨版本的代码要留意。

### 7.2 十六进制浮点字面量 0x1.8p3

格式是 `0x<十六进制尾数>p<十进制指数>`，其中 **`p` 后面是 2 的指数**（不是 16 的）：

```cpp
0x1.8p3    // 尾数 1.8(hex) = 1.5，乘以 2^3  =>  12.0
0x1p-4     // 1 乘以 2^-4                    =>  0.0625
0x1.921fb54442d18p+1                          //  double 能表示的最接近 π 的值
```

反向输出用 `std::hexfloat` 操纵符：

```cpp
std::cout << std::hexfloat << 12.0;   // 0x1.8p+3
```

**为什么需要它？** 十进制写浮点会经历一次十进制→二进制的舍入，你写的 `0.1` 和实际存进 `double` 的值不是同一个数。十六进制字面量直接对应 IEEE 754 的位模式，**精确无歧义**。

使用场景：单元测试里写边界值（最小正规数、`nextafter` 的结果）、复现浮点精度 bug、跨平台校验数值算法的常量。C 语言的 `printf("%a")` 早就支持这个格式，C++17 只是把它引入语言。

### 7.3 noexcept 进入类型系统

C++17 起，`noexcept` 是**函数类型的一部分**：

```cpp
void plain() {}
void safe() noexcept {}

static_assert(!std::is_same_v<decltype(&plain), decltype(&safe)>);   // C++17：不同类型
```

于是可以对它做重载：

```cpp
std::string kind(void (*)())          { return "普通函数指针"; }
std::string kind(void (*)() noexcept) { return "noexcept 函数指针"; }

kind(&plain);   // "普通函数指针"
kind(&safe);    // "noexcept 函数指针"
```

转换只能往**安全方向**走：

```cpp
void (*p1)()          = &safe;    // ✅ noexcept -> 非 noexcept，允许
void (*p2)() noexcept = &plain;   // ❌ 反过来不行
```

**这是一个破坏性改动。** 如果你的模板对函数指针类型做了特化或偏特化，C++17 下要多考虑一份 `noexcept` 版本，否则 `noexcept` 函数指针会匹配不上。实际收益是库可以据此做优化（比如知道回调不会抛异常，就省掉异常处理路径）。

---

## 8. 代码示例

完整可运行代码：[`cpp17_core_semantics_demo.cpp`](./cpp17_core_semantics_demo.cpp.html)

```bash
g++ -std=c++17 -Wall -Wextra docs/cpp17/cpp17_core_semantics_demo.cpp -o /tmp/cpp17_core_semantics_demo
/tmp/cpp17_core_semantics_demo
```

实际输出（g++ 13.3）：

```text
===== C++17 核心语义变化 =====

--- 1. 保证拷贝省略 ---
  从工厂函数返回不可拷贝、不可移动的类型: value = 42
    C++14 下同样代码报错: use of deleted function 'Immovable::Immovable(Immovable&&)'
  Tracked(Tracked(Tracked{99})) 构造 1 次，拷贝 0 次，移动 0 次   (层层包裹只物化一次)  value = 99
  Tracked a = make_prvalue();  构造 1 次，拷贝 0 次，移动 0 次   (C++17 标准保证)  value = 7
  Tracked b = make_named();    构造 1 次，拷贝 0 次，移动 0 次   (NRVO，编译器优化而非保证)  value = 8
  take_by_value(Tracked{1});   构造 1 次，拷贝 0 次，移动 0 次
  take_by_value(src);          构造 1 次，拷贝 1 次，移动 0 次   (左值传参，拷贝无法省略)
  实际收益：std::mutex、std::atomic 这类不可移动的类型现在能从工厂函数返回

--- 2. 严格指定的求值顺序 ---
  s << a << b       : left1 right2   (C++17 保证左先于右)
  v[i] = expr       : index1 obj2   (赋值是右先于左，所以 index 反而先算)
  arr[i] = i++      : i = 1 , arr = [-1 0 -1 -1]
                      写入的是 arr[1]，证明右边的 i++ 先求值（C++14 里这是未定义行为）
  链式调用 a.f().f(): a(1) b(2) c(3)  (C++17 保证从左到右)
  two_args(a(), b()): arg21 arg12   <- 顺序仍未指定！g++ 这里是从右往左
                      但 C++17 保证两个实参的求值「不交错」，这一点很关键
  经典泄漏场景 f(std::unique_ptr<T>(new T), may_throw()):
    C++14: 可能先 new T，再调 may_throw() 抛异常，此时 unique_ptr 还没接管 -> 泄漏
    C++17: 实参求值不交错，new T 与 unique_ptr 构造之间不会插进别的实参 -> 不泄漏
    （仍然推荐用 std::make_unique，它在 C++14 下也安全）

--- 3. 超对齐类型的动态分配 ---
  __STDCPP_DEFAULT_NEW_ALIGNMENT__ = 16 字节   (超过这个值就叫「超对齐」)
  alignof(std::max_align_t) = 16
  new CacheLine (alignas 64) -> 地址 % 64 = 0  对齐
  new CacheLine (alignas 64) -> 地址 % 64 = 0  对齐
  new CacheLine (alignas 64) -> 地址 % 64 = 0  对齐
  new Vec8f (alignas 32)     -> 地址 % 32 = 0
  new CacheLine[4]           -> 地址 % 64 = 0   (数组形式同样受保护)
  自定义对齐版 operator new / delete：
    自定义 operator new(size=128, align=128) 被调用
    自定义 operator delete(ptr, align=128) 被调用
  同样的代码用 -std=c++14 编译，g++ 13.3 会给出：
    warning: 'new' of type 'CacheLine' with extended alignment 64 [-Waligned-new=]
    note: uses 'void* operator new(std::size_t)', which does not have an alignment parameter
  实测 C++14 下 new CacheLine 返回的地址 % 64 = 48，是真的没对齐
  典型场景：SIMD 向量（16/32/64 字节）、避免伪共享的 cache line 对齐、DMA 缓冲区

--- 4. std::byte ---
  sizeof(std::byte) = 1 , 底层类型是 unsigned char
  它既不是整数也不是字符：+ - * / 全都不支持，只支持位运算
  std::byte b{0b0011'1100} = 0x3C
  b <<= 1                  -> 0x78
  b |= std::byte{0x01}     -> 0x79
  b &= std::byte{0xF0}     -> 0x70
  ~b                       -> 0x8F
  取出数值必须显式调用 std::to_integer<T>(b) = 112
  构造必须用 {} 直接初始化（std::byte b = 0x3F; 是编译错误）
  协议头示例: version=0x01 flags=0x80 length=300
  为什么不用 char？
    char 的符号性由实现决定，>> 右移可能做符号扩展，是经典 bug 来源
    char 会被 std::cout 当成字符打印，调试时看到的是乱码
    unsigned char 能用，但类型上和「字符」混在一起，看不出意图
    例: (char)0x80 提升为 int 后 = -128（本平台 char 有符号），而 std::to_integer<int>(std::byte{0x80}) = 128
  典型场景：二进制协议解析、序列化缓冲区、内存池、加密数据

--- 5. 用底层类型的值初始化 enum ---
  UserId user{1001} 直接初始化成功，值 = 1001
  OrderId order{2002}，值 = 2002
    处理用户 1001
  process_user(order) 编译失败——两个 ID 类型互不兼容，这正是我们要的
  仍然禁止：
    UserId u = 1001;    // error: 不能隐式转换（只允许 {} 直接初始化）
    UserId u = {1001};  // error: 拷贝列表初始化也不行
    UserId u{-1};       // error: narrowing，底层类型无符号
  位标志枚举: Read|Write = 3 , 也可以直接写 Permission{3} = 3
  典型场景：不透明的强类型 ID、位标志集合、句柄封装

--- 6. 新的字面量与 noexcept 进入类型系统 ---
  u8'A' 的类型在 C++17 里是 char，值 = 65
  只能写基本字符集里的单个字符：u8'中' 是编译错误（编码超过一个 UTF-8 码元）
  C++11 就有的 u8"..." 字符串仍可用: 中文 UTF-8
  0x1.8p3  = 12        (尾数 1.8(hex)=1.5，乘以 2^3)
  0x1p-4   = 0.0625    (1 乘以 2^-4)
  0x1.921fb54442d18p+1 = 3.1415926535897931  (double 能表示的最接近 π 的值)
  反向打印用 std::hexfloat: 0x1.8p+3 和 0x1p-4
  好处：十进制写浮点会经历一次舍入，十六进制字面量是位模式的精确表示，
        写单元测试的边界值、复现浮点 bug 时非常有用
  noexcept 进入类型系统：
    decltype(&plain_function) 与 decltype(&safe_function) 是不同类型
    kind(&plain_function) -> 普通函数指针
    kind(&safe_function)  -> noexcept 函数指针
    noexcept 函数指针可以隐式转成普通函数指针（安全方向）
    反过来不行：void (*p)() noexcept = &plain_function; 是编译错误
    影响：模板里对函数指针类型做特化时，要多考虑一份 noexcept 版本

全部示例结束。
```

---

## 9. 速查表

| 需求 | 写法 / 结论 |
|------|-----------|
| 工厂函数返回不可移动类型 | `return T{...};` 直接可用（返回 prvalue） |
| 保证零拷贝的写法 | 返回 prvalue，**不要**写 `return std::move(local);` |
| NRVO 是否有保证 | 否，`T t; return t;` 仍只是优化 |
| 赋值的求值顺序 | 右操作数先于左操作数 |
| `a[b]` / `a.b` / `a << b` | 左先于右 |
| 函数实参之间 | 顺序仍未指定，但保证不交错 |
| 超对齐类型堆分配 | 直接 `new T`，编译器自动选带对齐的重载 |
| 查询默认对齐上限 | `__STDCPP_DEFAULT_NEW_ALIGNMENT__` |
| 自定义对齐分配 | 重载 `operator new(size_t, std::align_val_t)` |
| 表示原始字节 | `std::byte`（`<cstddef>`） |
| 字节转数值 | `std::to_integer<int>(b)` |
| 构造 byte | `std::byte b{0x3F};`（必须用 `{}`） |
| 强类型 ID | `enum class UserId : std::uint64_t {};` + `UserId id{1001};` |
| UTF-8 字符 | `u8'A'`（C++17 是 `char`，C++20 是 `char8_t`） |
| 精确的浮点常量 | `0x1.921fb54442d18p+1` |
| 打印浮点位模式 | `std::cout << std::hexfloat << x;` |
| 判断函数指针是否 noexcept | 直接重载 `void(*)()` 与 `void(*)() noexcept` |

---

## 延伸阅读

- [C++17 总览](./cpp17_overview.md)——含完整的迁移检查清单
- [语法简化](./cpp17_syntax_tutorial.md)
- [模板与编译期编程](./cpp17_template_tutorial.md)
- [cppreference: 拷贝消除](https://en.cppreference.com/w/cpp/language/copy_elision)
- [cppreference: 求值顺序](https://en.cppreference.com/w/cpp/language/eval_order)
