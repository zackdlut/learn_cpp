# C++17 标准库其他新特性：并行算法、charconv、invoke、pmr、scoped_lock

> 除了[词汇类型](./cpp17_vocabulary_types_tutorial.md)和[文件系统](./cpp17_filesystem_tutorial.md)，C++17 还往标准库里塞了一大批东西。这一篇覆盖剩下的部分，从"给算法加一个参数就并行"到"终于有了不慢的数字转字符串"。
> 配套代码：[`cpp17_stdlib_demo.cpp`](./cpp17_stdlib_demo.cpp.html)（已用 `g++ 13.3 -std=c++17 -Wall -Wextra -pthread` 验证通过，零警告；含全局 `operator new` 计数器和计时器，数据均为实测）

## 目录

- [1. 概述](#1-概述)
- [2. 并行算法](#2-并行算法)
- [3. 基本字符串转换 to_chars / from_chars](#3-基本字符串转换-to_chars--from_chars)
- [4. std::invoke 与 std::apply](#4-stdinvoke-与-stdapply)
- [5. 多态分配器 std::pmr](#5-多态分配器-stdpmr)
- [6. std::scoped_lock](#6-stdscoped_lock)
- [7. 数学特殊函数](#7-数学特殊函数)
- [8. 一批小扩展](#8-一批小扩展)
- [9. 代码示例](#9-代码示例)
- [10. 速查表](#10-速查表)

---

## 1. 概述

| 特性 | 头文件 | 一句话 |
|------|-------|-------|
| 并行算法 | `<execution>` | 给 69 个标准算法加一个执行策略参数就能并行 |
| `to_chars` / `from_chars` | `<charconv>` | 最快的数字↔文本转换，无分配、无异常、无 locale |
| `invoke` / `apply` | `<functional>` / `<tuple>` | 统一五种"可调用对象"的调用语法 |
| `pmr` | `<memory_resource>` | 把分配器从模板参数变成运行期的指针 |
| `scoped_lock` | `<mutex>` | 一次锁多把互斥量，免死锁 |
| 数学特殊函数 | `<cmath>` | 贝塞尔、勒让德、黎曼 ζ 等 21 个 |
| 一批小工具 | 各处 | `clamp`、`gcd`、`try_emplace`、节点句柄…… |

---

## 2. 并行算法

### 2.1 原理

C++17 给 69 个标准算法加了一组重载，**第一个参数是执行策略**：

```cpp
std::sort(v.begin(), v.end());                        // 老写法
std::sort(std::execution::par, v.begin(), v.end());   // 并行
```

策略只是一个标签类型，告诉标准库实现"允许怎么执行"：

| 策略 | 含义 | 对你的可调用对象的要求 |
|------|------|---------------------|
| `seq` | 顺序执行 | 无（等价于不带策略的老版本） |
| `par` | 多线程并行 | 元素访问之间不能有数据竞争；可以加锁 |
| `par_unseq` | 并行 + 向量化 | 更严：调用可以在同一线程内**交错**，所以**不能加锁、不能分配内存** |
| `unseq` | 仅向量化 | 同上（这个是 C++20 才加的） |

`par_unseq` 那条限制很容易被忽略：向量化意味着一次循环可能同时处理多个元素，如果你在 lambda 里加锁，同一个线程会试图重复加锁 → 死锁。**拿不准就用 `par`。**

### 2.2 GCC 的重要注意事项：需要 TBB

**libstdc++ 的并行算法后端是 Intel TBB。** 如果编译时找不到 TBB 头文件，`par` 和 `par_unseq` 会**静默退化为串行执行**——代码照常编译、照常运行、结果完全正确，只是一点都不并行。

本机就是这个情况，所以示例输出里看不到加速：

```
TBB 并行后端: 未启用（本机找不到 TBB 头文件）
sort 2000000 个 double: seq 473.1 ms , par 470.5 ms
```

要真正并行，需要：

```bash
sudo apt install libtbb-dev
g++ -std=c++17 your.cpp -ltbb
```

可以在代码里检测：

```cpp
#if _GLIBCXX_USE_TBB_PAR_BACKEND
  // 真正并行
#endif
```

（MSVC 自带并行实现，不需要额外依赖；libc++ 的支持长期不完整。）

### 2.3 顺带来的新算法

并行化需要"可以任意结合"的语义，所以 C++17 加了几个 `<numeric>` 里的新算法：

**`std::reduce`——可并行版的 `accumulate`。**

`std::accumulate` 的语义规定了**严格从左到右**逐个累加，这天生无法并行。`std::reduce` 不规定结合顺序和求值顺序，因此可以分块并行再合并：

```cpp
std::accumulate(v.begin(), v.end(), 0.0);                        // 只能串行
std::reduce(std::execution::par, v.begin(), v.end(), 0.0);       // 可并行
```

代价是：**浮点求和的结果可能和 `accumulate` 有微小差异**（浮点加法不满足结合律）。要求逐位可复现的场景要注意。传给 `reduce` 的二元操作也必须满足结合律和交换律。

**`std::transform_reduce`——map-reduce 一步到位。**

```cpp
// 平方和：先对每个元素求平方，再累加
double sum_sq = std::transform_reduce(
    std::execution::par, v.begin(), v.end(), 0.0,
    std::plus<>{}, [](double x) { return x * x; });

// 双序列版：点积
double dot = std::transform_reduce(std::execution::par,
                                   a.begin(), a.end(), b.begin(), 0.0);
```

**`inclusive_scan` / `exclusive_scan`——可并行的前缀和。**

```
inclusive_scan(1,2,3,4,5) = 1 3 6 10 15    (含当前元素)
exclusive_scan(1,2,3,4,5) = 0 1 3 6 10     (不含当前元素，要给初值)
```

### 2.4 四个注意事项

1. **异常 = 直接 terminate。** 传给并行算法的可调用对象抛出异常时，不会传播给你，而是直接调用 `std::terminate`。原因是没法合理地合并多个线程里的异常。
2. **数据量小的时候并行更慢。** 线程调度和任务切分本身有开销，几百个元素的排序用 `par` 基本是负优化。**必须实测**。
3. **`for_each` 的并行版本不返回函数对象。** 串行版 `for_each` 会返回传入的函数对象（可以取出累积的状态），并行版返回 `void`——多个线程各有一份状态，没法合并。
4. **别在并行 lambda 里访问共享可变状态**，除非有同步。这是数据竞争，不是"结果不确定"那么简单。

### 2.5 使用场景

适合：大数组的排序、变换、归约、查找；图像/信号的逐像素处理；数值计算。

不适合：元素少、每个元素处理很快、有顺序依赖、有 I/O 或加锁的场景。

---

## 3. 基本字符串转换 to_chars / from_chars

### 3.1 要解决的问题

C++ 之前的数字↔文本转换全都有问题：

| 方式 | 问题 |
|------|------|
| `std::stringstream` | 慢（每次构造流对象、初始化 locale 和格式状态）；受 locale 影响 |
| `std::to_string` | 分配内存；受 locale 影响；浮点格式固定为 `%f`，精度写死 |
| `std::stoi` / `std::stod` | 抛异常；受 locale 影响；不能处理非 null 结尾的数据 |
| `sprintf` / `sscanf` | 不类型安全；受 locale 影响；缓冲区溢出风险 |

**"受 locale 影响"是最阴险的一条**：在德语 locale 下，小数点是逗号，`3.14` 会被写成 `3,14`。序列化 JSON、写配置文件、发网络协议时这就是灾难，而且往往只在特定用户的机器上出问题。

### 3.2 原理

`<charconv>` 里的两个函数被设计成**尽可能快且不做任何多余的事**：

```cpp
std::to_chars_result   to_chars(char* first, char* last, T value, ...);
std::from_chars_result from_chars(const char* first, const char* last, T& value, ...);
```

设计上的四个"不"：

- **不分配内存**——写进你给的缓冲区；
- **不抛异常**——通过返回的 `std::errc` 报错；
- **不查 locale**——小数点永远是 `.`；
- **不用虚函数**——不是流。

返回值是个小结构体，正好用[结构化绑定](./cpp17_syntax_tutorial.md#2-结构化绑定)拆开：

```cpp
std::array<char, 32> buf{};
auto [ptr, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), 12345);
if (ec == std::errc{}) {
    std::string_view result{buf.data(), size_t(ptr - buf.data())};   // "12345"
}
```

`from_chars` 的 `ptr` 指向**第一个没被解析的字符**，这比"再来一个已消费长度的出参"方便得多：

```cpp
std::string_view text = "42abc";
int value = 0;
auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
// value = 42，*ptr = 'a'
```

错误只有两种：

```cpp
ec == std::errc::invalid_argument      // 压根不是数字
ec == std::errc::result_out_of_range   // 数字太大，装不下
```

### 3.3 用法要点

**整数支持 2~36 进制**：

```cpp
std::to_chars(first, last, 255, 16);   // "ff"
```

**浮点支持四种格式**（`std::chars_format`）：`general`（默认）、`scientific`、`fixed`、`hex`。

默认的 `general` 格式给出的是**"最短且能精确往返"的表示**——也就是说，把结果再 `from_chars` 回来，能得到位级完全相同的值，而且在满足这个条件的所有写法里字符最少。这正是 JSON 序列化想要的行为，`to_string` 做不到。

### 3.4 实测

```
整数转字符串 200000 次：
  ostringstream   :    16.9 ms
  std::to_string  :     4.1 ms
  std::to_chars   :     3.5 ms
```

（这一组数字都很小，结果字符串都落在 SSO 缓冲区里，所以三者的堆分配次数都是 0，差距全部来自流对象构造和 locale 查询。换成长字符串或大数值时，只有 `to_chars` 仍然保持零分配。）

### 3.5 使用场景

| 场景 | 为什么 |
|------|-------|
| JSON / CSV / 配置文件的序列化 | 快，且不受 locale 影响 |
| 网络协议的编解码 | 同上，还能直接写进已有缓冲区 |
| 日志系统的热路径 | 零分配 |
| 解析不以 `\0` 结尾的数据 | 接受 `[first, last)` 区间，配合 `string_view` |

**注意**：GCC 从 11 起才完整支持浮点的 `to_chars`/`from_chars`（整数版本更早）。老编译器上只有整数版本可用。

---

## 4. std::invoke 与 std::apply

### 4.1 std::invoke：统一调用语法

C++ 里"可以被调用的东西"有五种，语法各不相同：

```cpp
free_add(1, 2);                 // 普通函数
lambda(3);                      // lambda / 函数对象
(obj.*member_func)(3);          // 成员函数指针 —— 这个语法很别扭
(ptr->*member_func)(3);         // 通过指针
obj.*member_var;                // 成员变量指针
```

写泛型代码时，"我拿到一个可调用对象和一堆参数，怎么调用它"就成了难题——要为成员指针写特殊分支。`std::invoke` 把五种统一成一种：

```cpp
std::invoke(free_add, 1, 2);              // 3
std::invoke(&Widget::scaled, w, 3);       // 成员函数：第一个参数是对象
std::invoke(&Widget::value, w);           // 成员变量：直接读出来
std::invoke([](int x){ return x*x; }, 6); // 36
```

对象参数可以是**对象、引用、指针、`reference_wrapper`**，`invoke` 都能正确处理。

配套的类型工具：

```cpp
std::is_invocable_v<F, Args...>          // 能不能这么调用
std::is_invocable_r_v<R, F, Args...>     // 调用结果能不能转成 R
std::invoke_result_t<F, Args...>         // 调用结果的类型
```

C++17 同时**弃用了 `std::result_of`**——它的设计有缺陷（对不可调用的组合是 UB 而不是 SFINAE 友好），`invoke_result` 是替代品。

### 4.2 std::apply：把 tuple 展开成实参

```cpp
auto args = std::make_tuple(3, 4);
std::apply(free_add, args);   // 7
```

C++14 要自己写 `index_sequence` 展开（那正是 [C++14 那一篇](../cpp14/cpp14_stdlib_tutorial.md)里讲的技巧）。现在一行搞定。

配合[折叠表达式](./cpp17_template_tutorial.md#2-折叠表达式)可以优雅地遍历 tuple：

```cpp
std::apply([](const auto&... items) { ((std::cout << items << ' '), ...); }, triple);
```

### 4.3 std::make_from_tuple

用 tuple 里的元素构造一个对象：

```cpp
auto p = std::make_from_tuple<Point>(std::make_tuple(1, 2, std::string{"origin"}));
```

**一个 C++17 的限制**：`make_from_tuple` 内部用的是圆括号构造 `T(args...)`，所以目标类型必须有**真正的构造函数**——聚合类不行（带圆括号的聚合初始化要到 C++20）。

### 4.4 使用场景

| 场景 | 用法 |
|------|------|
| 写泛型库 | `std::invoke` 让回调可以是任意可调用对象，包括成员指针 |
| 线程池 / 定时器 | 把函数和参数打包成 tuple 存起来，执行时 `std::apply` |
| RPC 框架 | 反序列化出参数 tuple，再 `apply` 到本地函数上 |
| 遍历 tuple | `std::apply` + 折叠表达式 |

---

## 5. 多态分配器 std::pmr

### 5.1 要解决的问题

C++11 的分配器是**模板参数**，这带来两个大麻烦：

```cpp
std::vector<int, MyAllocator>  a;
std::vector<int, YourAllocator> b;
a = b;                        // 编译错误——它们是不同的类型
void f(std::vector<int>& v);  // 接口写死了默认分配器，用自定义分配器的传不进来
```

于是自定义分配器几乎无法穿透接口边界，换一个分配器要改遍所有类型声明。

### 5.2 原理

`std::pmr` 的思路是**把分配策略从编译期的模板参数改成运行期的一个指针**：

```cpp
class memory_resource {                      // 抽象基类
    virtual void* do_allocate(size_t, size_t) = 0;
    virtual void  do_deallocate(void*, size_t, size_t) = 0;
    virtual bool  do_is_equal(const memory_resource&) const noexcept = 0;
};

// pmr::vector<int> 其实是 std::vector<int, std::pmr::polymorphic_allocator<int>>
std::pmr::vector<int> v{&my_resource};
```

所有 `pmr` 容器的类型都一样（都用 `polymorphic_allocator`），无论底层是什么资源。代价是**每次分配多一次虚函数调用**——换来的是类型不再被分配器污染。

### 5.3 四种标准 memory_resource

| 资源 | 行为 | 适合 |
|------|------|------|
| `monotonic_buffer_resource` | 只分配不回收，析构时整块释放 | "一波流"的场景，最快 |
| `unsynchronized_pool_resource` | 按大小分池，可回收，无锁 | 单线程里大量小对象 |
| `synchronized_pool_resource` | 同上，带锁 | 多线程 |
| `null_memory_resource` | 任何分配都抛 `bad_alloc` | 断言"这段代码绝不能分配内存" |

最常用的是 `monotonic_buffer_resource` 配一块**栈上缓冲区**：

```cpp
std::array<std::byte, 8192> buffer{};
std::pmr::monotonic_buffer_resource pool{buffer.data(), buffer.size()};
std::pmr::vector<int> v{&pool};
// 所有分配都从 buffer 里切，全程不碰系统堆
```

### 5.4 实测效果

```
push_back 1000 个 int：
  std::vector<int>                        : 11 次堆分配（反复扩容）
  pmr::vector + 栈上 8KB monotonic buffer : 0 次
  pmr::vector + 默认 monotonic buffer     : 4 次（按几何级数向上游批发大块）

装 200 个长字符串（每个都超过 SSO）：
  vector<string>                : 209 次堆分配
  pmr::vector<pmr::string> + 栈 : 0 次
```

第二组最能说明问题：`pmr` 的分配器会**自动传播给元素**，所以不只是 vector 自己的缓冲区，连每个字符串的内容都从栈上的池里切。209 次系统堆分配变成 0 次。

（这个例子里 `null_memory_resource` 也很有用——把它设成上游资源，一旦栈上缓冲区用完就会抛异常，从而验证"我的缓冲区确实够大"。）

### 5.5 使用场景

| 场景 | 说明 |
|------|------|
| 游戏每帧的临时对象 | 帧开始时重置 monotonic 池，帧结束整块丢弃 |
| 请求级别的内存池 | 每个 HTTP 请求一个池，请求结束一次性释放 |
| 实时系统 | 避免 `malloc` 的不确定延迟 |
| 嵌入式 | 固定大小的静态内存池 |
| 单元测试 | `null_memory_resource` 断言某段代码不分配内存 |

**权衡**：虚函数调用的开销 vs 定制分配策略的收益。对分配密集的代码是巨大的净收益，对普通业务代码则不必要。

---

## 6. std::scoped_lock

### 6.1 要解决的问题：ABBA 死锁

同时需要两把锁时，如果不同线程的加锁顺序相反，就会死锁：

```
线程 A: lock(a); lock(b);
线程 B: lock(b); lock(a);      <- 经典的 ABBA 死锁
```

C++11 提供了 `std::lock(m1, m2)`，它用一套免死锁算法（尝试加锁，失败就全部释放再重试）一次性获取所有锁。但它不管 RAII，所以要配 `adopt_lock` 用，写起来很啰嗦：

```cpp
void transfer(Account& from, Account& to, int amount) {
    std::lock(from.mutex, to.mutex);
    std::lock_guard<std::mutex> lock_from{from.mutex, std::adopt_lock};
    std::lock_guard<std::mutex> lock_to  {to.mutex,   std::adopt_lock};
    // ...
}
```

三行，而且漏掉 `adopt_lock` 就是重复加锁（死锁），漏掉一个 `lock_guard` 就是忘了解锁。

### 6.2 C++17 的做法

```cpp
void transfer(Account& from, Account& to, int amount) {
    std::scoped_lock lock{from.mutex, to.mutex};   // 一行，且免死锁
    from.balance -= amount;
    to.balance   += amount;
}
```

`scoped_lock` 是可变参数模板，接受零个或多个互斥量，内部对多个锁使用和 `std::lock` 相同的免死锁算法。注意这里连模板实参都不用写——靠的是[类模板参数推导](./cpp17_template_tutorial.md#4-类模板参数推导ctad)。

实测：两个线程各转账 20000 次、方向相反，6.2 ms 跑完，没有死锁，总额守恒。

### 6.3 三个锁类型怎么选

| 类型 | 互斥量个数 | 特点 |
|------|-----------|------|
| `lock_guard` | 恰好 1 个 | 最轻，不能提前解锁 |
| `scoped_lock` | 0 个或多个 | 免死锁（C++17 新增） |
| `unique_lock` | 1 个 | 可延迟加锁、提前解锁、移动；配合 `condition_variable` 必须用它 |

**只锁一把时 `scoped_lock` 和 `lock_guard` 等价**，用哪个都行（有人主张统一用 `scoped_lock` 减少选择）。

**一个提醒**：`std::scoped_lock lock;`（不带参数）是合法的，它什么都不锁。这通常是笔误——比如把 `std::scoped_lock{m}` 写成了 `std::scoped_lock lock{}`。另外 `std::scoped_lock{m};` 这种不给变量名的写法会立刻构造再析构，等于没加锁，是经典错误（`[[nodiscard]]` 在部分实现上会警告）。

---

## 7. 数学特殊函数

C++17 把一批数学物理里常用的特殊函数纳入 `<cmath>`（源自 ISO/IEC 29124，以前是 TR 的可选扩展）：

| 函数族 | 例子 | 实测值 |
|--------|------|-------|
| 贝塔函数 | `std::beta(2, 3)` | 0.083333 |
| 黎曼 ζ 函数 | `std::riemann_zeta(2)` | 1.644934（= π²/6） |
| 椭圆积分 | `std::comp_ellint_1(0.5)` | 1.685750 |
| 柱贝塞尔函数 | `std::cyl_bessel_j(0, 1.0)` | 0.765198 |
| 球贝塞尔函数 | `std::sph_bessel(0, 1.0)` | 0.841471（= sin(1)/1） |
| 勒让德多项式 | `std::legendre(2, 0.5)` | -0.125（= (3x²-1)/2） |
| 厄米多项式 | `std::hermite(3, 1.0)` | -4（= 8x³-12x） |
| 拉盖尔多项式 | `std::laguerre(2, 1.0)` | -0.5 |
| 指数积分 | `std::expint(1.0)` | 1.895118 |
| 连带勒让德 | `std::assoc_legendre(2, 1, 0.5)` | 1.299038 |

一共 21 个（每个还有 `f` / `l` 后缀的单精度、长双精度版本）。

**使用场景**：物理仿真、信号处理、统计分布、天线与光学计算、金融数学。用到的人会非常需要，用不到的人一辈子不会碰。

**兼容性警告**：MSVC 曾长期不支持这一组函数，跨平台项目要先确认工具链。

---

## 8. 一批小扩展

### 8.1 算法与数值

```cpp
std::clamp(15, 0, 10);      // 10  —— 取代手写的 std::min(std::max(v, lo), hi)
std::gcd(48, 18);           // 6   （<numeric>）
std::lcm(4, 6);             // 12

// 从序列里等概率抽取 n 个（不重复）
std::sample(pop.begin(), pop.end(), std::back_inserter(out), 4, std::mt19937{42});
```

### 8.2 容器

**`try_emplace`——key 已存在时不构造实参。**

这是 `emplace` 做不到的：`emplace` 为了判断 key 是否存在，往往需要先构造出节点，key 冲突时再销毁——白白构造了一次 value。`try_emplace` 先查 key，确定要插入才构造：

```cpp
registry.try_emplace("a", "should-not-be-built");   // key 已存在 -> 实参根本不会被用来构造
```

（示例输出里能看到 `Heavy` 的构造信息确实没有打印。）而且 `try_emplace` 的 key 和 value 参数是分开的，不像 `emplace` 要打包成 `pair`。

**`insert_or_assign`——有则改、无则插，且告诉你是哪一种。**

```cpp
auto [it, inserted] = counters.insert_or_assign("hits", 1);   // inserted = true
auto [it2, ins2]    = counters.insert_or_assign("hits", 2);   // ins2 = false，值被覆盖成 2
```

对比 `operator[]`：`operator[]` 要求值类型**可默认构造**（它会先默认构造一个再赋值），而且分不清是插入还是覆盖。

**节点句柄 `extract` / `merge`——不重新分配内存地搬移元素。**

```cpp
auto node = from.extract("a");
node.key() = "renamed";          // 改 key！以前只能「删掉再插入」
to.insert(std::move(node));

to.merge(from);                  // 整体搬移节点，key 冲突的留在源容器
```

`extract` 把节点从树/哈希表里摘下来交给你，**不释放内存也不拷贝值**。这解决了两个老问题：改 map 的 key 以前必须"删除 + 重新插入"（一次析构 + 一次构造 + 可能的重新分配），以及把元素从一个容器搬到另一个容器必须拷贝或移动。

**`emplace_back` 返回引用。**

```cpp
auto& ref = v.emplace_back("hello");   // C++14 返回 void
ref += " world";
```

### 8.3 类型工具

```cpp
std::is_integral_v<T>            // 所有 traits 都有了 _v 后缀（C++14 只有 _t）
std::void_t<...>                 // 写「检测成员是否存在」的 trait 的标准工具
std::conjunction_v<A, B>         // 与（短路）
std::disjunction_v<A, B>         // 或（短路）
std::negation_v<A>               // 非
std::as_const(v)                 // 强制走 const 重载
std::not_fn(pred)                // 取代被弃用的 not1 / not2
```

`std::size` / `std::data` / `std::empty` 是自由函数，**对原生数组和容器都能用**，写泛型代码时不用再为"数组还是容器"分两套：

```cpp
int raw[5];
std::vector<int> vec{1,2,3};
std::size(raw);    // 5
std::size(vec);    // 3
```

### 8.4 其他

```cpp
std::shared_ptr<int[]> arr{new int[4]{1,2,3,4}};   // 终于支持数组，会正确调用 delete[]
arr[0];                                             // 还能用 []
// 注意 make_shared<T[]> 要到 C++20

std::uncaught_exceptions();   // 返回「未处理异常的个数」，取代只返回 bool 的旧版
                              // 析构函数里据此判断「我是不是正在栈展开中被调用」
```

### 8.5 被移除或弃用的

C++17 也做了清理：

| 被移除 | 替代 |
|--------|------|
| `std::auto_ptr` | `std::unique_ptr` |
| `std::random_shuffle` | `std::shuffle`（要显式传随机数引擎） |
| `std::bind1st` / `std::bind2nd` | lambda 或 `std::bind` |
| `std::ptr_fun` | 不再需要 |
| `std::unary_function` / `binary_function` | 不再需要 |

| 被弃用 | 替代 |
|--------|------|
| `std::not1` / `std::not2` | `std::not_fn` |
| `std::result_of` | `std::invoke_result` |
| `std::iterator` 基类 | 直接写五个 typedef |
| `<codecvt>` | 无标准替代（这是个知名的遗留问题） |

老代码升级时最容易撞上的是 `auto_ptr` 和 `random_shuffle`。

---

## 9. 代码示例

完整可运行代码：[`cpp17_stdlib_demo.cpp`](./cpp17_stdlib_demo.cpp.html)

```bash
g++ -std=c++17 -Wall -Wextra -pthread docs/cpp17/cpp17_stdlib_demo.cpp -o /tmp/cpp17_stdlib_demo
/tmp/cpp17_stdlib_demo
```

实际输出（g++ 13.3，14 核，未安装 TBB）：

```text
===== C++17 标准库其他新特性 =====

--- 1. 并行算法 ---
  硬件并发线程数: 14
  TBB 并行后端: 未启用（本机找不到 TBB 头文件）
    -> libstdc++ 会让 par / par_unseq 静默退化为串行执行，
       代码照样编译运行，但下面的耗时对比看不出加速。
       装上 TBB（apt install libtbb-dev）并链接 -ltbb 才有并行效果。
  四种执行策略（<execution> 头文件）：
    seq        顺序执行，等价于不带策略的老版本
    par        多线程并行，元素访问函数不能有数据竞争
    par_unseq  并行 + 向量化，函数还必须能「交错」执行（不能加锁、不能分配）
    unseq      仅向量化，单线程（这个是 C++20 加的）
  sort 2000000 个 double: seq 473.1 ms , par 470.5 ms
  求和: accumulate 6.8 ms , reduce(par) 10.4 ms
    accumulate 语义上必须「从左到右」逐个累加，天生无法并行；
    reduce 不规定结合顺序，所以能并行——代价是浮点求和结果可能有微小差异
  transform_reduce（先变换再归约）平方和 = 666585.36
  transform_reduce 双序列版（点积）= 499962.64
  inclusive_scan(1,2,3,4,5) = 1 3 6 10 15   (含当前元素的前缀和)
  exclusive_scan(1,2,3,4,5) = 0 1 3 6 10   (不含当前元素)
  注意事项：
    1) 传给并行算法的可调用对象抛异常时，会直接调用 std::terminate
    2) par 要求元素访问互不冲突；par_unseq 更严，函数里不能加锁、不能分配内存
    3) 数据量小的时候并行反而更慢（线程调度开销），要实测
    4) for_each 的并行版本不返回函数对象（因为没法合并多个线程的状态）

--- 2. 基本字符串转换 to_chars / from_chars ---
  to_chars(12345) -> "12345"  (返回值用结构化绑定拆成 ptr 和 ec)
  to_chars(255, 16) -> "ff"  (第三个参数是进制，2~36)
  to_chars(3.14159265358979) -> "3.14159265358979"  (默认是「最短且能精确往返」的表示)
  from_chars("42abc") -> 值 42 , 停在 'a' 处（ptr 告诉你解析到哪里，不需要另一个「已消费长度」出参）
    错误码 ec == std::errc{} 表示成功: true
  from_chars("hello") -> ec == std::errc::invalid_argument : true（不抛异常）
  from_chars("999...") -> ec == std::errc::result_out_of_range : true
  整数转字符串 200000 次的实测：
    ostringstream   :    16.9 ms , 堆分配 0 次
    std::to_string  :     4.1 ms , 堆分配 0 次
    std::to_chars   :     3.5 ms , 堆分配 0 次
  说明：这一组数字都很小，所以结果字符串都落在 SSO 缓冲区里，三种写法
        的堆分配次数都是 0——这里的差距来自别处。换成长字符串或大数值时，
        只有 to_chars 仍然保持零分配（它写进你给的缓冲区）。
  to_chars 快在哪：不分配内存、不抛异常、不查 locale、不走虚函数；
        而 ostringstream 每次都要构造流对象、初始化 locale 和格式状态
  注意：这是「与 locale 无关」的转换，小数点永远是 '.'，
        这正是 JSON / 配置文件 / 网络协议需要的行为

--- 3. std::invoke 与 std::apply ---
  C++ 里有五种「可调用对象」，语法各不相同：
    普通函数        free_add(1, 2)            = 3
    lambda          [](int x){...}(3)         = 4
    成员函数指针    (w.*&Widget::scaled)(3)   = 21   <- 语法很别扭
    成员变量指针    w.*&Widget::value         = 7
  std::invoke 把它们统一成同一种写法：
    std::invoke(free_add, 1, 2)              = 3
    std::invoke(&Widget::scaled, w, 3)       = 21
    std::invoke(&Widget::value, w)           = 7
    std::invoke([](int x){return x*x;}, 6)   = 36
    对象参数可以是对象、引用、指针、reference_wrapper，invoke 都能处理: 10 (传指针)
  配套 traits: is_invocable_v / is_invocable_r_v / invoke_result_t
    （C++17 同时弃用了设计有缺陷的 std::result_of）
  std::apply(free_add, std::make_tuple(3, 4)) = 7   (C++14 要自己写 index_sequence 展开)
  std::apply + 折叠表达式遍历 tuple: 1 2 three
  std::make_from_tuple<Point>(tuple) -> (1, 2, origin)
    注意 make_from_tuple 用的是圆括号构造 T(args...)，所以 C++17 里目标类型
    必须有真正的构造函数——聚合类不行（带圆括号的聚合初始化是 C++20）
  典型场景：写泛型库时统一调用语法、把参数打包延迟调用（线程池、定时器、序列化的 RPC 参数）

--- 4. 多态分配器 std::pmr ---
  C++11 分配器的两个问题：
    1) 分配器是模板参数 -> vector<int, A> 和 vector<int, B> 是不同类型，不能互相赋值、不能塞进同一个容器
    2) 换分配器要改遍所有类型声明
  pmr 的做法：把分配策略变成运行期的一个指针（memory_resource*），类型不再受影响
  push_back 1000 个 int 的实测堆分配次数：
    std::vector<int>                        : 11 次
    pmr::vector + 栈上 8KB monotonic buffer : 0 次（全在栈上，一次都没找系统要）
    pmr::vector + 默认 monotonic buffer     : 4 次（按几何级数向上游批发大块内存）
  装 200 个长字符串（每个都超过 SSO，必须单独分配）：
    vector<string>                : 209 次堆分配
    pmr::vector<pmr::string> + 栈 : 0 次   <- 分配器会自动传播给元素，连每个字符串的缓冲区也从栈上的池里切
  四种标准 memory_resource：
    monotonic_buffer_resource    只分配不回收，析构时整块释放。最快，适合「一波流」的场景
    unsynchronized_pool_resource 按大小分池，可回收，单线程
    synchronized_pool_resource   同上，带锁，多线程可用
    null_memory_resource         任何分配都抛 bad_alloc，用来断言「这段代码绝不能分配内存」
  典型场景：游戏每帧的临时对象、请求级别的内存池、实时系统里避免 malloc 抖动、嵌入式的固定内存池
  代价：每次分配多一次虚函数调用（换来的是类型不再被分配器污染）

--- 5. std::scoped_lock ---
  问题：同时锁两把锁时，如果两个线程的加锁顺序相反就会死锁
    线程 A: lock(a); lock(b);
    线程 B: lock(b); lock(a);   <- 经典的 ABBA 死锁
  scoped_lock 内部用免死锁算法（回退重试）一次性获取所有锁
  两个线程各转账 20000 次（方向相反），耗时 6.2 ms，没有死锁
    最终余额: alice = 1000 , bob = 1000 , 总额 = 2000（守恒）
  C++11 写法（std::lock + 两个 adopt_lock）结果相同，但要写三行且容易漏
    转账 100 后: alice = 900 , bob = 1100
  三个锁类型的分工：
    lock_guard   : 单个互斥量，最轻，不能提前解锁
    scoped_lock  : 零个或多个互斥量，免死锁（C++17 新增）
    unique_lock  : 单个互斥量，可延迟加锁/提前解锁/移动，配合条件变量用
  提醒：scoped_lock 不带参数时什么都不锁（合法但通常是笔误），只锁一把时和 lock_guard 等价

--- 6. 数学特殊函数 ---
  C++17 把一批数学物理里常用的特殊函数纳入了 <cmath>：
    std::beta(2, 3)                  = 0.083333   (贝塔函数)
    std::riemann_zeta(2)             = 1.644934   (黎曼 ζ 函数，理论值 π²/6 = 1.644934)
    std::comp_ellint_1(0.5)          = 1.685750   (第一类完全椭圆积分)
    std::cyl_bessel_j(0, 1.0)        = 0.765198   (第一类柱贝塞尔函数)
    std::sph_bessel(0, 1.0)          = 0.841471   (球贝塞尔函数，等于 sin(x)/x = 0.841471)
    std::legendre(2, 0.5)            = -0.125000   (勒让德多项式 P2(x) = (3x²-1)/2 = -0.125000)
    std::hermite(3, 1.0)             = -4.000000   (厄米多项式 H3(x) = 8x³-12x)
    std::laguerre(2, 1.0)            = -0.500000   (拉盖尔多项式)
    std::expint(1.0)                 = 1.895118   (指数积分)
    std::assoc_legendre(2, 1, 0.5)   = 1.299038   (连带勒让德函数)
  一共 21 个函数（含 f / l 后缀的单精度、长双精度版本）。
  典型场景：物理仿真、信号处理、统计分布、天线与光学计算、金融数学
  注意：MSVC 曾长期不支持这一组函数，跨平台项目要先确认工具链

--- 7. 标准库的一批小扩展 ---
  std::clamp(value, lo, hi)  —— 取代手写的 min(max(...))
    clamp(15, 0, 10) = 10 , clamp(-5, 0, 10) = 0 , clamp(7, 0, 10) = 7
  std::gcd / std::lcm（<numeric>）
    gcd(48, 18) = 6 , lcm(4, 6) = 12
  std::as_const(v) 强制走 const 重载（比如拿 cbegin 而不是 begin），v.size() = 3
  std::size / std::data / std::empty 对数组和容器都能用：
    std::size(raw) = 5 , std::size(vec) = 3 , std::empty(vec) = false
    好处：写泛型代码时不用再为「数组还是容器」分两套
      Heavy("first") 被构造
  map::try_emplace —— key 已存在时不构造实参（emplace 做不到这点）：
    对已存在的 key 调 try_emplace:
      插入成功? false , 现有值 = first  <- 注意上面没有打印构造信息
    对新 key 调 try_emplace:
      Heavy("second") 被构造
      插入成功? true , 值 = second
  map::insert_or_assign —— 有则改、无则插，且告诉你是哪一种：
    第一次 insert_or_assign("hits", 1): 是新插入吗 = true , 值 = 1
    第二次 insert_or_assign("hits", 2): 是新插入吗 = false , 值 = 2（覆盖了旧值）
    对比 operator[]：它要求值类型可默认构造，而且分不清是插入还是覆盖
  节点句柄 extract：把节点摘出来改 key 再插回，不重新分配内存
    改名后 to 包含: c=30 renamed=1
  merge：整体搬移节点（不拷贝不分配），key 冲突的留在源容器
    合并后 to = b=2 c=30 renamed=1  , from 剩下 = c=3 （c 冲突所以留下了）
  emplace_back 现在返回新元素的引用（C++14 返回 void）: hello world
  std::sample —— 从序列里等概率抽取 n 个（不重复）: 1 4 7 10
  std::void_t —— 写「检测某成员是否存在」的 trait 的标准工具
  所有 type traits 都有了 _v 后缀的变量模板：
    C++14: std::is_integral<T>::value  ->  C++17: std::is_integral_v<T>
    新增逻辑组合 traits: conjunction（与）/ disjunction（或）/ negation（非）
  shared_ptr<T[]> 终于支持数组（会正确调用 delete[]，还能用 []）: 1 2 3 4
    注意 make_shared<T[]> 要到 C++20
  std::not_fn(pred) 取代被弃用的 not1 / not2，奇数个数 = 3
  std::uncaught_exceptions() 返回「未处理异常的个数」，取代只返回 bool 的 uncaught_exception()
    当前值 = 0（析构函数里可以据此判断「我是不是正在栈展开中被调用」）
  同时被移除或弃用的：std::auto_ptr、std::random_shuffle、std::bind1st/bind2nd、std::ptr_fun、std::not1/not2

全部示例结束。
```

---

## 10. 速查表

| 需求 | 写法 |
|------|------|
| 并行排序 | `std::sort(std::execution::par, first, last)` |
| 可并行的求和 | `std::reduce(std::execution::par, first, last, init)` |
| map-reduce | `std::transform_reduce(policy, first, last, init, reduce_op, map_op)` |
| 前缀和 | `std::inclusive_scan` / `std::exclusive_scan` |
| GCC 上启用真并行 | 装 TBB，链接 `-ltbb` |
| 最快的数字转字符串 | `std::to_chars(buf, buf + n, value)` |
| 最快的字符串转数字 | `std::from_chars(first, last, value)` |
| 判断转换是否成功 | `ec == std::errc{}` |
| 十六进制输出 | `std::to_chars(first, last, value, 16)` |
| 统一调用任意可调用对象 | `std::invoke(f, args...)` |
| 判断能否调用 | `std::is_invocable_v<F, Args...>` |
| 取调用结果类型 | `std::invoke_result_t<F, Args...>` |
| 把 tuple 展开成实参 | `std::apply(f, tuple)` |
| 用 tuple 构造对象 | `std::make_from_tuple<T>(tuple)`（T 需有构造函数） |
| 栈上内存池 | `monotonic_buffer_resource pool{buf.data(), buf.size()};` |
| 用池的容器 | `std::pmr::vector<int> v{&pool};` |
| 断言不分配内存 | 上游设为 `std::pmr::null_memory_resource()` |
| 一次锁多把互斥量 | `std::scoped_lock lock{m1, m2};` |
| 限制取值范围 | `std::clamp(v, lo, hi)` |
| 最大公约数 / 最小公倍数 | `std::gcd(a, b)` / `std::lcm(a, b)` |
| key 存在就别构造 value | `m.try_emplace(key, args...)` |
| 有则改无则插 | `m.insert_or_assign(key, value)` |
| 改 map 的 key | `auto n = m.extract(k); n.key() = k2; m.insert(std::move(n));` |
| 合并两个 map | `a.merge(b)` |
| 拿到刚插入的元素 | `auto& ref = v.emplace_back(args...);` |
| 随机抽样 | `std::sample(first, last, out, n, gen)` |
| 强制 const 重载 | `std::as_const(obj)` |
| 谓词取反 | `std::not_fn(pred)` |

---

## 延伸阅读

- [C++17 总览](./cpp17_overview.md)
- [词汇类型](./cpp17_vocabulary_types_tutorial.md)
- [文件系统](./cpp17_filesystem_tutorial.md)
- [cppreference: 执行策略](https://en.cppreference.com/w/cpp/algorithm/execution_policy_tag_t)
- [cppreference: std::to_chars](https://en.cppreference.com/w/cpp/utility/to_chars)
