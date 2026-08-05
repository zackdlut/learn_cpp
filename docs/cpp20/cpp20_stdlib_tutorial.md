# C++20 标准库的其余新特性

> 除了 Big Four 和 `std::format`，C++20 还往标准库里塞了一大批"早该有了"的小工具：`span` 终结了裸指针加长度的二元组，`source_location` 让日志库不再依赖宏，`<bit>` 把编译器内建的位操作标准化，`jthread`/`latch`/`barrier`/`semaphore` 补齐了并发原语的缺口。这些特性单个都不大，但合起来极大地改变了日常代码的写法。
> 配套代码：[`cpp20_stdlib_demo.cpp`](./cpp20_stdlib_demo.cpp.html)（已用 `g++ 13.3 -std=c++20 -Wall -Wextra -pthread` 验证通过，零警告；并通过 ASan/UBSan 检查）

## 目录

- [1. std::span：连续内存的非拥有视图](#1-stdspan连续内存的非拥有视图)
- [2. std::source_location：不用宏的位置信息](#2-stdsource_location不用宏的位置信息)
- [3. bit 头：位操作的标准化](#3-bit-头位操作的标准化)
- [4. numbers 头：数学常数](#4-numbers-头数学常数)
- [5. jthread 与协作式取消](#5-jthread-与协作式取消)
- [6. latch、barrier、semaphore](#6-latchbarriersemaphore)
- [7. atomic 的扩展](#7-atomic-的扩展)
- [8. 其他小扩展](#8-其他小扩展)
- [9. 特性测试宏](#9-特性测试宏)
- [10. 使用场景](#10-使用场景)
- [11. 代码示例](#11-代码示例)
- [12. 速查表](#12-速查表)

---

## 1. std::span：连续内存的非拥有视图

### 1.1 它解决的问题

要写一个"对一段连续的 int 求和"的函数，C++17 有三个选择，每个都难受。

**方案一：裸指针 + 长度。** 最通用，但长度和指针的一致性完全靠调用方保证：

```cpp
int sum(const int* p, std::size_t n);

sum(arr, 5);            // 对
sum(arr, 6);            // 越界，编译器不会说什么
sum(vec.data(), vec.size());   // 每次都要手写两个参数
```

**方案二：为每种容器写重载。** `vector`、`array`、C 数组、`string`……写不完。

**方案三：写成模板。** 能用，但函数定义必须放头文件里，编译变慢，而且错误信息很长，还会意外接受非连续容器（`std::list` 也能传进来，直到某行代码用到随机访问才报错）。

`std::span<T>` 是这三者的替代品：**它是一个"指针 + 长度"的轻量结构，但能从任何连续容器隐式构造。**

```cpp
int sum(std::span<const int> s) {
    int t = 0;
    for (int v : s) t += v;
    return t;
}
```

demo 里三种容器调的是同一个函数，不需要任何适配：

```text
  同一个 sum_new(span<const int>) 接受三种容器:
    C 数组  -> 15
    vector  -> 15
    array   -> 15
    C++17 的写法要传两个参数: sum_old(raw, 5) -> 15（长度可能传错）
```

!!! tip "`span<const T>` 还是 `span<T>`"
    加 `const` 表示"只读这段内存"，不加表示"可以改"。这个区别写在类型上，比注释可靠。注意 `const std::span<T>` 和 `std::span<const T>` 完全不同：前者是"这个 span 对象本身不能重新指向别处"，后者才是"不能通过它改数据"。

### 1.2 子视图

`first`、`last`、`subspan` 都只是算个新的指针和长度，不拷贝任何数据：

```cpp
std::span<int> sp{vec};
sum(sp.first(2));         // 前 2 个
sum(sp.last(2));          // 后 2 个
sum(sp.subspan(1, 3));    // 从下标 1 开始的 3 个
```

因为 span 是**视图**而不是拷贝，通过它写入会改到原容器：

```text
    double_all(subspan(1,3)) 后 vec = 1 4 6 8 5 （原容器真的被改了）
```

这正是它取代 `(T*, size_t)` 的意义——语义完全一样，但类型安全、自带长度、还能用 range-for。

### 1.3 静态范围与动态范围

`std::span` 的第二个模板参数是长度，默认是 `std::dynamic_extent`（实测等于 `size_t(-1)`）：

```cpp
std::span<int, 5> fixed{arr};   // 长度是类型的一部分
std::span<int>    dyn{vec};     // 长度在运行期存着
```

实测两者大小不同：

```text
  静态范围 span<int,5>  sizeof = 8（只存指针，长度在类型里）
  动态范围 span<int>    sizeof = 16（指针 + 长度）
```

静态范围省 8 字节，而且长度参与编译期检查，但只能用在长度真正编译期已知的场合。日常接口用动态范围就好。

### 1.4 span 是借用范围

`std::span` 满足 `borrowed_range`，意味着即使 span 对象本身是临时的，从它得到的迭代器也依然有效——因为迭代器指向的是**别人的**数据。这让它能安全地进 ranges 管道（见 [Ranges 教程](./cpp20_ranges_tutorial.md)）。

但"不拥有数据"是双刃剑：

```cpp
std::vector<int> v{1, 2, 3, 4};
std::span<int> s{v};
v.resize(100);         // vector 很可能重新分配内存
sum(s);                // s 里的指针已经指向被释放的内存
```

实测这个 span 完全不知道自己已经失效了：

```text
resize 前 s.size() = 4
resize 后 s.size() 仍是 4（但底层指针已失效）
```

!!! warning "span 的生命周期规则"
    把 span 当作"函数参数"用是安全的（调用期间源容器不会变）。**不要把 span 存进成员变量或返回它**，除非你能证明源数据活得比它久。

---

## 2. std::source_location：不用宏的位置信息

### 2.1 为什么宏做不到

写日志时想自动记录"这条日志是从哪一行打出来的"。C++17 只能用宏：

```cpp
#define LOG(msg) log_impl(msg, __FILE__, __LINE__)
```

必须是宏——因为如果写成普通函数，`__LINE__` 在函数**定义**处展开，得到的永远是日志函数自己的行号，而不是调用者的。

宏的代价是：不遵守命名空间和作用域、名字容易冲突、不能作为对象传递、拿不到函数名（`__PRETTY_FUNCTION__` 是编译器扩展，不是标准）。

### 2.2 默认实参在调用点求值

`std::source_location::current()` 配合默认实参，正好绕开了这个限制：**默认实参是在调用点求值的**，所以 `current()` 拿到的是调用者的位置。

```cpp
void log_impl(std::string_view msg,
              const std::source_location loc = std::source_location::current()) {
    std::cout << std::format("{}:{} [{}] {}\n",
                             loc.file_name(), loc.line(), loc.function_name(), msg);
}
```

同一个函数，从不同地方调用，自动记录不同的位置：

```text
  同一个 log_impl，自动记录不同的调用位置:
    cpp20_stdlib_demo.cpp:125 [void part2::caller_a()] 来自 caller_a
    cpp20_stdlib_demo.cpp:126 [void part2::caller_b()] 来自 caller_b
    cpp20_stdlib_demo.cpp:134 [void part2::run()] 来自 run()
```

注意 `function_name()` 给出的是完整签名 `void part2::caller_a()`，宏方案要靠非标准扩展才有。

### 2.3 四个字段

```text
    file_name()     = cpp20_stdlib_demo.cpp
    line()          = 139
    column()        = 46
    function_name() = void part2::run()
```

`column()` 是宏方案完全没有的（没有 `__COLUMN__`），用来在一行里有多个调用时精确定位。demo 里的断言辅助函数就用上了：

```text
    断言失败于 137:10 -> 1+1 应该等于 3
```

!!! note "开销"
    `source_location` 对象很小（通常就是两个指针加两个整数），且信息在编译期就确定了，构造它不涉及任何运行期计算。文件名字符串本来就在二进制里（`__FILE__` 也一样）。

---

## 3. `bit` 头：位操作的标准化

这些操作 CPU 早就有单条指令，编译器也早就有内建函数（`__builtin_popcount`、`_BitScanForward`），但一直没有标准写法。C++20 把它们标准化，且全部是 `constexpr`。

### 3.1 计数类操作

```text
  样本 v = 0x0B000000
    popcount(v)      = 3   （置位数）
    countl_zero(v)   = 4   （前导 0 的个数）
    countr_zero(v)   = 24  （尾部 0 的个数）
    countl_one(v)    = 0   （前导 1 的个数）
    bit_width(v)     = 28  （表示它需要几位）
```

`countr_zero` 常用来找最低位的 1 在哪（位图分配器的核心操作）；`bit_width(x)` 等于 `floor(log2(x)) + 1`，用来算需要多少位来存一个值。

### 3.2 2 的幂

写内存池、哈希表、环形缓冲区时天天要用：

```text
    x=    1  has_single_bit=true   bit_ceil=    1  bit_floor=    1
    x=    7  has_single_bit=false  bit_ceil=    8  bit_floor=    4
    x=    8  has_single_bit=true   bit_ceil=    8  bit_floor=    8
    x=  100  has_single_bit=false  bit_ceil=  128  bit_floor=   64
    x= 1024  has_single_bit=true   bit_ceil= 1024  bit_floor= 1024
```

`bit_ceil(x)` 是"不小于 x 的最小 2 的幂"，正是哈希表扩容要算的东西。边界情况实测：`bit_ceil(0) = 1`，`bit_floor(0) = 0`。

!!! warning "`bit_ceil` 会溢出"
    如果 `bit_ceil(x)` 的结果超出类型范围（比如 `bit_ceil(0x80000001u)`），行为是未定义的。用之前要确保 x 不超过类型最大 2 的幂。

### 3.3 循环移位

```text
    b        = 10010110
    rotl(b,3)= 10110100
    rotr(b,3)= 11010010
```

自己写循环移位的经典陷阱是 `(x << n) | (x >> (32 - n))`：当 `n == 0` 时，右移 32 位是**未定义行为**。`std::rotl`/`rotr` 正确处理了 0 和超出位宽的情况（会取模），还接受负数（表示反向旋转）。

### 3.4 bit_cast：合法的类型双关

想把 float 的比特位当成 uint32 看（写序列化、哈希、快速平方根倒数时常见），C++17 的三种做法都有问题：

| 写法 | 问题 |
|------|------|
| `union` 读非活跃成员 | C 允许，C++ 里严格来说是 UB |
| `reinterpret_cast<uint32_t&>(f)` | 违反严格别名规则，开优化后可能出错 |
| `memcpy(&u, &f, 4)` | 合法，但不能用在 `constexpr` 里 |

`std::bit_cast` 合法、零开销（编译器直接优化成寄存器移动）、而且是 `constexpr`：

```cpp
static_assert(std::bit_cast<std::uint32_t>(1.0f) == 0x3F800000u);   // 编译期就能验证
```

```text
    bit_cast<uint32_t>(1.0f) = 0x3F800000
    再 bit_cast 回来          = 1
```

要求：源类型和目标类型 `sizeof` 必须相同，且都是可平凡拷贝的。

### 3.5 字节序

```cpp
if constexpr (std::endian::native == std::endian::little) { /* ... */ }
```

```text
    endian::native == endian::little ? true
```

以前要靠 `__BYTE_ORDER__` 宏或者运行期探测（构造一个 int 看第一个字节）。现在是标准的编译期常量，能用在 `if constexpr` 里。

---

## 4. `numbers` 头：数学常数

`M_PI` 是 POSIX 的东西，不是 C++ 标准。MSVC 上得先 `#define _USE_MATH_DEFINES` 才有，而且只有 `double` 精度。

```text
  pi         = 3.14159265358979
  e          = 2.71828182845905
  sqrt2      = 1.4142135623731
  ln2        = 0.693147180559945
  ln10       = 2.30258509299405
  log2e      = 1.44269504088896
  inv_pi     = 0.318309886183791
  egamma     = 0.577215664901533  （欧拉-马歇罗尼常数）
  phi        = 1.61803398874989  （黄金比例）
```

关键设计：它们是**变量模板**，可以按精度取：

```text
    pi_v<float>       = 3.141592741
    pi_v<double>      = 3.14159265358979312
    pi_v<long double> = 3.141592653589793115998
```

在模板代码里写 `std::numbers::pi_v<T>` 就能自动匹配当前的浮点类型，不用为 `float` 版本手写一个精度不足的字面量。不带 `_v` 的 `std::numbers::pi` 只是 `pi_v<double>` 的简写。

---

## 5. jthread 与协作式取消

### 5.1 std::thread 的两个坑

**坑一：忘记 join 直接 terminate。** `std::thread` 析构时如果还是 joinable，会调 `std::terminate()` 干掉整个进程。这意味着任何一个提前 return 或者抛异常的路径都可能让程序直接死掉，得靠 RAII 包装或者到处写 try-catch。

**坑二：没有标准的停止机制。** 想让一个循环中的线程退出，只能自己搞一个 `std::atomic<bool> stop_flag`，然后所有相关代码都要传这个标志。

`std::jthread`（joining thread）两个都解决了。

### 5.2 自动 join

```cpp
{
    std::jthread t([]{ /* ... */ });
}   // 析构时自动 request_stop() 然后 join()
```

```text
  jthread 自动 join:
    离开作用域时 jthread 会自动 join，不用手写
    工作线程结束
    （上面这个块结束时已经 join 完了）
```

析构顺序是**先 `request_stop()` 再 `join()`**——这个顺序很重要，否则对一个还在死循环的线程 join 就是永久卡住。

### 5.3 stop_token

如果传给 `jthread` 的可调用对象的**第一个参数是 `std::stop_token`**，jthread 会自动把 token 传进去：

```cpp
std::jthread worker([&](std::stop_token st) {
    while (!st.stop_requested()) {
        // 干活
    }
});
worker.request_stop();     // 或者等析构自动触发
```

```text
  stop_token 协作式取消:
    主线程请求停止
    工作线程收到停止请求，干净退出
    工作线程共循环了 8 次
```

注意这是**协作式**的：`request_stop()` 只是把标志置位，线程必须自己主动检查并退出。C++ 没有、也不打算有强制杀死线程的机制（那会让所有 RAII 和锁的状态变得不可预测）。

### 5.4 stop_callback

如果线程阻塞在某个等待上（比如 `condition_variable` 或者 socket recv），光检查 `stop_requested()` 是没用的——它根本走不到检查那行。`std::stop_callback` 用来在停止请求发出时立刻执行一段代码，把线程唤醒：

```cpp
std::stop_callback cb(token, []{
    /* 唤醒条件变量 / 关闭 socket / 写 eventfd */
});
```

```text
  stop_callback:
    stop_callback 被触发（可用于唤醒阻塞中的等待）
```

三个类型的关系：`stop_source` 是"发令者"（可拷贝，共享同一个状态），`stop_token` 是"接收者"（只读），`stop_callback` 是"注册在 token 上的回调"。

---

## 6. latch、barrier、semaphore

C++17 只有 `mutex`、`condition_variable`、`future` 这几样。很多常见的同步模式要自己用 condition_variable 拼，而 condition_variable 有虚假唤醒、必须配 mutex、必须写 predicate 等一堆细节，容易写错。C++20 补了三个高层原语。

### 6.1 latch：一次性倒计时门闩

`std::latch` 就是一个计数器，`count_down()` 减一，`wait()` 阻塞到计数归零。**归零后永久打开，不能重置。**

demo 用两个 latch 实现了"所有工人就绪后统一发令"：

```cpp
std::latch ready{4};    // 等 4 个工人报到
std::latch go{1};       // 发令枪

// 工人线程：
ready.count_down();     // 报告「我好了」
go.wait();              // 等发令

// 主线程：
ready.wait();           // 等所有人就绪
go.count_down();        // 发令
```

```text
  latch（一次性倒计时，到 0 就永久打开）:
    工人 0 准备就绪
    工人 1 准备就绪
    工人 2 准备就绪
    工人 3 准备就绪
    全部就绪，发令
    工人 0 开始干活
    ...
```

这是性能测试的标准写法：让所有线程都启动完毕再同时开始计时，排除线程创建开销的干扰。

还有一个 `arrive_and_wait()`，等价于 `count_down()` 后接 `wait()`。

### 6.2 barrier：可重复使用的集合点

`std::barrier` 和 latch 像，但**到齐之后会自动重置**，可以用于多轮同步。而且它可以带一个**完成函数**，在每轮所有线程都到齐后、放行之前，由其中一个线程执行一次：

```cpp
std::barrier sync_point{4, []() noexcept {
    // 每轮都到齐时执行一次，此时保证没有其他线程在跑
}};

// 每个线程：
for (int r = 0; r < 3; ++r) {
    do_phase(r);
    sync_point.arrive_and_wait();
}
```

```text
      线程 0 完成第 1 阶段
      线程 2 完成第 1 阶段
      线程 3 完成第 1 阶段
      线程 1 完成第 1 阶段
      —— 第 1 轮全部完成 ——
      线程 0 完成第 2 阶段
      ...
      —— 第 3 轮全部完成 ——
```

完成函数执行的时刻很特别：所有线程都已到达、但都还没被放行，所以此时**不存在数据竞争**，可以安全地做汇总、交换缓冲区、检查收敛条件等工作。典型场景是迭代式数值计算（每轮算完后交换新旧数组）。

!!! warning "完成函数必须是 noexcept"
    barrier 的完成函数如果抛异常，程序直接 terminate，所以标准要求它标为 `noexcept`。

`arrive_and_drop()` 用来让一个线程退出后续轮次（把参与线程数永久减一）。

### 6.3 counting_semaphore：限流

信号量维护一个许可计数，`acquire()` 拿一个（没有就等），`release()` 还一个：

```cpp
std::counting_semaphore<3> sem{3};    // 模板参数是「最大」许可数，构造参数是「初始」许可数
sem.acquire();
// 最多 3 个线程能同时到这里
sem.release();
```

```text
    8 个线程竞争 3 个许可，实测并发峰值 = 3
```

demo 用原子变量实测了并发峰值，确认信号量真的把并发限制住了（重复运行 30 次，峰值从未超过 3）。

和 mutex 的两个关键区别：

| | mutex | semaphore |
|---|---|---|
| 计数 | 只有 0/1，且有所有权 | 任意计数 |
| 谁能释放 | **只能是加锁的线程** | **任何线程都可以** |

第二条是信号量不可替代的地方：生产者线程 `release()`、消费者线程 `acquire()`，这在 mutex 上是未定义行为。`std::binary_semaphore` 是 `counting_semaphore<1>` 的别名，可以当"能跨线程释放的锁"或者一次性事件通知用。

!!! note "都是 C++20 引入的，但不都能自旋"
    这几个原语的实现通常先自旋一小会儿再挂起，比 condition_variable 的路径短。实测 `counting_semaphore<3>::max()` 返回 3，`binary_semaphore::max()` 返回 1，`latch::max()` 返回 2147483647。

---

## 7. atomic 的扩展

### 7.1 wait / notify

C++20 给 `std::atomic` 加了 `wait()` / `notify_one()` / `notify_all()`：

```cpp
std::atomic<int> flag{0};

// 消费者：
flag.wait(0);           // 阻塞，直到 flag 的值不再是 0

// 生产者：
flag.store(1);
flag.notify_all();
```

```text
    消费者调用 flag.wait(0) 阻塞...
    被唤醒，flag = 1
```

语义是"如果当前值等于参数，就阻塞"。相比 `condition_variable`：不需要额外配一个 mutex，也不需要写 predicate 循环（虽然它内部仍可能虚假唤醒，但标准要求实现自己处理）。底层在 Linux 上直接映射到 futex。

### 7.2 atomic_ref：给普通变量临时加原子语义

这是最有实用价值的一个。C++17 里，一块数据要么整个声明成 `std::atomic<T>`，要么就完全不能并发访问。问题是 `std::atomic<T>` 不可拷贝、不能整块 `memcpy`、不能传给 C API、在数组里还可能因为对齐要求变大。

`std::atomic_ref<T>` 让你**对已经存在的普通对象**临时施加原子操作：

```cpp
std::vector<int> data(4, 0);       // 普通 vector<int>，不是 vector<atomic<int>>

// 并发地：
std::atomic_ref<int> ref{data[0]};
ref.fetch_add(1, std::memory_order_relaxed);
```

```text
    4 线程各 +1000 次，data[0] = 4000（无竞态）
```

实测 `atomic_ref<int>::is_always_lock_free` 为 true，`required_alignment` 为 4（等于 `alignof(int)`），所以对普通 int 数组直接用是安全的。

典型场景是并行数值计算：数组本身要能整块传给 BLAS、要能 `memcpy` 到 GPU，只在归约的那几行代码里套一层 `atomic_ref`。

!!! warning "生命周期与对齐"
    `atomic_ref` 存在期间，被引用的对象**只能通过 atomic_ref 访问**，不能再直接读写，否则就是数据竞争。另外对象的对齐必须满足 `required_alignment`，某些平台上它会大于 `alignof(T)`。

### 7.3 浮点的 fetch_add

C++17 的 `fetch_add` 只对整数和指针有。C++20 给浮点类型也加上了：

```cpp
std::atomic<double> acc{0.0};
acc.fetch_add(0.5);
```

```text
    4 线程各累加 1000 次 0.5，结果 = 2000
```

并行归约求和终于不用写 compare_exchange 循环了。

### 7.4 其他变化

- **`std::atomic<std::shared_ptr<T>>`** 现在是合法的特化，取代了 C++11 那套容易用错的 `std::atomic_load(&sp)` 自由函数（已弃用）。实测 GCC 13 上它 `is_lock_free()` 返回 false，即内部用了锁——但至少接口正确、不会用错。
- **`ATOMIC_FLAG_INIT` 弃用**：`std::atomic_flag` 现在默认构造就是清零状态。
- **`atomic_flag::test()`**：以前只有 `test_and_set()`，想"看一眼但不改"做不到。

```text
    atomic_flag 默认构造后 test() = false
```

---

## 8. 其他小扩展

### 8.1 osyncstream：输出不再交错

多线程往 `std::cout` 写，`operator<<` 每一次调用都是独立的，所以 `cout << a << b << c` 的三段中间可能被别的线程插进来。`std::osyncstream` 把整条消息缓存起来，在**析构时一次性原子地**写出：

```cpp
std::osyncstream(std::cout) << "线程 " << i << " 的一整行\n";
//                                                        ^ 临时对象在这里析构，整行原子输出
```

```text
    线程 0 的一整行输出不会被打断
    线程 1 的一整行输出不会被打断
    线程 2 的一整行输出不会被打断
```

demo 里所有多线程输出都用了它，否则前面几节的输出会乱成一团。

### 8.2 字符串与容器的便利方法

```text
    "/usr/local/lib/libfoo.so"
    starts_with("/usr")   = true
    ends_with(".so")      = true
```

C++17 里判断前缀要写 `s.rfind(prefix, 0) == 0`（能看懂的人不多），判断后缀更麻烦。

关联容器的 `contains()` 取代了 `m.find(k) != m.end()` 和 `m.count(k) > 0`：

```text
    map.contains("a") = true   set.contains(9) = false
```

### 8.3 统一的 erase / erase_if

erase-remove 惯用法 `v.erase(std::remove_if(v.begin(), v.end(), pred), v.end())` 是 C++ 最著名的坑之一——忘了外层 `erase` 就只是把元素移到后面，size 根本没变。C++20 给所有容器提供了自由函数：

```cpp
std::erase_if(vec, [](int x){ return x % 3 == 0; });
std::erase_if(map, [](const auto& kv){ return kv.first % 2 == 1; });
```

```text
    erase_if(vector, x%3==0) -> 1 2 4 5 7 8 
    对 map 也适用，剩余 1 项
```

对 `map`/`set` 这类节点式容器，它内部用的是正确的迭代器失效写法（`it = c.erase(it)`），不用自己操心。

### 8.4 ssize

```text
    v.size()  类型 = size_t   值 = 3
    ssize(v)  类型 = ptrdiff_t 值 = 3
```

`size()` 返回无符号数，导致这种循环在空容器上会灾难性失败：

```cpp
for (int i = 0; i < v.size() - 1; ++i)     // v 为空时 0 - 1 = 巨大的正数
```

`std::ssize(v)` 返回有符号的 `ptrdiff_t`，上面的写法就正常了。

### 8.5 midpoint 与 lerp

```text
    midpoint(2000000000, 2000000001) = 2000000000（不会溢出，(a+b)/2 会）
    lerp(0.0, 10.0, 0.25) = 2.5
```

`(a + b) / 2` 在两个大整数上会溢出——这是二分查找里流传了几十年的经典 bug（Java 的 binarySearch 也栽过）。`std::midpoint` 保证不溢出。实测它对整数是**向第一个参数取整**：`midpoint(1,2) = 1`，`midpoint(2,1) = 2`。

`std::lerp(a, b, t)` 是线性插值，保证 `t == 1` 时精确返回 `b`（朴素写法 `a + t*(b-a)` 因为浮点误差不保证这点）。

### 8.6 to_array 与 shift_left

```text
    to_array({1,2,3}) -> array<int,3>
    to_array("abc")     -> array<char,4>（含结尾 \0）
```

`std::to_array` 从 C 数组或初始化列表推导出 `std::array`，省掉手写长度。注意字符串字面量会带上结尾的 `\0`。

```text
    shift_left(v, 2) -> 3 4 5 4 5 （后两个位置的值未指定）
```

`std::shift_left`/`shift_right` 做的是元素移位（比 `rotate` 更轻，不保证尾部内容）。

### 8.7 大批算法变成 constexpr

C++20 里 `<algorithm>` 几乎所有算法、`std::string` 和 `std::vector` 的大部分成员函数都成了 `constexpr`。这意味着可以在编译期做真正的容器操作：

```cpp
constexpr auto sorted = []{
    std::array<int, 5> a{5, 3, 1, 4, 2};
    std::sort(a.begin(), a.end());
    return a;
}();
static_assert(sorted[0] == 1 && sorted[4] == 5);
```

```text
    编译期 std::sort 的结果: 1 2 3 4 5 
```

`constexpr vector` 有个额外限制：**编译期分配的内存必须在编译期释放**，所以不能把一个 `constexpr` 求值出来的 vector 直接留到运行期（详见[核心语言教程](./cpp20_core_language_tutorial.md#3-constexpr-的大幅放宽)）。上面的例子用 `array` 就没这个问题。

---

## 9. 特性测试宏

编译器对 C++20 的支持是**逐特性**推进的。GCC 13 声称支持 C++20，但模块要加 `-fmodules-ts`，`std::print` 完全没有。所以判断"能不能用某个特性"，检查 `__cplusplus == 202002L` 是不够的。

标准为每个特性定义了一个宏，值是"该特性定稿的年月"：

```text
    __cpp_concepts                     202002
    __cpp_impl_coroutine               201902
    __cpp_modules                      未定义（需 -fmodules-ts）
    __cpp_lib_ranges                   202110
    __cpp_lib_format                   202110
    __cpp_lib_span                     202002
    __cpp_lib_source_location          201907
    __cpp_lib_bit_cast                 201806
    __cpp_lib_jthread                  201911
    __cpp_lib_atomic_ref               201806
    __cpp_lib_constexpr_vector         201907
    __cpp_lib_three_way_comparison     201907
```

规律：`__cpp_xxx` 是语言特性（编译器直接定义），`__cpp_lib_xxx` 是库特性（需要包含对应的头，或者包含 `<version>` 一次拿到全部）。

```cpp
#include <version>

#if defined(__cpp_lib_format) && __cpp_lib_format >= 201907L
    std::cout << std::format("{}\n", x);
#else
    std::cout << x << '\n';
#endif
```

---

## 10. 使用场景

| 特性 | 什么时候用 |
|------|-----------|
| `span` | 任何"接收一段连续内存"的函数参数，替换 `(T*, size_t)` 和容器模板 |
| `source_location` | 日志库、断言、异常包装、性能采样点 |
| `<bit>` | 内存池、哈希表扩容、位图、序列化、编码解码 |
| `bit_cast` | 浮点位操作、网络字节序转换、类型双关 |
| `<numbers>` | 任何用到 `M_PI` 的地方，尤其是模板化的数值代码 |
| `jthread` | **默认用它取代 `std::thread`**，除非要 detach |
| `stop_token` | 需要优雅关闭的工作线程、后台任务 |
| `latch` | 性能测试的起跑线、"等 N 个初始化完成" |
| `barrier` | 迭代式并行计算（物理模拟、矩阵迭代、游戏帧同步） |
| `semaphore` | 连接池、限流、跨线程的事件通知 |
| `atomic_ref` | 并行归约，数据本身要保持普通类型时 |
| `atomic::wait` | 轻量的线程间通知，不想引入 mutex 时 |
| `osyncstream` | 任何多线程打日志到 stdout 的场合 |
| `erase_if` | 所有从容器按条件删除的场合 |
| `ssize` | 循环里要做减法或和有符号数比较时 |

---

## 11. 代码示例

完整可运行代码见 [`cpp20_stdlib_demo.cpp`](./cpp20_stdlib_demo.cpp.html)，包含 9 个部分：

1. `std::span` —— 三种容器共用一个函数、子视图、静态/动态范围的 sizeof 对比
2. `std::source_location` —— 日志与断言，展示默认实参在调用点求值
3. `<bit>` —— 计数、2 的幂、循环移位、`bit_cast`、字节序
4. `<numbers>` —— 全部常数与变量模板的精度对比
5. `jthread` —— 自动 join、`stop_token` 协作式取消、`stop_callback`
6. `latch` / `barrier` / `semaphore` —— 三个原语的完整多线程示例，含并发峰值实测
7. `atomic` 扩展 —— `wait`/`notify`、`atomic_ref` 四线程无竞态累加、浮点 `fetch_add`
8. 小扩展 —— `osyncstream`、`starts_with`、`contains`、`erase_if`、`ssize`、`midpoint`、`to_array`、编译期 `sort`
9. 特性测试宏 —— 实际打印当前编译器的支持情况

编译运行：

```bash
g++ -std=c++20 -Wall -Wextra -pthread cpp20_stdlib_demo.cpp -o demo && ./demo
```

!!! note "并发部分的验证"
    demo 的并发代码用 ASan + UBSan 跑过（无报错），并重复运行 30 次验证不变量：`atomic_ref` 累加结果恒为 4000、浮点归约恒为 2000、信号量并发峰值恒为 3。ThreadSanitizer 在 WSL2 内核上因内存映射限制无法启动，未能用它验证。

---

## 12. 速查表

**span**

```cpp
std::span<const T> s;             // 只读视图
std::span<T> s;                   // 可写视图
std::span<T, N> s;                // 静态范围，sizeof = 8
s.first(n) / s.last(n) / s.subspan(off, n)
s.size() / s.size_bytes() / s.empty() / s.data()
std::as_bytes(s) / std::as_writable_bytes(s)    // 转成字节视图
```

**source_location**

```cpp
void f(std::source_location loc = std::source_location::current());
loc.file_name() / line() / column() / function_name()
```

**`<bit>`**

```cpp
popcount(x)         // 1 的个数
countl_zero(x) / countr_zero(x) / countl_one(x) / countr_one(x)
bit_width(x)        // floor(log2(x)) + 1
has_single_bit(x)   // 是否 2 的幂
bit_ceil(x) / bit_floor(x)
rotl(x, n) / rotr(x, n)
bit_cast<To>(from)  // sizeof 必须相同，constexpr
endian::native == endian::little
```

**并发**

```cpp
std::jthread t{[](std::stop_token st){ while(!st.stop_requested()){} }};
t.request_stop();                          // 析构时也会自动调
std::stop_callback cb{token, fn};          // 停止时唤醒阻塞

std::latch l{n};   l.count_down();  l.wait();  l.arrive_and_wait();   // 一次性
std::barrier b{n, fn_noexcept};  b.arrive_and_wait();  b.arrive_and_drop();  // 可重用
std::counting_semaphore<Max> s{init};  s.acquire();  s.release();  s.try_acquire_for(d);
std::binary_semaphore                  // = counting_semaphore<1>

a.wait(old);  a.notify_one();  a.notify_all();
std::atomic_ref<T> ref{plain_obj};
std::atomic<double> d;  d.fetch_add(0.5);
std::atomic<std::shared_ptr<T>> asp;
```

**小工具**

```cpp
std::osyncstream(std::cout) << ... ;   // 整行原子输出
s.starts_with(p) / s.ends_with(p)
m.contains(k)
std::erase(c, val) / std::erase_if(c, pred)
std::ssize(c)                          // 有符号长度
std::midpoint(a, b) / std::lerp(a, b, t)
std::to_array({...})
std::shift_left(f, l, n) / std::shift_right(f, l, n)
```

**常见坑**

| 坑 | 后果 | 对策 |
|----|------|------|
| span 存进成员变量 | 源容器 resize/析构后悬垂 | 只当函数参数用 |
| `const span<T>` 当只读用 | 仍能改数据 | 要写 `span<const T>` |
| `bit_ceil` 结果超出类型范围 | UB | 先检查上界 |
| latch 想复用 | 归零后不能重置 | 用 barrier |
| barrier 完成函数抛异常 | terminate | 必须 `noexcept` |
| `atomic_ref` 存在期间直接读写原对象 | 数据竞争 | 全程只走 atomic_ref |
| 对死循环线程 join | 永久卡住 | 用 jthread（先 request_stop 再 join） |
| `stop_requested()` 检查不到 | 线程阻塞在等待上 | 配 `stop_callback` 唤醒 |
| 多线程 `cout << a << b` | 输出交错 | 用 `osyncstream` |
| `i < v.size() - 1` | 空容器时无符号回绕 | 用 `ssize` |

**与其他 C++20 特性的关系**

- `span` 是 `borrowed_range`，能安全进 [Ranges](./cpp20_ranges_tutorial.md) 管道
- `<bit>` 全部函数是 `constexpr`，配合 [`consteval`](./cpp20_core_language_tutorial.md#4-consteval-与-constinit) 可做编译期位运算
- `jthread` 的 `stop_token` 常和[协程](./cpp20_coroutines_tutorial.md)的取消机制配合
- 特性测试宏是判断[模块](./cpp20_modules_tutorial.md)等未完全实现特性可用性的唯一可靠手段
