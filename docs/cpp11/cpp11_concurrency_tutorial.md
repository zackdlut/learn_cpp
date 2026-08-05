# C++11 内存模型与并发

> 从「内存模型为什么是并发的基础」讲起，覆盖 atomic、thread、mutex、future 的原理、示例与踩坑清单。
> 配套代码：[`cpp11_concurrency_demo.cpp`](./cpp11_concurrency_demo.cpp.html)（已用 `g++ 13.3 -std=c++11 -Wall -Wextra -pthread` 验证通过，零警告）

## 目录

- [1. 为什么需要内存模型](#1-为什么需要内存模型)
- [2. std::atomic 与 memory_order](#2-stdatomic-与-memory_order)
- [3. std::thread](#3-stdthread)
- [4. 互斥与同步：mutex / lock / condition_variable](#4-互斥与同步mutex--lock--condition_variable)
- [5. 更高层的并发：future / promise / packaged_task / async](#5-更高层的并发future--promise--packaged_task--async)
- [6. 代码示例](#6-代码示例)
- [7. 工程实践与陷阱汇总](#7-工程实践与陷阱汇总)
- [8. 速查表](#8-速查表)

---

## 1. 为什么需要内存模型

### 1.1 C++98 的世界：没有线程，也没有内存模型

C++98/03 标准里检索不到 thread 这个词。标准描述的是一台**抽象机**，这台机器只有一条执行流，程序的行为由 observable behavior（I/O 与 volatile 访问）定义，其余一切编译器都可以随便改写，只要最终的可观察行为一致（as-if 规则）。

于是 C++98 时代的多线程程序建立在两个标准之外的支撑上：

| 支撑 | 内容 | 问题 |
|------|------|------|
| **平台 API** | POSIX `pthread_create` / Win32 `CreateThread` | 不可移植；类型不安全（`void*` 传参）；没有 RAII |
| **编译器的「善意」** | 靠 `volatile`、内联汇编、编译器特定屏障（`asm volatile("" ::: "memory")`）、平台原子函数（`InterlockedIncrement`） | **全是标准外行为**，换编译器 / 换优化等级就可能崩 |

第二条才是真正致命的。既然标准假设只有一条执行流，编译器就**有权做单线程假设的优化**。配套示例 `demo1_memory_model` 里这段代码：

```cpp
int g_plain = 0;               // 4 个线程同时执行 bump_plain()

void bump_plain()
{
    for (int i = 0; i < 200000; ++i)
    {
        ++g_plain;
    }
}
```

`g++ -O2 -S` 输出的函数体只有一条指令：

```asm
_ZN18demo1_memory_model10bump_plainEv:
    addl    $200000, _ZN18demo1_memory_model7g_plainE(%rip)
    ret
```

20 万次循环被折叠成一次 `addl`。编译器的推理完全正确：**在单线程语义下**，中间那 199999 个状态谁也看不见。但在多线程下这个优化把「20 万次丢一点更新」变成了「4 次读-改-写互相覆盖」——失效模式被优化等级彻底改变了。

这就是必须把并发写进标准的原因：**没有内存模型，就无法界定编译器可以做什么优化**，多线程程序在标准层面根本不存在合法的写法。C++11 是第一个包含线程与内存模型的 C++ 标准，它带来的不只是 `std::thread` 这个库，而是**语言层面的一份契约**。

### 1.2 三层重排：你写的顺序 ≠ 执行的顺序 ≠ 别人看到的顺序

程序里两条相邻语句的执行顺序，会被三个独立的环节各自打乱一次：

```
   ① 编译器重排            ② CPU 乱序执行            ③ 可见性延迟
   （静态，编译期）         （动态，取指/发射）        （store buffer / 缓存）

  你写的源码          编译器输出           核 0 实际执行         核 1 观察到的顺序
  ──────────         ──────────          ──────────           ──────────
  a = 1;      ──→    b = 2;      ──→     b = 2                b = 2
  b = 2;             a = 1;              a = 1（进 store       ...（等待）
                                              buffer 排队）    a = 1
                     ↑ 无依赖，           ↑ 谁的操作数先就绪    ↑ 写要先进 store
                       随便换序             谁先发射             buffer 才到缓存
```

三层的性质不同，必须分开理解：

| 层 | 谁做的 | 目的 | 阻止手段 |
|----|--------|------|---------|
| **编译器重排** | 编译器 | 寄存器分配、公共子表达式消除、循环不变量提升 | 编译屏障（`atomic_signal_fence`、`asm ::: "memory"`）；标准手段是 atomic |
| **CPU 乱序执行** | 处理器前端/后端 | 填满流水线，掩盖 cache miss | CPU 屏障指令（`mfence`、`dmb`）或带 `lock` 前缀的指令 |
| **可见性延迟** | store buffer + 缓存一致性协议 | 让写操作不必等到全局可见就能退休 | 同上，屏障会等 store buffer 排空 |

**不同 CPU 允许的重排差别巨大**，这也是「代码在 x86 上跑对了，换到 ARM 服务器就出错」的根源：

| 允许的重排 | x86-64 (TSO) | ARM64 / POWER (弱序) |
|-----------|--------------|---------------------|
| Load → Load | 不允许 | **允许** |
| Load → Store | 不允许 | **允许** |
| Store → Store | 不允许 | **允许** |
| Store → Load | **允许**（store buffer） | **允许** |
| 依赖的 load 可乱序 | 不允许 | POWER 允许（这是 `consume` 存在的原因） |

x86-64 只放开了 StoreLoad 一项，所以 x86 上很多写错内存序的代码「碰巧能跑」。这是个陷阱而不是福音：它让 bug 一直藏到你换平台的那天。

### 1.3 store buffer 与经典的 Dekker 例子

上表里 x86 唯一允许的 StoreLoad 重排足以打破直觉。两个线程分别执行：

```cpp
// 初始 x == y == 0，全部是普通 int
// 线程 A          线程 B
x = 1;           y = 1;
r1 = y;          r2 = x;
```

用「顺序一致」的直觉去枚举所有交错，`r1 == r2 == 0` 是不可能的：谁先写，另一个人就必然读到 1。但在真实的 x86 硬件上它**确实会发生**，原因是 store buffer：

```
        线程 A（核 0）                          线程 B（核 1）
        ─────────────                          ─────────────
  ①  x = 1  ──→ [核0 store buffer: x=1]
                （尚未进入缓存，核 1 看不见）
  ②  r1 = y  ←── 读 L1，y 还是 0            →  r1 = 0
                                       ③  y = 1 ──→ [核1 store buffer: y=1]
                                       ④  r2 = x ←── 读 L1，x 还是 0  →  r2 = 0
  ⑤  store buffer 刷出，缓存里 x = 1
                                       ⑥  store buffer 刷出，缓存里 y = 1

  结果：r1 == r2 == 0
```

store buffer 是每个核**私有**的写队列。写操作一进队列就算「退休」，CPU 立刻去执行后面的指令，不必等缓存一致性协议把这次写广播给其他核。而后面那个读会**先查自己的 store buffer**（保证自己看到自己的写，即 store-to-load forwarding），查不到才去缓存——它看不到别的核的 store buffer。这就是 StoreLoad 重排的物理来源。

要禁止这个结果，两条 store 都必须是 `seq_cst`。这解释了 x86 上一个反常的代价分布（下表实测于 `g++ 13.3 -O2 -masm=intel`）：

```asm
; seq_cst load —— 免费
mov     eax, DWORD PTR a[rip]
; seq_cst store —— 唯一要付钱的地方，用 xchg（隐含 lock，会排空 store buffer）
xchg    edi, DWORD PTR a[rip]
```

**在 x86 上，`seq_cst` 的全部成本都压在 store 一侧**，因为只需要堵住 StoreLoad 这一个漏洞。

### 1.4 C++11 给出的契约：SC-DRF

C++11 的解法不是「规定所有重排都不许发生」（太慢），也不是「随你便」（没法编程），而是一个双向契约：

> **程序员的义务**：不要写数据竞争（data race）。
> **标准的承诺**：无数据竞争的程序，行为等价于顺序一致（sequentially consistent）——即存在某个把所有线程操作交错起来的单一全序，程序的行为就像按那个顺序执行一样。

这个契约叫 **SC-DRF**（Sequential Consistency for Data-Race-Free programs）。

**数据竞争的精确定义**：两个来自不同线程的操作访问同一内存位置，其中**至少一个是写**，且两者之间**没有 happens-before 关系**，并且**至少一个不是原子操作**。

数据竞争的后果是**未定义行为**，不是「结果不确定」。这个区别很重要：

| | 数据竞争（UB） | relaxed atomic（定义良好但顺序弱） |
|---|---|---|
| 结果 | 编译器可以做任何事：把循环折叠、假设分支不可达、删除代码 | 每个操作都原子，只是顺序约束少 |
| 示例后果 | 上面那个 `addl $200000` | 计数值一定正确，只是别的数据没有顺序保证 |
| 能否推理 | **不能**，程序整体失去意义 | 能，标准给了精确规则 |

配套示例的输出直观展示了这个差异（`demo1`，`-O0`，4 线程 × 20 万次）：

```
期望结果            = 800000
int      ++         = 318189   （数据竞争 = UB，每次运行可能不同）
volatile ++         = 261570   （volatile 不是同步工具，照样丢更新，每次运行可能不同）
atomic<int> fetch_add = 800000 （永远等于期望值）
```

换成 `-O2` 编译，同一份代码里 `int ++` 稳定输出 `800000`——**看起来对了**。原因见 1.1：循环被折叠成一次 `addl`，4 个线程各做一次非原子 RMW，而线程创建的开销远大于一条指令，于是它们事实上串行了。UB 最恶劣的一面就是它可以「碰巧正确」，把问题留到生产环境。

### 1.5 核心概念：五个必须分清的关系

标准用一组关系来定义「什么时候一个写对另一个读可见」。它们是理解后面所有内容的词汇表。

| 概念 | 含义 | 范围 |
|------|------|------|
| **sequenced-before** | 单个线程内两个求值的先后关系（就是我们平时说的「语句顺序」，C++17 后表达式内部也大部分确定） | **线程内** |
| **synchronizes-with** | 跨线程的配对关系：一个 release 操作与「读到了它写的值」的 acquire 操作构成此关系 | **跨线程** |
| **happens-before** | sequenced-before 与 synchronizes-with 的**传递闭包**。A happens-before B 意味着 A 的效果对 B 可见 | 全局 |
| **modification order** | 每个原子变量各自的全部写操作构成的一个全序。**每个变量都有自己的一份**，即使用 relaxed 也存在 | 单变量 |
| **visible side effect** | 对某次读而言，它能看到的那个写。无竞争时唯一确定 | 单变量 |

三条推论值得记住：

**① happens-before 靠传递性延伸。** 线程 A 里 `写 data`（sequenced-before）`release store`（synchronizes-with）线程 B 的 `acquire load`（sequenced-before）`读 data`，串起来就得到「写 data happens-before 读 data」。这就是 release-acquire 能保护普通数据的原理。

**② modification order 保证「每个变量的写序全线程一致」。** 哪怕全用 relaxed，两个线程也不可能在「x 先变成 1 还是先变成 2」上产生分歧。relaxed 缺的不是这个，是**跨变量**的顺序。

**③ `seq_cst` 额外提供的是「所有 seq_cst 操作的单一全序」**，这个全序横跨所有变量，与各变量的 modification order 一致。前面的 Dekker 例子必须靠这个才能排除 `r1==r2==0`。

### 1.6 volatile 为什么不是同步工具

`volatile` 在 C++ 里只有一个意思：**这个对象的读写是可观察行为，编译器不许合并、删除、缓存到寄存器或重排到别的 volatile 访问之外**。它的设计目标是内存映射 I/O 寄存器和 `setjmp`/信号处理，不是线程。

| 需求 | `volatile` | `std::atomic` |
|------|-----------|---------------|
| 阻止编译器把变量缓存进寄存器 | ✅ | ✅ |
| 阻止编译器删除/合并访问 | ✅ | ✅ |
| **操作不可分割（无撕裂）** | ❌ `v = v + 1` 是三条指令 | ✅ |
| **阻止 CPU 乱序 / 发出屏障指令** | ❌ 一条屏障指令也不发 | ✅ |
| **建立 happens-before** | ❌ | ✅（release/acquire 及以上） |
| **消除数据竞争（脱离 UB）** | ❌ 仍是 UB | ✅ |

`demo1` 的实测印证了这一点：`volatile int` 的累加在 `-O0` 和 `-O2` 下都稳定丢失约 60% 的更新。它唯一的「贡献」是在 `-O2` 下阻止了循环折叠，让丢更新的现象更明显。

**与 Java 的 volatile 完全不同。** Java 的 `volatile` 是货真价实的同步原语：写是 release、读是 acquire，还禁止撕裂，大致等价于 C++ 的 `std::atomic<T>` 默认序。C++ 的 `volatile` 没有任何这类含义。从 Java/C# 迁移过来的人在这里踩坑的概率极高。

唯一还算合理的用法是**单线程内的信号处理**（配合 `std::atomic_signal_fence`），以及 `volatile std::atomic<T>`（表示这个原子对象还映射到硬件寄存器）。日常并发代码里出现 `volatile` 基本都是 bug 或误解。

---

## 2. std::atomic 与 memory_order

### 2.1 原子操作的两重含义

`std::atomic<T>` 上的每个操作同时提供两个**互相独立**的性质，混淆它们是绝大多数内存序错误的根源：

| 性质 | 含义 | 由什么控制 |
|------|------|-----------|
| **不可分割性**（atomicity） | 别的线程只能看到「操作前」或「操作后」，看不到中间状态；不会出现半个值（tearing） | 由类型是 atomic 决定，**所有 memory_order 都有** |
| **顺序约束**（ordering） | 这次操作与**周围其它内存操作**的相对顺序，以及对其它线程的可见性 | 由 `memory_order` 参数决定 |

所以 `fetch_add(1, memory_order_relaxed)` 的计数一定准确（不可分割性在），但你**不能**用它来发布别的数据（顺序约束没有）。

`std::atomic<T>` 要求 `T` 是平凡可复制（trivially copyable）的，因为实现需要用 `memcpy` 语义搬运它，还需要按位比较（这也是 CAS 不能用于含 padding 或浮点 NaN 的类型的原因）。

### 2.2 is_lock_free 与大对象的退化

`std::atomic<T>` **不保证** lock-free。当 `T` 太大或对齐不合适时，libstdc++ 会退化成「用锁实现的原子」：

`demo2_atomic` 的实测输出（x86-64，g++ 13.3）：

```
  atomic<char>      size=1  lock_free=1
  atomic<int>       size=4  lock_free=1
  atomic<long long> size=8  lock_free=1
  atomic<double>    size=8  lock_free=1
  atomic<void*>     size=8  lock_free=1
  atomic<Pair8>     size=8  lock_free=1  （8 字节的平凡可复制类型仍是 lock-free）
  atomic<Quad16>    size=16  align=8  （16 字节要 cmpxchg16b，默认未开启 → 非 lock-free）
  atomic<Big24>     size=24  align=8  （24 字节 → 退化成加锁实现，锁在 libstdc++ 的全局锁表里，对象本身不变大）
```

三个值得注意的细节：

**① 退化用的锁不在对象里。** `sizeof(std::atomic<Big24>) == 24`，和裸结构体一样大。libstdc++ 用一张**全局锁表**，按对象地址哈希到其中一把锁。副作用是两个毫不相干的 `atomic<Big24>` 可能哈希到同一把锁而互相阻塞。

**② 退化后不能在信号处理器里用**（可能死锁），也不能跨进程共享内存使用（锁表是进程私有的）。

**③ 在 `-O0` 下对 16/24 字节的 atomic 调用 `is_lock_free()` 会链接失败**，因为 GCC 无法折叠这个查询，转而调用 libatomic：

```
undefined reference to `__atomic_is_lock_free'
```

加 `-latomic` 即可。这个错误本身就是「它不是 lock-free」的证明——所以配套示例里干脆没调用它，只打印 `sizeof`/`alignof` 并注明原因。

想在编译期知道结果，C++17 有 `std::atomic<T>::is_always_lock_free`（`constexpr`）；C++11 只有 `ATOMIC_INT_LOCK_FREE` 之类的宏（取值 0/1/2，2 表示总是 lock-free）。

### 2.3 六种 memory_order

```cpp
enum class memory_order
{
    relaxed, consume, acquire, release, acq_rel, seq_cst
};
```

哪个 order 能配哪种操作是有限制的：

| 操作 | 合法的 memory_order |
|------|-------------------|
| `load` | `relaxed`、`consume`、`acquire`、`seq_cst` |
| `store` | `relaxed`、`release`、`seq_cst` |
| RMW（`fetch_add` / `exchange` / CAS） | 全部六种 |

完整语义与代价：

| order | 保证 | 典型用途 | x86-64 指令 | ARM64 指令 |
|-------|------|---------|------------|-----------|
| **`relaxed`** | 只有不可分割性 + 该变量的 modification order。**不建立任何跨线程顺序** | 独立计数器、统计量、停止标志的轮询、引用计数的增加 | load: `mov`<br>store: `mov`<br>RMW: `lock xadd` | `ldr` / `str` / `ldxr+stxr` |
| **`consume`** | 理论上比 acquire 弱：只对**数据依赖**该值的后续读有序 | 指针追逐（RCU 风格）。**实际已被劝退** | 同 acquire | 同 acquire |
| **`acquire`**（仅 load / RMW） | 本操作**之后**的所有读写不能被重排到它**之前**；且能看到与之配对的 release 之前的所有写 | 读锁标志、读 SPSC 队列的 head、消费共享数据 | `mov`（**免费**） | `ldar` |
| **`release`**（仅 store / RMW） | 本操作**之前**的所有读写不能被重排到它**之后**；一旦别人 acquire 读到这个值，那些写全部对他可见 | 释放锁、发布已构造好的数据、写 SPSC 队列的 head | `mov`（**免费**） | `stlr` |
| **`acq_rel`**（仅 RMW） | 同时是 acquire 和 release | CAS 循环、`fetch_sub` 减引用计数、自旋锁的 test_and_set | `lock xadd` / `lock cmpxchg` | `ldaxr` + `stlxr` 循环 |
| **`seq_cst`**（默认） | acq_rel 的全部保证 **+** 所有 seq_cst 操作存在一个单一全序 | 不确定时的默认选择；需要排除 Dekker 式结果的场合 | load: `mov`（免费）<br>store: **`xchg`**<br>fence: `lock or [rsp],0` | load: `ldar`<br>store: `stlr` + `dmb ish` |

**关于 `consume`：不要用。** 它的动机是在 POWER 这类允许「依赖 load 乱序」的架构上，让指针追逐免掉屏障。但标准对「依赖链」的定义无法映射到任何真实编译器的中间表示上——只要经过一次优化，依赖关系可能被常量传播抹掉。结果是 **GCC、Clang、MSVC 一律把 `consume` 当 `acquire` 处理**，P0371 已正式建议「暂时不鼓励使用」。写 `consume` 只会让读代码的人以为你懂了什么他们不懂的东西。

**关于 x86 上 acquire/release 几乎免费**：因为 x86-64 的 TSO 模型本来就禁止 LoadLoad / LoadStore / StoreStore 重排，acquire/release 需要的硬件保证本就成立，编译器只需要**抑制自己的重排**，不必发出任何指令。实测中 `atomic_thread_fence(acquire)` 和 `atomic_thread_fence(release)` 编译出的函数体是空的：

```asm
_Z9fence_acqv:
    ret
_Z9fence_relv:
    ret
```

在 ARM64 上它们分别要变成 `dmb ishld` / `dmb ish`，是实打实的指令。**「x86 上试出来没问题」不能作为内存序正确的证据。**

### 2.4 release-acquire 配对：最重要的一张图

这是整篇文档最需要记住的机制。它让**非原子数据**也能安全跨线程传递：

```
              线程 A（发布方）                                 线程 B（消费方）
   ┌────────────────────────────────────┐
   │  buf[0] = 11;                      │ ┐
   │  buf[1] = 22;                      │ │ 全是普通 int，
   │  buf[2] = 33;                      │ │ 没有任何原子性
   │  buf[3] = 44;                      │ ┘
   ├────────────────────────────────────┤
   │  ready.store(true, release);     ●─┼──┐
   └────────────────────────────────────┘  │
                                           │  synchronizes-with
              「之前的写不许跨过这条线」        │  （B 必须真的读到 A 写的那个值）
                                           │
                                           ▼
                        ┌───────────────────────────────────────────┐
                        │  while (!ready.load(acquire)) { yield(); }○│
                        ├───────────────────────────────────────────┤
                        │  sum = buf[0]+buf[1]+buf[2]+buf[3];       │
                        │        ↑ 保证读到 11/22/33/44，不会读到 0   │
                        └───────────────────────────────────────────┘
                             「之后的读不许提到这条线之前」
```

三条必须同时成立的条件，缺一条保证就失效：

1. **A 的写必须在 release store 之前**（sequenced-before）
2. **B 必须真的读到了 A 写进去的那个值**——只是「load 了一次」不够，值必须来自那次 release store
3. **B 的读必须在 acquire load 之后**（sequenced-before）

`demo2_atomic` 的输出验证了它：

```
release-acquire 发布数组：consumer 读到的和 = 110（恒为 110，非原子数据也安全）
```

反过来看，如果把 `release`/`acquire` 换成 `relaxed`，`buf` 的四次写就完全可能被重排到 `ready.store` 之后，consumer 读到 `ready == true` 时看到的可能是 `0+0+0+0`，而且这段代码同时构成数据竞争（普通 int 的跨线程读写没有 happens-before）→ UB。

**心法**：release 是「打包发货」，acquire 是「签收拆包」。锁的 `unlock` 是 release，`lock` 是 acquire，这就是「持锁修改的数据下一个持锁者一定能看到」的原理。

### 2.5 relaxed：什么时候可以用

**可以用的场景**（判据：这个原子变量的值本身就是全部信息，不用它给别的数据「担保」）：

```cpp
// ① 纯计数器 / 统计量：只要最终总数对
std::atomic<long long> requests(0);
requests.fetch_add(1, std::memory_order_relaxed);

// ② 停止标志的轮询：晚看到几纳秒无所谓
std::atomic<bool> stop(false);
while (!stop.load(std::memory_order_relaxed)) { do_work(); }

// ③ shared_ptr 式引用计数的「增加」（减少必须是 acq_rel，见下）
count.fetch_add(1, std::memory_order_relaxed);
```

**不能用的场景**：

```cpp
// ✗ 当锁用：临界区里对其它数据的读写没有任何顺序保证
while (locked.exchange(true, std::memory_order_relaxed)) {}
shared_data = compute();      // 别的线程拿到锁后可能看不到这次写
locked.store(false, std::memory_order_relaxed);

// ✗ 发布数据：ready 为 true 时 payload 可能还没写进去
payload = build();
ready.store(true, std::memory_order_relaxed);

// ✗ 引用计数的减少：必须 acq_rel，否则「最后一个减到 0 的线程」
//    可能看不到别的线程在释放引用前对对象做的写，析构时读到脏数据
if (count.fetch_sub(1, std::memory_order_acq_rel) == 1) { delete ptr; }
```

一个反直觉的推论：**用 relaxed 甚至无法保证两个线程对「两个变量谁先变」达成一致**。这不是实现缺陷，是 relaxed 的定义。

### 2.6 CAS：compare_exchange_weak vs strong

CAS（compare-and-swap）是无锁编程的基本工具。语义是：**如果当前值等于 `expected`，就写入 `desired` 并返回 true；否则把 `expected` 更新为当前实际值并返回 false**。

```cpp
bool compare_exchange_weak  (T& expected, T desired,
                             memory_order success, memory_order failure);
bool compare_exchange_strong(T& expected, T desired,
                             memory_order success, memory_order failure);
```

| | `weak` | `strong` |
|---|---|---|
| 值相等时是否可能失败 | **可能**（spurious failure，虚假失败） | 不可能 |
| 实现代价 | 在 LL/SC 架构（ARM/POWER）上就是一对 `ldaxr`/`stlxr`，最便宜 | LL/SC 架构上需要额外的重试循环包一层 |
| 用法 | **必须**写在循环里 | 可以单次调用 |
| 选择 | 本来就要循环重试 → 用 weak | 只试一次、失败就做别的 → 用 strong |

虚假失败的物理原因：ARM/POWER 没有单条 CAS 指令，用 load-linked / store-conditional 实现。中间被中断、上下文切换、或同一 cache line 上别的地址被写，`stlxr` 就会失败，即使目标值没变。x86 有 `lock cmpxchg`，`weak` 和 `strong` 生成的代码相同。

**标准循环写法**（`demo2_atomic` 里用它实现了 atomic 没提供的 `fetch_max`）：

```cpp
void fetch_max(std::atomic<int>& target, int value)
{
    int expected = target.load(std::memory_order_relaxed);
    while (expected < value
           && !target.compare_exchange_weak(expected, value,
                                            std::memory_order_acq_rel,   // 成功时
                                            std::memory_order_relaxed))  // 失败时
    {
        // 循环体为空：失败时 expected 已被 CAS 自动写成当前实际值，直接重试
    }
}
```

两个关键点：**`expected` 是引用，失败时会被覆盖**，所以循环体里不需要重新 load；失败分支不需要 acquire 语义（什么也没读到），用 `relaxed` 省一点。

其它 RMW 操作都返回**操作前的旧值**（`demo2_atomic` 实测）：

```
fetch_add(5) 返回旧值 10，现在 = 15
fetch_sub(3) 返回旧值 15，现在 = 12
exchange(99)  返回旧值 12，现在 = 99
CAS(99 -> 100) 成功=1，现在 = 100
CAS(99 -> 200) 成功=0，expect 被改写为实际值 100
```

整数类型还有 `fetch_and` / `fetch_or` / `fetch_xor`，以及 `++` / `--` / `+=` 运算符重载（等价于 `seq_cst` 的 `fetch_*`）。指针类型有 `fetch_add`/`fetch_sub`（按元素步进）。浮点的 `fetch_add` 是 C++20 才有的。

### 2.7 atomic_flag 与手写自旋锁

`std::atomic_flag` 是标准**保证一定 lock-free** 的唯一类型。它只有两个操作：`test_and_set()`（置位并返回旧值）和 `clear()`。C++20 之前它连「读当前值」都做不到（`test()` 是 C++20 加的）。

```cpp
class SpinLock
{
public:
    SpinLock()
    {
        flag_.clear(std::memory_order_relaxed);
    }

    void lock()
    {
        // test_and_set 返回旧值：旧值为 true 说明别人持锁，继续转
        // acquire：保证「进入临界区之后的读」不会被重排到加锁之前
        while (flag_.test_and_set(std::memory_order_acquire))
        {
            std::this_thread::yield();
        }
    }

    void unlock()
    {
        // release：保证「临界区内的写」在下一个持锁者看来全部已完成
        flag_.clear(std::memory_order_release);
    }

private:
    std::atomic_flag flag_;
};
```

**为什么必须是 acquire/release 而不是 relaxed？** 换成 relaxed 之后，`demo3_spinlock` 里的计数结果依然正确——因为 `test_and_set` 本身的不可分割性不受 order 影响。但那只是这个例子恰好只有一个 `++`：

```
自旋锁保护下的累加结果 = 200000（期望 200000，恒等）
```

真实的临界区里会读写多个变量。用 relaxed 时，编译器和 CPU 都有权把临界区内的读提到 `lock()` 之前、把写推到 `unlock()` 之后，锁就完全失去意义了。**锁的 `lock` 必须是 acquire、`unlock` 必须是 release，这是「锁」这个抽象的定义的一部分。**

**自旋锁的适用范围很窄**：只有在「临界区极短（几十条指令）+ 竞争不激烈 + 线程数不超过核数」时才比 `std::mutex` 快。否则自旋线程会白烧 CPU，甚至在超线程/单核上把持锁线程挤走。工程默认应该用 `std::mutex`——glibc 的实现本身就先自旋一小段再进内核 futex 等待。

另外两个细节：真正的高质量自旋锁应该用 `_mm_pause()` / `__builtin_ia32_pause()`（x86 的 `PAUSE` 指令）而非 `yield()`，并且用「先只读 test，观察到空闲再 test_and_set」的 TTAS 结构减少 cache line 争抢。C++11 没有标准的 pause，示例里用 `yield()` 代替。

### 2.8 std::atomic_thread_fence

fence 是**不绑定到任何具体变量**的独立屏障：

```cpp
std::atomic_thread_fence(std::memory_order_release);
```

它与「带 order 的原子操作」大致可以互换：

| 写法 | 等价形式 |
|------|---------|
| `x.store(v, release)` | `atomic_thread_fence(release); x.store(v, relaxed);` |
| `x.load(acquire)` | `x.load(relaxed); atomic_thread_fence(acquire);` |

但 fence 的语义**更强也更宽**：它约束该线程内**所有**内存操作，而不只是与某一个变量相关的那些。所以 fence 是更粗的锤子，性能通常不会更好，而代码更难验证。

`atomic_signal_fence` 是它的近亲：只阻止**编译器**重排，不发出任何 CPU 指令，专门用于「同一线程内主流程与信号处理器之间」的同步。

**日常建议：优先用带 order 的原子操作，只在实现底层原语时才考虑 fence。**

### 2.9 陷阱清单

**① `atomic<T>` 不等于「整段逻辑原子」。** 这是最常见的误解：

```cpp
std::atomic<int> n(0);

if (n.load() == 0)     // ← 这里到下一行之间，别的线程可以插进来
{
    n.store(1);        // 两个线程可能都通过了检查，都执行了 store
}

// 正确：用一次 RMW 完成「检查+修改」
int expected = 0;
if (n.compare_exchange_strong(expected, 1)) { /* 我是唯一成功的那个 */ }
```

同理 `n = n + 1` 不是原子的（它是一次 load 加一次 store），必须写 `n.fetch_add(1)` 或 `++n`。

**② `shared_ptr` 的引用计数是原子的，指向的对象不是。**

```cpp
std::shared_ptr<Config> p = get();
// 多线程同时 copy p、销毁副本：安全（控制块的计数是原子的）
// 多线程同时 p->modify()：不安全（对象本身没有任何保护）
// 多线程同时对同一个 shared_ptr 变量赋值：不安全（C++11 需要 std::atomic_store(&p, ...) 系列自由函数；C++20 才有 std::atomic<std::shared_ptr<T>>）
```

**③ ABA 问题。** CAS 只比较值，不知道值「变过又变回来」。典型场景是无锁栈：线程 1 读到栈顶 A，准备 CAS 把栈顶换成 A->next；期间线程 2 弹出 A、弹出 B、又压回 A（这次 A 的 next 变了，甚至 A 被 free 后重新分配到同一地址）。线程 1 的 CAS 看到栈顶仍是 A，成功，但链表已经损坏。

解法都不便宜：带版本号的双字 CAS（需要 `cmpxchg16b`，即 `-mcx16`）、hazard pointer、epoch-based reclamation、`atomic<shared_ptr>`（C++20）。

**④ 无锁编程的难度警告。** 无锁数据结构的正确性依赖三件极难同时验证的事：内存序、ABA、内存回收（何时能安全 `delete` 一个可能仍被别人读的节点）。这类代码在 x86 上测一万次通过，换到 ARM 上五分钟就崩，而且 bug 只在高负载下出现。详见 [7.3](#73-不要自己写无锁数据结构)。

### 2.10 场景：SPSC 无锁环形缓冲区

**单生产者单消费者**是无锁编程里唯一容易做对的情形：`head_` 只有生产者写、`tail_` 只有消费者写，所以**根本不需要 CAS**，一对 release/acquire 就够。

```cpp
template <typename T, std::size_t N>   // N 必须是 2 的幂
class SpscRing
{
public:
    SpscRing() : head_(0), tail_(0) {}

    bool push(const T& value)
    {
        const std::size_t head = head_.load(std::memory_order_relaxed);  // 只有我写，relaxed 够
        const std::size_t next = (head + 1) & (N - 1);
        if (next == tail_.load(std::memory_order_acquire))
        {
            return false;   // 满：故意留一个空位来区分「满」和「空」
        }
        buffer_[head] = value;
        head_.store(next, std::memory_order_release);   // 数据写完了才让对方看见
        return true;
    }

    bool pop(T& out)
    {
        const std::size_t tail = tail_.load(std::memory_order_relaxed);
        if (tail == head_.load(std::memory_order_acquire))
        {
            return false;   // 空
        }
        out = buffer_[tail];
        tail_.store((tail + 1) & (N - 1), std::memory_order_release);
        return true;
    }

private:
    T buffer_[N];
    std::atomic<std::size_t> head_;   // 生产者写，消费者读
    std::atomic<std::size_t> tail_;   // 消费者写，生产者读
};
```

四处内存序的作用一一对应：

| 位置 | order | 理由 |
|------|-------|------|
| `push` 读 `head_` | `relaxed` | 只有生产者自己写它，读自己的写不需要同步 |
| `push` 读 `tail_` | `acquire` | 要和消费者的 `tail_.store(release)` 配对，才能确定「消费者真的取走了那个槽位、不会再读它」 |
| `push` 写 `head_` | `release` | 发布 `buffer_[head] = value` 这次普通写 |
| `pop` 读 `head_` | `acquire` | 和生产者的 `head_.store(release)` 配对，保证读 `buffer_[tail]` 时数据已写完 |

`demo4_spsc_ring` 用 64 槽缓冲区搬运 10 万个整数，结果恒定：

```
收到 100000 个元素，求和 = 5000050000（期望 5000050000，恒等）
```

**生产环境还要加一样东西**：`head_` 和 `tail_` 应该各自 `alignas(64)` 分开，否则它们在同一 cache line 上，生产者和消费者会疯狂抢这条 line（伪共享，见 [7.2](#72-伪共享false-sharing)）。示例为了突出内存序逻辑省掉了这一步。

---

## 3. std::thread

### 3.1 原理：OS 线程的 RAII 句柄

`std::thread` 不是「一个线程」，而是**一个操作系统线程的句柄**。它在 libstdc++ 里就是一层薄薄的包装：

```
std::thread 对象（栈上，8 字节）        操作系统线程
┌────────────────────┐
│ native_handle_type │ ────────────→   pthread_t → 内核 task_struct
│  （pthread_t）      │                 独立栈（默认 8 MB）、独立寄存器上下文
└────────────────────┘                 共享地址空间、文件描述符表
```

关键性质：

- **构造即启动**。没有 `start()` 方法，`std::thread t(f)` 返回时新线程已经在跑（或至少已被创建）。
- **move-only**。线程所有权是唯一的：拷贝构造和拷贝赋值被删除，只能 `std::move`。详见 [`cpp11_move_semantics_tutorial.md`](./cpp11_move_semantics_tutorial.md)。
- **`joinable()` 表示「还持有一个未回收的线程」**。默认构造的、已 join 的、已 detach 的、被移走的 `thread` 都不 joinable。
- 可调用对象可以是函数指针、函数对象、lambda、`std::bind` 表达式、成员函数指针（第二个参数传对象指针/引用）。lambda 是最常见的写法，见 [`lambda_tutorial.md`](../misc/lambda_tutorial.md)。

### 3.2 参数传递：最容易出错的地方

`std::thread` 的构造函数用变参模板 + 完美转发接收参数（见 [`cpp11_constexpr_template_tutorial.md`](./cpp11_constexpr_template_tutorial.md)），但它做的事有一个决定性的细节：

> **所有参数都会被拷贝或移动到「线程自己的存储」里，然后以右值的形式传给可调用对象。**

原因很好理解：创建者随时可能离开当前作用域，线程不能持有指向创建者栈帧的东西。这个设计导出三个后果：

**① 想传引用必须用 `std::ref`。**

```cpp
void add_ten(int& target) { target += 10; }

int value = 1;
std::thread t(add_ten, value);              // 编译错误：内部的右值副本无法绑定到 int&
std::thread t(add_ten, std::ref(value));    // 正确：传的是 reference_wrapper
```

`demo5_thread` 的实测：

```
按值传参后 value = 1（线程改的是拷贝，外面不变）
std::ref 传参后 value = 11（真的改到了原变量）
```

注意 `std::thread(f, value)` 在形参是 `int&` 时是**编译错误**而不是静默拷贝——这点比 `std::bind` 友好。但形参是 `const int&` 时就会静默拷贝一份，你以为避免了拷贝，其实拷了两次。

**② 隐式转换发生在新线程里，不是创建线程时。** 这是个真实的悬垂陷阱：

```cpp
void log(const std::string& msg);

void oops(int id)
{
    char buffer[64];
    std::sprintf(buffer, "id = %d", id);
    std::thread t(log, buffer);   // 危险：buffer 以 char* 拷进线程存储，
    t.detach();                   // char* → std::string 的转换在新线程里才做
}                                 // oops 返回，buffer 销毁 → 悬垂

// 修复：在创建线程之前完成转换
std::thread t(log, std::string(buffer));
```

**③ 只能移动的参数要显式 `std::move`。**

```cpp
std::unique_ptr<Task> task(new Task);
std::thread t(process, std::move(task));    // 所有权转入线程存储
```

**④ 用 `std::ref` 传的引用，生命周期风险完全由你负责。** 这和 lambda 的 `[&]` 捕获是同一个坑：只要线程可能活得比被引用对象长，就必须改成拷贝/移动或 `shared_ptr`。

### 3.3 join / detach，以及为什么不 join 会 terminate

`std::thread` 的析构函数只有一句判断：

```cpp
~thread()
{
    if (joinable())
    {
        std::terminate();   // 直接杀进程
    }
}
```

| 操作 | 语义 | 之后 |
|------|------|------|
| `join()` | 阻塞直到线程结束，回收其资源 | 不再 joinable |
| `detach()` | 放弃对线程的所有控制，让它自己跑完自行回收 | 不再 joinable；**无法再获知它是否结束** |
| 都不做就析构 | `std::terminate()` | 进程死 |

**标准为什么选择 terminate 这个看起来最粗暴的方案？** 因为另外两个默认值都更糟：

- **默认 join**：`~thread` 会隐式阻塞。一个异常沿栈向上传播时突然卡在某个析构函数里等一个可能永不结束的线程，这违反「析构函数应该快速且不抛」的基本预期，而且这种阻塞在代码里完全看不见。
- **默认 detach**：线程会继续访问已经销毁的栈变量（引用捕获、`std::ref` 参数），变成静默的内存损坏。

terminate 的好处是**立刻、响亮、在开发阶段就暴露**。它是一个刻意的设计选择：迫使你每次都显式表态。

`detach` 的线程叫 daemon thread，两个必须注意的点：detach 后的线程**不能**引用创建者的任何局部对象；`main` 返回时 detach 的线程会被强行终止（不跑析构函数），所以它不适合承担必须完成的工作。

### 3.4 RAII 包装：joining_thread

`std::terminate` 的规则让「异常安全的线程管理」变得繁琐——手写 try/catch 包住 `join()` 又冗长又容易漏。标准解法是 RAII，但 C++11 没提供，得自己写（C++20 的 `std::jthread` 就是这个，还多了 stop_token）：

```cpp
class joining_thread
{
public:
    joining_thread() {}

    // 变参完美转发：和 std::thread 的构造函数签名一致
    template <typename Callable, typename... Args>
    explicit joining_thread(Callable&& f, Args&&... args)
        : thread_(std::forward<Callable>(f), std::forward<Args>(args)...)
    {
    }

    explicit joining_thread(std::thread t) : thread_(std::move(t)) {}

    joining_thread(joining_thread&& other) : thread_(std::move(other.thread_)) {}

    joining_thread& operator=(joining_thread&& other)
    {
        if (thread_.joinable())
        {
            thread_.join();      // 先收掉自己手上的线程，否则赋值会 terminate
        }
        thread_ = std::move(other.thread_);
        return *this;
    }

    ~joining_thread()
    {
        if (thread_.joinable())
        {
            thread_.join();      // 无论正常返回还是抛异常，都不会 terminate
        }
    }

private:
    std::thread thread_;

    joining_thread(const joining_thread&);              // C++11 也可以写 = delete
    joining_thread& operator=(const joining_thread&);
};
```

两个实现细节：移动赋值里**必须先 join 自己原有的线程**，否则 `thread_ = std::move(...)` 会在一个 joinable 的 thread 上赋值，那也是 terminate。变参构造模板在真实工程里应该加 SFINAE（`std::enable_if` + `is_same`）排除「用另一个 `joining_thread` 的非 const 左值构造」的情形，否则它会比拷贝构造更匹配。

管理一批线程时，`std::vector<std::thread>` 也需要同样的收尾纪律：

```cpp
std::vector<std::thread> workers;
for (unsigned i = 0; i < n; ++i)
{
    workers.push_back(std::thread(work, i));
}
for (std::size_t i = 0; i < workers.size(); ++i)
{
    workers[i].join();        // 中间任何一处抛异常，剩下的线程就漏了 → terminate
}
```

生产代码里应该把这个循环放进一个 RAII 类的析构函数，或者直接用线程池（[第 5.4 节](#54-packaged_task-与极简线程池)）。

### 3.5 常用接口

| 接口 | 说明 |
|------|------|
| `std::thread::hardware_concurrency()` | 硬件支持的并发线程数**提示**。可能返回 0（信息不可用），也不反映 cgroup / CPU 亲和性限制，容器里常常严重高估 |
| `t.get_id()` / `std::this_thread::get_id()` | `std::thread::id`，可比较、可哈希、可 `<<` 输出；默认构造的 id 表示「不代表任何线程」 |
| `std::this_thread::sleep_for(d)` / `sleep_until(tp)` | 基于 `<chrono>`（见 [`cpp11_stdlib_tutorial.md`](./cpp11_stdlib_tutorial.md)）。实际睡眠时间**至少**是 `d`，受调度精度影响 |
| `std::this_thread::yield()` | 提示调度器「可以把 CPU 让给别人」。自旋等待里用它避免独占 CPU；不保证真的切换 |
| `t.native_handle()` | 拿到 `pthread_t`，用于设置线程名（`pthread_setname_np`）、优先级、CPU 亲和性等标准没有覆盖的功能 |
| `t.swap(other)` / `std::swap` | 交换两个句柄 |

`demo5_thread` 在本机输出 `hardware_concurrency() = 14`。**不要用它当线程池大小的唯一依据**：容器内应该读 cgroup 配额，I/O 密集型任务应该开得比核数多。

### 3.6 异常安全：线程函数抛出异常会杀掉整个进程

```cpp
std::thread t([] { throw std::runtime_error("boom"); });
t.join();     // 到不了这里
```

异常从线程函数逃出去时，`std::terminate` 被调用，**整个进程死掉**。异常**不会**传播到创建线程的那一方——两个线程有两个独立的栈，栈展开机制没有跨线程的通路。

所以线程函数必须自己兜底：

```cpp
std::thread t([] {
    try
    {
        do_work();
    }
    catch (const std::exception& e)
    {
        log(e.what());     // 或者存进 exception_ptr 交给主线程，见 5.7
    }
});
```

这正是 `std::future` 存在的第二个理由（第一个是传返回值）：它把异常自动装进共享状态，在 `get()` 处重新抛出，让「跨线程传播异常」变成默认行为。**能用 `future` / `packaged_task` 的地方就不要裸用 `std::thread`。**

### 3.7 thread_local 存储期

`thread_local` 是 C++11 新增的第四种存储期（前三种是 static、automatic、dynamic）。语义是**每个线程各有一份独立实例**。

| | `static` 局部变量 | `thread_local` 局部变量 |
|---|---|---|
| 实例数 | 整个程序 1 份 | 每线程 1 份 |
| 初始化时机 | 首次执行到声明处（C++11 起线程安全） | **每个线程**首次执行到声明处 |
| 销毁时机 | 程序退出（逆序） | **该线程退出**时（逆序） |
| 需要加锁保护吗 | 需要 | **不需要**（其它线程访问不到） |
| 访问开销 | 直接寻址 | 通过 TLS 块间接寻址（x86-64 上是 `%fs` 段寄存器偏移，很便宜） |

可以修饰命名空间作用域变量、静态数据成员、函数内局部变量（此时隐含 static）。

`demo5_thread` 演示了完整的生命周期：

```
  [TLS] 构造，线程 id 哈希 = 862（每次运行可能不同）
  [TLS] worker-A 看到的 t_call_count = 3（每个线程都是 3，互不影响）
  [TLS] 析构，owner = worker-A
  [TLS] 构造，线程 id 哈希 = 198（每次运行可能不同）
  [TLS] worker-B 看到的 t_call_count = 3（每个线程都是 3，互不影响）
  [TLS] 析构，owner = worker-B
主线程的 t_call_count = 0（主线程从未 ++ 过，仍是 0）
```

两个线程各自构造、各自析构、互不干扰；主线程从未触碰那个 `TlsTracer`，所以它在主线程里**根本没被构造**（非平凡类型的 `thread_local` 是惰性初始化的，实现上通过一个 guard 变量 + `__cxa_thread_atexit` 注册析构）。

**典型用途**：每线程的日志缓冲区、随机数引擎（`std::mt19937` 不是线程安全的，每线程一个最省事）、内存池的 per-thread free list、错误码（`errno` 本身就是 `thread_local`）、调用栈深度计数。

**陷阱**：`detach` 的线程如果在 `main` 返回后被强行终止，它的 `thread_local` 析构函数**不会**运行；动态库卸载时 `thread_local` 的销毁时机在部分平台上有坑；构造函数抛异常会导致 `std::terminate`；`thread_local` 变量的地址不能在线程间传递。

---

## 4. 互斥与同步：mutex / lock / condition_variable

### 4.1 mutex 家族

C++11 提供四种互斥量，C++14/17 各补了一种：

| 类型 | 版本 | 可重复加锁 | 支持超时 | 说明 |
|------|------|-----------|---------|------|
| `std::mutex` | C++11 | ❌ 同线程再 lock 是 UB | ❌ | 默认选择。glibc 实现：先自旋一小段，再进内核 futex 等待 |
| `std::recursive_mutex` | C++11 | ✅ 同线程可嵌套（内部计数，unlock 次数要匹配） | ❌ | 通常是设计不良的信号；见 [4.7](#47-陷阱清单) |
| `std::timed_mutex` | C++11 | ❌ | ✅ `try_lock_for` / `try_lock_until` | 需要「拿不到锁就干别的」时用 |
| `std::recursive_timed_mutex` | C++11 | ✅ | ✅ | 上面两者的组合 |
| `std::shared_timed_mutex` | C++14 | ❌ | ✅ | 读写锁：多个读者共享，写者独占 |
| `std::shared_mutex` | C++17 | ❌ | ❌ | 不带超时的读写锁，比 C++14 版轻 |

统一的成员函数是 `lock()` / `try_lock()` / `unlock()`。**但正确的代码里几乎不应该出现直接调用它们**：任何在 `lock()` 和 `unlock()` 之间的 `return`、`break`、`continue` 或异常都会漏掉 `unlock()`。永远用 RAII。

读写锁（`shared_mutex`）看起来很美，实际收益常常低于预期：它自身的实现比 `mutex` 复杂得多（要维护读者计数、处理写者饥饿），只有在「读操作占绝对多数且每次读耗时较长」时才划算。短临界区上它往往比普通 `mutex` 更慢。

### 4.2 lock_guard vs unique_lock 与三个标签

| | `std::lock_guard` | `std::unique_lock` |
|---|---|---|
| 开销 | 一个引用，通常完全被优化掉 | 引用 + 一个 `bool`（是否持锁） |
| 构造时加锁 | 总是（除 `adopt_lock`） | 可延迟 / 可尝试 / 可超时 |
| 中途 `unlock()` / 再 `lock()` | ❌ | ✅ |
| 可移动（转移锁所有权） | ❌ | ✅ move-only |
| 配合 `condition_variable::wait` | ❌ | ✅ **必须用它** |
| `owns_lock()` 查询 | ❌ | ✅ |
| 选择 | 默认用它 | 需要上面任一能力时 |

C++17 还有 `std::scoped_lock`（可变参数版 `lock_guard`，一次锁多个）和 `std::shared_lock`（配 `shared_mutex` 的读锁 RAII）。

三个标签结构体控制构造时的行为：

| 标签 | 构造时做什么 | 用途 |
|------|-------------|------|
| `std::defer_lock` | **不加锁** | 稍后手动 `lock()`；或者先构造好一批 lock 对象，再用 `std::lock` 一次性加锁 |
| `std::try_to_lock` | 调 `try_lock()`，拿不到就算了 | 「能拿到锁就顺手做点事，拿不到就跳过」，配 `owns_lock()` 判断 |
| `std::adopt_lock` | **假定调用者已经持锁**，只负责析构时解锁 | 配合 `std::lock(m1, m2)` 使用 |

`demo6_mutex_cv` 的实测：

```
defer_lock 构造后 owns_lock = 0
手动 lock() 后 owns_lock = 1
手动 unlock() 后 owns_lock = 0
try_to_lock 是否拿到锁 = 1
```

`unique_lock` 可移动这一点让「从函数返回一把已持有的锁」成为可能：

```cpp
std::unique_lock<std::mutex> acquire_and_prepare()
{
    std::unique_lock<std::mutex> lk(mutex_);
    prepare();
    return lk;           // 锁的所有权随返回值转移给调用者
}
```

### 4.3 死锁：条件、示例与三种解法

**四个必要条件**（Coffman 条件，同时成立才可能死锁，破坏任一即可）：

| 条件 | 含义 | 在 C++ 里如何破坏 |
|------|------|------------------|
| **互斥** | 资源不能共享 | 通常无法破坏（锁的本质） |
| **持有并等待** | 拿着 A 去等 B | `std::lock` 一次性加锁；或先放开 A 再拿 B |
| **不可剥夺** | 别人不能抢走你的锁 | `try_lock` + 超时退避 |
| **循环等待** | 存在等待环 | **固定加锁顺序**（最常用）；层级锁 |

**经典的双锁死锁**：

```cpp
void transfer(Account& from, Account& to, long long amount)
{
    std::lock_guard<std::mutex> lk1(from.mutex_);    // 先锁 from
    std::lock_guard<std::mutex> lk2(to.mutex_);      // 再锁 to
    from.balance_ -= amount;
    to.balance_ += amount;
}
```

单看没问题，两个方向同时调用就死：

```
      线程 1: transfer(alice, bob)          线程 2: transfer(bob, alice)
      ───────────────────────────          ───────────────────────────
 t1   lock(alice.m)   ✔ 拿到
 t2                                        lock(bob.m)     ✔ 拿到
 t3   lock(bob.m)     ✘ 阻塞（线程 2 持有）
 t4                                        lock(alice.m)   ✘ 阻塞（线程 1 持有）
      ═══════════════════ 双方永久互等，进程挂死 ═══════════════════
```

注意这里循环等待环是**运行期才形成**的，源码里只有一处加锁顺序——所以代码审查很难发现，而且它只在特定交错下触发，测试常常漏过。

**解法一：固定全局加锁顺序。** 按某个与业务无关的稳定量排序，最常用的是地址：

```cpp
std::mutex* first  = &from.mutex_;
std::mutex* second = &to.mutex_;
if (first > second)
{
    std::swap(first, second);      // 无论调用方向如何，加锁顺序都一致
}
std::lock_guard<std::mutex> lk1(*first);
std::lock_guard<std::mutex> lk2(*second);
```

**解法二：`std::lock` 一次性加多把锁**（推荐）：

```cpp
friend void transfer(Account& from, Account& to, long long amount)
{
    if (&from == &to)
    {
        return;      // 自己转给自己会对同一把 mutex 加锁两次 → UB
    }
    std::lock(from.mutex_, to.mutex_);
    // adopt_lock：锁已经拿到了，lock_guard 只负责析构时解锁
    std::lock_guard<std::mutex> lk1(from.mutex_, std::adopt_lock);
    std::lock_guard<std::mutex> lk2(to.mutex_, std::adopt_lock);
    from.balance_ -= amount;
    to.balance_ += amount;
}
```

`std::lock` **不是简单地按顺序 lock**，它用 **try-and-back-off** 算法：

```
1. 对第一把锁调用阻塞的 lock()
2. 对剩下每把锁依次调用 try_lock()
3. 若某把 try_lock 失败：
     解锁已经拿到的全部锁
     把「失败的那把」提升为下一轮的第一把（对它阻塞 lock）
     回到步骤 2 重试
4. 全部成功 → 返回；期间任何异常都会解锁已获得的锁（异常安全）
```

关键点是**它绝不会「持有一把锁并阻塞地等另一把」**——非首把锁只用 `try_lock`。持有并等待这个条件被破坏了，所以不可能死锁。代价是竞争激烈时可能反复重试（活锁风险极低，因为每轮换一把锁做阻塞等待）。

`demo6_mutex_cv` 用 4 个线程做 8000 次双向转账验证：

```
std::lock 双向转账后：alice=1000 bob=1000 总额=2000（恒为 2000，无死锁）
```

**解法三：层级锁（hierarchical mutex）。** 给每把锁一个层级号，规定**只能按层级递减的顺序加锁**，运行期检查并在违规时抛异常。它把「加锁顺序」从一个靠人记的约定变成了可执行的断言：

```cpp
class hierarchical_mutex
{
public:
    explicit hierarchical_mutex(unsigned long level)
        : level_(level), previous_(0)
    {
    }

    void lock()
    {
        if (this_thread_level_ <= level_)
        {
            throw std::logic_error("违反锁层级顺序");
        }
        mutex_.lock();
        previous_ = this_thread_level_;    // 保存以便 unlock 时恢复
        this_thread_level_ = level_;
    }

    void unlock()
    {
        if (this_thread_level_ != level_)
        {
            throw std::logic_error("解锁顺序错误");
        }
        this_thread_level_ = previous_;
        mutex_.unlock();
    }

    bool try_lock()
    {
        if (this_thread_level_ <= level_)
        {
            throw std::logic_error("违反锁层级顺序");
        }
        if (!mutex_.try_lock())
        {
            return false;
        }
        previous_ = this_thread_level_;
        this_thread_level_ = level_;
        return true;
    }

private:
    std::mutex mutex_;
    const unsigned long level_;
    unsigned long previous_;
    // 每线程各自记录「当前持有的最低层级」，初值是最大值（还没拿任何锁）
    static thread_local unsigned long this_thread_level_;
};

thread_local unsigned long hierarchical_mutex::this_thread_level_ = ULONG_MAX;
```

`this_thread_level_` 是 `thread_local` 的——层级是**每个线程的加锁历史**，不是全局状态。这个类满足 Lockable 概念，所以可以直接塞进 `lock_guard` / `unique_lock` / `std::lock`。代价是每次加锁多两次 TLS 访问，通常可以接受，尤其是只在 Debug 构建里启用时。

### 4.4 condition_variable：原理与两个不同的「唤醒问题」

`std::condition_variable` 解决的是「等待某个条件成立」。为什么不能自己写循环？

```cpp
// 忙等：白烧 CPU，还可能因为 shared_ 没有保护而是 UB
while (!ready) {}

// 睡一会儿再查：延迟和 CPU 占用之间怎么选都不对
while (!ready) { std::this_thread::sleep_for(std::chrono::milliseconds(10)); }
```

`condition_variable` 的核心能力是一个**原子的三步操作**：

```
  cv.wait(lk) 的内部时序（lk 必须已持锁）
  ──────────────────────────────────────────────────────────────
  ① 把「当前线程」加入 cv 的等待队列          ┐ 这三步对外
  ② 解锁 lk（让别人能进临界区去修改条件）      │ 是原子的：
  ③ 让线程进入阻塞（内核 futex_wait）        ┘ 不存在「已解锁但还没入队」的窗口

              ...被 notify 唤醒 / 或虚假唤醒...

  ④ 重新加锁 lk（可能要排队等）
  ⑤ wait 返回，此时你又持有锁了，可以安全检查条件
```

① 和 ② 之间不存在窗口，这是 `cv` 无法用「解锁 + 睡眠」手工模拟的原因，也是为什么 `wait` **必须**接收一个已持锁的 `unique_lock`（需要中途 unlock/lock 的能力，`lock_guard` 做不到）。

**必须使用带谓词的 wait。** 因为有两个**性质完全不同**的问题：

| 问题 | 是什么 | 后果 | 谓词如何解决 |
|------|--------|------|-------------|
| **虚假唤醒**<br>spurious wakeup | 没有任何人 `notify`，`wait` 也可能返回。POSIX 明确允许（信号中断、futex 实现细节、多核竞争窗口） | 醒来后条件其实不成立，如果直接往下走就会操作空队列 | 醒来后重新检查，不成立就继续等 |
| **丢失唤醒**<br>lost wakeup | 条件在你调用 `wait` **之前**就已经满足并 notify 过了。`cv` 没有任何记忆，那次 notify 白发了 | 条件明明成立，你却永远睡下去（**死锁**） | 进入等待前**先检查一次**，已成立就根本不 wait |

```cpp
// ✗ 两个问题都中
cv_.wait(lk);
process(queue_.front());

// ✓ 谓词版本
cv_.wait(lk, [this] { return stopped_ || !queue_.empty(); });

// 它精确等价于：
while (!(stopped_ || !queue_.empty()))
{
    cv_.wait(lk);
}
```

注意谓词版本先检查后等待的顺序：这是它同时治好两个问题的关键。**另外，修改条件时必须持有同一把 mutex**，否则「检查条件」和「notify」之间会重新出现丢失唤醒的窗口。

**`notify_one` vs `notify_all`**：

| | `notify_one` | `notify_all` |
|---|---|---|
| 唤醒 | 等待队列中的某一个（哪一个未指定） | 全部 |
| 用于 | 所有等待者**完全等价**，且一次事件只够一个人消费（如队列里加了 1 个元素） | 等待者等待的**条件不同**；或一次事件让多个人都能继续（如广播 stop、初始化完成） |
| 风险 | 唤醒了一个「谓词仍不成立」的等待者，它继续睡，而真正能继续的人没被叫醒 → **挂死** | 惊群效应（thundering herd）：n 个线程同时醒来抢同一把锁，n-1 个白醒 |

一个实用判据：**只要等待者的谓词不完全相同，就用 `notify_all`**。停止标志必须用 `notify_all`（每个等待者都要被叫起来看一眼 stop）。

`notify_*` 可以在持锁时调用也可以在锁外调用。锁外调用通常更好（避免被唤醒的线程立刻又因为拿不到锁而阻塞），但有一个例外：如果 notify 之后 cv 对象本身可能被销毁，就必须在锁内 notify。

**`condition_variable_any`** 可以配任何满足 BasicLockable 的锁类型（自定义锁、`shared_lock`、层级锁）。代价是它内部要额外维护一个 `mutex` + `condition_variable`，比 `condition_variable`（可以直接映射到 pthread 原语）慢一截，对象也更大。C++20 之前它还有一个特殊用途：配合可中断的自定义锁实现线程中断。

### 4.5 线程安全队列：完整实现

生产者-消费者是 `condition_variable` 的标准应用。关键难点不是 push/pop，而是**优雅退出**：

```cpp
template <typename T>
class BlockingQueue
{
public:
    BlockingQueue() : stopped_(false) {}

    void push(const T& value)
    {
        {
            std::lock_guard<std::mutex> lk(mutex_);
            queue_.push(value);
        }
        // 在锁外 notify：避免被唤醒的线程立刻又因为拿不到锁而阻塞
        cv_.notify_one();
    }

    // 返回 false 表示「已停止且队列已空」，消费者据此退出，不会永久阻塞
    bool wait_pop(T& out)
    {
        std::unique_lock<std::mutex> lk(mutex_);
        cv_.wait(lk, [this] { return stopped_ || !queue_.empty(); });
        if (queue_.empty())
        {
            return false;         // 此时只可能是 stopped_ == true
        }
        out = queue_.front();
        queue_.pop();
        return true;
    }

    void stop()
    {
        {
            std::lock_guard<std::mutex> lk(mutex_);
            stopped_ = true;      // 必须持锁修改，否则会有丢失唤醒的窗口
        }
        cv_.notify_all();         // 所有等待者都要醒来看一眼 stopped_
    }

private:
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::queue<T> queue_;
    bool stopped_;
};
```

设计要点：

- **谓词是 `stopped_ || !queue_.empty()`**，两个退出理由合成一个条件。
- **`stop()` 后仍然把剩余元素取完**（先判 `empty()` 才返回 false），所以是「优雅」退出而不是丢数据。想要立刻丢弃就把 `stopped_` 的检查提前。
- **`stopped_` 的修改必须持锁**。这不是为了保护 `bool` 的原子性（改成 `std::atomic<bool>` 也不行），而是为了消除「消费者检查完谓词、还没进入 wait」和「生产者置 stop + notify」之间的窗口。
- **`stop()` 用 `notify_all`**：所有消费者的谓词都变成了 true，都必须被叫醒。
- **接口返回 `bool` + 输出参数而不是返回 `T`**。返回 `T` 的话，「队列已停止」只能靠异常或 `optional`（C++17）表达；而且 `pop` 返回值时如果拷贝构造抛异常，元素已经被移出队列，就丢了（这是 `std::stack::pop()` 不返回值的同一个理由）。

`demo6_mutex_cv` 用 3 个生产者 × 5 项 + 2 个消费者验证，结果完全确定：

```
生产者-消费者：消费 15 项，和 = 1545（期望 15 项 / 1545，恒等）
```

### 4.6 call_once 与 magic static

**需求**：某个初始化只能做一次，多个线程同时到达也只能一个人做，其他人等它做完。

C++11 之前流行的做法是 double-checked locking，而它**在没有内存模型的年代根本是错的**：

```cpp
// 经典的错误代码，C++11 之前无法写对
Singleton* get()
{
    if (instance == nullptr)             // ① 无锁快速路径
    {
        std::lock_guard<std::mutex> lk(m);
        if (instance == nullptr)         // ② 加锁后再查
        {
            instance = new Singleton();  // ③
        }
    }
    return instance;                     // ④
}
```

③ 包含两步：构造对象、把指针写进 `instance`。这两步的顺序没有任何保证，别的线程可能在 ① 处读到一个**非空但指向未构造完成的对象**的指针。而且 ①/④ 与 ③ 构成数据竞争 → UB。用 `volatile` 修不了（见 1.6）。

C++11 给了两个正确答案。

**答案一：`std::call_once` + `std::once_flag`**

```cpp
class OnceConfig
{
public:
    static OnceConfig& instance()
    {
        std::call_once(flag_, &OnceConfig::init);
        return *instance_;
    }
private:
    static void init() { instance_ = new OnceConfig(); }
    static std::once_flag flag_;
    static OnceConfig* instance_;
};
std::once_flag OnceConfig::flag_;
OnceConfig* OnceConfig::instance_ = 0;
```

标准保证：`init` 恰好执行一次；`call_once` 的返回 happens-after `init` 的完成（所以你一定看到完整初始化的对象）；**如果 `init` 抛异常，`once_flag` 不被标记为已完成**，下一个调用者会重试。`once_flag` 不可拷贝不可移动。`call_once` 可以传参数（`std::call_once(flag, f, a, b)`），实现上通常映射到 `pthread_once` 或等价的 futex 逻辑。

**答案二：magic static（推荐）**

```cpp
class MagicConfig
{
public:
    static MagicConfig& instance()
    {
        static MagicConfig singleton;    // 就这一行
        return singleton;
    }
};
```

C++11 起标准明确规定：**函数内 static 局部变量的初始化是线程安全的**。如果多个线程同时到达声明处，只有一个执行初始化，其余阻塞等待完成。这个特性俗称 **magic static**。编译器生成的代码大致是：

```cpp
// 编译器为 static MagicConfig singleton; 生成的等价逻辑
if ((guard_variable & 1) == 0)                    // 快速路径：一次原子读
{
    if (__cxa_guard_acquire(&guard_variable))     // 慢速路径：加锁 + 再检查
    {
        new (&storage) MagicConfig();             // 构造
        __cxa_guard_release(&guard_variable);     // 置位（release 语义）
        __cxa_atexit(destructor, &storage);       // 注册程序退出时的析构
    }
}
```

也就是说编译器**替你写了正确的 double-checked locking**，还顺带处理了「构造抛异常时下次重试」和「程序退出时逆序析构」。

| | `call_once` | magic static |
|---|---|---|
| 代码量 | 需要 `once_flag` + 单独的 init 函数 | 一行 |
| 适用范围 | 任何初始化逻辑（不限于构造某个对象），可传参 | 只能是「初始化一个变量」 |
| 惰性 | 是 | 是 |
| 自动析构 | ❌ 要自己管（示例里故意 `new` 了不 delete） | ✅ 程序退出时逆序析构 |
| 快速路径开销 | 一次原子读 + 分支 | 一次原子读 + 分支（相同） |
| 老编译器 | 可靠 | MSVC 2013 及更早不支持（`/Zc:threadSafeInit`） |
| 建议 | 需要在多处触发同一次初始化，或初始化逻辑与对象生命周期无关时用 | **默认首选** |

`demo6_mutex_cv` 用 8 个线程同时抢两种单例：

```
8 线程抢单例：call_once 初始化次数 = 1，magic static 初始化次数 = 1，version 累加 = 176（期望 16*11=176）
```

magic static 的一个已知缺陷是**析构顺序**：它注册在 `atexit` 链上，如果两个单例互相引用，后析构的那个可能访问已析构的对象（static destruction order fiasco 的变体）。生产代码里的常见对策是「故意泄漏」（用 `new` 且不 delete，让 OS 回收）或者显式的初始化/关闭阶段。

### 4.7 陷阱清单

**① 持锁时调用用户回调 —— 最危险的一条。**

```cpp
void Registry::notify_all(int event)
{
    std::lock_guard<std::mutex> lk(mutex_);
    for (std::size_t i = 0; i < callbacks_.size(); ++i)
    {
        callbacks_[i](event);       // 灾难：回调里做什么你完全不知道
    }
}
```

回调可能：反过来调用 `Registry` 的方法（`std::mutex` 不可重入 → 死锁）、加另一把锁（引入新的加锁顺序 → 潜在死锁环）、阻塞很久（放大锁竞争）、抛异常。

标准做法是**在锁外调用回调**：

```cpp
std::vector<Callback> snapshot;
{
    std::lock_guard<std::mutex> lk(mutex_);
    snapshot = callbacks_;          // 只在锁内拷一份
}
for (std::size_t i = 0; i < snapshot.size(); ++i)
{
    snapshot[i](event);             // 锁外执行
}
```

配套示例的线程池（`worker_loop`）也严格遵守这条：任务从队列取出后，**先释放锁再执行**。

**② 用 `recursive_mutex` 掩盖设计问题。** 需要可重入通常意味着「公有函数 A 加锁后调用了同样加锁的公有函数 B」。正确的重构是把逻辑抽成一个**不加锁的私有函数**，让 A 和 B 都在加锁后调它。用 `recursive_mutex` 的代价是：你无法再断言「进入这段代码时不变量成立」——因为你可能是从自己的临界区中间递归进来的。

**③ 锁粒度：两个方向都会出错。**

```cpp
// 太粗：整个耗时操作都在锁内，并发度归零
{
    std::lock_guard<std::mutex> lk(mutex_);
    Data d = data_;
    heavy_computation(d);           // 几十毫秒，别人全在等
    result_ = d;
}

// 太细：锁的粒度小于「不变量」的范围 → 别人能看到中间状态
{ std::lock_guard<std::mutex> lk(mutex_); size_ = n; }
{ std::lock_guard<std::mutex> lk(mutex_); buffer_.resize(n); }
//  ↑ 这两行之间，size_ 和 buffer_.size() 不一致

// 合适：锁只覆盖数据访问，耗时计算在锁外
Data snapshot;
{
    std::lock_guard<std::mutex> lk(mutex_);
    snapshot = data_;
}
heavy_computation(snapshot);
{
    std::lock_guard<std::mutex> lk(mutex_);
    result_ = snapshot;
}
```

**锁保护的单位是「不变量」，不是「变量」。** 如果 `size_` 和 `buffer_` 必须一致，它们就必须在同一个临界区内一起改。

**④ 返回内部数据的引用/指针会彻底破坏封装。**

```cpp
class Registry
{
public:
    std::vector<int>& items()               // ✗ 调用者拿到引用后在锁外随便改
    {
        std::lock_guard<std::mutex> lk(mutex_);
        return items_;
    }

    std::vector<int> snapshot() const       // ✓ 返回拷贝
    {
        std::lock_guard<std::mutex> lk(mutex_);
        return items_;
    }

    template <typename F>
    void with_items(F f)                    // ✓ 或者把操作传进来，在锁内执行
    {
        std::lock_guard<std::mutex> lk(mutex_);
        f(items_);                          // 注意：这又回到了陷阱 ①，f 必须可信
    }
};
```

同类问题：`if (!q.empty()) { auto v = q.front(); }` 这种「两次调用之间条件已变」的接口本质上不可能线程安全，这就是线程安全队列必须提供 `wait_pop` 这种**复合操作**的原因。

**⑤ 忘记 `mutable`。** `const` 成员函数里要加锁，`mutex` 成员必须声明为 `mutable`。这是 `mutable` 最正当的用途之一。

---

## 5. 更高层的并发：future / promise / packaged_task / async

### 5.1 原理：共享状态

`std::future` 家族全部围绕**共享状态**（shared state）这一个概念。它是一块堆上的、引用计数的控制块，一端写、一端读：

```
    promise<int> / packaged_task / async         future<int> / shared_future<int>
   ┌──────────────────────┐                      ┌──────────────────────┐
   │  指向共享状态 ────────┼──┐              ┌────┼──── 指向共享状态      │
   └──────────────────────┘  │              │    └──────────────────────┘
    set_value(v)             │              │      get()
    set_exception(ep)        ▼              ▼      wait() / wait_for()
                    ┌────────────────────────────────────┐    valid()
                    │  共享状态（堆上，引用计数）           │
                    │ ┌────────────────────────────────┐ │
                    │ │ 结果：T 值  或  exception_ptr   │ │  ← 二者之一
                    │ ├────────────────────────────────┤ │
                    │ │ ready 标志（是否已就绪）         │ │
                    │ ├────────────────────────────────┤ │
                    │ │ mutex + condition_variable     │ │  ← get() 阻塞就靠它
                    │ ├────────────────────────────────┤ │
                    │ │ 等待队列                        │ │
                    │ ├────────────────────────────────┤ │
                    │ │ （async 专属）延迟任务 / 线程句柄 │ │
                    │ └────────────────────────────────┘ │
                    └────────────────────────────────────┘
```

`future` 提供的一切能力都由这个结构解释：

- `get()` 阻塞 = 在内部 cv 上等 ready 标志
- 结果可以是**值或异常** = 结果槽位是个 variant 式的联合，这也是为什么跨线程传异常「自动就有」（内部用 `exception_ptr`，见 [5.7](#57-exception_ptr跨线程搬运异常)）
- `future` 是 **move-only** 且 `get()` 后失效 = 它对结果有唯一所有权，`get()` 把结果**移动**出来
- `shared_future` 可拷贝 = 多个副本共享同一个状态，`get()` 返回 `const&`

### 5.2 promise 与 future

`std::promise<T>` 是共享状态的**写端**，`std::future<T>` 是**读端**：

```cpp
std::promise<int> prom;
std::future<int> fut = prom.get_future();        // 只能调一次

std::thread t([&prom] {
    prom.set_value(42);                          // 写入并唤醒等待者
});

std::cout << fut.get();                          // 42（阻塞直到就绪）
t.join();
```

| 接口 | 说明 |
|------|------|
| `prom.get_future()` | 取读端。**只能调用一次**，第二次抛 `future_error(future_already_retrieved)` |
| `prom.set_value(v)` | 写值。第二次调用抛 `promise_already_satisfied` |
| `prom.set_exception(ep)` | 写异常（一个 `exception_ptr`），`get()` 时重新抛出 |
| `prom.set_value_at_thread_exit(v)` | 值先存下，但直到本线程退出（`thread_local` 析构完成后）才标记就绪 |
| `~promise()` 未设值 | 自动设置 `future_error(broken_promise)` 异常，**避免 `get()` 永久阻塞** |
| `fut.get()` | 阻塞取结果；有异常则抛出。**只能调一次**，之后 `valid() == false` |
| `fut.wait()` | 只等就绪，不取走结果 |
| `fut.wait_for(d)` / `wait_until(tp)` | 带超时的等待，返回 `future_status` |
| `fut.valid()` | 是否还关联着共享状态 |
| `fut.share()` | 转成 `shared_future`（原 `future` 失效） |

`future_status` 三个取值：

| 值 | 含义 |
|----|------|
| `ready` | 结果已就绪 |
| `timeout` | 超时了，还没就绪 |
| `deferred` | **仅 `async(launch::deferred)` 会出现**：任务还没开始跑，且只会在 `get()` 时才跑。注意此时 `wait_for` **立刻返回**，不会等待 |

`broken_promise` 这个设计值得单独说：如果工作线程在 `set_value` 之前就抛异常退出了，`promise` 析构会自动往共享状态里塞一个异常，等待方的 `get()` 会抛 `std::future_error` 而不是永久卡住。这是标准库为你兜的一个底。

`demo7_future` 的实测输出覆盖了值、异常、超时三条路径：

```
promise 传值：fut.get() = 42
  get() 之后 fut.valid() = 0（值只能取一次）
promise 传异常：主线程接到 "promise 里抛出的异常"
wait_for(5ms) 状态 = timeout
再等结果 = 7
```

### 5.3 shared_future：多个消费者

`std::future` 是 move-only 且 `get()` 只能调一次，所以「一个结果广播给 N 个等待者」需要 `std::shared_future`：

```cpp
std::promise<std::string> prom;
std::shared_future<std::string> shared = prom.get_future().share();

for (int i = 0; i < 3; ++i)
{
    readers.push_back(std::thread([shared, i] {      // 每个线程拷一份
        use(shared.get());                            // 都能拿到，返回 const&
    }));
}
prom.set_value("广播给所有人的结果");
```

| | `future` | `shared_future` |
|---|---|---|
| 拷贝 | ❌ move-only | ✅ |
| `get()` 次数 | 1 次 | 任意多次 |
| `get()` 返回 | `T`（移动出来） | `const T&` |
| 多线程访问同一个对象 | 不安全 | **同一个对象也不安全**；正确做法是每线程持有自己的副本 |

最后一行是重点：`shared_future` 的**副本之间**是线程安全的（各自有独立的内部指针），但让多个线程同时操作**同一个** `shared_future` 对象仍然是数据竞争。所以上面示例里 lambda 用的是**按值捕获**。

### 5.4 packaged_task 与极简线程池

`std::packaged_task<R(Args...)>` 把一个可调用对象包装成「带 future 的任务」：

```cpp
std::packaged_task<int(int)> task([](int n) { return n * n; });
std::future<int> fut = task.get_future();
task(7);                       // 在这里（当前线程）执行，结果写入共享状态
std::cout << fut.get();        // 49
```

它和 `promise` 的关系：**`packaged_task` 就是「自动调用 `set_value` / `set_exception` 的 promise」**。函数正常返回 → `set_value(返回值)`；抛异常 → `set_exception(current_exception())`。

| 特性 | 说明 |
|------|------|
| 移动语义 | move-only（因为持有共享状态和可调用对象） |
| 何时执行 | 显式调用 `operator()` 时，**在调用它的那个线程里** |
| `valid()` | 是否持有任务 |
| `reset()` | 重置为新的共享状态，可以再跑一次 |
| `make_ready_at_thread_exit()` | 执行任务，但延迟到线程退出时才标记就绪 |

`packaged_task` 是**线程池的天然任务单元**：任务和它的结果通道打包在一起，投进队列，工作线程取出来直接调用即可。

```cpp
class ThreadPool
{
public:
    explicit ThreadPool(unsigned n) : stopped_(false)
    {
        for (unsigned i = 0; i < n; ++i)
        {
            workers_.push_back(std::thread(&ThreadPool::worker_loop, this));
        }
    }

    ~ThreadPool() { shutdown(); }

    // C++11 没有返回类型推导，只能用 result_of 手工算出返回类型
    template <typename F>
    std::future<typename std::result_of<F()>::type> submit(F fn)
    {
        typedef typename std::result_of<F()>::type result_type;

        // packaged_task 是 move-only，而 C++11 的 lambda 不能移动捕获，
        // 所以套一层 shared_ptr 才能塞进可拷贝的 std::function
        std::shared_ptr<std::packaged_task<result_type()> > task(
            new std::packaged_task<result_type()>(fn));
        std::future<result_type> future = task->get_future();

        {
            std::lock_guard<std::mutex> lk(mutex_);
            if (stopped_)
            {
                throw std::runtime_error("线程池已关闭，拒绝新任务");
            }
            tasks_.push([task] { (*task)(); });
        }
        cv_.notify_one();
        return future;
    }

    void shutdown()
    {
        {
            std::lock_guard<std::mutex> lk(mutex_);
            if (stopped_) { return; }
            stopped_ = true;
        }
        cv_.notify_all();
        for (std::size_t i = 0; i < workers_.size(); ++i)
        {
            if (workers_[i].joinable()) { workers_[i].join(); }
        }
    }

private:
    void worker_loop()
    {
        for (;;)
        {
            std::function<void()> task;
            {
                std::unique_lock<std::mutex> lk(mutex_);
                cv_.wait(lk, [this] { return stopped_ || !tasks_.empty(); });
                if (tasks_.empty())
                {
                    return;              // stopped_ 且没有剩余任务 → 线程退出
                }
                task = tasks_.front();
                tasks_.pop();
            }
            task();                      // 关键：在锁外执行任务
        }
    }

    std::vector<std::thread> workers_;
    std::queue<std::function<void()> > tasks_;
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    bool stopped_;
};
```

五个 C++11 特有的实现要点：

1. **`std::result_of<F()>::type` 代替返回类型推导。** C++14 才能写 `auto submit(F fn) -> ...` 的推导形式，C++17 起 `result_of` 被 `invoke_result` 取代并弃用。
2. **`shared_ptr<packaged_task>` 这层间接是必要的。** `std::function` 要求可调用对象**可拷贝**，而 `packaged_task` 是 move-only；C++11 的 lambda 又没有初始化捕获（`[t = std::move(task)]` 是 C++14），无法把它移进闭包。C++14 起可以省掉 `shared_ptr`。
3. **`std::queue<std::function<void()> >` 的空格。** C++11 已经允许 `>>`，但示例保留空格以兼容更老的风格阅读习惯。
4. **`worker_loop` 在锁外执行任务。** 见 [4.7 陷阱 ①](#47-陷阱清单)：持锁执行用户代码是死锁的头号来源。而且持锁执行等于把线程池退化成串行执行。
5. **退出条件是 `stopped_ && tasks_.empty()`。** 已提交的任务会跑完（graceful shutdown）。想要立即退出就把判断改成只看 `stopped_`。

`demo8_thread_pool` 的实测输出（结果按提交顺序取，所以完全确定）：

```
线程池工作线程数 = 4
任务结果（按提交顺序）：1 4 9 16 25 36 49 64
求和 = 204（1^2+...+8^2 = 204，恒等）
任务抛异常，get() 处重新抛出："任务内部失败"
异常之后再提交任务：线程池未受影响
shutdown 完成
```

注意第三、四行：**任务抛出的异常被 `packaged_task` 装进共享状态，在 `get()` 处重新抛出，工作线程毫发无伤。** 如果直接用 `std::thread` 跑任务，同样的异常会杀掉整个进程（见 [3.6](#36-异常安全线程函数抛出异常会杀掉整个进程)）。这是 `packaged_task` 最实用的价值。

这个线程池还缺三样生产级功能：任务窃取（work stealing，减少单队列争抢）、任务优先级、以及处理「任务里又提交任务并等待其结果」造成的死锁（需要让等待中的线程去帮忙执行队列里的任务）。

### 5.5 std::async 与启动策略

`std::async` 是最高层的封装：给它一个可调用对象，它返回 `future`。

```cpp
std::future<int> f = std::async(std::launch::async, compute, 42);
int r = f.get();
```

| 策略 | 何时执行 | 在哪个线程 | 说明 |
|------|---------|-----------|------|
| `std::launch::async` | **立刻** | **新线程** | 真并发。每次调用通常真的创建一个线程（libstdc++ 不做线程池复用） |
| `std::launch::deferred` | `get()` / `wait()` 时 | **调用 `get()` 的线程** | 惰性求值，根本没有并发。如果永远不 `get()`，函数**永远不执行** |
| `async \| deferred`（**默认**） | **实现自选** | 实现自选 | 库根据当前负载/线程数决定 |

**默认策略是个陷阱**：不带策略参数的 `std::async(f)` 等价于 `std::async(async | deferred, f)`，**不保证并发**。libstdc++ 目前的行为几乎总是选 async，但这不是标准保证，MSVC 的行为历史上就不同。由此产生三个具体问题：

1. **无法预测任务跑在哪个线程**，所以 `work` 里的 `thread_local` 变量究竟是主线程那一份还是新线程那一份不确定。
2. **无法预测任务是否已经开始跑**。被 deferred 时，不 `get()` 就永远不执行。
3. **轮询式的 `wait_for` 循环会变成死循环**。被 deferred 时 `wait_for` **立刻返回 `deferred`** 而不是等待，于是下面这段永不退出：

```cpp
auto f = std::async(work);                                    // 默认策略，可能被 deferred
while (f.wait_for(std::chrono::milliseconds(10)) != std::future_status::ready)
{
    do_something_else();                                      // 死循环：状态永远是 deferred
}
```

要写对必须先把 deferred 分出去：

```cpp
if (f.wait_for(std::chrono::seconds(0)) == std::future_status::deferred)
{
    f.get();                         // 是 deferred，只能直接跑
}
else
{
    while (f.wait_for(std::chrono::milliseconds(10)) != std::future_status::ready)
    {
        do_something_else();         // 真的在别的线程跑，轮询才有意义
    }
}
```

**结论：永远显式写 `std::launch::async`。** 想要惰性求值，用 `deferred` 也要写明白。

`demo7_future` 的实测：

```
launch::async 结果 = 36（在别的线程真并发跑）
launch::deferred 已创建，但函数还没开始跑
launch::deferred 结果 = 49（get() 时才在当前线程执行）
```

### 5.6 async 的 future 析构会阻塞

这是整个 `future` 体系里最反直觉的行为：

> **`std::async` 返回的 `future`，其析构函数会阻塞，直到任务完成。**

```cpp
{
    std::future<int> f = std::async(std::launch::async, slow_task);
    // 不调用 f.get()
}   // ← 这里阻塞，等 slow_task 跑完
```

标准为什么这么规定？因为 `async` 启动的线程不属于任何人。如果 `future` 析构不等它，那个线程会继续访问可能已经销毁的对象（`async` 常常按引用捕获），而且没有任何人能 join 它。标准选择让 `future` 的析构承担这个 join 责任——本质上 `async` 的共享状态里就存着一个 `std::thread`，析构时对它 `join()`。

**关键限定：只有 `async` 产生的 future 才有这个行为。**

| future 的来源 | 析构时是否阻塞 |
|--------------|---------------|
| `std::async(launch::async, ...)` | **是**（join 那个线程） |
| `std::async(launch::deferred, ...)` | 否（任务从未开始，直接丢弃） |
| `std::promise::get_future()` | **否** |
| `std::packaged_task::get_future()` | **否** |

标准的措辞是「共享状态是由 `std::async` 创建的、且任务尚未完成」。所以线程池（用 `packaged_task`）返回的 `future` 可以随便丢掉，不会阻塞。

**由此产生的陷阱：临时 future 导致意外串行化。**

```cpp
std::async(std::launch::async, task_a);      // 临时 future，语句末尾立刻析构 → 阻塞
std::async(std::launch::async, task_b);      // 上一句跑完了才开始
```

这两句看起来是「并发启动两个任务」，实际是**完全串行**的。`demo7_future` 用两个各睡 60 ms 的任务做了对照实验：

```
不接住返回值（临时 future 析构阻塞）：120 ms   ≈ 2 x 60 ms，被串行化了（毫秒数每次运行略有浮动）
接住返回值（两个任务真并发）      ：60 ms   ≈ 1 x 60 ms（毫秒数每次运行略有浮动）
```

10 次运行的结果分别稳定在 120/121 ms 和 60 ms。这个坑在「用 `async` 做 fire-and-forget」时最容易中招——而 `async` 本身根本不适合 fire-and-forget：你要么持有 future 到用完，要么就该用别的机制（线程池、detach 的线程）。

### 5.7 exception_ptr：跨线程搬运异常

C++ 的异常机制是**单栈**的：`throw` 触发的栈展开只在当前线程的栈上进行，没有跨线程的通路。`std::exception_ptr` 是 C++11 给出的桥梁。

**原理**：它是一个**类型未指定的、共享所有权的智能指针**，指向异常对象本身（实现上通常就是 `__cxa_exception` 那块堆内存 + 引用计数）。因为它是可拷贝的普通对象，就可以放进容器、通过 `promise` 传递、跨线程搬运。

| 函数 | 作用 |
|------|------|
| `std::current_exception()` | 在 `catch` 块内调用，返回指向「当前正在处理的异常」的 `exception_ptr`。不在处理异常时返回空 |
| `std::rethrow_exception(ep)` | 重新抛出 `ep` 指向的异常。`[[noreturn]]`；`ep` 为空是 UB |
| `std::make_exception_ptr(e)` | 不用真的 `throw` 就造一个 `exception_ptr`（实现上通常内部 throw/catch 一次） |
| `std::nested_exception` / `throw_with_nested` | 嵌套异常，用于「捕获底层异常后抛出高层异常但保留原因链」 |

`exception_ptr` 可以和 `nullptr` 比较、可以转成 `bool`。它**不能**直接问「里面是什么类型」——想知道就得 `rethrow_exception` 再 `catch`。

```cpp
void worker(std::exception_ptr* slot)
{
    try
    {
        risky_work();
    }
    catch (...)
    {
        *slot = std::current_exception();     // 打包
    }
}

// 主线程
std::exception_ptr slot;
std::thread t(worker, &slot);
t.join();
if (slot)
{
    try
    {
        std::rethrow_exception(slot);         // 在主线程「复活」这个异常
    }
    catch (const std::exception& e)
    {
        log(e.what());
    }
}
```

`demo7_future` 的实测：

```
exception_ptr：主线程 rethrow 后接到 "工作线程里出错了"
make_exception_ptr：凭空造的异常
```

**`future` 内部就是靠它工作的。** `packaged_task` 的调用逻辑大致是：

```cpp
try
{
    state->set_value(fn(args...));
}
catch (...)
{
    state->set_exception(std::current_exception());   // 就是这一行
}
```

而 `future::get()` 检查共享状态里是否有 `exception_ptr`，有就 `rethrow_exception`。所以**你几乎永远不需要手写 `exception_ptr` 的代码**——用 `future` 就自动获得了跨线程异常传播。手工使用 `exception_ptr` 的场景只剩：批量收集多个线程的错误、自己实现类似 future 的机制、以及在不能用异常的边界（C API、`noexcept` 函数）上暂存错误。

### 5.8 选型：thread / async / packaged_task / promise

| 需求 | 选择 | 理由 |
|------|------|------|
| 需要返回值或跨线程异常 | `async` / `packaged_task` / `promise` | `thread` 两个都不支持 |
| 一次性的并行计算，用完就取结果 | **`std::async(std::launch::async, f)`** | 最短的正确代码 |
| 固定的工作线程 + 大量小任务 | **`packaged_task` + 自己的线程池** | `async` 每次可能新建线程，开销不可控 |
| 结果由「某个事件」而不是「某个函数返回」产生（回调、I/O 完成、外部通知） | **`promise`** | 只有它能在任意时刻、任意位置手动设值 |
| 一个结果多个消费者 | `shared_future` | `future` 只能 `get()` 一次 |
| 长期运行的后台循环（事件循环、日志刷盘） | **`std::thread`**（配 RAII 包装） | 没有「返回值」这个概念；用 `async` 会被 future 析构语义绑住 |
| 需要控制线程属性（名字、优先级、亲和性） | `std::thread` + `native_handle()` | 高层封装拿不到句柄 |
| 惰性求值，可能根本不需要算 | `std::async(std::launch::deferred, f)` | 不 `get()` 就不执行 |
| fire-and-forget | **都不合适**：用线程池，或 detach 的线程 | `async` 的 future 析构会阻塞；`thread` 的 detach 有悬垂风险 |

一条经验：**优先级从高到低是 `async` > `packaged_task` + 线程池 > `promise` > `std::thread`**。越靠前的抽象层次越高、越难写错。只在低层抽象确实做不到时才往下降。

---

## 6. 代码示例

配套文件 [`cpp11_concurrency_demo.cpp`](./cpp11_concurrency_demo.cpp.html) 有 9 组可运行示例：

```bash
g++ -std=c++11 -Wall -Wextra -pthread cpp11_concurrency_demo.cpp -o /tmp/cpp11_concurrency_demo
/tmp/cpp11_concurrency_demo
```

| 命名空间 | 演示内容 |
|----------|---------|
| `demo1_memory_model` | 数据竞争的 `int` / `volatile int` / `atomic<int>` 三方对比；relaxed 停止标志 |
| `demo2_atomic` | 各类型的 `is_lock_free`、release-acquire 发布非原子数组、CAS 循环实现 `fetch_max`、全部 RMW 操作、`atomic_thread_fence` |
| `demo3_spinlock` | `atomic_flag` 自旋锁，套进 `std::lock_guard` 使用 |
| `demo4_spsc_ring` | 单生产者单消费者无锁环形缓冲区，搬运 10 万个整数 |
| `demo5_thread` | 参数传递（值 vs `std::ref`）、move-only、`joining_thread` RAII、线程内异常、`thread_local` 生命周期 |
| `demo6_mutex_cv` | `unique_lock` 三个标签、`std::lock` 双向转账、线程安全队列（3 生产者 / 2 消费者 / 优雅退出）、`call_once` 与 magic static 单例 |
| `demo7_future` | promise 传值与传异常、`wait_for`/`future_status`、`shared_future` 广播、两种 launch 策略、**async future 析构阻塞的对照实验**、`exception_ptr` |
| `demo8_thread_pool` | 基于 `packaged_task` 的极简线程池：提交、按序取结果、任务抛异常不影响池子、graceful shutdown |
| `demo9_false_sharing` | 紧密排布 vs `alignas(64)` 填充的 `fetch_add` 吞吐对比 |

### 6.1 实测输出

本机环境：Ubuntu on WSL2、x86-64、14 逻辑核、`g++ 13.3.0`。总运行时间约 **510 ms**，连续 10 次运行所有确定性结果完全一致。

```
--- 1. 内存模型与数据竞争 ---
期望结果            = 800000
int      ++         = 318189	（数据竞争 = UB，每次运行可能不同）
volatile ++         = 261570	（volatile 不是同步工具，照样丢更新，每次运行可能不同）
atomic<int> fetch_add = 800000	（永远等于期望值）
relaxed 停止标志：worker 轮询 99349 次后退出（每次运行可能不同）

--- 3. atomic_flag 自旋锁 ---
自旋锁保护下的累加结果 = 200000（期望 200000，恒等）

--- 4. SPSC 无锁环形缓冲区 ---
收到 100000 个元素，求和 = 5000050000（期望 5000050000，恒等）

--- 5. std::thread ---
hardware_concurrency() = 14（只是提示值，可能为 0）
按值传参后 value = 1（线程改的是拷贝，外面不变）
std::ref 传参后 value = 11（真的改到了原变量）
移动后原 thread joinable = 0，新 thread joinable = 1

--- 6. mutex / condition_variable / call_once ---
std::lock 双向转账后：alice=1000 bob=1000 总额=2000（恒为 2000，无死锁）
生产者-消费者：消费 15 项，和 = 1545（期望 15 项 / 1545，恒等）
8 线程抢单例：call_once 初始化次数 = 1，magic static 初始化次数 = 1，version 累加 = 176（期望 16*11=176）

--- 7. future / promise / packaged_task / async ---
不接住返回值（临时 future 析构阻塞）：120 ms   ≈ 2 x 60 ms，被串行化了（毫秒数每次运行略有浮动）
接住返回值（两个任务真并发）      ：60 ms   ≈ 1 x 60 ms（毫秒数每次运行略有浮动）

--- 8. packaged_task 极简线程池 ---
任务结果（按提交顺序）：1 4 9 16 25 36 49 64
求和 = 204（1^2+...+8^2 = 204，恒等）
任务抛异常，get() 处重新抛出："任务内部失败"

--- 9. 伪共享对比 ---
sizeof(Packed) = 32 字节，4 个计数器挤在 1~2 条 cache line 上
sizeof(Padded) = 256 字节，每个计数器独占 64 字节
4 线程 x 2000000 次 relaxed fetch_add：
  紧密排布（伪共享）= 166 ms（每次运行可能不同）
  独占 cache line   = 14 ms（每次运行可能不同）
  加速比 ≈ 11.8571 倍（每次运行不同；受 CPU、核数、调度、是否开优化影响很大）
```

**关于多线程示例的输出可复现性**：并发程序默认输出交错、不可复现。示例采取三个措施保证可读性——① 所有从工作线程发出的打印都走 `util::say()`，一次加锁写完整行；② 所有验证性结果都设计成**与调度无关的恒定值**（求和、总额、计数），而不是打印执行顺序；③ 确实不确定的量（丢更新数量、轮询次数、耗时）在输出里显式标注「每次运行可能不同」。

---

## 7. 工程实践与陷阱汇总

### 7.1 并发 bug 的调试工具

并发 bug 的特点是**不可复现**：它依赖调度交错，可能一万次里只出现一次，而且加上打印语句后就消失（Heisenbug）。靠肉眼审查和重跑测试是低效的，必须上工具。

| 工具 | 编译/运行方式 | 抓什么 | 开销 |
|------|-------------|--------|------|
| **ThreadSanitizer** | `g++ -std=c++11 -g -O1 -fsanitize=thread -pthread` | **数据竞争**、锁顺序倒置（潜在死锁）、误用线程 API | 内存 5～10×，速度 2～20× |
| **AddressSanitizer** | `g++ -std=c++11 -g -fsanitize=address -pthread` | 悬垂访问、栈/堆越界、use-after-free（并发常见的「detach 线程访问已销毁对象」） | 内存 ~3×，速度 ~2× |
| **helgrind** | `valgrind --tool=helgrind ./prog` | 数据竞争、锁顺序、pthread API 误用。不需要重新编译 | 速度 20～100× |
| **DRD** | `valgrind --tool=drd ./prog` | 同上，内存占用比 helgrind 小 | 速度 20～50× |
| **`-fsanitize=undefined`** | `g++ -fsanitize=undefined` | 顺带抓其它 UB | 低 |

**TSan 和 ASan 不能同时开**（`-fsanitize=thread,address` 会报错），要分两次跑。

一个能被 TSan 抓到的最小例子：

```cpp
#include <thread>
#include <iostream>
int counter = 0;                                    // 没有任何保护
void bump() { for (int i = 0; i < 1000; ++i) ++counter; }
int main()
{
    std::thread t1(bump), t2(bump);
    t1.join(); t2.join();
    std::cout << counter << '\n';
}
```

```bash
g++ -std=c++11 -g -O1 -fsanitize=thread -pthread race.cpp -o race_tsan && ./race_tsan
```

TSan 报告的结构固定为「冲突的两次访问 + 各自的调用栈 + 线程创建位置 + 涉及的变量」：

```
==================
WARNING: ThreadSanitizer: data race (pid=12345)
  Write of size 4 at 0x55e8f2a4c014 by thread T2:
    #0 bump() race.cpp:4 (race_tsan+0x1234)
    #1 ...
  Previous write of size 4 at 0x55e8f2a4c014 by thread T1:
    #0 bump() race.cpp:4 (race_tsan+0x1234)
    #1 ...
  Location is global 'counter' of size 4 at 0x55e8f2a4c014 (race_tsan+0x...)
  Thread T2 (tid=12347, running) created by main thread at:
    #0 pthread_create ...
    #1 main race.cpp:8
SUMMARY: ThreadSanitizer: data race race.cpp:4 in bump()
==================
```

**注意**：TSan 报告的是「**这次运行中实际发生的**、缺少 happens-before 的两次访问」，不是静态分析。它的强项是**只要竞争的代码路径被执行到，即使这次运行的结果碰巧正确，它也会报告**——这正是纯靠重跑测试做不到的。反过来，没被执行到的路径它也查不出来，所以 TSan 的效果取决于测试覆盖率。

**本机环境的一个实际障碍**：在 kernel 6.6 的 WSL2 上运行 TSan 二进制会立刻失败：

```
FATAL: ThreadSanitizer: unexpected memory mapping 0x5ea4793cf000-0x5ea4793d0000
```

这是新内核默认的 `vm.mmap_rnd_bits=32` 与 GCC 13 自带的 TSan 运行时不兼容（TSan 需要固定的影子内存布局）。解决办法是降低 ASLR 熵：

```bash
sudo sysctl -w vm.mmap_rnd_bits=28      # 临时生效
```

或者换用更新的 clang/LLVM 运行时。ASan 在同一环境下工作正常（已实测），所以本文档里的 TSan 报告格式是标准格式示例，不是本机运行结果。

**除了工具，还有一条纪律**：并发代码的正确性主要靠**设计**保证，而不是靠测试发现。明确写下「哪把锁保护哪些数据」「加锁顺序是什么」「这个 atomic 用 relaxed 的理由是什么」，比事后 debug 便宜得多。

### 7.2 伪共享（false sharing）

CPU 的缓存一致性协议（MESI 家族）的操作单位是 **cache line**（x86-64 上是 64 字节），不是单个变量。当两个线程各自读写**同一条 cache line 上的不同变量**时：

```
        cache line（64 字节）
   ┌───────┬───────┬───────┬───────┬─────────────────────────┐
   │ cnt[0]│ cnt[1]│ cnt[2]│ cnt[3]│      （其它数据）         │
   └───┬───┴───┬───┴───┬───┴───┬───┴─────────────────────────┘
       │       │       │       │
     核0      核1     核2     核3      ← 4 个核各写自己那 8 字节

   逻辑上毫无冲突，物理上：
   核0 写 cnt[0] → 需要独占(Exclusive)这条 line → 让核1/2/3 的副本失效(Invalid)
   核1 写 cnt[1] → 需要独占这条 line          → 让核0/2/3 的副本失效
   ...
   这条 line 在四个核的 L1 之间来回弹跳，每次写都变成一次跨核传输
```

程序逻辑上没有任何共享，性能上却像加了一把锁。这就是**伪共享**。

`demo9_false_sharing` 做了对照实验。两种布局：

```cpp
// A. 紧密排布：4 个 8 字节计数器挤在 32 字节里，必然同 line
struct Packed
{
    std::atomic<long long> counters[4];
};

// B. 填充到 64 字节：每个计数器独占一条 cache line
struct alignas(64) PaddedCounter
{
    std::atomic<long long> value;
    char padding[64 - sizeof(std::atomic<long long>)];
};

struct Padded
{
    PaddedCounter counters[4];
};
```

4 线程 × 200 万次 `fetch_add(1, relaxed)`，本机（14 核，`-O0`）10 次运行的结果：

| 布局 | 耗时范围 | `sizeof` |
|------|---------|---------|
| 紧密排布（伪共享） | 142 ～ 182 ms | 32 字节 |
| 独占 cache line | 13 ～ 16 ms | 256 字节 |
| **加速比** | **9.5 ～ 13.2 倍** | 空间换时间 8 倍 |

`-O2` 下差距类似（150 ms vs 11 ms，约 13.6 倍）。这个差距足够大、足够稳定，可以放心当结论：**多线程各自更新的计数器必须分开到不同 cache line。**

需要诚实说明的是，**加速比的绝对数值高度依赖环境**：核数、这些核是否在同一个 NUMA node 或同一个 CCX、是否有超线程共享 L1、以及是否有别的负载在跑，都会显著改变结果。在单核容器里跑这个实验会得到「几乎没差别」。所以自己的项目要自己测，不要照抄倍数。

**对齐的正确写法**（详见 [`alignof_alignas_tutorial.md`](../misc/alignof_alignas_tutorial.md)）：

```cpp
// C++11：手工填充 + alignas
struct alignas(64) Counter
{
    std::atomic<long long> value;
    char padding[64 - sizeof(std::atomic<long long>)];
};

// C++17：用标准提供的常量，不必硬编码 64
#include <new>
struct alignas(std::hardware_destructive_interference_size) Counter17
{
    std::atomic<long long> value;
};
```

`alignas` 只保证**起始地址**对齐，不保证对象之间不共享 line——所以对**数组元素**必须同时把 `sizeof` 填充到 64 的倍数（`alignas(64)` 会自动把 `sizeof` 向上取整到 64，所以上面的 `padding` 严格说是为了表达意图；去掉它 `sizeof(Counter)` 仍是 64）。

伪共享的其它常见来源：`std::vector<std::atomic<int>>` 的相邻元素；把互斥量和它保护的数据放在一起（多个线程 spin 在锁上会拖累数据访问）；SPSC 队列的 head 和 tail（见 [2.10](#210-场景spsc-无锁环形缓冲区)）；把「热的写字段」和「热的读字段」放在同一个结构体的相邻位置。

反过来还有 **true sharing** 的代价：即使正确分开了，多个线程高频更新**同一个**原子变量本身就慢（每次 `lock xadd` 都要独占那条 line）。解法是分片：每个线程一个私有计数器（各自独占 cache line），只在读取总数时求和。

### 7.3 不要自己写无锁数据结构

无锁编程的诱惑很大（没有阻塞、没有优先级反转、没有死锁），但它的成本被严重低估。一个无锁容器要同时做对四件事：

| 难点 | 为什么难 |
|------|---------|
| **内存序** | 每个 load/store 都要论证用哪个 order，论证依赖 happens-before 的传递链。x86 上写错也能跑，ARM 上才暴露 |
| **ABA** | CAS 只比较值。见 [2.9](#29-陷阱清单) |
| **内存回收** | 「什么时候能 `delete` 一个可能仍被别的线程读的节点」是无锁编程真正的难题。需要 hazard pointer / epoch-based reclamation / RCU，这些机制本身比数据结构复杂 |
| **进度保证** | lock-free（至少一个线程前进）、wait-free（每个线程有界步数内前进）、obstruction-free 是三个不同的强度，选错了在高竞争下会退化 |

更现实的问题是**验证**：无锁代码的 bug 只在特定交错下出现，单元测试通不过就是运气好。业界的做法是形式化模型检查（CDSChecker、Relacy、GenMC）——如果你不打算做这个，就不该写无锁数据结构。

而且**收益往往不如预期**。`std::mutex` 在 glibc 上的实现是「先自旋若干次，失败才进内核 futex」，无竞争路径就是一条 `lock cmpxchg`，跟自旋锁一样快。无锁结构在高竞争下反而可能因为 CAS 反复失败重试而比加锁更慢（加锁至少让失败者睡觉，不烧总线带宽）。

**务实的层级**：

1. **优先重新设计成不需要共享**：每线程私有数据 + 最后归并（map-reduce 风格）；消息传递代替共享内存。
2. **然后是 `mutex` + `condition_variable`**，配合合理的锁粒度。这能覆盖 95% 的场景。
3. **再考虑「简单的无锁」**：`atomic` 计数器、标志位、SPSC 队列（只有一个生产者一个消费者，不需要 CAS，见 [2.10](#210-场景spsc-无锁环形缓冲区)）。这一档是可以自己写对的。
4. **确实需要 MPMC 无锁队列 / 无锁哈希表时，用成熟库**：Boost.Lockfree、moodycamel::ConcurrentQueue、folly、Intel TBB。它们被无数人在多种架构上验证过。
5. **只在你的工作就是写并发库时，才自己实现。**

**先测量再优化。** 「锁很慢」在绝大多数程序里是想象出来的瓶颈；真实瓶颈更常见的是锁粒度太粗、伪共享、或者算法本身。

### 7.4 C++14/17/20 的演进

| 版本 | 新增 | 解决了什么 |
|------|------|-----------|
| **C++14** | `std::shared_timed_mutex` | 读写锁（带超时版本） |
| **C++17** | `std::shared_mutex` | 不带超时的读写锁，更轻 |
| | `std::scoped_lock` | 可变参数的 `lock_guard`，`scoped_lock lk(m1, m2)` 直接替掉 `std::lock` + 两个 `adopt_lock` |
| | `std::atomic<T>::is_always_lock_free` | 编译期常量，可以 `static_assert` |
| | `std::hardware_destructive_interference_size` | 不必硬编码 64 做伪共享填充 |
| | 并行算法 `std::for_each(std::execution::par, ...)` | 标准库层面的数据并行 |
| **C++20** | **`std::jthread`** | 自动 join 的 thread，还带协作式取消（`stop_token` / `stop_source` / `request_stop`）。终于不用自己写 `joining_thread` |
| | **`std::latch` / `std::barrier`** | 一次性 / 可重用的会合点，取代手写的「cv + 计数器」 |
| | **`std::counting_semaphore` / `binary_semaphore`** | 标准信号量，做限流和资源池 |
| | **`std::atomic_ref<T>`** | 对**非** atomic 对象临时施加原子操作，无需把类型本身改成 `atomic` |
| | **`std::atomic<std::shared_ptr<T>>` / `weak_ptr`** | 终于有了正确的原子智能指针，取代易错的 `atomic_load(&sp)` 自由函数 |
| | `atomic::wait` / `notify_one` / `notify_all` | 原子变量自带的高效等待，不必配一个 cv（底层直接用 futex） |
| | `atomic_flag::test()` | 终于能只读不置位 |
| | 浮点 `fetch_add` / `fetch_sub` | 原子浮点累加 |
| | **协程**（`co_await` / `co_yield` / `co_return`） | 异步代码的写法从回调地狱变成顺序代码。注意标准只给了语言机制，`task`/`generator` 等库设施要到 C++23 才有一部分 |
| | `std::osyncstream` | 保证一整行输出不被其它线程打断，替代示例里手写的打印锁 |
| | `constinit` | 保证静态初始化在编译期完成，避免动态初始化顺序问题 |
| **C++23** | `std::generator`，`std::stacktrace` | 协程生成器；诊断时抓调用栈 |
| **C++26** | `std::execution`（sender/receiver） | 标准化的结构化并发框架 |

**升级到 C++20 时最值得立刻替换的三处**：`joining_thread` → `std::jthread`；手写的 `alignas(64)` → `hardware_destructive_interference_size`；「cv + 计数器」实现的会合 → `std::latch` / `std::barrier`。

---

## 8. 速查表

**内存模型核心结论**

| 结论 | 说明 |
|------|------|
| 数据竞争 = **未定义行为** | 不是「结果随机」；编译器可以据此做任意优化 |
| SC-DRF | 无数据竞争的程序表现为顺序一致 |
| `volatile` 不是同步工具 | 无原子性、无顺序保证、不消除 UB；与 Java 的 volatile 完全不同 |
| happens-before = sequenced-before + synchronizes-with 的传递闭包 | 这是「可见性」的唯一判据 |
| release-acquire 配对 | release 之前的所有写，对读到该值的 acquire 之后的所有读可见 |
| x86-64 上 acquire/release 几乎免费 | 只有 `seq_cst` store 要付钱（`xchg`）。**别拿 x86 的测试结果当正确性证据** |
| 每个原子变量都有 modification order | 即使 relaxed 也有；relaxed 缺的是**跨变量**顺序 |

**memory_order 速查**

```cpp
relaxed  // 只要原子性：独立计数器、停止标志轮询、引用计数 ++
acquire  // load  侧：读锁、消费数据                  x86: mov（免费）
release  // store 侧：解锁、发布数据                  x86: mov（免费）
acq_rel  // RMW   侧：CAS 循环、引用计数 --、自旋锁
seq_cst  // 默认。需要跨变量全序时（Dekker）           x86: store 用 xchg
consume  // 不要用：所有编译器都当 acquire 处理
```

**atomic API**

```cpp
std::atomic<int> a(0);
a.load(order);  a.store(v, order);  a.exchange(v, order);
a.fetch_add(n, order);  a.fetch_sub(n, order);
a.fetch_and(m, order);  a.fetch_or(m, order);  a.fetch_xor(m, order);
a.compare_exchange_weak(expected, desired, ok_order, fail_order);    // 放循环里
a.compare_exchange_strong(expected, desired, ok_order, fail_order);  // 可单次
a.is_lock_free();
std::atomic_thread_fence(order);   std::atomic_signal_fence(order);

std::atomic_flag f;                // 唯一保证 lock-free 的类型
f.test_and_set(order);  f.clear(order);
```

**thread 关键规则**

| 规则 | 说明 |
|------|------|
| 构造即启动 | 没有 `start()` |
| move-only | 线程所有权唯一 |
| 参数被拷贝到线程存储 | 传引用要 `std::ref`；隐式转换在新线程里做，小心悬垂 |
| 析构时未 join 未 detach → `std::terminate` | 用 RAII 包装（C++20 的 `jthread`） |
| 线程函数抛出未捕获异常 → `std::terminate` | 异常不会传到创建者；用 `future` 或 `exception_ptr` |
| `hardware_concurrency()` 只是提示 | 可能返回 0，且不反映 cgroup 限制 |
| `thread_local` 每线程一份 | 首次使用时构造，线程退出时析构；detach 的线程在 `main` 返回后不跑析构 |

**锁与 cv**

```cpp
std::lock_guard<std::mutex>  lk(m);                    // 默认选择
std::unique_lock<std::mutex> lk(m);                    // 需要灵活性时
std::unique_lock<std::mutex> lk(m, std::defer_lock);   // 先不锁
std::unique_lock<std::mutex> lk(m, std::try_to_lock);  // 试着锁，查 owns_lock()
std::lock(m1, m2);                                     // 一次性加锁，不会死锁
std::lock_guard<std::mutex> a(m1, std::adopt_lock);    // 配合上一行
std::lock_guard<std::mutex> b(m2, std::adopt_lock);

cv.wait(lk, pred);          // 必须带谓词！== while (!pred()) cv.wait(lk);
cv.notify_one();            // 等待者完全等价时
cv.notify_all();            // 等待者条件不同时 / 广播 stop 时
```

| 问题 | 是什么 | 谓词版 wait 如何解决 |
|------|--------|-------------------|
| 虚假唤醒 | 没人 notify 也可能返回 | 醒来重新检查，不成立继续等 |
| 丢失唤醒 | 条件在 wait 之前就满足了 | 进入等待前先检查一次 |

**死锁四条件与解法**

```
互斥 + 持有并等待 + 不可剥夺 + 循环等待   ← 全部成立才死锁，破一条即可
解法：① 固定加锁顺序（按地址排序）
      ② std::lock(m1, m2)  —— try-and-back-off，绝不「持有一把锁并阻塞等另一把」
      ③ 层级锁 hierarchical_mutex（thread_local 记录当前层级，违规抛异常）
      ④ 缩小临界区：绝不在持锁时调用用户回调
```

**future 家族**

| 谁 | 角色 |
|----|------|
| `promise<T>` | 手动写端：`set_value` / `set_exception` |
| `packaged_task<R(A...)>` | 自动写端：调用它就自动 set；**线程池的任务单元** |
| `async(launch::async, f)` | 一步启动 + 拿 future；**永远显式写策略** |
| `future<T>` | move-only 读端，`get()` 一次 |
| `shared_future<T>` | 可拷贝读端，多消费者；每线程持有自己的副本 |

```cpp
// 三个必须记住的行为
std::async(f); std::async(g);      // ✗ 临时 future 析构阻塞 → 完全串行
auto f = std::async(work);         // ✗ 默认策略不保证并发，显式写 launch::async
fut.get();  fut.get();             // ✗ 第二次是 UB（valid() 已经是 false）
```

| future 来源 | 析构是否阻塞 |
|------------|-------------|
| `async(launch::async, ...)` | **是** |
| `promise` / `packaged_task` / `async(deferred, ...)` | 否 |

**性能与调试**

```bash
g++ -std=c++11 -Wall -Wextra -pthread ...                 # 基础（-pthread 不能漏）
g++ -std=c++11 -g -O1 -fsanitize=thread  -pthread ...     # 数据竞争 + 锁顺序
g++ -std=c++11 -g     -fsanitize=address -pthread ...     # 悬垂 / use-after-free
valgrind --tool=helgrind ./prog                           # 不用重新编译
sudo sysctl -w vm.mmap_rnd_bits=28                        # WSL2/新内核上 TSan 的前提
```

| 性能陷阱 | 表现 | 对策 |
|---------|------|------|
| 伪共享 | 逻辑无共享但极慢，本机实测 **10 倍以上**差距 | `alignas(64)` 分开到不同 cache line |
| true sharing | 多线程抢同一个原子变量 | 分片计数，读时求和 |
| 锁粒度太粗 | 并发度接近 1 | 耗时计算移到锁外，只在锁内拷快照 |
| 锁粒度太细 | 别人看到不变量的中间状态 | 锁的单位是**不变量**，不是变量 |
| 用自旋锁 | 高竞争下白烧 CPU | 默认用 `std::mutex`（它内部已经先自旋） |
| `async` 每次建线程 | 大量小任务时开销失控 | 用 `packaged_task` + 线程池 |

**选型一图流**

```
需要返回值 / 跨线程异常？
├─ 否 ─→ 长期后台循环？──→ std::thread + RAII 包装
└─ 是 ─┬─ 一次性并行计算       ──→ std::async(std::launch::async, f)
        ├─ 大量小任务          ──→ packaged_task + 线程池
        ├─ 结果由外部事件产生   ──→ std::promise
        └─ 一个结果多个消费者   ──→ shared_future
```

---

## 参考

- 本仓库示例：[`cpp11_concurrency_demo.cpp`](./cpp11_concurrency_demo.cpp.html)
- 相关教程：[C++11 总览](./cpp11_overview.md) · [类型推导 auto / decltype](./cpp11_type_deduction_tutorial.md) · [统一初始化与类特性](./cpp11_init_and_class_tutorial.md) · [移动语义](./cpp11_move_semantics_tutorial.md)（`thread` / `future` / `packaged_task` 都是 move-only） · [constexpr 与变参模板](./cpp11_constexpr_template_tutorial.md)（线程池任务的完美转发） · [标准库新设施](./cpp11_stdlib_tutorial.md)（智能指针、chrono） · [Lambda 表达式](../misc/lambda_tutorial.md)（线程函数的常见写法） · [内存对齐 alignof / alignas](../misc/alignof_alignas_tutorial.md)（伪共享与填充）
- cppreference：[Memory model](https://en.cppreference.com/w/cpp/language/memory_model) · [`std::memory_order`](https://en.cppreference.com/w/cpp/atomic/memory_order) · [Thread support library](https://en.cppreference.com/w/cpp/thread)
- 书：Anthony Williams《C++ Concurrency in Action, 2nd Edition》——中文版《C++ 并发编程实战》，第 5 章（内存模型）和第 7 章（无锁数据结构）是本文档许多结论的来源
- 论文与文章：Hans Boehm & Sarita Adve, *Foundations of the C++ Concurrency Memory Model* (PLDI'08)；Paul McKenney et al., [P0371 *Temporarily discourage memory_order_consume*](https://wg21.link/p0371)；Herb Sutter, *atomic<> Weapons* 演讲
