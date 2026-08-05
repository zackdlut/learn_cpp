# C++11 标准库新设施

> 从「资源管理为什么要交给类型系统」讲起，覆盖智能指针、新容器、tuple、chrono、random、regex 的原理与实战。
> 配套代码：[`cpp11_stdlib_demo.cpp`](./cpp11_stdlib_demo.cpp.html)（已用 `g++ 13.3 -std=c++11 -Wall -Wextra` 验证通过，零警告）

## 目录

- [1. 概述](#1-概述)
- [2. 智能指针：RAII 的集大成者](#2-智能指针raii-的集大成者)
- [3. 新容器](#3-新容器)
- [4. std::tuple](#4-stdtuple)
- [5. std::function、std::bind、std::ref](#5-stdfunctionstdbindstdref)
- [6. chrono：类型安全的时间](#6-chrono类型安全的时间)
- [7. random：正确的随机数](#7-random正确的随机数)
- [8. regex：正则表达式](#8-regex正则表达式)
- [9. 其他标准库改进](#9-其他标准库改进)
- [10. 速查表](#10-速查表)

---

## 1. 概述

C++98 的标准库只有容器、算法、iostream、string 和一个残废的 `auto_ptr`。凡是超出这个范围的东西 —— 哈希表、智能指针、正则、随机数、时间、可调用对象包装 —— 都得去用 Boost，或者自己手写一份。C++11 的标准库做的事情，本质上是**把 Boost 里被验证过十年的组件搬进标准**，同时利用新的语言特性（移动语义、变参模板、`constexpr`）把它们做对。

这一篇要讲的每一个设施，都在替换一段 C++98 时代的痛苦写法：

| C++98 只能这么写 | 痛点 | C++11 起 |
|-----------------|------|---------|
| 裸 `new` / `delete`，或 `std::auto_ptr` | 异常路径必泄漏；`auto_ptr` 拷贝即转移所有权 | `unique_ptr` / `shared_ptr` / `weak_ptr` |
| 固定长度数组 `int a[N]` | 传参退化成指针、丢长度、不能赋值、不能返回 | `std::array<T, N>` |
| `std::map` 或自己撸哈希表 | 查找 O(log n)；手写哈希表容易写错 | `unordered_map` / `unordered_set` |
| `std::list` | 每节点多一个 `prev` 指针的开销 | `std::forward_list` |
| `push_back(T(a, b))` | 多一次临时对象构造 + 拷贝/移动 + 析构 | `emplace_back(a, b)` |
| `std::pair` 套 `std::pair` | 三个以上的值就没法看了 | `std::tuple` |
| 函数指针、`bind1st` / `mem_fun` | 只能绑一个参数，语法丑陋，无法统一存储 | `std::function` / `std::bind` / lambda |
| `clock()` / `time()` / `int timeout` | 单位不在类型里，传错单位无人拦截 | `<chrono>` 的 `duration` / `time_point` |
| `rand() % n` | 模偏、低位质量差、`RAND_MAX` 太小、线程不安全 | `<random>` 的引擎 + 分布 |
| 手写状态机或链接 PCRE | 造轮子 / 引入外部依赖 | `<regex>`（但性能有坑，见第 8 节） |
| `sprintf` / `atoi` | 缓冲区溢出；出错时静默返回 0 | `std::to_string` / `std::stoi` 家族 |

贯穿全篇的主线只有一条：**把「正确性」从程序员的自觉转移到类型系统里去**。`unique_ptr` 让泄漏变成不可能，`chrono` 让单位错误变成编译错误，`uniform_int_distribution` 让模偏变成不可能。这比「写文档提醒大家注意」要可靠得多。

配套代码按主题分成 13 组，可以对照阅读：

```bash
g++ -std=c++11 -Wall -Wextra cpp11_stdlib_demo.cpp -o /tmp/cpp11_stdlib_demo && /tmp/cpp11_stdlib_demo
```

| 命名空间 | 演示内容 |
|----------|---------|
| `demo1_unique_ptr` | `sizeof` 对比表、异常安全对比、四种 deleter、数组特化、pimpl |
| `demo2_shared_ptr` | 控制块尺寸、`make_shared` 分配次数实测、别名构造、`shared_from_this` |
| `demo3_cycle` | 循环引用泄漏（析构打印证明）与 `weak_ptr` 修复 |
| `demo4_array` | 零开销证明、传参/返回、嵌套大括号、零长度 array |
| `demo5_unordered` | 桶结构探查、rehash 时机、迭代器 vs 引用稳定性、自定义 key 哈希 |
| `demo6_forward_list` | 节点开销、`*_after` 系列 API、`splice_after` |
| `demo7_emplace` | `push_back` vs `emplace_back` 的完整操作序列 |
| `demo8_tuple` | 真实内存偏移、编译期递归遍历、`tie` 的两大惯用法 |
| `demo9_function` | 类型擦除、SBO 堆分配实测、`bind` 占位符、`ref` |
| `demo10_chrono` | `ratio` 单位、`common_type`、三个时钟、Stopwatch |
| `demo11_random` | 模偏的数学、引擎对比、六种分布、正态分布 ASCII 直方图 |
| `demo12_regex` | 三大算法、`sregex_token_iterator` 分割、regex 复用的性能实测 |
| `demo13_misc` | `stoi` 家族、新算法、`ratio`、`error_code`、`nested_exception` |

---

## 2. 智能指针：RAII 的集大成者

### 2.1 RAII 原理：为什么裸 new/delete 写不对

RAII（Resource Acquisition Is Initialization）的机制只有一句话：**C++ 保证栈上对象的析构函数一定被调用，包括异常引起的栈展开（stack unwinding）**。所以只要把「释放」写进析构函数，释放就变成了语言层面的保证，而不是程序员的记忆力。

反过来看，裸 `new`/`delete` 在有异常的代码里几乎不可能写对：

```cpp
void process()
{
    Res* r = new Res("裸指针");
    validate();            // 如果这里抛异常……
    r->use();
    delete r;              // ……这一行永远执行不到
}
```

这不是「记得写 `delete` 就行」的问题。真实代码里的退出路径远不止一条：每个可能抛异常的函数调用、每个 `return`、每个 `break`，都是一条退出路径。一个有 5 个可能抛异常的调用点的函数，就有 6 条退出路径，你要在每条路径上都释放正确的资源子集。配套代码 `demo1_unique_ptr` 把两个版本并排跑了一遍：

```
  ① 裸指针版本：
    [Res 裸指针] 构造
    捕获: 中途抛异常 —— 注意上面没有 Res 析构，内存泄漏了
  ② unique_ptr 版本：
    [Res unique_ptr] 构造
    [Res unique_ptr] 析构
    捕获: 中途抛异常 —— 析构照常发生
```

`try`/`catch` 手工补救在理论上可行，但代码量会爆炸，而且遇到「构造函数里有多个成员要分配」这种场景基本无解。C++98 时代的所谓解法叫 `std::auto_ptr`，而它自己就是个大坑。

### 2.2 std::auto_ptr 为什么被废弃

`auto_ptr` 想表达「独占所有权」，但 C++98 没有移动语义，它只能把**拷贝构造**扭曲成转移：

```cpp
// C++98：auto_ptr 的拷贝构造会修改源对象！
std::auto_ptr<int> a(new int(42));
std::auto_ptr<int> b(a);     // a 被置空了，尽管 a 不是 const 也不是右值
// 现在 *a 是解引用空指针
```

这违背了拷贝的基本约定 ——「拷贝之后两者相等，且源对象不变」。后果是灾难性的：

```cpp
void print(std::auto_ptr<int> p);   // 按值传参
std::auto_ptr<int> p(new int(1));
print(p);                          // 传完之后 p 变空了，调用者被偷了所有权
*p;                                // 未定义行为

std::vector<std::auto_ptr<int>> v; // 编译能过，但任何导致元素拷贝的操作
std::sort(v.begin(), v.end(), ...); // （扩容、sort、erase）都会随机清空元素
```

标准库算法和容器建立在「拷贝是无副作用的」这个假设上，`auto_ptr` 从根上破坏了这个假设，所以它**不能放进任何容器**。C++11 用 `= delete` 显式禁掉了 `unique_ptr` 的拷贝，把「转移」交给独立的移动构造函数表达，才第一次真正说清了「独占所有权」这件事。`auto_ptr` 在 C++11 被弃用，C++17 正式移除。

**结论：`unique_ptr` 不是「更好的 `auto_ptr`」，而是「移动语义使之成为可能的东西」。** 它是 C++11 语言特性与库特性配合的教科书案例，理解移动语义可参见 [`cpp11_move_semantics_tutorial.md`](./cpp11_move_semantics_tutorial.md)。

### 2.3 std::unique_ptr

#### 原理：零开销抽象

`unique_ptr<T>` 在没有自定义 deleter 时，与裸指针**同宽、同快**。libstdc++ 内部用 `tuple<T*, Deleter>` 存储，空 deleter 走空基类优化（EBO，Empty Base Optimization）被压缩掉。这可以静态断言：

```cpp
static_assert(sizeof(std::unique_ptr<Res>) == sizeof(Res*),
              "unique_ptr 必须与裸指针同宽");
```

deleter 是**类型的一部分**（`unique_ptr<T, D>`），这个设计决定了它的空间行为。实测（x86-64，指针 8 字节）：

```
sizeof(Res*)                                      = 8
sizeof(unique_ptr<Res>)                           = 8   <- 零开销
sizeof(unique_ptr<Res[]>)                         = 8
sizeof(unique_ptr<void, FreeDeleter>)             = 8   <- 空 deleter 被 EBO 掉
sizeof(unique_ptr<Res, void(*)(Res*)>)            = 16  <- 函数指针要存
sizeof(unique_ptr<Res, CountingDeleter>)          = 16  <- deleter 有 1 个指针成员
sizeof(unique_ptr<Res, std::function<void(Res*)>>) = 40 <- 最坏情况，别这么写
```

| deleter 形式 | 是否占空间 | 说明 |
|-------------|-----------|------|
| 默认 `default_delete<T>` | 否 | 空类，EBO 掉 |
| 无捕获 lambda / 空函数对象 | 否 | 同上，**推荐** |
| 函数指针 | 是，+8 | 而且调用无法内联 |
| 有捕获的 lambda | 是，+捕获大小 | 捕获越多越大 |
| `std::function` | 是，+32 | 双重类型擦除，性能最差 |

所以自定义 deleter 首选**无状态函数对象**（`struct`）或**无捕获 lambda**，而不是函数指针。

#### 核心 API

| 操作 | 语义 |
|------|------|
| `get()` | 取裸指针，**不转移**所有权 |
| `release()` | 交出裸指针并置空自己，**不析构**（调用者负责） |
| `reset(p)` | 先析构旧对象，再接管 `p`（`reset()` 即销毁） |
| `operator*` / `operator->` | 解引用（数组特化没有这两个） |
| `operator[]` | 仅 `unique_ptr<T[]>` 特化提供 |
| `operator bool` | 是否非空；`explicit`，所以 `if (p)` 可以，`bool b = p;` 不行 |
| `get_deleter()` | 拿到 deleter 引用 |
| 移动构造 / 移动赋值 | 转移所有权 |
| 拷贝构造 / 拷贝赋值 | `= delete` |

`unique_ptr<T[]>` 是独立特化，析构时调用 `delete[]`。**千万不要用 `unique_ptr<T>` 管理数组**，那会导致 `delete` 而非 `delete[]`，是未定义行为。

#### 自定义 deleter 管理非 new 资源

这是 `unique_ptr` 最被低估的用途 —— 它不只管 `new` 出来的内存，任何「获取-释放」成对的资源都能托管：

```cpp
// ① malloc 得来的内存
struct FreeDeleter
{
    void operator()(void* p) const { std::free(p); }
};
std::unique_ptr<void, FreeDeleter> buf(std::malloc(64));

// ② C 风格的 FILE*
struct FileCloser
{
    void operator()(std::FILE* f) const { if (f != 0) { std::fclose(f); } }
};
std::unique_ptr<std::FILE, FileCloser> fp(std::fopen(path, "r"));
if (fp) { std::fgets(line, sizeof(line), fp.get()); }
```

对于「句柄是整数而不是指针」的情况（Windows 的 `HANDLE`、POSIX 的 `fd`），要让 deleter 提供 `pointer` 类型别名，或者包一层小结构体。**直接用 `unique_ptr<int>` 存 fd 是错的** —— `unique_ptr` 用 `nullptr`（即 0）表示空，而 fd `0` 是合法的标准输入。

#### 用函数签名表达所有权语义

这是 `unique_ptr` 带来的最大工程价值：**函数签名从此能说清所有权**。以前 `void f(Widget* w)` 里那个指针，读者无法判断自己该不该 `delete`，只能翻文档或猜。现在：

| 签名 | 表达的语义 | 调用者要做什么 |
|------|-----------|--------------|
| `void f(T* p)` | 非拥有的观察者，可能为空 | 什么都不用做，`f` 不会接管 |
| `void f(T& r)` | 非拥有的观察者，保证非空 | 什么都不用做 |
| `void f(std::unique_ptr<T> p)` | **接管**所有权（sink） | 必须 `std::move` 进去，之后自己的指针就空了 |
| `std::unique_ptr<T> f()` | **交出**所有权（source） | 必须接住返回值，否则对象立刻销毁 |
| `void f(std::unique_ptr<T>& p)` | 要**改写**调用者的这个智能指针 | 少见；仅当 `f` 真的要 `reset` 它时才这么写 |
| `void f(std::shared_ptr<T> p)` | 共享所有权，`f` 会存起来延长生命周期 | 引用计数 +1（有原子操作开销） |
| `void f(const std::shared_ptr<T>& p)` | 只是读，或者**有条件地**才拷贝一份存起来 | 无计数开销；`f` 内部需要时自己拷贝 |

实用规则：**默认用 `T*` 或 `T&` 传递非拥有的参数**。函数不接管所有权时，传 `const unique_ptr<T>&` 是没有意义的 —— 它只是给参数加了一个无用的限制（调用者必须恰好持有 `unique_ptr`），换成 `T*` 或 `T&` 就能同时接受栈对象、`shared_ptr` 管理的对象和裸指针。

#### C++11 没有 make_unique

`std::make_shared` 在 C++11 就有，`std::make_unique` 却要等到 C++14 —— 这是标准里公认的疏漏（提案交晚了）。手写只需三行：

```cpp
template <typename T, typename... Args>
std::unique_ptr<T> make_unique_11(Args&&... args)
{
    return std::unique_ptr<T>(new T(std::forward<Args>(args)...));
}

// 数组版本要单独写：元素只做值初始化，不转发参数
template <typename T>
std::unique_ptr<T[]> make_unique_array_11(std::size_t n)
{
    return std::unique_ptr<T[]>(new T[n]());
}
```

`Args&&...` 配 `std::forward` 是完美转发的标准形态，细节见 [`cpp11_constexpr_template_tutorial.md`](./cpp11_constexpr_template_tutorial.md) 与 [`cpp11_move_semantics_tutorial.md`](./cpp11_move_semantics_tutorial.md)。注意这个手写版本**不支持自定义 deleter**（真正的 `std::make_unique` 也不支持），需要 deleter 时只能显式写构造。

即使在 C++11 里没有 `make_unique`，也应该避免裸 `new` 出现在参数位置：

```cpp
f(std::unique_ptr<A>(new A()), std::unique_ptr<B>(new B()));
```

两个参数的求值顺序在 C++17 之前是未指定的，编译器可以先 `new A()`、再 `new B()`、再构造两个 `unique_ptr`。如果 `new B()` 抛异常，`A` 就泄漏了。用 `make_unique_11` 能消除这个窗口，因为每次调用内部的 `new` 到 `unique_ptr` 构造之间不会插入别的操作。

#### pimpl 与不完整类型

pimpl（pointer to implementation）用 `unique_ptr` 是天然搭配，但有一个必须知道的陷阱：**析构函数必须在 `.cpp` 里定义**。

```cpp
// widget.h
class Widget
{
public:
    Widget();
    ~Widget();                    // 必须声明！不能省，也不能写 = default
    Widget(Widget&&);
    Widget& operator=(Widget&&);
    void render() const;
private:
    struct Impl;                  // 只声明，此处是不完整类型
    std::unique_ptr<Impl> impl_;
};

// widget.cpp
struct Widget::Impl { /* 完整定义 */ };
Widget::Widget() : impl_(new Impl()) {}
Widget::~Widget() {}              // 到这里 Impl 已完整，析构才能正确实例化
```

原因在于 `default_delete<Impl>::operator()` 里有一句 `static_assert(sizeof(T) > 0)`，并且执行 `delete p` 要求 `T` 是完整类型（否则编译器无法知道该调用哪个析构函数，也无法判断是否有虚析构）。如果你把 `~Widget()` 留给编译器隐式生成，它会生成在**头文件被包含的位置**，那时 `Impl` 还是不完整类型，于是报错：

```
error: invalid application of 'sizeof' to incomplete type 'Widget::Impl'
```

注意 `~Widget() = default;` 写在头文件里**同样会失败** —— `= default` 的定义点就在那里。移动赋值运算符也有这个问题（它内部要销毁旧对象），所以移动操作也必须挪到 `.cpp`。

### 2.4 std::shared_ptr

#### 原理：控制块

`shared_ptr` 是**两个指针宽**：一个指向对象，一个指向**控制块**（control block）。实测 `sizeof(shared_ptr<Node>) == sizeof(weak_ptr<Node>) == 16`。

控制块里放着所有共享状态：

```
shared_ptr<T> sp;  (16 字节，栈上或作为成员)
┌────────────────────┬────────────────────┐
│   T* ptr           │   控制块指针        │
└─────────┬──────────┴──────────┬─────────┘
          │                     │
          │                     ▼
          │        控制块 (heap)
          │        ┌──────────────────────────────┐
          │        │ vptr（控制块是多态的）         │  8
          │        ├──────────────────────────────┤
          │        │ use_count   强引用计数（原子） │  4
          │        ├──────────────────────────────┤
          │        │ weak_count  弱引用计数（原子） │  4
          │        ├──────────────────────────────┤
          │        │ deleter（类型擦除后存在这里）  │  0..N
          │        ├──────────────────────────────┤
          │        │ allocator                    │  0..N
          │        └──────────────────────────────┘
          ▼
      T 对象 (另一块 heap)
      ┌────────────────┐
      │  ...           │
      └────────────────┘
```

`make_shared<T>()` 把对象和控制块**合并成一次分配**：

```
sp = std::make_shared<Payload>();
          ┌──────────────────────────────────────────────┐
          │ vptr │ use │ weak │      Payload 对象         │   一块 536 字节
          └──────────────────────────────────────────────┘
            ▲                  ▲
            └ 控制块指针         └ T* ptr（指向同一块内的偏移）
```

配套代码用替换全局 `operator new` 的方式实测了分配次数（`Payload` 是 516 字节）：

```
shared_ptr<Payload>(new Payload) : 2 次分配，共 540 字节
make_shared<Payload>()           : 1 次分配，共 536 字节
```

540 = 516（对象）+ 24（独立控制块：vptr 8 + 被管理指针 8 + 两个计数 8）。536 = 516（对象）+ 16（内嵌控制块只需 vptr + 两个计数）+ 4（对齐填充）。这两个数字把「合并分配」讲得比任何文字都清楚。

**deleter 不是 `shared_ptr` 类型的一部分**（与 `unique_ptr` 恰好相反），它被类型擦除后存进控制块。所以 `shared_ptr<Node>` 带不带自定义 deleter，`sizeof` 都是 16，而且不同 deleter 的 `shared_ptr<Node>` 可以互相赋值、放进同一个容器。代价是必须有那次控制块分配。

#### make_shared vs shared_ptr(new T)

| 维度 | `make_shared<T>(args...)` | `shared_ptr<T>(new T(args...))` |
|------|--------------------------|--------------------------------|
| 堆分配次数 | **1 次** | **2 次**（对象 + 控制块） |
| 异常安全 | 安全 | `new` 成功但 `shared_ptr` 构造失败时会泄漏（罕见但存在） |
| 缓存局部性 | 好，对象与计数同一 cache line 附近 | 差，两块内存可能相距很远 |
| `weak_ptr` 存活时 | **对象内存无法释放**（与控制块同块） | 对象内存立刻释放，只留 24 字节控制块 |
| 支持自定义 deleter | 否 | 是 |
| 支持 `new T[]` / 括号初始化细节 | 受限 | 灵活 |
| 能否用私有构造函数 | 不能（`make_shared` 不是友元） | 能（配合工厂函数） |

第四行是唯一需要小心的：因为对象和控制块在同一块内存里，**只要还有一个 `weak_ptr` 活着，整块内存（含对象那 516 字节）就无法归还给系统**，即使对象本身早已析构。实测：

```
  make_shared 的代价：weak_ptr 会钉住整块内存
    强计数归零后已释放的块数: 0（512 字节还占着）
    弱计数归零后已释放的块数: 1
```

所以：**默认用 `make_shared`；只有在对象很大、且预期会有长命 `weak_ptr`（比如缓存索引）时，才退回两步写法。**

#### 线程安全：三个层次要分清

这是 `shared_ptr` 最容易被误解的地方。**引用计数的增减是原子的，但仅此而已。**

| 操作 | 是否线程安全 | 说明 |
|------|------------|------|
| 多线程各自持有 `shared_ptr` 副本，各自拷贝/销毁 | **安全** | 计数用原子操作，这是标准的唯一保证 |
| 多线程读写**同一个** `shared_ptr` 变量（一个 `reset`，一个读） | **不安全** | `shared_ptr` 有两个成员指针，赋值不是原子的，需要外部加锁 |
| 多线程通过 `shared_ptr` 读写**被指对象** | **不安全** | 对象本身的线程安全与 `shared_ptr` 无关，该加锁还得加锁 |

第二行常被忽略：`shared_ptr` **本身**不是线程安全的对象。多个线程同时给同一个 `shared_ptr` 变量赋值是数据竞争（C++20 才有 `atomic<shared_ptr<T>>`；C++11/14/17 只有一组 `std::atomic_load(&sp)` / `atomic_store(&sp, v)` 自由函数，用起来很别扭且在 C++20 被弃用）。

另外，原子计数是**有成本的**：每次拷贝一个 `shared_ptr` 都是一次原子递增，在高竞争路径上会成为瓶颈。这就是为什么函数参数应该优先用 `const shared_ptr<T>&` 或干脆 `T&` —— 避免无谓的计数震荡。并发相关内容参见 [`cpp11_concurrency_tutorial.md`](./cpp11_concurrency_tutorial.md)。

#### 别名构造与 enable_shared_from_this

**别名构造（aliasing constructor）** `shared_ptr(sp, ptr)` 让你「指向 A 的一部分，但共享 A 的所有权」：

```cpp
std::shared_ptr<Node> p1 = std::make_shared<Node>(42, "root");
std::shared_ptr<std::string> name_ptr(p1, &p1->name);  // 指成员，共享整体
p1.reset();
// name_ptr 依然有效：Node 靠 name_ptr 的引用计数继续存活
```

实测输出确认了这一点：`p1.reset()` 之后 `*name_ptr` 仍然是 `"root"`。典型用途是把结构体的某个成员（或数组的某个元素）交给别人用，同时保证宿主对象不会被提前销毁。

**`enable_shared_from_this`** 解决「成员函数里需要拿到指向自己的 `shared_ptr`」的问题。为什么不能直接 `return shared_ptr<Session>(this)`？因为那会创建**第二个独立的控制块**，两套计数各自归零，对象会被 `delete` 两次。

它的原理是：基类里藏了一个 `weak_ptr<T>`，**由 `shared_ptr` 的构造过程负责回填**；`shared_from_this()` 只是把这个 `weak_ptr` 提升成 `shared_ptr`。由此直接推出两条限制：

```cpp
class Session : public std::enable_shared_from_this<Session>
{
public:
    Session()
    {
        // 错：此刻还没有任何 shared_ptr 指向 this，内部 weak_ptr 是空的
        // auto self = shared_from_this();   -> 抛 std::bad_weak_ptr
    }
    std::shared_ptr<Session> self() { return shared_from_this(); }
};

std::shared_ptr<Session> ok = std::make_shared<Session>();
ok->self();                      // 正常

Session stack_obj;               // 栈对象，从未被 shared_ptr 管理
stack_obj.self();                // 抛 std::bad_weak_ptr（实测已验证）
```

所以用了 `enable_shared_from_this` 的类，通常应该把构造函数设为 `private` 并只提供返回 `shared_ptr` 的静态工厂函数，从设计上排除栈对象和裸 `new`。C++17 之前对未被管理的对象调用 `shared_from_this()` 是未定义行为，C++17 起明确规定抛 `bad_weak_ptr`（libstdc++ 一直是抛异常的）。

#### 循环引用：shared_ptr 唯一的致命缺陷

引用计数无法回收环。父子互相持有 `shared_ptr` 时：

```
   ┌──────────────────┐            ┌─────────────────┐
   │  BadParent       │            │  BadChild       │
   │  use_count = 2   │            │  use_count = 2  │
   │                  │  shared    │                 │
   │  child ─────────────────────► │                 │
   │                  │            │                 │
   │                  │  shared    │                 │
   │  ◄───────────────────────────── parent          │
   └──────────────────┘            └─────────────────┘
        ▲                                ▲
        │ 外部 shared_ptr 离开作用域        │ 外部 shared_ptr 离开作用域
        │ 计数 2 -> 1，不为 0，不析构        │ 计数 2 -> 1，不为 0，不析构
        └────────── 两个对象互相「担保」对方存活，永久泄漏 ──────────┘
```

配套代码用析构打印证明了泄漏（两个类的析构函数都会打印，但一行都没出现）：

```
  ① 双向 shared_ptr（错误）：
    作用域内 parent.use_count() = 2（自己 + child 持有）
    离开作用域：上面没有任何析构打印
    watch.expired() = 假 -> 对象还活着，两块内存永久泄漏
```

把**其中一个方向**改成 `weak_ptr` 就打破了环。选哪个方向的判断标准是「谁在逻辑上拥有谁」：父拥有子，所以子指向父的那条边改成 `weak_ptr`。

```
   ┌──────────────────┐            ┌─────────────────┐
   │  GoodParent      │  shared    │  GoodChild      │
   │  use_count = 1   │ ─────────► │  use_count = 1  │
   │  weak_count = 1  │            │                 │
   │                  │  weak（不计入 use_count）      │
   │  ◄╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌╌ parent          │
   └──────────────────┘            └─────────────────┘
```

修复后的实测输出：

```
  ② child 改用 weak_ptr（正确）：
    作用域内 parent.use_count() = 1（只有自己持有）
    lock() 结果: 父对象还活着
    [GoodParent] 析构
    [GoodChild] 析构
    watch2.expired() = 真 -> 已全部回收
```

### 2.5 std::weak_ptr

`weak_ptr` 是「不参与生命周期决策的观察者」：它只增加**弱引用计数**，不影响对象是否存活。它不能直接解引用 —— 必须先 `lock()` 提升成 `shared_ptr`。

| 成员 | 语义 |
|------|------|
| `lock()` | **原子地**「检查是否过期 + 若未过期则强计数 +1」，返回 `shared_ptr`（过期则返回空） |
| `expired()` | 等价于 `use_count() == 0`，但**只能用于诊断** |
| `use_count()` | 强引用计数 |
| `reset()` | 放弃观察 |

`lock()` 的原子性是关键。下面这段代码是**错的**：

```cpp
if (!wp.expired())                      // 线程 A 在这里判断为「还活着」
{
    std::shared_ptr<T> sp = wp.lock();  // 线程 B 在两行之间把最后一个 shared_ptr 释放了
    sp->use();                          // sp 是空的，崩溃
}
```

正确写法永远是「先 `lock`，再判断」：

```cpp
if (std::shared_ptr<T> sp = wp.lock())  // 一步完成，无竞争窗口
{
    sp->use();                          // sp 非空，且在作用域内保证对象存活
}
```

`expired()` 只适合用在「反正不打算访问对象，只想知道它死没死」的场景，比如定期清理缓存里的失效条目。

**四类典型用途：**

| 用途 | 说明 |
|------|------|
| 打破循环引用 | 见 2.4；父子、双向链表、观察者注册表都属于这一类 |
| 缓存 | 缓存持 `weak_ptr`，使用者持 `shared_ptr`；使用者全部释放后缓存条目自动失效 |
| 观察者模式 | 被观察者持一堆 `weak_ptr` 指向订阅者，订阅者析构后不需要主动反注册 |
| 检测对象存活 | 异步回调触发时，先 `lock()` 确认目标还在，避免向已销毁对象投递 |

### 2.6 三者选型与「什么时候还该用裸指针」

| 需求 | 选择 | 理由 |
|------|------|------|
| 单一所有者，作用域内管资源 | `unique_ptr` | 零开销，语义最强，**默认选它** |
| 工厂函数返回值 | `unique_ptr` | 调用者可以自由升级成 `shared_ptr` |
| 类的成员，独占持有 | `unique_ptr` | 同时让宿主类自动获得正确的移动语义 |
| 生命周期确实由多方共同决定 | `shared_ptr` | 计数有代价，只在真的需要时用 |
| 缓存 / 观察者 / 打破环 | `weak_ptr` | 不影响存活 |
| **只是访问，不管生命周期** | `T*` 或 `T&` | 见下 |
| 管理数组 | `std::vector` 或 `unique_ptr<T[]>` | 优先 `vector` |
| 对接 C API | `unique_ptr<T, CustomDeleter>` | 让 RAII 覆盖非 new 资源 |

**裸指针并没有被淘汰。** 它现在的正确含义是「非拥有的、可能为空的观察者」：

```cpp
void render(const Widget* w);       // 可能为空的观察者
void render(const Widget& w);       // 保证非空的观察者，优先用这个
Widget* find(int id);               // 返回「找到了就给你看，没找到给 nullptr」，不转移所有权
```

判断标准是**这段代码是否需要对析构负责**。不需要，就用裸指针或引用；`shared_ptr<T>` 满天飞的代码库通常不是「用得好」，而是「没想清楚谁拥有谁」。同理，除了要接管所有权（sink）的场合，不要让 `unique_ptr` 出现在参数列表里。

---

## 3. 新容器

### 3.1 std::array

#### 原理：一个带成员函数的裸数组

`std::array<T, N>` 的实现基本就是：

```cpp
template <typename T, std::size_t N>
struct array
{
    T _M_elems[N];      // 唯一的成员，没有指针、没有 size 字段
    // ... 一堆成员函数
};
```

所以它是**聚合类型**、**无堆分配**、**零开销**：

```cpp
static_assert(sizeof(std::array<int, 4>) == sizeof(int[4]), "array 是零开销包装");
// 实测：两者都是 16
```

它解决的是裸数组的四个老毛病：

```cpp
void take_raw(int a[5])       // 形参真实类型是 int*，方括号里的 5 被完全忽略
{
    // sizeof(a) == 8，长度信息彻底丢失
}
int raw_bad[3] = {1,2,3};
int raw_other[3];
// raw_other = raw_bad;       // 错误：裸数组不能整体赋值
// int[3] f();                // 错误：裸数组不能作返回值
```

#### 三方对比

| 维度 | `T a[N]` | `std::array<T, N>` | `std::vector<T>` |
|------|---------|-------------------|------------------|
| 长度确定时机 | 编译期 | 编译期（是类型的一部分） | 运行期，可变 |
| 存储位置 | 就地（栈/静态区/宿主对象内） | 就地 | **堆** |
| `sizeof` | `N * sizeof(T)` | `N * sizeof(T)` | 24（三个指针），与元素数无关 |
| 传参 | **退化成指针**，丢长度 | 保留长度，可按值/引用传 | 保留长度 |
| 整体赋值 / 比较 | 不能 | 能（`=`、`==`、`<`） | 能 |
| 作返回值 | 不能 | 能 | 能 |
| 越界检查 | 无 | `at()` 有，`[]` 无 | `at()` 有，`[]` 无 |
| 迭代器 / 算法 | 靠 `std::begin/end`（C++11 起） | 原生支持 | 原生支持 |
| 能否改大小 | 不能 | 不能 | 能 |
| 移动成本 | 逐元素 | 逐元素（无捷径！） | O(1)，只搬指针 |

最后一行值得注意：`array` 的移动是逐元素移动，没有 `vector` 那种「偷指针」的捷径。所以大的 `array` 当返回值传递时成本不低（虽然通常会被返回值优化掉）。

#### API 与注意点

```cpp
std::array<int, 5> a = {{5, 3, 9, 1, 7}};
a.size(); a.empty(); a.front(); a.back(); a.data();
a.at(2);                    // 越界抛 std::out_of_range
a.fill(-1);                 // 裸数组没有
std::sort(a.begin(), a.end());
std::snprintf(buf.data(), buf.size(), "id=%d", 1234);   // data() 对接 C API
```

**双层大括号问题。** 因为 `array` 是聚合类型且它唯一的成员是个裸数组，严格按聚合初始化规则要写两层大括号：外层给 `array`，内层给它的数组成员。

```cpp
std::array<int, 4> a1 = {{1, 2, 3, 4}};   // 严格正确
std::array<int, 4> a2 = {1, 2, 3, 4};     // 大括号省略（brace elision），也合法

// 嵌套时最容易出问题
std::array<std::array<int, 2>, 2> m1 = {{{{1, 2}}, {{3, 4}}}};   // 完全展开，最稳
std::array<std::array<int, 2>, 2> m2 = {{{1, 2}, {3, 4}}};       // 可能触发 -Wmissing-braces
```

`m2` 这种写法在 GCC 上通常没事，在 clang 上会给 `-Wmissing-braces` 警告。工程上的建议：要么完全展开，要么统一用 `{{...}}` 加一层。统一初始化的规则详见 [`cpp11_init_and_class_tutorial.md`](./cpp11_init_and_class_tutorial.md)。

**零长度 array 是合法的**：`std::array<int, 0>` 的 `size() == 0`、`empty()` 为真、`begin() == end()`，但 `sizeof` 不为 0（完整对象大小不能为 0），且 `front()`/`back()`/`data()` 的行为未定义。裸数组 `int a[0]` 反而是非标准扩展。

### 3.2 unordered_map / unordered_set

#### 原理：开链哈希表

C++11 的四个无序容器（`unordered_map`、`unordered_set`、`unordered_multimap`、`unordered_multiset`）标准要求的实现是**开链哈希（separate chaining）**：一个桶数组，每个桶挂一条节点链表。

```
    桶数组 buckets（bucket_count = 13）
    ┌────┬────┬────┬────┬────┬────┬─────┬────┬───┐
    │ 0  │ 1  │ 2  │ 3  │ 4  │ 5  │ ... │ 11 │12 │
    └─┬──┴────┴────┴─┬──┴────┴─┬──┴─────┴────┴───┘
      │              │         │
      ▼              ▼         ▼
   ┌───────┐     ┌────────┐  ┌────────┐   ┌────────┐
   │"apple"│     │"cherry"│  │"durian"│──►│"banana"│──► nullptr
   │  10   │     │   20   │  │   3    │   │   5    │
   └───────┘     └────────┘  └────────┘   └────────┘
       └► nullptr    └► nullptr           ▲
                                          └ 桶 5 有两个元素：哈希碰撞

    桶号 = hash(key) % bucket_count      （所以是「哈希值低位决定桶号」）
```

配套代码把这个结构直接打印了出来：

```
  桶结构探查：
    bucket_count = 13
    桶[ 0] 有 1 个元素: apple
    桶[ 3] 有 1 个元素: cherry
    桶[ 5] 有 2 个元素: durian banana
    "apple" 落在桶 0，哈希值低位决定桶号
```

**libstdc++ 的实现细节值得一提**：它并不是「每个桶各有一条独立链表」，而是**所有节点串在一条全局单链表上，桶数组存的是「指向该桶第一个节点的前驱」**。这么做的好处是 `begin()`/`end()` 遍历整个容器只需 O(n) 且不用跳过空桶（否则遍历要扫过所有桶，`bucket_count` 很大而元素很少时会很慢）；代价是每个节点要缓存哈希值以便 rehash 时重新分桶。它也解释了上面输出里桶 5 为什么是 `durian banana` 而不是插入顺序的 `banana durian` —— 新节点插在所属桶链的**头部**。

#### 与 map（红黑树）的完整对比

| 维度 | `unordered_map`（哈希表） | `map`（红黑树） |
|------|------------------------|----------------|
| 查找 | 平均 **O(1)**，最坏 O(n) | 稳定 **O(log n)** |
| 插入 | 平均 O(1)，rehash 时 O(n) | O(log n) |
| 删除 | 平均 O(1) | O(log n) |
| **有序遍历** | **不支持**，顺序不可预测 | 天然按 key 升序 |
| 范围查询 | **不支持**（只有按等值的 `equal_range`） | **支持**，`lower_bound`/`upper_bound` |
| 前驱 / 后继 / 第 k 大 | 不支持 | 支持 |
| 内存开销 | 桶数组 + 每节点 1 指针（+缓存的哈希值） | 每节点 3 指针 + 颜色位 |
| 缓存友好度 | 桶数组连续，但节点分散 | 节点分散，且树高导致多次跳转 |
| **迭代器稳定性** | rehash 后**全部失效** | 只有被删元素的迭代器失效 |
| **引用/指针稳定性** | **始终不失效**（节点不搬家） | 始终不失效 |
| key 的要求 | `std::hash` 特化 + `operator==` | 严格弱序（`operator<` 或自定义比较器） |
| 最坏情况可控性 | 差（恶意输入可制造全碰撞，是 DoS 手段） | 好，O(log n) 有保证 |

**迭代器失效那一行是最容易踩的差异，而且方向和 `vector` 相反：**

| 容器 | 扩容后迭代器 | 扩容后引用/指针 |
|------|-------------|---------------|
| `vector` | 失效 | **失效**（元素被搬到新内存） |
| `unordered_map` | 失效 | **不失效**（只重挂桶指针，节点原地不动） |

实测确认：

```
  rehash 使迭代器失效，但引用/指针不失效（与 vector 相反）：
    bucket_count: 5 -> 409（rehash 过）
    原来的 std::string* 是否还指向 m[1]: 是，内容 = "one"
    原因：rehash 只重挂节点指针，节点本身不搬家
```

#### 负载因子与 rehash

| 成员 | 含义 |
|------|------|
| `bucket_count()` | 当前桶数 |
| `load_factor()` | `size() / bucket_count()`，平均每桶几个元素 |
| `max_load_factor()` | 阈值，默认 `1.0`；超过就 rehash |
| `rehash(n)` | 把桶数调到**至少** `n`（并满足负载因子约束） |
| `reserve(n)` | 保证能装 `n` 个元素而不 rehash，等价于 `rehash(ceil(n / max_load_factor))` |
| `bucket(key)` | key 落在哪个桶 |
| `bucket_size(i)` | 第 i 个桶里有几个元素 |
| `begin(i)` / `end(i)` | 遍历单个桶的 local iterator |

libstdc++ 用素数序列做桶数（素数能让 `hash % bucket_count` 更均匀地打散低位有规律的哈希值）。实测插入 200 个元素的过程：

```
      size  bucket_count   load_factor  说明
         0             1         0.000  初始状态
         1            13         0.077  <- 发生 rehash
        14            29         0.483  <- 发生 rehash
        30            59         0.508  <- 发生 rehash
        60           127         0.472  <- 发生 rehash
       128           257         0.498  <- 发生 rehash
       200           257         0.778  最终，max_load_factor = 1.000
    reserve(200) 后 bucket_count = 211（一次到位）
```

桶数大致按 2 倍增长，共发生了 5 次 rehash，每次都要重算所有元素的桶号。**已知规模就先 `reserve`**：一次分配 211 个桶，比 5 次 rehash 便宜得多。

#### 自定义类型作 key

无序容器对 key 有两个硬要求：**能算哈希**、**能判相等**。有两种提供方式。

**方式一：函数对象作第三个模板参数**（不侵入 `std` 命名空间，适合同一类型需要多种哈希策略时）：

```cpp
struct Point
{
    int x, y;
    bool operator==(const Point& o) const { return x == o.x && y == o.y; }
};

struct PointHash
{
    std::size_t operator()(const Point& p) const
    {
        std::size_t seed = 0;
        hash_combine(seed, std::hash<int>()(p.x));
        hash_combine(seed, std::hash<int>()(p.y));
        return seed;
    }
};

std::unordered_map<Point, std::string, PointHash> grid;
```

**方式二：特化 `std::hash`**（之后到处都不用写第三个模板参数）：

```cpp
namespace std
{
template <>
struct hash<Version>
{
    std::size_t operator()(const Version& v) const { /* ... */ }
};
}  // namespace std

std::unordered_set<Version> versions;   // 干净
```

特化 `std::hash` 是标准明确允许的（对程序自定义类型），前提是至少有一个模板实参是用户定义类型。

**组合多字段的哈希：不要用朴素 XOR。**

```cpp
// 错误做法
std::size_t bad(const Point& p)
{
    return std::hash<int>()(p.x) ^ std::hash<int>()(p.y);
}
```

XOR 是**对称的**，所以 `(3,4)` 和 `(4,3)` 必然哈希相同；而且 `x == y` 时结果恒为 0。实测对比：

```
    hash_combine 版哈希: 175247769232 vs 175247769302
    若用朴素 XOR: 7 vs 7  <- 必然相等，对称即碰撞
```

（注意 `std::hash<int>` 在 libstdc++ 上是恒等函数，所以 `3 ^ 4 == 7`。这也说明整数 key 的哈希值本身毫无扩散性，全靠桶数取模来打散。）

正确做法是用 Boost 的 `hash_combine` 那套混合：

```cpp
inline void hash_combine(std::size_t& seed, std::size_t value)
{
    seed ^= value + 0x9e3779b9U + (seed << 6) + (seed >> 2);
}
```

`0x9e3779b9` 是黄金比例的 32 位定点表示，作用是引入非对称性；两个移位把输入的比特往高低两端扩散，使得「交换字段顺序」和「字段相等」都不再产生碰撞。C++11 标准库没有提供 `hash_combine`，得自己抄一份（C++ 至今仍无标准版本）。

#### 什么时候 map 反而更好

| 场景 | 用 `map` 的理由 |
|------|---------------|
| 元素很少（几个到几十个） | 哈希计算 + 桶数组的固定开销超过了 O(log n) 的收益；甚至 `vector<pair<K,V>>` 线性查找更快 |
| 需要有序遍历或按序输出 | 哈希表根本做不到，排序又要额外 O(n log n) |
| 需要范围查询 | `lower_bound`/`upper_bound`/「所有 key 在 [a, b] 之间的元素」 |
| key 是复杂类型，哈希算起来贵 | 比如长字符串，`operator<` 常常在前几个字符就能比出结果，而哈希必须扫完整个串 |
| 需要最坏情况保证 | 面向不可信输入时，哈希碰撞是可被利用的 DoS 向量 |
| 需要迭代器长期有效 | `map` 的迭代器只在元素被删时失效 |

### 3.3 std::forward_list

单链表。每个节点只有一个 `next` 指针，容器本身也只有一个头指针 —— **连 `size()` 都不存**。

```
  forward_list<int>：容器 8 字节（一个头指针）
    head ──► ┌──────┬──────┐   ┌──────┬──────┐   ┌──────┬──────┐
             │ val  │ next │──►│ val  │ next │──►│ val  │ null │
             └──────┴──────┘   └──────┴──────┘   └──────┴──────┘
             节点 = int(4) + 指针(8) = 12，对齐后 16 字节

  list<int>：容器 24 字节（哨兵节点的两个指针 + size）
    ◄──┬──────┬──────┬──────┐◄──►┌──────┬──────┬──────┐
       │ prev │ val  │ next │    │ prev │ val  │ next │
       └──────┴──────┴──────┘    └──────┴──────┴──────┘
       节点 = int(4) + 两个指针(16) = 20，对齐后 24 字节
```

实测：`sizeof(forward_list<int>) == 8`，`sizeof(list<int>) == 24`。每个节点省 8 字节，元素多时差别可观。

#### 为什么 API 全是 *_after

单链表拿到指向某节点的迭代器后，**只能修改它后面的连接**（因为找不到前驱）。所以插入删除全部是「在给定位置之后操作」：

| `list` 的写法 | `forward_list` 的写法 |
|--------------|---------------------|
| `insert(pos, v)` | `insert_after(pos, v)` |
| `erase(pos)` | `erase_after(pos)` |
| `splice(pos, other)` | `splice_after(pos, other)` |
| `push_back(v)` | **没有**（那要 O(n) 找尾巴） |
| `size()` | **没有**（要 O(n) 数，用 `std::distance`） |
| `begin()` | `begin()`，另有 `before_begin()` |

那么怎么在**头部**插入？需要一个「头之前」的虚拟位置，这就是 `before_begin()` 的用途 —— 它返回一个不可解引用、只能作为 `*_after` 参数的迭代器：

```cpp
fl.insert_after(fl.before_begin(), 0);   // 等价于 push_front(0)
```

实测的一组操作：

```
    初始: 1 2 3
    插入后: 0 1 2 99 3
    erase_after(begin()) 后: 0 2 99 3
```

中间那步做了两件事：`insert_after(before_begin(), 0)` 在头部插 0，`insert_after(第 3 个元素, 99)` 在中间插 99。

`splice_after` 是链表的杀手级操作：**O(1) 搬移任意长的一段，不拷贝也不移动任何元素**，只改几个 `next` 指针。

```
    合并后: 100 200 300 0 2 99 3
    源容器是否为空: 是
```

#### 使用场景与建议

`forward_list` 的适用场景很窄：**元素多、只需单向遍历、需要频繁在已知位置插入删除、且内存敏感**。典型例子是自己实现哈希表的桶链、内存池的空闲链表、以及某些解析器的 token 流。

但实话是：**绝大多数情况下应该先考虑 `vector`。** 现代 CPU 上，`vector` 的顺序遍历因为缓存预取往往比链表快一个数量级，哪怕算法复杂度上「链表中间插入是 O(1)、vector 是 O(n)」—— 因为那个 O(n) 是一次连续的 `memmove`，而链表的 O(1) 每次都是一次可能 cache miss 的指针跳转。链表真正不可替代的地方只有两个：**元素的引用/指针必须永久稳定**，以及 **`splice` 式的 O(1) 整段搬移**。

### 3.4 emplace 系列

#### 原理：完美转发 + 原地构造

`push_back(x)` 接收一个**已经构造好的对象**，然后把它拷贝或移动进容器。`emplace_back(args...)` 接收**构造参数**，用完美转发把它们传到容器内存上，通过 placement new **原地构造**：

```cpp
// emplace_back 的核心（简化）
template <typename... Args>
void emplace_back(Args&&... args)
{
    // 在已分配但未构造的内存位置上直接构造，参数保持原有值类别
    ::new (static_cast<void*>(end_)) T(std::forward<Args>(args)...);
    ++end_;
}
```

省掉的正是「临时对象的构造 + 移动 + 析构」这一轮。配套代码用一个把五大操作全打印出来的 `Tracer` 类做了实测（先 `reserve` 排除扩容干扰）：

```
  ① v.push_back(Tracer(1, "a"))：
      构造(int,const char*)  id=1
      移动构造              id=1
      析构                  id=1
     -> 1 次构造 + 1 次移动构造 + 1 次析构（临时对象）

  ② v.emplace_back(2, "b")：
      构造(int,const char*)  id=2
     -> 只有 1 次构造，参数被完美转发到容器内存上原地构造
```

三个操作变成一个。如果 `T` 的移动构造很贵（或者只有拷贝构造），差距会更明显。

#### 什么时候 emplace 没有优势

**当你传的已经是一个同类型对象时，两者完全等价：**

```
  ③ 已经有对象时 push_back(t) 与 emplace_back(t) 完全一样：
      构造(int,const char*)  id=3
     push_back(t):
      拷贝构造              id=3
     emplace_back(t):
      拷贝构造              id=3
     -> 都是 1 次拷贝构造，emplace 没有任何优势
```

因为此时 `emplace_back` 转发过去的「构造参数」就是那个对象本身，原地构造调用的正是拷贝构造函数。所以 `v.emplace_back(existing_obj)` 只是 `v.push_back(existing_obj)` 的同义词，没必要为了「emplace 更快」而无脑替换。

还有一个反直觉的点：`emplace_back` 用的是**直接初始化**，`push_back` 用的是隐式转换 + 拷贝初始化。这让 `emplace` 能调用 `explicit` 构造函数，有时会绕过你本以为存在的类型检查：

```cpp
std::vector<std::unique_ptr<int>> v;
// v.push_back(new int(1));      // 编译错误：unique_ptr 的构造函数是 explicit，好事
v.emplace_back(new int(1));      // 编译通过！但如果扩容时抛异常，这个裸指针就泄漏了
```

#### 其他 emplace 相关细节

**`emplace_back` 在 C++11 返回 `void`**，C++17 起才返回新元素的引用。所以 C++11 里想拿到刚插入的元素只能：

```cpp
nums.emplace_back(1);
int& just_added = nums.back();
```

**`map::emplace` 有「插入失败但对象已构造」的浪费。** 关联容器的 `emplace` 必须先构造出 `value_type`（即 `pair<const K, V>`）才能知道 key 是否已存在。key 重复时，刚构造的对象立刻被销毁：

```
  ④ map::emplace 与「插入失败但已经构造」问题：
      构造(int,const char*)  id=10
      移动构造              id=10
      析构                  id=10
     再对同一个 key emplace：
      构造(int,const char*)  id=11
      移动构造              id=11
      析构                  id=11
      析构                  id=11
     插入是否成功: 否 —— 但上面的构造/析构说明对象白造了一遍
```

标准其实允许（但不要求）实现避免这次构造，libstdc++ 没有避免。更糟的是如果你 `emplace` 的是一个 `unique_ptr`，插入失败时它已经被移动走了 —— **原来的 `unique_ptr` 被清空，而新对象被销毁，资源直接丢失**。C++17 的 `try_emplace` 才彻底解决：它先只用 key 查找，确认要插入了才构造 value。

C++11 里的规避办法是先 `find` 再 `emplace`（两次查找，但安全），或者用 `insert` 配合已构造好的对象。

**`emplace` vs `emplace_hint`**：关联容器还有 `emplace_hint(pos, args...)`，给一个「大概在哪」的提示。如果提示准确（比如顺序插入时给 `end()`），可以把 O(log n) 降到均摊 O(1)。

### 3.5 C++11 给旧容器的其他改进

| 改进 | 说明 |
|------|------|
| 移动语义 | 返回 `vector` 不再深拷贝；`vector<string>` 扩容时移动而非拷贝元素 |
| `initializer_list` 构造 | `std::vector<int> v = {1, 2, 3};`，见 [`cpp11_init_and_class_tutorial.md`](./cpp11_init_and_class_tutorial.md) |
| `cbegin()` / `cend()` / `crbegin()` / `crend()` | 无需容器本身是 `const` 就能拿常量迭代器（`auto` 推导时尤其有用） |
| `data()` | `vector` / `array` / `string` 直接取连续缓冲区首址，对接 C API |
| `shrink_to_fit()` | 把 `capacity` 降到 `size`；C++98 只能 `vector<T>(v).swap(v)` 这种黑魔法 |
| `erase` 返回迭代器 | 返回被删元素之后的位置，让「边遍历边删」能正确写出来 |
| `std::begin` / `std::end` 自由函数 | 裸数组也能进泛型算法：`std::sort(std::begin(raw), std::end(raw))` |
| `emplace` / `emplace_back` / `emplace_front` / `emplace_hint` | 见 3.4 |
| `at()` 加到更多容器 | 带边界检查的访问 |
| 容器的 `noexcept` 保证 | `swap`、`move` 等标注 `noexcept`，让 `vector` 扩容能选择移动而非拷贝 |
| 分配器要求放宽 | `allocator_traits`，自定义分配器不用再实现一堆样板代码 |
| `std::string` 的连续性保证 | C++11 起明确要求连续存储，`&s[0]` 到 `&s[size()]` 有效 |

「边遍历边删」的正确写法值得单独写出来，因为它是 C++98 时代的高频 bug：

```cpp
// C++98：erase 返回 void（对 vector 是 void，对 map 是 void），要小心
for (std::vector<int>::iterator it = v.begin(); it != v.end(); )
{
    if (*it % 2 == 0) { it = v.erase(it); }   // C++11 起 map/set 的 erase 也返回迭代器
    else              { ++it; }
}
```

---

## 4. std::tuple

### 4.1 原理：变参模板 + 递归继承

`std::tuple` 是 C++11 变参模板（variadic template）最有代表性的应用。libstdc++ 的实现用**递归继承**：`tuple<T0, T1, T2>` 继承自 `tuple<T1, T2>`，后者继承自 `tuple<T2>`，每一层通过一个 `_Head_base` 持有一个元素。

```
tuple<int, double, char> 的继承链（libstdc++）

  _Tuple_impl<0, int, double, char>          持有 int
        └─ 继承 _Tuple_impl<1, double, char>  持有 double
                └─ 继承 _Tuple_impl<2, char>   持有 char
                        └─ 继承 _Tuple_impl<3> （空，递归终点）

内存布局（基类先于派生类的成员）：
  偏移:  0        1..7          8              16      20..23
        ┌──────┬──────────────┬──────────────┬───────┬──────────┐
        │ char │ ▓▓ 填充 7 ▓▓ │   double     │  int  │ ▓填充 4▓ │
        └──────┴──────────────┴──────────────┴───────┴──────────┘
        get<2>                 get<1>          get<0>
        总大小 24 字节
```

配套代码打印了真实偏移，证实了这一点：

```
  内存布局实测（libstdc++ 递归继承 + 逆序存储）：
    tuple 整体大小 = 24 字节
    get<0>(int)    偏移 = 16
    get<1>(double) 偏移 = 8
    get<2>(char)   偏移 = 0
    -> 声明顺序与内存顺序不一致，标准不做任何保证
```

**元素在内存中是逆序的。** 这不是 bug，标准对 `tuple` 的内存布局**不做任何保证**（libstdc++ 逆序，MSVC 也是逆序，但都不是标准要求）。实践后果：

- 不能对 `tuple` 做 `memcpy` 式的序列化或与 C 结构体互转
- 不能假设 `&get<0>(t) < &get<1>(t)`
- `sizeof(tuple<A,B>)` 可能因为对齐填充而大于 `sizeof(A) + sizeof(B)`
- 需要确定布局时必须用 `struct`

### 4.2 API

| 设施 | 用途 |
|------|------|
| `std::tuple<Ts...>` | 类型本体 |
| `std::make_tuple(args...)` | 从值构造，**会退化类型**（去掉引用和 cv） |
| `std::forward_as_tuple(args...)` | 构造一个全是引用的 tuple，用于参数转发 |
| `std::get<N>(t)` | 按下标取元素，`N` 必须是**编译期常量** |
| `std::tuple_size<T>::value` | 元素个数（编译期） |
| `std::tuple_element<N, T>::type` | 第 N 个元素的类型（编译期） |
| `std::tie(vars...)` | 构造一个全是**左值引用**的 tuple，用于解包 |
| `std::ignore` | 在 `tie` 中占位，丢弃不需要的返回值 |
| `std::tuple_cat(ts...)` | 拼接多个 tuple |
| `operator==` / `<` 等 | 按字典序逐元素比较 |

**为什么是 `std::get<N>(t)` 而不是 `t.get<N>()`？** 因为在模板代码里，对依赖类型的成员模板调用必须写 `t.template get<N>()`，那个 `template` 关键字是必需的且极易被漏掉：

```cpp
template <typename Tuple>
void f(const Tuple& t)
{
    // 假如 get 是成员：t.template get<0>()  —— 丑陋且容易忘
    std::cout << std::get<0>(t);   // 自由函数：干净
}
```

自由函数还有个额外好处：它能通过 ADL 支持第三方的类似元组的类型（`std::pair`、`std::array` 也支持 `std::get`）。

**为什么索引必须是编译期常量？** 因为 `get` 的返回类型依赖于 `N` —— `get<0>` 返回 `int&`，`get<1>` 返回 `double&`。C++ 是静态类型语言，函数的返回类型必须在编译期确定，所以 `N` 不可能是运行期变量。想要「按运行期下标访问」，只能自己写一条 `switch` 或递归展开（C++17 的 `std::variant` 才是这类需求的正解）。

### 4.3 std::tie 的两大惯用法

**① 多返回值解包**（C++17 结构化绑定之前的标准做法）：

```cpp
std::tuple<int, double, std::string> analyze(const std::vector<int>& v);

int sum = 0;
double avg = 0.0;
std::string status;
std::tie(sum, avg, status) = analyze(data);          // 一次性解包

int only_sum = 0;
std::tie(only_sum, std::ignore, std::ignore) = analyze(data);   // 只要第一个
```

原理很简单：`std::tie(sum, avg, status)` 构造的是 `tuple<int&, double&, std::string&>`，给它赋值就是给那三个引用逐个赋值。`std::ignore` 是一个特殊对象，它的赋值运算符什么都不做。

C++17 起这段可以写成 `auto [sum, avg, status] = analyze(data);`，更短且能一步声明变量（`tie` 要求变量已存在且已初始化）。

**② 一行实现多字段比较**（这个用法在 C++17/20 之后依然是最佳实践）：

```cpp
struct Record
{
    int year;
    int month;
    std::string title;

    bool operator<(const Record& o) const
    {
        // 等价于「先比 year，相等再比 month，再比 title」的十几行嵌套 if
        return std::tie(year, month, title) < std::tie(o.year, o.month, o.title);
    }
};
```

`tuple` 的 `operator<` 是**字典序**：先比第一个元素，相等才比第二个，以此类推。这正是多字段排序想要的语义，而且它生成的是**正确的严格弱序** —— 手写嵌套 `if` 时漏一个分支就会得到非法比较器，让 `std::sort` 越界崩溃。

因为 `tie` 生成的是引用，这里**没有任何拷贝开销**（哪怕 `title` 是个长字符串）。降序只要交换两边：`std::tie(o.year, o.month) < std::tie(year, month)`。

### 4.4 遍历 tuple：C++11 只能手写编译期递归

`tuple` 的元素类型各不相同，所以不存在运行期循环 —— 必须在编译期展开。C++11 没有 `std::index_sequence`（C++14）也没有 `std::apply`（C++17），只能靠模板特化做递归：

```cpp
template <std::size_t I, typename Tuple>
struct Printer
{
    static void print(const Tuple& t)
    {
        Printer<I - 1, Tuple>::print(t);            // 先打印前 I-1 个
        std::cout << ", " << std::get<I>(t);
    }
};

template <typename Tuple>
struct Printer<0, Tuple>                            // 递归终点：偏特化
{
    static void print(const Tuple& t) { std::cout << std::get<0>(t); }
};

template <typename Tuple>
void print_tuple(const Tuple& t)                    // 从最高下标往下递归
{
    Printer<std::tuple_size<Tuple>::value - 1, Tuple>::print(t);
}
// print_tuple(std::tuple<int,double,char>(42, 3.14, 'x'))  ->  42, 3.14, x
```

必须用类模板偏特化而不是函数模板，因为**函数模板不能偏特化**。这段代码是 C++11 元编程的典型形态，展开细节参见 [`cpp11_constexpr_template_tutorial.md`](./cpp11_constexpr_template_tutorial.md)。

后续标准的演进方向就是消灭这段样板代码：

| 版本 | 写法 |
|------|------|
| C++11 | 上面这一大坨类模板递归 |
| C++14 | `std::index_sequence` + 一个辅助函数，短一半 |
| C++17 | `std::apply(f, t)` 直接把 tuple 展开成参数；折叠表达式一行搞定 |
| C++17 | 结构化绑定 `auto [a, b, c] = t;` |

### 4.5 tuple vs struct

| 维度 | `std::tuple` | 自定义 `struct` |
|------|-------------|----------------|
| 字段有名字 | **没有**，只有 `get<0>` | 有，`r.year` |
| 可读性 | 差，超过 2-3 个字段就要查文档 | 好 |
| 定义成本 | 零，就地写出来 | 要单独定义一个类型 |
| 通用算法 | 能被泛型代码遍历/比较/哈希 | 要手写这些 |
| 比较运算符 | 自带字典序 | 要自己写（可以用 `tie` 实现） |
| 内存布局 | 不保证 | 保证按声明顺序 |
| 适合场景 | 内部实现细节、临时打包多返回值、元编程 | **任何跨接口的数据** |

判断标准：**这个组合会不会出现在别人要读的接口上？** 会，就用 `struct`。`std::tuple<int, int, int>` 这种签名对调用者是纯粹的折磨 —— 三个 `int` 分别是什么，只能靠猜。

`std::pair` 的问题一样：`first`/`second` 在 `map` 的语境下还算清楚（key/value），但用在别处就是可读性灾难。

### 4.6 std::pair 的 C++11 改进

`pair` 在 C++11 获得了移动语义、`emplace` 友好性，以及一个不太常见但很有用的构造方式 —— **`piecewise_construct`**：

```cpp
std::pair<std::string, std::vector<int>> pr(
    std::piecewise_construct,
    std::forward_as_tuple(3, 'z'),      // 给 first  的构造参数：string(3, 'z')
    std::forward_as_tuple(4, 7));       // 给 second 的构造参数：vector(4, 7)
// first = "zzz", second = {7, 7, 7, 7}
```

它让 `pair` 的两个成员**各自用一组参数原地构造**，而不是「先分别构造好再拷贝进 pair」。这正是 `map::emplace(key_args, value_args)` 内部需要的机制 —— 没有它，关联容器的 `emplace` 就无法把参数分别转发给 key 和 value。`std::piecewise_construct` 本身是个空标签类型，只用来区分重载。

---

## 5. std::function、std::bind、std::ref

### 5.1 std::function：类型擦除

C++ 里的「可调用物」有五六种，彼此类型毫不相关：函数指针、成员函数指针、lambda（每个都是独一无二的匿名类）、重载了 `operator()` 的类、`bind` 的结果。`std::function<R(Args...)>` 用**类型擦除（type erasure）**把它们统一到一个类型下：

```cpp
std::vector<std::function<int(int)>> fs;
fs.push_back(&triple);                                  // 函数指针
fs.push_back(Multiplier(5));                            // 函数对象
fs.push_back([](int x) { return x + 100; });            // lambda
fs.push_back(std::bind(&Multiplier::scaled, Multiplier(2), std::placeholders::_1));
// 全部能放进同一个 vector，统一用 fs[i](10) 调用
```

原理是「虚函数 + 小对象优化」：

```
std::function<int(int)>  （libstdc++，32 字节）
┌──────────────────────────────────┬──────────┬──────────┐
│  _M_functor（16 字节联合体）        │ _M_manager│ _M_invoker│
│  ┌────────────────────────────┐  │  函数指针 │  函数指针  │
│  │ 小对象直接放这里（SBO）       │  │           │           │
│  │ 或者只放一个指向堆的指针 ────────────────────────────────► 堆上的可调用对象
│  └────────────────────────────┘  │           │           │
└──────────────────────────────────┴──────────┴──────────┘
   _M_manager：负责拷贝/移动/销毁被擦除的对象
   _M_invoker：负责把参数转发给真正的 operator()（间接调用，无法内联）
```

**SBO（Small Buffer Optimization）的判定条件**在 libstdc++ 里是：可调用对象**可平凡拷贝**（trivially copyable）**且** `sizeof <= 16` **且**对齐要求不超过缓冲区。满足则就地存储，零堆分配；否则堆分配。配套代码实测：

```
  小对象优化（SBO）实测：什么时候 std::function 会堆分配
    sizeof(std::function<int(int)>) = 32 字节（libstdc++：16 字节存储 + vtable 指针 + 调用指针）
    捕获 1 个 int 的 lambda    -> 0 次堆分配（塞进 SBO）
    捕获 std::string 的 lambda -> 2 次堆分配（1 次给闭包本体，1 次是 string 自己拷贝字符）
    判定条件：可平凡拷贝 且 sizeof <= 16；string 两条都不满足
```

#### 开销对比

| 方式 | 大小 | 堆分配 | 调用 | 能否内联 |
|------|------|-------|------|---------|
| lambda 直接用（`auto`） | 等于捕获大小（无捕获时 1） | 无 | 直接调用 | **能** |
| 模板参数 `template <typename F> void g(F&& f)` | 同上 | 无 | 直接调用 | **能** |
| 函数指针 | 8 | 无 | 间接调用 | 通常不能 |
| `std::function` | **32** | 超出 SBO 时**有** | **两跳**间接调用 | **不能** |

`std::function` 的三笔账：**32 字节的体积**、**可能的堆分配**（且赋值可能抛 `bad_alloc`）、**无法内联的间接调用**。热路径、嵌入式、实时系统里应该用模板参数代替。

另外两个限制：`std::function` 要求可调用对象**可拷贝**，所以移动捕获了 `unique_ptr` 的 lambda 放不进去（C++23 的 `std::move_only_function` 才解决）；空的 `std::function` 被调用会抛 `std::bad_function_call`（实测已验证），所以存回调时记得判空。

### 5.2 std::bind 与 C++98 的对比

`std::bind` 做**参数绑定**：固定住一部分参数，剩下的用占位符 `_1`、`_2` 表示「留给调用者的第 N 个实参」。

```cpp
using std::placeholders::_1;
using std::placeholders::_2;

std::function<int(int)> times7 = std::bind(std::multiplies<int>(), 7, _1);
times7(6);                          // 42

// 占位符还能重排参数顺序
std::function<int(int, int)> reversed = std::bind(std::minus<int>(), _2, _1);
reversed(3, 10);                    // 7，即 10 - 3

// 绑定成员函数：第一个参数是对象
std::bind(&Multiplier::scaled, Multiplier(2), _1);
```

对比 C++98 只能用的那套东西：

| C++98 | 限制 |
|-------|------|
| `std::bind1st(std::greater<int>(), 3)` | **只能绑第一个参数**，且要求函数对象提供 `first_argument_type` 等 typedef |
| `std::bind2nd(std::less<int>(), 5)` | 只能绑第二个参数 |
| `std::mem_fun(&C::f)` / `std::mem_fun_ref` | 指针版和引用版是**两个不同的名字**，用错就编译错误 |
| `std::ptr_fun` | 把普通函数包装成「适配器兼容」的函数对象 |
| 组合它们 | `bind2nd(mem_fun(&C::f), x)` 这种嵌套几乎无法阅读，且不支持超过两个参数 |

`std::bind` 相比之下是巨大进步：任意个参数、任意顺序、支持成员函数和成员变量、可嵌套。C++11 弃用了 `bind1st`/`bind2nd`/`mem_fun`/`ptr_fun`，C++17 移除。

### 5.3 结论：绝大多数场合 lambda 优于 bind

虽然 `bind` 比 C++98 好得多，但它和 lambda 是**同一个标准里的两个竞品**，而 lambda 赢了：

| 维度 | `std::bind` | lambda |
|------|------------|--------|
| 可读性 | 差：`bind(greater<int>(), _1, 3)` 要在脑内做参数替换 | 好：`[](int v) { return v > 3; }` 直接写出逻辑 |
| 能否内联 | 难：`bind` 的结果是个复杂的模板对象，且常被塞进 `std::function` | 易：闭包类型唯一，`operator()` 可完全内联 |
| 参数默认行为 | **默认拷贝**，要引用必须显式 `std::ref` | 捕获方式一目了然（`[x]` / `[&x]`） |
| 嵌套 / 组合 | 几乎不可读：`bind(f, bind(g, _1), _2)` | 直接写嵌套调用 |
| 重载函数 | **无法处理**，必须手动 `static_cast` 消歧义 | 直接调用，重载决议正常工作 |
| 多态调用 | 绑定后参数类型固定 | C++14 泛型 lambda 可以 |
| 表达「延后求值」 | 是它的本职 | 同样能做 |
| 唯一优势 | 绑定成员函数时略短；占位符重排参数 | —— |

一个具体对比（实测两者结果相同）：

```cpp
std::function<bool(int)> gt_via_bind   = std::bind(std::greater<int>(), _1, 3);
std::function<bool(int)> gt_via_lambda = [](int v) { return v > 3; };
```

**实用规则：写新代码时默认用 lambda。** `std::bind` 只在两种情况下还有用武之地：绑定成员函数时想少写几个字，以及需要重排参数顺序。lambda 的完整用法见 [`lambda_tutorial.md`](../misc/lambda_tutorial.md)。

### 5.4 std::ref / std::cref 与 reference_wrapper

`std::ref(x)` 返回一个 `std::reference_wrapper<T>` —— 一个**行为像引用、但可以拷贝和赋值的对象**（内部就是一个指针，实测 `sizeof == 8`）。

为什么需要它？因为**几个关键设施默认按值拷贝参数**：

| 设施 | 默认行为 | 后果 |
|------|---------|------|
| `std::bind(f, x, _1)` | 拷贝 `x` 存进 bind 对象 | 改的是副本，外部 `x` 不变 |
| `std::thread(f, x)` | 拷贝 `x`（**故意的**，避免线程比调用者活得长时悬垂） | 同上 |
| `std::make_tuple(x)` | 拷贝并**退化类型** | 存的是值不是引用 |
| `std::async(f, x)` | 拷贝 | 同上 |

实测 `bind` 的这个行为：

```
  bind 默认拷贝参数，要共享得显式 std::ref：
    bind(&add_into, sink, _1) 之后 sink = 0（改的是 bind 内部的副本）
    bind(&add_into, std::ref(sink), _1) 之后 sink = 12
```

`std::ref` 就是明确告诉这些设施「我知道风险，请按引用传」。`std::cref` 是常量版本。这个「默认拷贝 + 显式选择引用」的设计是刻意的：把危险的选项变成需要显式写出来的，能挡掉大量悬垂引用 bug。

`reference_wrapper` 还有一个独立价值：**引用不能放进容器，但 `reference_wrapper` 可以**（因为它可拷贝可赋值）：

```cpp
std::vector<std::reference_wrapper<int>> refs;   // vector<int&> 是非法的
refs.push_back(std::ref(p));
refs[0].get() = 10;                              // 通过 .get() 访问被引用对象
```

这在「想让容器存别处的对象而不拷贝」时很有用（比如对一个大对象的 vector 做多种排序视图）。注意它有隐式转换到 `T&`，所以很多场合不需要显式 `.get()`。

### 5.5 std::mem_fn

`std::mem_fn(&Class::member)` 把成员函数（或成员变量）包装成可调用对象，接收对象作为第一个参数：

```cpp
std::vector<std::string> words = {"a", "bbb", "cc"};
std::vector<std::size_t> lens(words.size());
std::transform(words.begin(), words.end(), lens.begin(), std::mem_fn(&std::string::size));
// lens = {1, 3, 2}
```

它取代了 C++98 的 `mem_fun`/`mem_fun_ref` 二元组 —— `mem_fn` 一个名字同时支持对象、引用、指针、智能指针作为第一个参数。不过在 C++11 之后，等价的 lambda `[](const std::string& s) { return s.size(); }` 通常更清楚，`mem_fn` 主要在泛型代码里省事。

---

## 6. chrono：类型安全的时间

### 6.1 原理：duration = 数值 + 编译期有理数单位

`<chrono>` 的核心洞察是：**时间的「数值」和「单位」应该分开，而单位应该是类型的一部分、在编译期处理掉。**

```cpp
template <typename Rep, typename Period = std::ratio<1>>
class duration;
```

- `Rep`：存数值的算术类型（`long long`、`double`……）
- `Period`：一个 `std::ratio<Num, Den>`，表示「一个 tick 等于多少秒」

于是标准单位就是一组 `typedef`：

| 类型 | `Period` | 一个 tick 等于 |
|------|---------|--------------|
| `nanoseconds` | `ratio<1, 1000000000>` | 十亿分之一秒 |
| `microseconds` | `ratio<1, 1000000>` | 百万分之一秒 |
| `milliseconds` | `ratio<1, 1000>` | 千分之一秒 |
| `seconds` | `ratio<1>` | 1 秒 |
| `minutes` | `ratio<60>` | 60 秒 |
| `hours` | `ratio<3600>` | 3600 秒 |

因为 `ratio` 是纯编译期的（模板参数就是分子分母），**所有单位换算都在编译期算成一个乘法/除法常数，运行期零额外开销**。

`duration` 内部只有一个 `Rep` 成员，所以 `sizeof(milliseconds) == sizeof(long long) == 8` —— 类型安全在这里是完全免费的。

### 6.2 三个概念

| 概念 | 含义 | 例子 |
|------|------|------|
| `duration` | **时间段**，一个长度 | 「100 毫秒」 |
| `time_point` | **时间点** = 某个时钟的纪元（epoch）+ 一个 `duration` | 「自 1970-01-01 起 495914 小时」 |
| `clock` | **时钟**，提供 `now()`、`period`、`is_steady`，并定义了纪元 | `system_clock` |

三者的关系：`time_point - time_point == duration`，`time_point + duration == time_point`，而 `time_point + time_point` **无意义因此不存在**（这也是类型系统在帮你）。

```cpp
std::chrono::system_clock::time_point now = std::chrono::system_clock::now();
std::chrono::system_clock::time_point later = now + std::chrono::hours(24);
std::chrono::duration_cast<std::chrono::minutes>(later - now).count();   // 1440
now.time_since_epoch();     // 相对纪元的 duration
```

### 6.3 三个时钟

| 时钟 | 单调 | 能转 `time_t` | 用途 |
|------|------|-------------|------|
| `system_clock` | **否** | **是**（`to_time_t` / `from_time_t`） | 墙上时间：显示、日志时间戳、与外部系统交换时间 |
| `steady_clock` | **是** | 否 | **测量耗时、超时判断，必须用它** |
| `high_resolution_clock` | 未指定 | 未指定 | **不要用**（见下） |

实测本机（libstdc++ / Linux）：

```
    steady_clock::is_steady        = 真（测耗时必须用它）
    system_clock::is_steady        = 假（会被 NTP / 用户改动）
    high_resolution_clock == steady_clock : 否
    high_resolution_clock == system_clock : 是  <- libstdc++ 上它就是 system_clock 的别名，因此不单调
```

**为什么测耗时必须用 `steady_clock`？** `system_clock` 会被 NTP 校时、用户手动改时间、夏令时切换所影响，**可能倒退**。用它测耗时会得到负数或荒谬的巨大值：

```cpp
// 错：NTP 在这期间把时钟往回调了 1 秒，结果是负数
auto t0 = std::chrono::system_clock::now();
work();
auto elapsed = std::chrono::system_clock::now() - t0;

// 对
auto t0 = std::chrono::steady_clock::now();
work();
auto elapsed = std::chrono::steady_clock::now() - t0;
```

**为什么不用 `high_resolution_clock`？** 标准只说它是「精度最高的时钟」，允许它是前两者的**别名**。libstdc++ 上它是 `system_clock`（所以不单调，测耗时是错的），libc++ 和 MSVC 上它是 `steady_clock`。也就是说，同一段代码换个平台语义就变了。**结论：需要单调就写 `steady_clock`，需要墙上时间就写 `system_clock`，永远不写 `high_resolution_clock`。**

### 6.4 转换规则：隐式 vs duration_cast

规则很简洁：**不丢精度的转换是隐式的，可能丢精度的必须显式 `duration_cast`。**

```cpp
std::chrono::seconds sec(2);
std::chrono::milliseconds ms = sec;          // OK：秒 -> 毫秒，放大，无损
// std::chrono::seconds bad = ms;            // 编译错误：毫秒 -> 秒会截断

std::chrono::milliseconds odd(2999);
std::chrono::seconds s = std::chrono::duration_cast<std::chrono::seconds>(odd);
// s.count() == 2   <- 截断，不是四舍五入！
```

`duration_cast` 是**向零截断**，不是四舍五入 —— 2999 毫秒变成 2 秒。这是超时计算里的经典 bug 来源（把 1999ms 的剩余时间转成 1s 去等待，然后提前醒来）。C++17 提供了 `round`/`floor`/`ceil` 版本；C++11 只能自己处理。

想要无损，就把 `Rep` 换成浮点：

```cpp
std::chrono::duration<double> exact = odd;   // 2.999 秒，隐式转换合法
```

因为 `Rep` 是 `double` 时，任何单位转换都被认为「不丢精度」，所以隐式转换全部放开。这也是实现秒表时返回 `double` 秒最方便的原因。

**不同单位相加自动取 `common_type`：**

```cpp
std::chrono::milliseconds a(1);
std::chrono::microseconds b(500);
auto mixed = a + b;          // 类型是 microseconds，值 1500
```

`common_type<duration<R1,P1>, duration<R2,P2>>` 的结果单位是「两个 `Period` 的最大公约数」—— 也就是**更细的那个单位**（严格说是 `gcd(N1,N2) / lcm(D1,D2)`），保证两边都能无损转换过去。整个过程在编译期完成，运行期没有任何单位判断的分支。

### 6.5 与 C++98 的对比：为什么 int timeout 是 bug 之源

```cpp
// C++98 风格
void wait(int timeout);        // 这个 timeout 是秒？毫秒？微秒？

wait(100);                     // 谁知道我等了多久
clock() / CLOCKS_PER_SEC;      // clock() 测的是 CPU 时间，不是墙上时间，多线程下会翻倍
time(0);                       // 只有秒级精度
```

`clock()` 的坑尤其隐蔽：它测的是**进程消耗的 CPU 时间**。单线程且没有 IO 等待时它接近墙上时间，但只要程序开了 4 个线程满载跑，`clock()` 的增量就是墙上时间的 4 倍；反过来，如果程序在等 IO，`clock()` 几乎不动。用它测「这个函数跑了多久」在现代程序里基本是错的。

`<chrono>` 版本：

```cpp
void wait(std::chrono::milliseconds timeout);

wait(std::chrono::milliseconds(100));       // 单位明确
wait(std::chrono::seconds(2));              // 也能传，自动无损转成 2000ms
// wait(100);                               // 编译错误！不能从裸 int 隐式构造
// wait(std::chrono::microseconds(100));     // 编译错误！会丢精度
```

**「传错单位」从运行期的诡异 bug 变成了编译错误**，这就是把语义搬进类型系统的价值。

### 6.6 完整的 Stopwatch

```cpp
template <typename Clock = std::chrono::steady_clock>
class Stopwatch
{
public:
    Stopwatch() : start_(Clock::now()) {}

    void reset() { start_ = Clock::now(); }

    double elapsed_seconds() const
    {
        return std::chrono::duration<double>(Clock::now() - start_).count();
    }

    long long elapsed_us() const
    {
        return std::chrono::duration_cast<std::chrono::microseconds>(
                   Clock::now() - start_).count();
    }

private:
    typename Clock::time_point start_;
};
```

实测（`busy_work` 是个纯计算循环，绝对微秒数每次运行都会浮动，要看的是两者的**比例**）：

```
  Stopwatch 实测：
    busy_work(2,000,000) 耗时 ≈ 3111 us
    busy_work(4,000,000) 耗时 ≈ 6126 us（大致翻倍）
```

两点值得注意：`typename Clock::time_point` 前面的 `typename` 是必需的（依赖类型）；默认模板参数选 `steady_clock` 而不是 `high_resolution_clock`，理由见 6.3。

### 6.7 C++11 的缺失部分

| 想要的东西 | C++11 写法 | 什么时候进标准 |
|-----------|-----------|--------------|
| `100ms` 字面量 | `std::chrono::milliseconds(100)` | **C++14**（`std::literals::chrono_literals`） |
| `round`/`floor`/`ceil` | 手动处理余数 | C++17 |
| 日历（年月日）、时区 | 靠 `to_time_t` + `<ctime>` 的 `localtime`/`strftime` | **C++20**（`year_month_day`、`zoned_time`） |
| 格式化输出时间 | `std::strftime` | C++20（`std::format` 支持 chrono） |
| `utc_clock` / `tai_clock` / `file_clock` | 无 | C++20 |

所以 C++11 里写时间常量会比较啰嗦。常见做法是自己定义几个短名字，或者用[用户自定义字面量](../misc/user_defined_literals_tutorial.md)自己实现一套 `_ms`、`_s`（C++11 就支持 UDL）：

```cpp
constexpr std::chrono::milliseconds operator"" _ms(unsigned long long v)
{
    return std::chrono::milliseconds(static_cast<long long>(v));
}
auto timeout = 100_ms;    // C++11 也能有这种写法
```

日期时间格式化在 C++11 只能借 C 的接口，注意 `std::localtime` 返回的是**共享的静态缓冲区**，多线程下必须用 `localtime_r`（POSIX）或 `localtime_s`（Windows）。

---

## 7. random：正确的随机数

### 7.1 原理：引擎与分布分离

`<random>` 的核心设计是把随机数生成拆成两个正交的部分：

```
   ┌──────────────┐   均匀分布的原始位     ┌──────────────┐   你要的形状
   │   引擎        │  ──────────────────►  │   分布        │  ──────────────►
   │  engine       │   [min(), max()]      │ distribution  │
   └──────────────┘                        └──────────────┘
   mt19937                                 uniform_int_distribution<int>(1, 6)
   保存状态，产生均匀的随机位                 把均匀位映射成 [1,6] 上的均匀整数
   与「你想要什么分布」无关                   与「位从哪来」无关
```

好处是二者可以自由组合，而且各自的职责单一：引擎负责**随机性质量**，分布负责**数学正确性**。`rand()` 把两件事混在一起，两件都做不好。

### 7.2 rand() % n 的三宗罪

**罪一：模偏（modulo bias）。** 这是最严重的，需要用数学讲清楚。

设引擎输出 `[0, M-1]` 上的 M 个等概率值，你想要 `[0, n)`，写 `rand() % n`。如果 `n` 不能整除 `M`，那么余数就不是等概率的：余数 `0` 到 `(M mod n) - 1` 各多一个原像。

配套代码算了一个具体例子（`M = 32768`，即某些实现的 `RAND_MAX + 1`；`n = 10000`）：

```
    设原始值域 M = 32768，要映射到 [0, 10000)
    M / n = 3，M mod n = 2768
    余数 0..2767 各有 4 个原像，概率 0.000122
    余数 2768..9999 各有 3 个原像，概率 0.000092
    前者比后者高 33.33%，n 越接近 M 越离谱
```

前 2768 个值出现的概率比其余高 **33%**。这不是理论洁癖 —— 抽奖、A/B 分流、蒙特卡洛模拟里这种偏差会直接产出错误结论。偏差的相对大小约为 `n / M`，所以 `M` 越小、`n` 越大越严重。

`uniform_int_distribution` 用**拒绝采样（rejection sampling）**消除它：把值域切成 `n` 个等长区间，落在尾部余数区的样本直接丢弃重抽。这样每个结果的概率严格相等，代价是偶尔多抽一次。

**罪二：`RAND_MAX` 太小、低位质量差。** 标准只保证 `RAND_MAX >= 32767`。在 Windows / MSVC 上它就是 32767 —— 意味着 `rand()` 最多只能产生 32768 个不同的值，做洗牌时连一副 52 张的牌的排列都覆盖不到（52! 远大于 32768）。此外历史上很多 `rand()` 实现是线性同余（LCG），LCG 的**低位周期极短**（最低位可能是 0101 交替），而 `% n` 恰好只用低位。所以 `rand() % 2` 在某些老实现上会得到几乎交替的序列。

**罪三：全局状态、线程不安全。** `rand()` 用一个隐藏的全局状态，`srand()` 修改它。这导致：多线程调用是数据竞争（或者被实现加锁，成为瓶颈）；库函数偷偷调用 `rand()` 会干扰你的序列；无法做到「这个模块用自己的可复现随机流」。`<random>` 的引擎是**普通对象**，你想要几个就有几个，各自独立。

### 7.3 引擎对比

| 引擎 | 算法 | 状态大小 | 周期 | 质量 | 速度 |
|------|------|---------|------|------|------|
| `mt19937` | 梅森旋转 | **5000 字节**（实测） | 2^19937 − 1 | 好，通过大部分统计检验 | 中等 |
| `mt19937_64` | 梅森旋转 64 位 | ~5000 字节 | 2^19937 − 1 | 好 | 中等 |
| `minstd_rand` | 线性同余 | **8 字节**（实测） | 2^31 − 2 | **差**，高维分布有规律 | 快 |
| `minstd_rand0` | 线性同余 | 8 字节 | 2^31 − 2 | 差 | 快 |
| `ranlux24` / `ranlux48` | 滞后 Fibonacci + 丢弃 | 中等 | 很长 | 很好 | **慢**（要丢弃大量输出） |
| `knuth_b` | 带打乱的 LCG | 中等 | — | 中等 | 中等 |
| `default_random_engine` | **实现自选** | — | — | — | — |

实测同一种子下三个引擎的输出（固定种子 `20250729`）：

```
    mt19937      前 3 个: 3651565360 1617796600 4103332629
    minstd_rand  前 3 个: 417880174 179982883 1382393178
    mt19937_64   前 3 个: 9108395864435903327 3234738292554916708 5893684447467322242
    mt19937 状态大小 = 5000 字节（624 个状态字 + 索引）
    minstd_rand 状态大小 = 8 字节（快，但质量差）
    mt19937::min() = 0, max() = 4294967295
```

`mt19937` 的 5000 字节值得注意：算法本身是 624 个 32 位字（2496 字节），但 libstdc++ 用 `uint_fast32_t` 存状态，在 x86-64 上它是 8 字节，于是变成 624 × 8 + 8 = 5000。**这个体积意味着 `mt19937` 不适合「每个对象带一个」的用法**，也不适合放在栈上频繁构造。

**`default_random_engine` 应当避免。** 标准允许实现随便选一个（libstdc++ 选的是 `minstd_rand0`，MSVC 选的是 `mt19937`），所以同一份代码换编译器就换了随机数质量和序列。要可移植就显式写 `std::mt19937`。

### 7.4 random_device 与播种

`std::random_device` 是**非确定性**的随机源（Linux 上通常读 `/dev/urandom` 或用 `RDRAND` 指令）。它的定位是**只用来播种，不用来产生大量随机数**（因为慢，而且熵可能耗尽）。

```cpp
std::random_device rd;
std::mt19937 eng(rd());          // 用真随机数播种
```

**著名的坑：MinGW 上 `std::random_device` 曾经是个常量。** 早期 MinGW-w64 的实现直接返回 `mt19937` 的固定序列，导致「用 `random_device` 播种」的程序每次运行得到完全相同的结果 —— 而且不报任何错。判断方法是看 `entropy()`：返回 0 通常意味着它不是真随机源（但这个接口本身也不可靠，libstdc++ 实测返回 32）。

**播种的质量问题。** `mt19937` 的状态是 624 个字（19968 位），而 `rd()` 只给 32 位。用 32 位种子只能到达 2^32 个可能的初始状态，远小于状态空间。正规做法是用 `seed_seq` 从多个随机字扩展：

```cpp
std::random_device rd;
std::seed_seq seq{rd(), rd(), rd(), rd(), rd(), rd(), rd(), rd()};
std::mt19937 eng(seq);           // seed_seq 会把这些字搅拌成完整的初始状态
```

**「可复现随机」：测试里必须固定种子。** 配套代码全篇用固定种子 `kSeed = 20250729`，原因是：

1. **输出可与文档核对** —— 直方图、洗牌结果每次运行完全一致
2. **失败可复现** —— 随机化测试挂了之后，能重跑出同一个失败用例；用真随机播种的测试挂了你只能干瞪眼
3. **可以做回归对比** —— 改了代码之后 diff 输出，差异必然来自代码而不是随机

实测确认：

```
    重新用同种子构造，第 1 个数 = 3651565360（与上面第一行首个数相同，可复现）
```

生产环境反过来 —— 必须用 `random_device` 播种，否则每次启动产生同样的序列（会话 ID、盐值、重试抖动全都可预测）。折中做法是「默认真随机，但允许通过环境变量或命令行注入固定种子」，兼顾生产安全和调试可复现。

### 7.5 常用分布

| 分布 | 区间 / 参数 | 用途 |
|------|-----------|------|
| `uniform_int_distribution<T>(a, b)` | **闭区间 `[a, b]`** | 掷骰子、随机下标 |
| `uniform_real_distribution<T>(a, b)` | **半开区间 `[a, b)`** | 随机浮点、概率值 |
| `normal_distribution<T>(mean, sd)` | 正态 | 模拟测量误差、自然现象 |
| `bernoulli_distribution(p)` | `true` 的概率是 p | 带概率的开关 |
| `binomial_distribution<T>(n, p)` | n 次伯努利里成功次数 | 计数型 |
| `poisson_distribution<T>(mean)` | 泊松 | 单位时间到达次数（排队、请求量） |
| `exponential_distribution<T>(λ)` | 指数 | 到达间隔时间 |
| `discrete_distribution<T>{w0, w1, ...}` | 按权重选下标 | 加权随机、有偏抽样 |
| `piecewise_constant_distribution` | 分段常数 | 自定义直方图形状 |

注意 `uniform_int_distribution` 是**闭区间**而 `uniform_real_distribution` 是**半开区间**，这是最常错的地方：

```cpp
std::uniform_int_distribution<int> dice(1, 6);       // 能取到 6
std::uniform_real_distribution<double> unit(0.0, 1.0);  // 取不到 1.0

// 随机下标：注意上界是 size() - 1，而不是 size()
std::uniform_int_distribution<std::size_t> idx(0, v.size() - 1);
```

`rand() % 6 + 1` 与 `uniform_int_distribution<int>(1,6)` 的区别就是有没有模偏 —— 后者是数学上严格均匀的。

实测输出：

```
    uniform_int [1,6]   : 6 3 6 5 2 2 1 4 5 5
    uniform_real [0,1)  : 0.6585 0.2028 0.3031 0.8023 0.3146
    bernoulli(0.3) 10000 次得到 3064 次 true（期望 3000）
    poisson(4.0)        : 4 3 6 3 2 2 2 5 3 6
    discrete{1,1,3,5} 10000 次: 1013 1048 3010 4929（期望 1000/1000/3000/5000）
```

### 7.6 正态分布的 ASCII 直方图

把 `normal_distribution(0, 1)` 采样 200000 次分到 25 个桶里，直接把钟形曲线打出来（固定种子，输出可复现）：

```
     -2.88 | 300
     -2.64 |# 581
     -2.40 |## 1060
     -2.16 |#### 1865
     -1.92 |######## 3141
     -1.68 |############ 4613
     -1.44 |################# 6721
     -1.20 |######################## 9284
     -0.96 |############################### 11954
     -0.72 |####################################### 14935
     -0.48 |############################################ 17033
     -0.24 |################################################ 18509
      0.00 |################################################## 19109
      0.24 |################################################ 18602
      0.48 |############################################ 17116
      0.72 |###################################### 14764
      0.96 |############################### 11976
      1.20 |######################## 9379
      1.44 |################# 6834
      1.68 |############ 4670
      1.92 |######## 3111
      2.16 |#### 1874
      2.40 |## 1134
      2.64 |# 569
      2.88 | 325
    |v| >= 3 的样本数 = 541 / 200000 = 0.271%（正态分布理论值 0.270%）
```

尾部占比 0.271% 与理论值 0.270%（即「3 sigma 之外」）吻合到小数点后三位，说明分布实现和采样都是正确的。

顺带一个实现细节：写这段直方图时有个容易犯的错 —— `static_cast<int>` 是**朝零取整**，所以 `-0.4` 会变成 `0` 而不是 `-1`。如果先算桶下标再判断范围，稍微小于下界的样本会被错误地算进第 0 个桶（实测尾部占比会因此偏低到 0.203%）。必须**先判断值域再算下标**。

### 7.7 陷阱

**① 把引擎或分布放在循环里重建。** 这是最常见的错误 —— 每次构造都用同样的种子，于是每次拿到同样的第一个数：

```cpp
// 错：引擎在循环体内，每轮都从同一个种子重新开始
for (int i = 0; i < 5; ++i)
{
    std::mt19937 local(kSeed);
    std::uniform_int_distribution<int> d(1, 100);
    std::cout << d(local);          // 实测输出：86 86 86 86 86
}

// 对：引擎在循环外，只播种一次
std::mt19937 eng(kSeed);
std::uniform_int_distribution<int> d(1, 100);
for (int i = 0; i < 5; ++i) { std::cout << d(eng); }   // 实测输出：86 38 96 70 27
```

用 `std::random_device` 播种时这个 bug 更隐蔽：结果确实每次都在变，看起来「随机」，但你实际上是在测试 `random_device` 的质量而不是引擎的，而且性能极差（`mt19937` 的构造要初始化 5000 字节的状态）。

**分布对象也应该复用**：有些分布（如 `normal_distribution` 用 Marsaglia 极坐标法一次生成两个值）内部**有状态缓存**，每次重建会丢掉缓存的那一半，既慢又浪费。

**② 多线程共享引擎。** 引擎的 `operator()` 会修改内部状态，多线程调用是数据竞争。正确做法是**每个线程一个引擎**，用不同的种子（比如 `seed_seq{base_seed, thread_id}`）：

```cpp
thread_local std::mt19937 eng(make_thread_seed());
```

注意不要简单地用 `base_seed + thread_id` —— 相邻种子在某些引擎上会产生相关的序列。用 `seed_seq` 搅拌一下更稳妥。

**③ `std::random_shuffle` 已被移除，用 `std::shuffle`。** 旧的 `random_shuffle` 默认使用 `rand()`（带上面所有毛病），且它的实现细节未指定。C++11 弃用、C++17 移除。新版必须显式给引擎：

```cpp
std::mt19937 shuffler(kSeed);
std::shuffle(deck.begin(), deck.end(), shuffler);
// 实测：1..10 洗成 4 3 9 10 7 5 8 6 2 1
```

**④ 用 `%` 或强制转换裁剪引擎输出。** `eng() % 100` 把前面讲的模偏又请回来了；`static_cast<int>(unit(eng) * n)` 也有浮点舍入引入的不均匀。**永远通过分布对象取值。**

---

## 8. regex：正则表达式

### 8.1 原理与语法风格

`std::regex` 是把正则**编译**成内部状态机的对象。构造 `std::regex` 是有实打实开销的（解析 + 构建状态机），所以核心原则是：**regex 对象必须复用，绝不能在循环里构造。**

配套代码实测了这个差距（2000 轮 `regex_match`）：

```
    每轮重新构造 regex: 359332 us / 2000 轮
    复用同一个 regex  : 2647 us / 2000 轮
    差距 ≈ 135 倍（命中数 2000/2000，确认逻辑一致）
```

**一百倍量级的差距**（多次运行在 80～135 倍之间波动）。编译一次这个正则约 180 微秒，而匹配一次只要 1～2 微秒。工程上的做法是把 regex 存成 `const` 静态变量、成员变量，或者函数内的 `static const`（C++11 起局部静态初始化是线程安全的）。

支持六种语法风格，通过 `syntax_option_type` 选择：

| 风格 | 常量 | 说明 |
|------|------|------|
| ECMAScript | `std::regex_constants::ECMAScript`（**默认**） | JavaScript 那套，支持 `\d`、`\w`、非贪婪 `*?`、前向断言 |
| POSIX 基本 | `basic` | 没有 `\d`、`+`、`?`、`\|`，功能很弱 |
| POSIX 扩展 | `extended` | 相当于 `egrep` |
| awk | `awk` | extended + 更多转义 |
| grep | `grep` | basic + 换行作为 `\|` |
| egrep | `egrep` | extended + 换行作为 `\|` |

另有可叠加的标志：`icase`（忽略大小写）、`multiline`（C++17）、`nosubs`（不保存捕获组，更快）、`optimize`（花更多时间编译换取更快匹配）、`collate`。

```cpp
std::regex ecma(R"(\d+)");                                        // 默认 ECMAScript
std::regex basic("[0-9][0-9]*", std::regex_constants::basic);     // BRE 没有 \d
std::regex icase(R"(ABC)", std::regex_constants::icase);          // 匹配 abc
```

### 8.2 原始字符串字面量：写正则的必备搭档

正则里的反斜杠在 C++ 字符串里要**二次转义**，不用原始字符串字面量的话很快就会失控：

```cpp
// 传统写法：每个 \ 都要写成 \\，第一眼根本看不出这是什么正则
std::regex date1("(\\d{4})-(\\d{2})-(\\d{2})");
std::regex path1("^[A-Za-z]:\\\\(?:[^\\\\/:*?\"<>|]+\\\\)*[^\\\\/:*?\"<>|]*$");

// R"(...)" 原始字符串字面量：所见即所得
std::regex date2(R"((\d{4})-(\d{2})-(\d{2}))");
std::regex path2(R"(^[A-Za-z]:\\(?:[^\\/:*?"<>|]+\\)*[^\\/:*?"<>|]*$)");
```

`R"(...)"` 里的内容完全不做转义处理，连 `"` 都可以直接写。如果正则本身包含 `)"` 序列，用自定义分隔符：`R"delim(...)delim"`。原始字符串字面量的完整规则见 [`cpp11_type_deduction_tutorial.md`](./cpp11_type_deduction_tutorial.md)。

**这两个 C++11 特性是天然搭配的** —— 没有原始字符串字面量，`<regex>` 的可用性会差一半。

### 8.3 三大算法

| 算法 | 语义 | 常见误用 |
|------|------|---------|
| `regex_match(s, re)` | **整个字符串**必须完全匹配 | 用它找子串（永远失败） |
| `regex_search(s, re)` | 找**第一个**匹配的子串 | 用它做校验（`"abc123def"` 会通过 `\d+`） |
| `regex_replace(s, re, fmt)` | 替换所有匹配（默认） | 忘了它返回新串，不改原串 |

实测对比同一个日期正则：

```
  ① regex_match：要求整个字符串完全匹配
    match("2026-07-29") = 真
    match("日期 2026-07-29") = 假
    match("2026-7-29") = 假

  ② regex_search：只要能找到子串就成功，并给出捕获组
    m[0] 整体匹配 = "2026-07-29"，位置 10，长度 10
```

第二行说明 `regex_match` 不接受任何前缀后缀，第三行说明 `\d{2}` 不匹配一位数的月份。**校验用 `regex_match`，提取用 `regex_search`。** 如果一定要用 `regex_search` 做校验，必须自己加 `^` 和 `$` 锚点。

`regex_replace` 的格式串支持反向引用：

| 记号 | 含义 |
|------|------|
| `$1` ... `$9` | 第 n 个捕获组 |
| `$&` | 整个匹配 |
| `` $` `` | 匹配之前的部分（prefix） |
| `$'` | 匹配之后的部分（suffix） |
| `$$` | 一个字面的 `$` |

配合 flag：

```
  ③ regex_replace：$1/$2 是反向引用
    默认           : 发布于 29/07/2026，上一版是 01/12/2025。
    format_no_copy : [2026][2025]  <- 未匹配部分被丢弃
    format_first_only: 发布于 <日期>，上一版是 2025-12-01。
```

| flag | 作用 |
|------|------|
| `format_default` | 默认，ECMAScript 替换规则 |
| `format_sed` | 用 sed 的 `\1` 风格而不是 `$1` |
| `format_no_copy` | **不拷贝未匹配部分**，只输出替换结果 |
| `format_first_only` | 只替换第一个匹配 |

`format_no_copy` 配合捕获组是个巧妙的「提取所有匹配并格式化」技巧。

### 8.4 匹配结果与捕获组

`std::smatch`（`match_results<string::const_iterator>`）保存匹配结果；对 `const char*` 用 `std::cmatch`。

| 成员 | 含义 |
|------|------|
| `m[0]` | **整个匹配** |
| `m[1]`、`m[2]`… | 第 1、2… 个捕获组 |
| `m.size()` | `1 + 捕获组个数` |
| `m.position(n)` | 第 n 个子匹配在原串中的偏移 |
| `m.length(n)` | 第 n 个子匹配的长度 |
| `m.str(n)` | 第 n 个子匹配的 `std::string` 拷贝 |
| `m.prefix()` / `m.suffix()` | 匹配之前 / 之后的部分 |
| `m[n].matched` | 这个组是否参与了匹配（可选组可能没匹配上） |

```cpp
std::string text = "发布于 2026-07-29，上一版是 2025-12-01。";
std::smatch m;
if (std::regex_search(text, m, date_re))
{
    m[0];             // "2026-07-29"，m.position(0) == 10
    m[1]; m[2]; m[3]; // "2026" "07" "29"
    m.size();         // 4
}
```

**致命陷阱：`smatch` 内部存的是迭代器，不是拷贝。**

```cpp
std::smatch m;
std::regex_search(std::string("temp") + suffix, m, re);   // 临时 string！
std::cout << m[1];                                        // 悬垂：临时对象已销毁
```

C++11 起 `regex_search`/`regex_match` 对 `string&&` 的重载被 `= delete` 掉了，所以上面这种明显的错误编译不过。但如果临时对象先存进一个具名变量、然后那个变量被修改或销毁，`smatch` 依然会悬垂 —— **`smatch` 的生命周期不能超过被匹配的字符串。** 需要留存结果就用 `m.str(n)` 取拷贝。

### 8.5 迭代器：遍历与分割

**`sregex_iterator`** 遍历所有匹配：

```cpp
std::sregex_iterator it(text.begin(), text.end(), date_re);
std::sregex_iterator end;                     // 默认构造的是「尾后」
for (; it != end; ++it)
{
    std::cout << it->str() << " 偏移 " << it->position() << '\n';
}
// 第 1 处: 2026-07-29（偏移 10）
// 第 2 处: 2025-12-01（偏移 36）
```

**`sregex_token_iterator`** 更灵活 —— 它能取「匹配的某个子组」，也能取「匹配**之间**的部分」。后者用第四个参数 `-1` 表示，正是**字符串分割（split）**：

```cpp
std::string csv = "alice, 30 ,  beijing,,tester";
const std::regex sep(R"(\s*,\s*)");
std::sregex_token_iterator tok(csv.begin(), csv.end(), sep, -1);   // -1 = 分隔符之间
std::sregex_token_iterator tok_end;
for (; tok != tok_end; ++tok) { std::cout << '"' << *tok << "\"\n"; }
```

实测结果（注意它正确处理了不规则空格和空字段）：

```
    字段[0] = "alice"
    字段[1] = "30"
    字段[2] = "beijing"
    字段[3] = ""
    字段[4] = "tester"
```

C++ 至今没有标准的 `split` 函数（C++20 有 `views::split`），`sregex_token_iterator` 是 C++11 里最接近的东西。给一组组号还能只取某些组：

```cpp
std::vector<int> groups(1, 2);      // 只要第 2 组
std::sregex_token_iterator vals(kv.begin(), kv.end(), kv_re, groups);
// "a=1;bb=22;ccc=333" -> 1 22 333
```

### 8.6 实用示例

```cpp
// 邮箱粗筛（真正符合 RFC 5322 的正则长达几千字符，实务上只做粗筛 + 发验证邮件）
const std::regex email_re(R"([\w.%+-]+@[\w.-]+\.[A-Za-z]{2,})");

// IPv4：每段限定 0-255。纯正则能做，但可读性已在临界点
const std::regex ipv4_re(
    R"((25[0-5]|2[0-4]\d|1\d\d|[1-9]?\d)(\.(25[0-5]|2[0-4]\d|1\d\d|[1-9]?\d)){3})");

// 提取日志字段
const std::regex log_re(R"(^\[(\w+)\]\s+(\d{2}:\d{2}:\d{2})\s+(\w+):\s*(.*)$)");
```

实测：

```
    邮箱 dev@example.com    -> 通过
    邮箱 bad@@example.com   -> 拒绝
    IPv4 192.168.1.1        -> 通过
    IPv4 256.1.1.1          -> 拒绝
    级别=ERROR 时间=12:30:59 模块=db    正文="connection refused"
```

### 8.7 陷阱：libstdc++ 的 std::regex 有严重问题

这一节比前面的用法都重要。**`std::regex` 是 C++ 标准库里公认最失败的组件之一。**

**① 运行期性能比 PCRE / RE2 慢一个数量级。** libstdc++ 的实现是**递归回溯**匹配器，没有做 DFA 编译、没有做 Boyer-Moore 式的字面量预筛。实测中「匹配一次 10 字符的日期」要 2 微秒，这对一个只有十几个状态的正则来说慢得离谱（PCRE2 在同样任务上通常是几十纳秒）。

**② 复杂正则可能爆栈。** 因为匹配是**递归**实现的，输入越长递归越深。长字符串配上带嵌套量词的正则，会直接 stack overflow **崩溃**（不是抛异常，是段错误）。这在处理不可信输入时是可被利用的漏洞。

**③ 灾难性回溯（catastrophic backtracking）。** 这是正则引擎的通病，但回溯型实现尤其脆弱：

```cpp
// 危险：嵌套量词，回溯路径数随输入长度指数增长
std::regex bad(R"((a+)+b)");
std::string s(30, 'a');          // 30 个 a，没有 b
std::regex_match(s, bad);        // 需要尝试 2^30 种拆分方式，实际上是挂住
```

`(a+)+` 对于 n 个 `a`，有指数级多种「怎么切分成若干组」的方式；因为末尾没有 `b`，引擎必须全部试完才能宣告失败。**30 个字符就能让程序卡死几分钟**（所以配套代码只在文档里讲、没有真的跑这个例子）。

规避办法：

| 手段 | 说明 |
|------|------|
| 避免嵌套量词 | `(a+)+`、`(a*)*`、`(a\|aa)+` 这类形状是雷区 |
| 让分支互斥 | `(a\|b)+` 安全，`(a\|ab)+` 危险 |
| 用更具体的字符类 | `[^"]*` 好于 `.*` |
| 加长度上限 | 匹配前先检查输入长度 |
| 不对不可信输入用回溯引擎 | 换 RE2（保证线性时间，无回溯） |

**④ 编译期开销巨大。** `#include <regex>` 会让编译时间显著上升（模板实例化量极大）。配套 demo 里 `<regex>` 是编译最慢的一个头文件。所以不要在广泛包含的头文件里 `#include <regex>`。

**⑤ 长期不支持 Unicode。** `std::regex` 只按「码元」（`char` 或 `wchar_t`）工作，不理解 UTF-8 多字节序列。`.` 匹配一个字节而不是一个字符，`[а-я]` 这种非 ASCII 字符类行为不可预期，大小写折叠对非 ASCII 无效。处理 UTF-8 基本只能靠字节级正则加自己小心。

**⑥ ABI 冻结。** `std::regex` 的实现问题从 GCC 4.9 就被反复报告，但因为 ABI 兼容性承诺，libstdc++ 无法替换内部实现。所以**不要指望它变好**。

#### 实用建议

| 场景 | 建议 |
|------|------|
| 固定前缀/后缀/包含判断 | 用 `std::string` 的 `find` / `compare` / `substr`，**快几十倍** |
| 简单固定格式解析 | 手写字符检查，或 `std::sscanf` / `istringstream` |
| 配置文件、一次性脚本、编译期已知的简单正则 | `std::regex` 够用，图个方便 |
| 热路径（每秒上万次匹配） | **RE2** 或 **PCRE2**（带 JIT） |
| 不可信输入（用户提交的正则或待匹配文本） | **RE2**（线性时间保证，无回溯，无爆栈风险） |
| 需要 Unicode | PCRE2（`PCRE2_UTF`）或 ICU |

一个具体对比：判断字符串是否以 `"GET "` 开头，`s.compare(0, 4, "GET ") == 0` 是几纳秒，`std::regex_search(s, std::regex("^GET "))` 是几百微秒（含编译）到几微秒（复用）。**能不用正则就不用正则**，这在 C++ 里比在其他语言里更成立。

---

## 9. 其他标准库改进

### 9.1 数值与字符串转换

C++98 想把 `int` 转成 `string` 只能用 `sprintf`（缓冲区溢出风险）或 `ostringstream`（啰嗦且慢）。C++11 给了直接的函数：

| 函数 | 说明 |
|------|------|
| `std::to_string(v)` | 支持 `int`/`long`/`long long`/`unsigned`/`float`/`double`/`long double` |
| `std::stoi` / `stol` / `stoll` | 转有符号整数，第二参数返回消耗的字符数，第三参数是进制 |
| `std::stoul` / `stoull` | 转无符号整数 |
| `std::stof` / `stod` / `stold` | 转浮点 |

**`stoi` 家族与 `atoi` 的关键区别是错误处理**：

```cpp
std::stoi("  123abc");                    // 123（跳过前导空白，忽略尾部）
std::size_t consumed = 0;
std::stod("2.5e3xyz", &consumed);         // 2500，consumed == 5
std::stol("ff", 0, 16);                   // 255

std::stoi("abc");                         // 抛 std::invalid_argument
std::stoi("99999999999999999999");        // 抛 std::out_of_range
std::atoi("abc");                         // 静默返回 0 —— 无法区分「出错」和「真的是 0」
```

`atoi` 无法报错这一点让它基本不可用于校验输入。不过 `to_string` 也有缺点：它对浮点数用 `%f` 格式，`to_string(3.14159)` 得到 `"3.141590"`（固定 6 位小数），既不精确也不简洁 —— 需要精确控制格式时还是得用 `ostringstream`（或 C++17 的 `to_chars`、C++20 的 `std::format`）。

### 9.2 新增算法与迭代器工具

| 设施 | 用途 |
|------|------|
| `std::all_of` / `any_of` / `none_of` | 谓词的全称/存在量化，取代「`find_if` 之后跟 `end()` 比较」 |
| `std::copy_n(src, n, dst)` | 拷贝固定个数，不需要算尾迭代器 |
| `std::copy_if` | C++98 居然漏了这个（只有 `remove_copy_if`） |
| `std::iota(b, e, start)` | 填充递增序列（在 `<numeric>` 里） |
| `std::minmax` / `std::minmax_element` | **一次遍历**同时求最小和最大，比调两次少一半比较 |
| `std::is_sorted` / `is_sorted_until` | 判断是否有序 |
| `std::is_partitioned` / `partition_point` | 划分相关 |
| `std::move(b, e, dst)`（算法版） | 逐元素**移动**而非拷贝 |
| `std::move_backward` | 反向移动，处理区间重叠 |
| `std::shuffle` | 取代 `random_shuffle`，见 7.7 |
| `std::next(it, n)` / `std::prev(it, n)` | 不修改原迭代器地前进/后退（`advance` 会改原迭代器） |
| `std::begin` / `std::end` 自由函数 | 让裸数组也能进泛型算法 |

`std::begin`/`std::end` 值得单独说 —— 它让「写一个同时接受容器和裸数组的模板」变得可能：

```cpp
int raw[4] = {9, 8, 7, 6};
std::sort(std::begin(raw), std::end(raw));      // 无需手写 raw + 4，也不会数错

template <typename Container>
void process(Container& c)
{
    for (auto it = std::begin(c); it != std::end(c); ++it) { /* 数组和容器都能进来 */ }
}
```

算法版 `std::move` 与 `std::move(x)`（转换成右值的那个）**同名但完全不同**，靠参数个数区分（三参数是算法，一参数是类型转换）：

```cpp
std::move(src.begin(), src.end(), dst.begin());   // 算法：搬走元素
// src[0] 现在是「有效但未指定」状态，实测长度变成 0
```

### 9.3 std::ratio 与 std::addressof

**`std::ratio<N, D>`** 是编译期有理数，`<chrono>` 的基础，但也可以单独用：

```cpp
typedef std::ratio_add<std::ratio<1, 3>, std::ratio<1, 6>> half;
half::num;    // 1
half::den;    // 2   <- 编译期就已约分
std::ratio_less<std::ratio<1, 3>, std::ratio<1, 2>>::value;   // true
```

提供 `ratio_add`/`subtract`/`multiply`/`divide` 和 `ratio_equal`/`less`/`greater` 等比较。因为是纯类型运算，结果可以做模板参数、`static_assert` 的操作数，运行期完全没有痕迹。

**`std::addressof(x)`** 返回真实地址，绕过被重载的 `operator&`：

```cpp
template <typename T>
void store(T& obj)
{
    T* p = &obj;                    // 如果 T 重载了 operator& 返回别的东西，这里就错了
    T* q = std::addressof(obj);     // 永远是真实地址
}
```

日常代码几乎不需要（重载 `operator&` 是很糟的设计），但写泛型库时必须用它 —— 你无法保证用户的类型没干这种事。

### 9.4 <system_error>：可移植的错误码

C++11 引入了一套「不用异常也能传递错误」的机制，`<filesystem>`、网络库和 `<thread>` 都建立在它之上。

| 类型 | 作用 |
|------|------|
| `std::error_code` | **值语义**的错误码：一个 `int` + 一个 `error_category*`。转 `bool` 表示「是否出错」 |
| `std::error_condition` | 平台无关的错误「种类」，用来做可移植的比较 |
| `std::error_category` | 错误码的命名空间，负责把码翻译成消息 |
| `std::errc` | 枚举，覆盖 POSIX 的 `errno` 值 |
| `std::system_error` | 异常类型，内含一个 `error_code` |

```cpp
std::error_code ec = std::make_error_code(std::errc::no_such_file_or_directory);
ec.value();            // 2
ec.category().name();  // "generic"
ec.message();          // "No such file or directory"
if (ec) { /* 出错了 */ }

throw std::system_error(ec, "打开配置文件失败");
// what() == "打开配置文件失败: No such file or directory"
```

它的价值在于**把「错误码的数值」和「它属于哪个体系」绑在一起**。以前一个 `int` 返回值是 `errno`、是 HTTP 状态码、还是自定义码，只能靠约定；`error_code` 带着 category，能被正确翻译和比较，还能通过 `error_condition` 做跨平台判断（Windows 的 `ERROR_FILE_NOT_FOUND` 和 POSIX 的 `ENOENT` 都能映射到 `errc::no_such_file_or_directory`）。

自定义错误体系只需继承 `error_category` 并特化 `is_error_code_enum`，这是比「到处返回魔法整数」好得多的做法。

### 9.5 std::nested_exception：保留异常链

底层抛出的异常往往缺乏上下文（「socket read 返回 -1」不知道是哪个请求），而在中间层 `catch` 后重新抛出一个有上下文的异常又会**丢掉根本原因**。`nested_exception` 解决这个矛盾：

```cpp
try { throw std::runtime_error("socket read 返回 -1"); }
catch (...) { std::throw_with_nested(std::runtime_error("解析响应失败")); }
// 再往外一层同理，最外层用 catch (const std::exception& e) { print_nested(e, 0); }
```

递归展开的辅助函数：

```cpp
void print_nested(const std::exception& e, int depth)
{
    std::cout << std::string(depth * 2, ' ') << "-> " << e.what() << '\n';
    try { std::rethrow_if_nested(e); }        // 有嵌套就重抛，没有就什么都不做
    catch (const std::exception& inner) { print_nested(inner, depth + 1); }
}
```

实测输出是一条完整的因果链（从最外层的业务语义一直到最底层的系统调用）：

```
    -> 请求 /api/v1/user 失败
      -> 解析响应失败
        -> socket read 返回 -1
```

`std::throw_with_nested(E)` 抛出的实际类型是「`E` 和 `nested_exception` 的混合子类」，所以原有的 `catch (const E&)` 依然能捕获；`std::rethrow_if_nested` 通过 `dynamic_cast` 检测有没有嵌套。这是 Java 的 `caused by` 在 C++ 里的对应物，可惜知道的人不多。

### 9.6 std::string 的新保证与 GCC 5 双 ABI

C++11 给 `string` 加了几条硬保证和一些便利成员：

| 变化 | 说明 |
|------|------|
| **连续存储** | 明确要求 `&s[0]` 到 `&s[size()]` 连续有效，可以安全地当缓冲区用 |
| `s[s.size()]` 合法 | 返回 `'\0'` 的引用（只读），所以 `c_str()` 是零成本的 |
| `data()` | 与 `c_str()` 等价（C++11 起保证 `\0` 结尾），实测 `data() == &s[0]` |
| `front()` / `back()` | 便利访问 |
| `shrink_to_fit()` | 释放多余容量 |
| **禁止 COW** | 见下 |

**禁止 COW 是影响最大的一条。** C++98 允许 `string` 用写时拷贝（copy-on-write）实现，libstdc++ 就是这么做的。但 COW 在多线程下需要原子引用计数，而且 `operator[]` 这种非 const 访问必须触发「解共享」—— 这让并发读都变得昂贵。C++11 通过要求「不同 `string` 对象的操作不产生数据竞争」和「迭代器只在特定操作后失效」，实际上**禁止了 COW**。

后果是 libstdc++ 必须换掉 `std::string` 的内部表示，而这是**破坏 ABI** 的改动。GCC 5 的解决方案是**同时提供两套实现**：

```
_GLIBCXX_USE_CXX11_ABI=1  ->  std::__cxx11::basic_string   （新，符合 C++11）
_GLIBCXX_USE_CXX11_ABI=0  ->  std::basic_string            （旧，COW）
```

两者是**不同的类型**，符号名不同。这就是那个经典链接错误的来源：

```
undefined reference to `foo(std::__cxx11::basic_string<char...> const&)'
```

它的含义是「一个 `.o`/`.so` 用新 ABI 编译，另一个用旧 ABI」。混用不同 GCC 版本或不同发行版编译的二进制时经常撞到。解决办法是**统一整个项目（含所有第三方库）的 `_GLIBCXX_USE_CXX11_ABI` 取值**。这个坑至今还在，值得记住它的来历就是 C++11 禁掉 COW。

顺带一提：`std::list::size()` 在 C++11 被要求是 O(1)（C++98 允许 O(n)），这同样是个破坏 ABI 的改动，属于同一批 ABI 事故。

### 9.7 没赶上 C++11 的东西

C++11 的标准库虽然扩张巨大，但仍留下不少空缺。列在这里方便定位版本：

| 设施 | 版本 | 说明 |
|------|------|------|
| `std::make_unique` | **C++14** | 著名遗漏，见 2.3 |
| `chrono` 字面量 `100ms` | C++14 | 见 6.7 |
| `std::index_sequence` | C++14 | tuple 展开的基础设施 |
| 泛型 lambda `[](auto x){}` | C++14 | |
| `std::shared_timed_mutex` | C++14 | |
| `std::string_view` | **C++17** | 非拥有的字符串视图，取代 `const string&` 参数 |
| `std::optional` | **C++17** | 「可能没有值」，取代 `bool` + 输出参数 |
| `std::variant` / `std::any` | C++17 | 类型安全的联合体 |
| `std::filesystem` | **C++17** | 来自 Boost.Filesystem |
| `try_emplace` / `insert_or_assign` | C++17 | 修补 `map::emplace` 的浪费，见 3.4 |
| `std::apply` / 结构化绑定 | C++17 | tuple 的最终解法，见 4.4 |
| `std::to_chars` / `from_chars` | C++17 | 无分配、无 locale 的快速转换 |
| `std::shared_mutex` | C++17 | |
| `std::format` | **C++20** | 来自 fmtlib，终于替掉了 iostream 和 printf |
| `std::span` | C++20 | 非拥有的连续序列视图 |
| `<ranges>` | C++20 | |
| 日历与时区 | C++20 | `<chrono>` 的完整形态，见 6.7 |
| `std::jthread` / `std::stop_token` | C++20 | |
| `std::atomic<shared_ptr<T>>` | C++20 | 见 2.4 的线程安全讨论 |
| `std::expected` | C++23 | 带错误信息的返回值 |
| `std::move_only_function` | C++23 | 修补 `std::function` 要求可拷贝的限制 |

---

## 10. 速查表

### 智能指针

```cpp
// unique_ptr：独占，零开销，move-only
std::unique_ptr<T> p(new T(args));                    // C++11（无 make_unique）
std::unique_ptr<T[]> a(new T[n]());                   // 数组特化，析构调 delete[]
std::unique_ptr<FILE, FileCloser> f(fopen(...));      // 自定义 deleter 管非 new 资源
p.get(); p.release(); p.reset(); p.reset(q);          // release 不析构！
std::unique_ptr<T> q = std::move(p);                  // 只能移动

// shared_ptr：共享，双指针宽，控制块存计数和 deleter
std::shared_ptr<T> s = std::make_shared<T>(args);     // 默认用这个：1 次分配
std::shared_ptr<T> s2(new T(args), custom_deleter);   // 需要 deleter 时才两步
std::shared_ptr<U> alias(s, &s->member);              // 别名构造：指成员，共享整体
s.use_count();                                        // 仅用于调试

// weak_ptr：不影响存活
std::weak_ptr<T> w = s;
if (std::shared_ptr<T> locked = w.lock()) { }         // 永远这样写，不要先 expired()
```

| 需求 | 选择 |
|------|------|
| 单一所有者 | `unique_ptr`（**默认**） |
| 真正的共享所有权 | `shared_ptr` |
| 观察 / 缓存 / 打破环 | `weak_ptr` |
| 只访问，不管生命周期 | `T*` 或 `T&` |

### 容器

| 需求 | 容器 |
|------|------|
| 默认选择 | `std::vector` |
| 长度编译期固定、要放栈上 | `std::array<T, N>` |
| 按 key 查找，不关心顺序 | `std::unordered_map` |
| 按 key 查找，需要有序 / 范围查询 | `std::map` |
| 元素很少（< 几十个） | `std::vector<std::pair<K,V>>` 线性查找 |
| 频繁在已知位置插删 + 引用要稳定 | `std::list` / `std::forward_list` |
| O(1) 整段搬移 | `std::list::splice` / `forward_list::splice_after` |

```cpp
// unordered_map 关键操作
m.reserve(n);                     // 已知规模先 reserve，避免多次 rehash
m.load_factor(); m.max_load_factor(); m.bucket_count(); m.bucket(key);
// rehash 后：迭代器失效，引用/指针不失效（与 vector 相反！）

// forward_list：所有插删都是 *_after
fl.insert_after(fl.before_begin(), v);   // 等价于 push_front
fl.erase_after(pos);
fl.splice_after(pos, other);             // O(1)
// 没有 push_back，没有 size()

// emplace：省掉临时对象
v.emplace_back(a, b);             // 1 次构造
v.push_back(T(a, b));             // 1 构造 + 1 移动 + 1 析构
v.emplace_back(existing);         // 与 push_back(existing) 完全等价，无优势
```

### tuple

```cpp
std::tuple<int, double, char> t(42, 3.14, 'x');
std::get<0>(t);                              // 索引必须是编译期常量
std::tuple_size<decltype(t)>::value;         // 3
std::tie(a, b, c) = f();                     // 解包多返回值
std::tie(a, std::ignore, c) = f();           // 丢弃不要的
return std::tie(x, y) < std::tie(o.x, o.y);  // 一行实现多字段比较（无拷贝）
std::tuple_cat(t1, t2);
// 内存布局不保证与声明顺序一致（libstdc++ 逆序）
// 遍历需要编译期递归（C++11）/ std::apply（C++17）
```

### function / bind / ref

```cpp
std::function<int(int)> f = ...;   // 32 字节，可能堆分配，无法内联，要求可拷贝
                                   // 热路径改用模板参数 template <typename F>
std::bind(g, 7, _1);               // 默认拷贝参数
std::bind(g, std::ref(x), _1);     // 要引用必须显式 ref
std::mem_fn(&C::method);
// 新代码默认用 lambda，不用 bind
```

### chrono

```cpp
using namespace std::chrono;
steady_clock::time_point t0 = steady_clock::now();      // 测耗时必须用 steady_clock
duration<double>(steady_clock::now() - t0).count();     // 秒（double，无损）
duration_cast<microseconds>(now() - t0).count();        // 截断，不是四舍五入！

milliseconds(100)                    // C++11 没有 100ms 字面量
seconds(2) -> milliseconds           // 隐式（放大，无损）
milliseconds -> seconds              // 必须 duration_cast（会截断）
milliseconds(1) + microseconds(500)  // 自动取 common_type = microseconds

system_clock::to_time_t(tp)          // 只有 system_clock 能转 time_t
// 不要用 high_resolution_clock（可能是 system_clock 的别名，不单调）
```

### random

```cpp
// 生产：真随机播种
std::random_device rd;
std::seed_seq seq{rd(), rd(), rd(), rd()};
std::mt19937 eng(seq);

// 测试：固定种子，可复现
std::mt19937 eng(20250729u);

std::uniform_int_distribution<int> dice(1, 6);       // 闭区间 [1, 6]
std::uniform_real_distribution<double> unit(0, 1);   // 半开 [0, 1)
std::normal_distribution<double> gauss(0.0, 1.0);
std::shuffle(v.begin(), v.end(), eng);               // 取代 random_shuffle

// 禁忌
// rand() % n                        模偏 + 低位质量差 + 线程不安全
// 循环里构造 engine / distribution   每次同样的种子，或丢掉内部缓存
// 多线程共享 engine                  数据竞争，用 thread_local
// eng() % n / (int)(unit(eng) * n)   自己裁剪 = 把模偏请回来
```

### regex

```cpp
const std::regex re(R"((\d{4})-(\d{2})-(\d{2}))");   // 必须复用！构造慢一百倍量级
                                                      // 用 R"(...)" 免二次转义
std::regex_match(s, re);                              // 整串匹配 -> 校验
std::regex_search(s, m, re);                          // 找子串   -> 提取
std::regex_replace(s, re, "$3/$2/$1");                // 替换，$1 是反向引用

m[0]; m[1]; m.position(1); m.length(1); m.str(1);     // m[0] 是整体
std::sregex_iterator(b, e, re);                        // 遍历所有匹配
std::sregex_token_iterator(b, e, sep, -1);             // split！
// smatch 存迭代器，不能比被匹配的字符串活得久
```

| 陷阱 | 后果 |
|------|------|
| 循环里构造 `regex` | 慢一百倍量级（实测 80～135 倍） |
| 用 `regex_search` 做校验 | 子串匹配就通过，要加 `^$` |
| 嵌套量词 `(a+)+` | 灾难性回溯，30 个字符就卡死 |
| 长输入 + 回溯 | libstdc++ 递归实现，**爆栈崩溃** |
| 期待 Unicode | 不支持，按码元工作 |
| 热路径 / 不可信输入 | 换 RE2 / PCRE2 |

### 编译诊断

```bash
g++ -std=c++11 -Wall -Wextra ...                 # 基础
g++ -fsanitize=address,leak ...                  # 抓泄漏、悬垂（循环引用泄漏也能报）
g++ -fsanitize=undefined ...                     # 未定义行为
g++ -fsanitize=thread ...                        # shared_ptr 误用、共享 engine 的数据竞争
g++ -D_GLIBCXX_DEBUG ...                         # 容器的调试模式，抓迭代器失效
g++ -D_GLIBCXX_USE_CXX11_ABI=0 ...               # 对接旧 ABI 的库时（见 9.6）
valgrind --leak-check=full ./prog                # 循环引用泄漏的确认
```

---

## 参考

- 本仓库示例：[`cpp11_stdlib_demo.cpp`](./cpp11_stdlib_demo.cpp.html)
- cppreference：[Smart pointers](https://en.cppreference.com/w/cpp/memory) · [Containers](https://en.cppreference.com/w/cpp/container) · [std::tuple](https://en.cppreference.com/w/cpp/utility/tuple) · [Date and time](https://en.cppreference.com/w/cpp/chrono) · [Pseudo-random number generation](https://en.cppreference.com/w/cpp/numeric/random) · [Regular expressions](https://en.cppreference.com/w/cpp/regex)
- 相关教程（本仓库）：
  - [C++11 总览](./cpp11_overview.md)
  - [类型推导：auto、decltype、原始字符串字面量](./cpp11_type_deduction_tutorial.md)
  - [统一初始化与类的新特性](./cpp11_init_and_class_tutorial.md)
  - [移动语义与完美转发](./cpp11_move_semantics_tutorial.md) —— `unique_ptr` 与 `emplace` 的语言基础
  - [constexpr 与模板](./cpp11_constexpr_template_tutorial.md) —— `tuple` 与变参模板的实现基础
  - [并发](./cpp11_concurrency_tutorial.md) —— `shared_ptr` 的线程安全性、`chrono` 用于超时
  - [Lambda 表达式](../misc/lambda_tutorial.md) —— lambda vs `std::bind`
  - [用户自定义字面量](../misc/user_defined_literals_tutorial.md) —— 在 C++11 里自制 `_ms` 字面量
  - [内存对齐 alignof / alignas](../misc/alignof_alignas_tutorial.md) —— 控制块与 tuple 布局里的填充
