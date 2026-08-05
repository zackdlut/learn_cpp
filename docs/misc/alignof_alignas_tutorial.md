# C++ 内存对齐：alignof 与 alignas 教程

> 从 CPU 为什么在意地址讲起，覆盖对齐原理、完整语法、可运行示例与工程常用套路。
> 配套代码：[`alignment_demo.cpp`](./alignment_demo.cpp.html)（已用 `g++ 13.3 -std=c++20 -O2 -Wall -Wextra -pthread` 验证通过，零警告）

## 目录

- [1. 概述](#1-概述)
- [2. 基本原理](#2-基本原理)
- [3. 语法详解](#3-语法详解)
- [4. 代码示例](#4-代码示例)
- [5. 常用用法](#5-常用用法)
- [6. 常见陷阱](#6-常见陷阱)
- [7. 速查表](#7-速查表)

---

## 1. 概述

C++11 引入了一对关键字，把过去只能靠 `#pragma pack`、`__attribute__((aligned))` 这类编译器扩展完成的事情标准化了：

| 关键字 | 作用 | 类比 |
|--------|------|------|
| `alignof(T)` | **查询**：T 类型要求的对齐字节数 | 类似 `sizeof` |
| `alignas(N)` | **指定**：强制某个类型/变量按 N 字节对齐 | 没有类比，是新能力 |

两者都在**编译期**完成，`alignof` 的结果是 `std::size_t` 类型的常量表达式，可以直接用于 `static_assert` 和模板参数。

**为什么要关心对齐：**

- **性能**：把多线程共享的计数器按缓存行对齐，本文示例实测能快 **14 倍**（消除伪共享）
- **正确性**：SIMD 指令 `_mm256_load_ps` 要求 32 字节对齐，否则直接段错误；ARM 等架构上未对齐访问会触发硬件异常
- **内存占用**：仅调整结构体成员声明顺序，示例中 `sizeof` 从 24 降到 16
- **底层编程**：DMA 缓冲区、硬件寄存器映射、内存池、手写 `variant`/`optional` 都要手工控制对齐

---

## 2. 基本原理

### 2.1 硬件为什么在意地址

CPU 访问内存不是一个字节一个字节地取，而是**按固定大小的块**（通常是 8 字节的机器字，再往上是 64 字节的缓存行）从内存搬运数据。

假设读一个 4 字节 `int`：

```
地址:  0    4    8    12
      ┌────┬────┬────┬────┐
      │    │    │    │    │   内存按 4 字节块读取
      └────┴────┴────┴────┘

对齐的 int（地址 4）:      [4..7]     → 一次读取搞定
未对齐的 int（地址 6）:  [4..7][8..11] → 要读两块，再拼接、移位
                            ↑    ↑
                          跨越了块边界
```

后果分三档：

1. **x86/x64**：硬件帮你做拼接，能跑，但**慢**；如果还跨越了缓存行，代价更大
2. **部分 ARM、SPARC、MIPS**：直接抛出总线错误 / `SIGBUS`，**程序崩溃**
3. **原子操作与 SIMD**：无论什么架构，未对齐都可能导致失去原子性或直接崩溃

所以编译器**主动**帮你安排：让每个对象的地址都是其对齐要求的整数倍。这就是「对齐」。

### 2.2 对齐要求的定义

每个类型 `T` 都有一个 **对齐要求（alignment requirement）** `alignof(T)`：

> `T` 类型对象的地址，必须是 `alignof(T)` 的整数倍。

三条硬性规则：

1. **`alignof(T)` 一定是 2 的幂**（1、2、4、8、16、32…）
2. **`sizeof(T)` 一定是 `alignof(T)` 的整数倍** —— 这样数组 `T[N]` 里每个元素才都能自动对齐
3. 通常 `alignof(T) <= sizeof(T)`

x86-64 Linux 上的典型值：

| 类型 | sizeof | alignof |
|------|--------|---------|
| `char` | 1 | 1 |
| `short` | 2 | 2 |
| `int` / `float` | 4 | 4 |
| `long` / `long long` / `double` / `void*` | 8 | 8 |
| `long double` | 16 | 16 |
| `std::max_align_t` | 32 | **16** |

注意 `int[100]`：`sizeof` 是 400，但 `alignof` 仍是 **4**。**数组的对齐等于元素的对齐，与长度无关。**

### 2.3 基本对齐 vs 扩展对齐

标准把对齐分成两类，分界线是 `alignof(std::max_align_t)`（本机为 16）：

```
alignof(T) <= alignof(std::max_align_t)   →  基本对齐（fundamental alignment）
                                              malloc / new 天然保证

alignof(T) >  alignof(std::max_align_t)   →  扩展对齐（extended alignment）
                                              也叫「超对齐类型 over-aligned type」
                                              需要特殊的分配手段
```

这个区分**非常重要**：`std::malloc` 只承诺返回满足 `max_align_t` 的地址。一旦你写了 `alignas(64)`，类型就变成超对齐类型，`malloc` 就不再可靠了（详见 [6.3](#63-超对齐类型不能用-malloc-分配)）。

### 2.4 对齐如何决定结构体布局

结构体的两条规则：

- **结构体的对齐 = 所有成员中最大的那个对齐**
- 每个成员放在满足自己对齐要求的偏移上，不够就插入**填充字节（padding）**；末尾还要补齐到结构体对齐的整数倍（**尾部填充**，保证数组里下一个元素也对齐）

```cpp
struct Bad  { char a; double b; int c; };   // sizeof = 24
struct Good { double b; int c; char a; };   // sizeof = 16
```

```
Bad（24 字节，浪费 8 字节）
偏移: 0    1                8                16      20      24
     ┌────┬───────────────┬────────────────┬───────┬───────┐
     │ a  │ ▓▓ 7 填充 ▓▓  │       b        │   c   │▓4 填充│
     └────┴───────────────┴────────────────┴───────┴───────┘
            ↑ b 要求 8 对齐，只能从偏移 8 开始      ↑ 补到 8 的倍数

Good（16 字节，只浪费 3 字节）
偏移: 0                8       12   13      16
     ┌────────────────┬───────┬────┬───────┐
     │       b        │   c   │ a  │▓3 填充│
     └────────────────┴───────┴────┴───────┘
```

**经验法则：结构体成员按对齐要求从大到小声明，通常就能拿到最紧凑的布局。**

---

## 3. 语法详解

### 3.1 alignof

```cpp
std::size_t n = alignof(类型);      // 只接受「类型」，不接受表达式
```

- 结果是 **编译期常量**，可用于 `static_assert`、模板实参、数组长度
- 需要的话也可以用 `<type_traits>` 里的等价写法：`std::alignment_of<T>::value` / `std::alignment_of_v<T>`

几个细节：

```cpp
static_assert(alignof(int&)   == alignof(int));    // 引用 → 被引用类型的对齐
static_assert(alignof(int[100]) == alignof(int));  // 数组 → 元素的对齐

alignof(void);          // ❌ error: invalid application of 'alignof' to a void type
alignof(Incomplete);    // ❌ error: invalid application to incomplete type
alignof(void());        // ❌ 函数类型不行
```

**`alignof` 不能作用于表达式**，这是和 `sizeof` 的重要区别：

```cpp
int x;
alignof(x);        // ⚠️ GCC 扩展，-Wpedantic 下警告：
                   //    ISO C++ does not allow 'alignof' with a non-type
alignof(decltype(x));   // ✅ 标准写法
```

### 3.2 alignas

两种等价形式：

```cpp
alignas(常量表达式)   // 值必须是 2 的幂，如 alignas(64)
alignas(类型)         // 等价于 alignas(alignof(类型))，如 alignas(double)
```

`alignas` 只能**加强**对齐，不能削弱。

### 3.3 能用和不能用的位置

| 位置 | 能否使用 | 示例 |
|------|----------|------|
| 类 / 结构体 / 联合的声明 | ✅ | `struct alignas(64) S { ... };` |
| 非静态数据成员 | ✅ | `struct S { alignas(16) int x; };` |
| 变量声明（局部、全局、静态） | ✅ | `alignas(32) float buf[8];` |
| 枚举声明 | ✅ | `enum alignas(4) E { ... };` |
| **函数参数** | ❌ | `error: alignment may not be specified for 'x'` |
| **位域** | ❌ | 标准禁止（GCC 未报错，属实现自由） |
| **typedef / using 别名** | ❌ | 标准禁止（GCC 作为扩展接受，**不可移植**） |
| **函数返回类型** | ❌ | — |
| catch 子句的形参 | ❌ | — |

### 3.4 多个 alignas 的合并规则

```cpp
struct alignas(8) alignas(32) MaxWins { char c; };
// alignof(MaxWins) == 32  ← 取最严格（最大）的那个
```

- 同时写多个 `alignas` → **取最大值**
- 与类型自身的自然对齐冲突时 → 也**取最大值**（所以削弱无效）
- `alignas(0)` → 按标准**被忽略**，不产生效果（GCC 会给一个 `-Wattributes` 警告）
- 非 2 的幂 → 编译错误：`requested alignment '3' is not a positive power of 2`

### 3.5 alignas 会撑大 sizeof

这一点容易被忽略。因为「`sizeof` 必须是 `alignof` 的整数倍」，加了 `alignas` 之后 `sizeof` 会跟着变大：

```cpp
struct alignas(64) CacheLineAligned { int value; };
static_assert(sizeof(CacheLineAligned) == 64);   // 不是 4！
```

一个只装了 4 字节数据的对象占了 64 字节 —— 这是消除伪共享必须付出的代价，用之前要想清楚数量级。

---

## 4. 代码示例

完整可运行代码见 [`alignment_demo.cpp`](./alignment_demo.cpp.html)：

```bash
cd docs
g++ -std=c++20 -O2 -Wall -Wextra -pthread alignment_demo.cpp -o alignment_demo && ./alignment_demo
```

### 4.1 查询对齐

```cpp
#include <cstddef>
#include <iostream>

std::cout << alignof(char)             << '\n';   // 1
std::cout << alignof(double)           << '\n';   // 8
std::cout << alignof(long double)      << '\n';   // 16
std::cout << alignof(std::max_align_t) << '\n';   // 16
std::cout << alignof(int[100])         << '\n';   // 4  ← 数组看元素

static_assert(alignof(int&) == alignof(int));
static_assert(sizeof(double) % alignof(double) == 0);
```

### 4.2 观察填充，用成员重排省内存

```cpp
#include <cstddef>   // offsetof

struct Bad  { char a; double b; int c; };
struct Good { double b; int c; char a; };

// sizeof(Bad)=24  offsets: a=0  b=8  c=16
// sizeof(Good)=16 offsets: b=0  c=8  a=12
static_assert(sizeof(Bad) == 24 && sizeof(Good) == 16);
static_assert(alignof(Bad) == alignof(double));   // 结构体对齐 = 最大成员对齐
```

对于百万级对象的容器，这 8 字节差异就是 8 MB。

### 4.3 alignas 的四个使用位置

```cpp
// (a) 作用在类型上：所有该类型的对象都被强制对齐
struct alignas(64) CacheLineAligned { int value; };
static_assert(alignof(CacheLineAligned) == 64 && sizeof(CacheLineAligned) == 64);

// (b) 作用在数据成员上：只把这个成员推到边界
struct Mixed {
    char head;
    alignas(16) int body;   // 偏移被推到 16
    char tail;
};
// sizeof(Mixed)=32  offsets: head=0  body=16  tail=20

// (c) alignas(类型)：等价于 alignas(alignof(类型))
struct alignas(double) AsDouble { char c; };
static_assert(alignof(AsDouble) == 8 && sizeof(AsDouble) == 8);

// (d) 作用在变量上
alignas(32) int buf[8];     // buf 的地址一定是 32 的倍数
```

### 4.4 超对齐类型的分配（C++17 起自动处理）

```cpp
struct alignas(64) Over { double data[4]; };

Over* p = new Over;        // ✅ C++17 起自动调用 operator new(size, align_val_t{64})
delete p;                  //    C++17 之前不保证对齐！

std::vector<Over> v(3);    // ✅ C++17 起 std::allocator 也正确处理超对齐

void* raw = std::aligned_alloc(64, 128);   // C 风格：大小必须是对齐的整数倍
std::free(raw);

void* m = std::malloc(128);   // ❌ 只保证 max_align_t(16)，实测未对齐到 64
std::free(m);
```

### 4.5 在原始缓冲区上手工构造对象

`std::aligned_storage` 在 C++23 已被弃用，现在的推荐写法是 `alignas` + `std::byte` 数组：

```cpp
struct Widget { int id; double weight; };

alignas(Widget) std::byte storage[sizeof(Widget)];
Widget* w = new (storage) Widget{7, 1.5};   // placement new
// ... 使用 w ...
w->~Widget();                               // 必须手动析构
```

需要在一段已有内存里"切"出对齐区间时，用 `<memory>` 里的 `std::align`：

```cpp
alignas(1) char pool[128];
void* ptr = pool + 1;                 // 故意从奇数地址开始
std::size_t space = sizeof(pool) - 1;

// 在 [ptr, ptr+space) 中找一个 64 字节对齐、能放下 sizeof(Widget) 的位置
void* aligned = std::align(64, sizeof(Widget), ptr, space);
// 成功返回对齐后的指针（同时原地更新 ptr 和 space），失败返回 nullptr
```

### 4.6 编译期判断是否为超对齐类型

```cpp
template <typename T>
inline constexpr bool is_over_aligned_v = alignof(T) > alignof(std::max_align_t);

struct alignas(128) Huge { char c; };

static_assert(!is_over_aligned_v<double>);
static_assert( is_over_aligned_v<Huge>);
```

---

## 5. 常用用法

### 5.1 消除伪共享（最有价值的用法）

**伪共享（false sharing）**：两个线程各自修改**不同的变量**，但这两个变量恰好落在**同一条缓存行**（通常 64 字节）里。缓存一致性协议以缓存行为单位工作，于是每次写入都会让其它核心的缓存行失效，性能雪崩。

```
无填充：4 个 atomic<long> 挤在一条 64 字节缓存行里
┌──────────────── 一条缓存行 (64B) ────────────────┐
│ counter0 │ counter1 │ counter2 │ counter3 │ ... │
└──────────────────────────────────────────────────┘
  线程0 写 ↑   线程1 写 ↑   → 互相踩，缓存行反复失效

alignas(64)：各占一条缓存行
┌── 缓存行0 ──┐┌── 缓存行1 ──┐┌── 缓存行2 ──┐┌── 缓存行3 ──┐
│ counter0    ││ counter1    ││ counter2    ││ counter3    │
└─────────────┘└─────────────┘└─────────────┘└─────────────┘
  互不干扰
```

写法：

```cpp
#include <new>       // std::hardware_destructive_interference_size

// 用标准常量比硬编码 64 更可移植（本机为 64）
struct alignas(std::hardware_destructive_interference_size) Padded {
    std::atomic<long> counter{0};
};

std::vector<Padded> counters(kThreads);
```

**实测数据**（4 线程 × 2000 万次 `fetch_add`，本机 `-O2`）：

| 方案 | 耗时 | 加速比 |
|------|------|--------|
| 无对齐（伪共享） | 1494 ms | 1x |
| `alignas(64)` | 106 ms | **14.09x** |

代价是 `sizeof` 从 8 变成 64。**只对高频并发写入的热点数据这么做**，不要滥用。

> 配套常量还有 `std::hardware_constructive_interference_size`，表示"希望放在同一条缓存行"的尺寸上限，用于反向优化（把常一起访问的数据挤进同一行）。

### 5.2 SIMD 向量化

SSE 要求 16 字节对齐、AVX 要求 32 字节、AVX-512 要求 64 字节。用 `_mm256_load_ps` 这类**对齐加载**指令时，地址不对齐会直接崩溃：

```cpp
#include <immintrin.h>

struct alignas(32) Vec8f { float v[8]; };

alignas(32) float a[8] = {1,2,3,4,5,6,7,8};
alignas(32) float b[8] = {8,7,6,5,4,3,2,1};
alignas(32) float r[8];

__m256 va = _mm256_load_ps(a);     // 对齐加载，要求 32 字节对齐
__m256 vb = _mm256_load_ps(b);
_mm256_store_ps(r, _mm256_add_ps(va, vb));
```

编译：`g++ -std=c++20 -O2 -mavx simd.cpp`。
（对应的 `_mm256_loadu_ps` 是非对齐版本，慢一些但安全。）

### 5.3 内存池与自定义容器

自己管理内存时，必须保证切出来的每一块都满足元素类型的对齐：

```cpp
template <typename T, std::size_t N>
class StaticPool {
    alignas(T) std::byte storage_[sizeof(T) * N];   // 关键：alignas(T)
    std::size_t used_ = 0;
public:
    template <typename... Args>
    T* create(Args&&... args) {
        if (used_ >= N) return nullptr;
        void* slot = storage_ + sizeof(T) * used_++;
        return new (slot) T(std::forward<Args>(args)...);
    }
};
```

因为 `sizeof(T)` 保证是 `alignof(T)` 的整数倍，只要起始地址对齐，后面每个槽位就自动对齐。

### 5.4 手写 variant / optional 的存储

```cpp
#include <algorithm>   // std::max(initializer_list)

template <typename... Ts>
struct RawStorage {
    alignas(Ts...) std::byte data[std::max({sizeof(Ts)...})];
};

// RawStorage<char, double, Big>（Big 为 alignas(32)）→ sizeof=32 alignof=32
```

`alignas` 支持写多个参数，效果是取其中最大的对齐要求 —— 这正是联合体式存储需要的。

### 5.5 结构体瘦身

在做内存优化时，把成员按 `alignof` 从大到小排序，是**零成本**的优化（不改变任何语义）：

```cpp
// 优化前 24 字节
struct Bad  { char a; double b; int c; };
// 优化后 16 字节
struct Good { double b; int c; char a; };
```

可以用 GCC 的 `-Wpadded` 找出所有存在填充的结构体。

### 5.6 与硬件打交道

DMA 缓冲区、页对齐、硬件寄存器映射通常有明确的对齐约定：

```cpp
alignas(4096) std::byte dma_buffer[4096];   // 页对齐
```

---

## 6. 常见陷阱

### 6.1 alignas 不能削弱对齐，而且可能悄无声息

```cpp
struct alignas(2) S { double d; };
// 标准：ill-formed（本该报错）
// GCC 13 实测：静默忽略，alignof(S) 仍然是 8
```

想减小结构体大小请调整成员顺序，或使用 `#pragma pack` / `__attribute__((packed))`（注意那会产生未对齐成员，读写有性能甚至正确性风险）。

### 6.2 alignas 会让 sizeof 变大

```cpp
struct alignas(64) S { int x; };
static_assert(sizeof(S) == 64);   // 4 字节数据占了 64 字节
```

对 `std::vector<S>` 这类容器，内存放大 16 倍。用于伪共享优化时要评估对象总量。

### 6.3 超对齐类型不能用 malloc 分配

```cpp
struct alignas(64) Over { double d[4]; };

Over* p1 = static_cast<Over*>(std::malloc(sizeof(Over)));   // ❌ 不保证 64 对齐
Over* p2 = new Over;                                         // ✅ C++17 起正确
void* p3 = std::aligned_alloc(64, sizeof(Over));             // ✅ 显式指定
```

而且 **C++17 之前连 `new` 都不保证**。老标准下只能用 `posix_memalign` / `_aligned_malloc` / `std::align` 手工处理。

另外 `std::aligned_alloc` 有个约束：**size 必须是 alignment 的整数倍**，否则是未定义行为。

### 6.4 alignof 不能用于表达式

```cpp
int x;
alignof(x);              // ⚠️ GCC 扩展，-Wpedantic 警告，不可移植
alignof(decltype(x));    // ✅ 标准写法
```

### 6.5 alignas 用在 typedef / using 上是非标准的

```cpp
using T alignas(16) = int;   // GCC 接受且真的生效（alignof(T)==16），但标准不允许
```

GCC 把它当扩展处理，**换个编译器就可能失效或报错**。要给类型加对齐，请定义一个真正的结构体。

### 6.6 数组元素的间距是 sizeof 不是 alignof

```cpp
alignas(64) int arr[4];
// 只有 arr[0] 的地址是 64 的倍数！
// arr[1] 在 +4，arr[2] 在 +8 …… 间距永远是 sizeof(int)
```

要让**每个元素**都对齐，必须对**元素类型**加 `alignas`：

```cpp
struct alignas(64) Elem { int v; };
Elem arr[4];   // ✅ 每个元素都 64 对齐（因为 sizeof(Elem) == 64）
```

### 6.7 std::aligned_storage 已被弃用

`std::aligned_storage` 和 `std::aligned_storage_t` 在 **C++23 被弃用**（其接口易误用，`::type` 的大小可能大于请求值）。改用：

```cpp
alignas(T) std::byte storage[sizeof(T)];
```

### 6.8 alignas(0) 与非 2 的幂

```cpp
alignas(0)  char c;      // 标准：忽略；GCC：-Wattributes 警告
struct alignas(3) S {};  // error: requested alignment '3' is not a positive power of 2
```

---

## 7. 速查表

**查询**

```cpp
alignof(T)                      // 编译期常量，只接受类型
std::alignment_of<T>::value     // <type_traits>，等价写法
std::alignment_of_v<T>          // C++17 变量模板
alignof(std::max_align_t)       // 基本对齐的上限（x86-64 上是 16）
```

**指定**

```cpp
struct alignas(64) S { ... };        // 类型
struct S { alignas(16) int x; };     // 数据成员
alignas(32) float buf[8];            // 变量
struct alignas(double) S { ... };    // 用类型指定
struct alignas(Ts...) S { ... };     // 多个，取最大
```

**核心规则**

| 规则 | 说明 |
|------|------|
| `alignof(T)` 必是 2 的幂 | 1、2、4、8、16… |
| `sizeof(T)` 必是 `alignof(T)` 的倍数 | 保证数组元素都对齐 |
| 结构体对齐 = 最大成员对齐 | 加 `alignas` 可再提高 |
| `alignas` 只能加强不能削弱 | 削弱会被忽略或报错 |
| 多个 `alignas` 取最大值 | 与自然对齐冲突时也取最大 |
| `alignas` 会撑大 `sizeof` | `alignas(64)` 的类至少 64 字节 |
| 数组的 `alignof` = 元素的 `alignof` | 与长度无关 |
| 超对齐 = `alignof(T) > alignof(max_align_t)` | 不能用 `malloc` |

**分配超对齐对象**

| 方式 | 可用性 |
|------|--------|
| `new T` | ✅ C++17 起自动对齐 |
| `std::vector<T>` | ✅ C++17 起 |
| `std::aligned_alloc(a, size)` | ✅ C++17，size 须为 a 的倍数，配 `std::free` |
| `std::align(a, size, ptr, space)` | ✅ 在已有缓冲区中切对齐区间 |
| `std::malloc` | ❌ 只保证 `max_align_t` |

**常用编译选项**

```bash
g++ -std=c++20 -O2 -pthread ...   # 本文示例
g++ -Wpadded ...                  # 报告所有产生填充的结构体
g++ -mavx / -mavx512f ...         # SIMD，注意配套的对齐要求
```

---

## 参考

- 本仓库示例：[`alignment_demo.cpp`](./alignment_demo.cpp.html)
- cppreference：[alignof](https://en.cppreference.com/w/cpp/language/alignof) / [alignas](https://en.cppreference.com/w/cpp/language/alignas)
- 相关教程：[用户自定义字面量](./user_defined_literals_tutorial.md) · [Lambda 表达式](./lambda_tutorial.md)
