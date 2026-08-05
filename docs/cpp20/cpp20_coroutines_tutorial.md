# C++20 协程（Coroutines）：可暂停的函数

> 协程是 "The Big Four" 里**最强大也最难上手**的一个。难点不在于概念——"函数可以暂停、之后再从原地继续"很好理解——而在于 C++20 只交付了**语言机制**，没有交付任何可用的类型。`std::generator` 要等到 C++23，`task` 至今仍在标准之外。所以想用协程，第一步是自己实现 `promise_type`。
> 配套代码：[`cpp20_coroutines_demo.cpp`](./cpp20_coroutines_demo.cpp.html)（已用 `g++ 13.3 -std=c++20 -Wall -Wextra` 验证通过，零警告；并通过 AddressSanitizer + UndefinedBehaviorSanitizer，无泄漏）

## 目录

- [1. 概述：协程解决什么问题](#1-概述协程解决什么问题)
- [2. 什么函数是协程](#2-什么函数是协程)
- [3. promise_type：编译器要求的那套回调](#3-promise_type编译器要求的那套回调)
- [4. 生命周期全程追踪](#4-生命周期全程追踪)
- [5. 写一个能用的 Generator](#5-写一个能用的-generator)
- [6. awaiter 协议与 co_await](#6-awaiter-协议与-co_await)
- [7. Task 与对称转移](#7-task-与对称转移)
- [8. 异常处理](#8-异常处理)
- [9. 陷阱](#9-陷阱)
- [10. 使用场景](#10-使用场景)
- [11. 代码示例](#11-代码示例)
- [12. 速查表](#12-速查表)

---

## 1. 概述：协程解决什么问题

**普通函数是"一次性"的**：调用它，它跑到 `return`，栈帧销毁，一切归零。想让一个函数"产出一个值，暂停，下次接着从这里跑"，C++17 只有三条路，都不好走：

**路一：手写状态机。** 把局部变量提升成成员变量，用一个 `state` 字段记录跑到哪了：

```cpp
class FibIterator {
    int a = 0, b = 1;        // 本该是局部变量
    int state = 0;           // 本该是"程序计数器"
public:
    int next() { /* switch (state) { case 0: ... } */ }
};
```

逻辑越复杂，状态机越难写、越难读。一个带嵌套循环和分支的算法，手工转成状态机基本等于重写。

**路二：回调。** 把"接着做什么"作为参数传进去。结果是回调地狱——三层异步操作嵌套，控制流被撕成碎片，错误处理更是灾难。

**路三：开线程。** 一个"暂停"就配一个线程，成本高得离谱（默认 8MB 栈 + 内核调度），而且引入了同步问题。

**协程给的是第一条路的效果、普通函数的写法。** 你照常写循环、写递归、写 `try/catch`，编译器帮你把它转成状态机：

```cpp
Generator<long long> fibonacci() {
    long long a = 0, b = 1;
    while (true) {
        co_yield a;              // 暂停，把 a 交出去；下次从这行继续
        auto next = a + b;
        a = b;
        b = next;
    }
}
```

这是个**无穷序列**，但它不占用无穷内存——只在你要下一个值的时候才算一步。

| 需求 | C++17 做法 | C++20 协程 |
|------|-----------|-----------|
| 惰性序列 | 手写迭代器 + 状态机 | `co_yield` |
| 无穷序列 | 基本不可行 | 天然支持 |
| 惰性的树遍历 | 手动维护显式栈 | 递归 + `co_yield` |
| 异步 IO | 回调嵌套 / `future.then` | `co_await`，写成同步的样子 |
| 暂停的成本 | 一个线程（约 8MB 栈） | 一个协程帧（几十到几百字节） |

---

## 2. 什么函数是协程

**规则很简单：函数体里出现 `co_await`、`co_yield`、`co_return` 三个关键字中的任意一个，这个函数就是协程。** 没有 `coroutine` 关键字，签名上也看不出来——只能看函数体。

这带来一个实际后果：**函数是不是协程，是实现细节**。改动函数体就可能让它变成/不再是协程，而声明保持不变。

三个关键字的分工：

| 关键字 | 作用 | 对应 promise 的回调 |
|--------|------|-------------------|
| `co_yield expr` | 产出一个值并暂停 | `yield_value(expr)` |
| `co_await expr` | 等待某件事，可能暂停 | awaiter 的三个函数 |
| `co_return expr` | 结束协程并给出最终结果 | `return_value(expr)` |
| `co_return;` | 结束协程，无返回值 | `return_void()` |

**协程不能是**：`constexpr` / `consteval` 函数、构造函数、析构函数、`main`。返回类型也**不能用 `auto` 推导**——编译器需要在分析函数体之前就知道返回类型（它要从中找 `promise_type`）。

协程里也**不能写 `return`**，只能 `co_return`。

---

## 3. promise_type：编译器要求的那套回调

### 3.1 编译器怎么找到它

写下 `Generator<int> f()` 时，编译器去找 `std::coroutine_traits<Generator<int>>::promise_type`。默认实现就是取 `Generator<int>::promise_type`。所以最常见的做法是把 `promise_type` 定义成返回类型的嵌套类型。

**"返回类型"和"协程的行为"是绑定的**——`Generator<T>` 之所以是生成器，完全是因为它的 `promise_type` 那样定义。同一段协程体配不同的返回类型，行为可以完全不同。

### 3.2 编译器把协程体改写成什么

一个协程体大致被改写成这样（简化版，但顺序是准确的）：

```cpp
{
    // 1. 在堆上分配协程帧，存放：promise、参数副本、局部变量、"跑到哪了"
    frame* f = new frame(...);

    // 2. 构造 promise 对象
    promise_type promise;

    // 3. 立刻生成要返回给调用者的对象（注意：协程体还没开始跑！）
    auto return_object = promise.get_return_object();

    // 4. 第一个挂起点
    co_await promise.initial_suspend();

    try {
        <这里才是你写的函数体>
    } catch (...) {
        promise.unhandled_exception();
    }

    // 5. 最后一个挂起点
    co_await promise.final_suspend();

    // 6. 销毁 promise、参数副本，释放协程帧
}
```

### 3.3 必须提供的六个成员

| 成员 | 何时调用 | 作用 |
|------|---------|------|
| `get_return_object()` | 协程体执行**之前** | 生成返回给调用者的那个对象 |
| `initial_suspend()` | 紧接其后 | 返回 awaiter，决定协程是**惰性**还是**急切**启动 |
| `final_suspend() noexcept` | 协程体结束后 | 返回 awaiter，决定协程帧**是否自动销毁** |
| `return_value(v)` 或 `return_void()` | `co_return` 时 | 二选一，不能都有 |
| `unhandled_exception()` | 协程体抛出异常时 | 通常存进 `exception_ptr` |
| `yield_value(v)` | `co_yield` 时 | 仅当需要支持 `co_yield` |

两个决定性的选择：

**`initial_suspend()` 返回 `suspend_always`** → 惰性：创建协程对象时函数体一行都不跑，等第一次 `resume()` 才开始。生成器和 Task 都该这样。
**返回 `suspend_never`** → 急切：创建时立刻跑到第一个挂起点。

**`final_suspend()` 返回 `suspend_always`** → 协程结束后帧**保留**，调用方可以查 `done()`、可以读 promise 里存的结果，但**必须手动 `destroy()`**。
**返回 `suspend_never`** → 帧自动销毁，但之后碰 handle 就是悬垂。

!!! warning "`final_suspend()` 必须标 `noexcept`"
    标准强制要求。它在协程结束的清理路径上，抛异常无处可去。

---

## 4. 生命周期全程追踪

示例第 1 节给 `promise_type` 的每个回调都加了日志。这是理解协程最直接的方式——下面是**真实运行输出**：

```text
  调用 counter() 之前，什么都还没发生
    [1] promise_type 构造
    [2] get_return_object()  <- 生成返回给调用者的对象
    [3] initial_suspend() -> suspend_always（协程体还没开始跑）
  counter() 已返回，注意协程体一行都还没跑
    [4] 调用方: handle.resume()
    [5]   >>> 协程体开始执行
    [6] yield_value(1) 存值并挂起
         -> 取到 yield 的值: 1
    [7] 调用方: handle.resume()
    [8]   >>> 协程体从第一次挂起恢复
    [9] yield_value(2) 存值并挂起
         -> 取到 yield 的值: 2
    [10] 调用方: handle.resume()
    [11]   >>> 协程体从第二次挂起恢复，即将结束
    [12] return_void()
    [13] final_suspend() -> suspend_always（协程体已跑完，但帧还在）
  协程结束（h.done() == true），但帧还没销毁
    [14] ~Traced() -> handle.destroy()
    [15] promise_type 析构
```

几个容易搞反的点：

- **[2] 在 [5] 之前**：`get_return_object()` 在协程体的第一行代码之前就调用了。所以它不可能拿到协程体的任何计算结果——它只能返回一个"把手"。
- **[3] 之后控制权就回到调用方了**：`initial_suspend` 返回 `suspend_always`，协程在这里挂起，`counter()` 这个调用返回。
- **[13] 之后 `done()` 才为 true**：`final_suspend` 挂起了，但帧还活着。这就是为什么调用方能在协程结束后还读到 promise 里的值。
- **[14] 必须由你来做**：`destroy()` 不会自己发生。这是内存泄漏的主要来源，所以 handle 一定要用 RAII 类包起来。

---

## 5. 写一个能用的 Generator

C++20 没有 `std::generator`（那是 C++23），所以要自己写。核心是给它一个迭代器，好让 range-for 能用：

```cpp
template <typename T>
class Generator {
public:
    struct promise_type {
        T current;
        std::exception_ptr error;

        Generator get_return_object() {
            return Generator{std::coroutine_handle<promise_type>::from_promise(*this)};
        }
        std::suspend_always initial_suspend() noexcept { return {}; }
        std::suspend_always final_suspend() noexcept { return {}; }
        std::suspend_always yield_value(T v) { current = std::move(v); return {}; }
        void return_void() {}
        void unhandled_exception() { error = std::current_exception(); }
    };

    class iterator {
        void advance() {
            if (h_ && !h_.done()) {
                h_.resume();
                if (h_.done() && h_.promise().error)
                    std::rethrow_exception(h_.promise().error);
            }
        }
    public:
        const T& operator*() const { return h_.promise().current; }
        iterator& operator++() { advance(); return *this; }
        bool operator==(std::default_sentinel_t) const { return !h_ || h_.done(); }
    };

    iterator begin() { return iterator{h_}; }
    std::default_sentinel_t end() { return {}; }
    ~Generator() { if (h_) h_.destroy(); }   // RAII，别忘了
};
```

两个设计细节值得注意：

**用 `std::default_sentinel_t` 当 `end()`。** 生成器没有"末尾迭代器"这个概念——是否结束取决于 `h_.done()`。C++20 允许 `begin()` 和 `end()` 返回不同类型（这正是范围库的哨位机制），于是 `end()` 返回一个空标记类型，比较时去问 `done()`。

**移动构造要用 `std::exchange` 清空源的 handle**，否则源和目标析构时会 `destroy()` 同一个帧——双重释放。

实测效果（示例第 2 节）：

```text
  斐波那契前 12 项（无穷生成器 + 手动截断）: 0 1 1 2 3 5 8 13 21 34 55 89
  range(0, 20, 3)                   : 0 3 6 9 12 15 18
  squares_of(range(1, 7))           : 1 4 9 16 25 36
  二叉树中序遍历（递归生成器）      : 1 2 3 4 5 6 7
```

**最后一行是协程真正的杀手锏。** 惰性的中序遍历，写法就是最朴素的递归：

```cpp
Generator<int> inorder(Node* n) {
    if (!n) co_return;
    for (int v : inorder(n->left)) co_yield v;
    co_yield n->value;
    for (int v : inorder(n->right)) co_yield v;
}
```

用 C++17 实现同样"可随时中断、不预先算完"的遍历，得手工维护一个显式栈，代码量翻几倍且容易写错。

!!! note "递归生成器的性能代价"
    上面这个写法每层递归都会创建一个协程帧，且值要逐层 `co_yield` 传递上来，是 O(深度) 的转发开销。C++23 的 `std::generator` 提供了 `co_yield std::ranges::elements_of(...)` 来优化这种嵌套委托。C++20 手写版本没有这个优化。

---

## 6. awaiter 协议与 co_await

### 6.1 三个回调

`co_await expr` 中的 `expr` 要能变成一个 **awaiter**，awaiter 需要三个成员：

```cpp
struct Awaiter {
    bool await_ready();                          // 已经就绪？就绪就不挂起
    void await_suspend(std::coroutine_handle<> h);  // 挂起时调用，把 h 交出去
    T    await_resume();                          // 恢复后调用，返回值就是 co_await 的结果
};
```

`co_await expr` 展开成大致：

```cpp
auto&& aw = <把 expr 变成 awaiter>;
if (!aw.await_ready()) {
    <挂起协程，把状态存进协程帧>;
    aw.await_suspend(handle);      // 控制权交出去
    <返回到调用方，或转移到别的协程>;
}
result = aw.await_resume();        // 恢复后从这里继续
```

实测两种情况（示例第 3 节）：

```text
    协程体：即将 co_await 一个 ready=true 的 awaiter
      A.await_ready() -> true（不挂起，直接继续）
      A.await_resume() -> 返回 co_await 的结果值
    协程体：拿到 a = 42
    协程体：即将 co_await 一个 ready=false 的 awaiter
      B.await_ready() -> false（要挂起）
      B.await_suspend() 被调用，这里可以把 handle 存起来交给别人
      B.await_resume() -> 返回 co_await 的结果值
    协程体：拿到 b = 42
```

`await_ready()` 返回 `true` 时 `await_suspend` **根本不会被调用**。这是个重要的优化点：异步操作如果已经有结果了（比如数据已在缓冲区），就不必付出挂起/恢复的代价。

### 6.2 `await_suspend` 的三种返回类型

| 返回类型 | 行为 |
|---------|------|
| `void` | 挂起，控制权还给**调用方**（谁 resume 的这个协程，就回到谁那儿） |
| `bool` | 返回 `false` 表示"不用挂了"，立即继续执行当前协程 |
| `std::coroutine_handle<>` | 挂起当前协程，**立即恢复返回的那个协程**——对称转移 |

第三种是实现高效异步的关键，见下一节。

### 6.3 两个内置 awaiter

```cpp
std::suspend_always   // await_ready() 永远 false —— 一定挂起
std::suspend_never    // await_ready() 永远 true  —— 从不挂起
```

`initial_suspend` / `final_suspend` 返回的就是这两个之一（或自定义的）。

### 6.4 让自己的类型可 `co_await`

有三条途径，编译器按顺序尝试：

1. promise 有 `await_transform(expr)` → 用它的返回值
2. `expr` 有 `operator co_await()` → 用它的返回值
3. `expr` 本身就满足 awaiter 协议 → 直接用

`await_transform` 很有用：它让 promise 能**拦截所有 `co_await`**，比如给协程注入调度器上下文，或者禁止 `co_await` 某些类型（定义成 `= delete`）。

---

## 7. Task 与对称转移

### 7.1 Task 要解决的问题

生成器是"协程产出值给调用方"。Task 是反过来的："协程 A 等待协程 B 完成"。关键是 B 结束时要**唤醒 A**。

做法是在 promise 里存一个"续体（continuation）"——谁在等我：

```cpp
struct promise_type {
    std::optional<T> result;
    std::exception_ptr error;
    std::coroutine_handle<> continuation;   // 等我的那个协程
    // ...
};
```

Task 自己实现 awaiter 协议，好让别人 `co_await` 它：

```cpp
bool await_ready() const noexcept { return !h_ || h_.done(); }

std::coroutine_handle<> await_suspend(std::coroutine_handle<> awaiting) noexcept {
    h_.promise().continuation = awaiting;   // 记下谁在等
    return h_;                              // 对称转移：立刻开始跑我自己
}

T await_resume() {
    if (h_.promise().error) std::rethrow_exception(h_.promise().error);
    return std::move(*h_.promise().result);
}
```

然后在 `final_suspend` 里跳回等待者：

```cpp
struct FinalAwaiter {
    bool await_ready() const noexcept { return false; }
    std::coroutine_handle<> await_suspend(std::coroutine_handle<promise_type> h) noexcept {
        auto cont = h.promise().continuation;
        return cont ? cont : std::noop_coroutine();
    }
    void await_resume() const noexcept {}
};
FinalAwaiter final_suspend() noexcept { return {}; }
```

实测（示例第 4 节）：

```text
  创建 build_report() —— 惰性，此时协程体没跑:
  调用 run_sync() 驱动它:
    build_report 开始，准备 co_await 两个子任务
    load_config 开始
    build_report 拿到 config = 100
    load_user_count 开始
    build_report 拿到 users = 7
  最终结果: 配置=100, 用户数=7
```

注意这段代码**读起来完全是同步的**：

```cpp
Task<std::string> build_report() {
    int cfg   = co_await load_config();
    int users = co_await load_user_count();
    co_return "配置=" + std::to_string(cfg) + ", 用户数=" + std::to_string(users);
}
```

换成回调风格，这就是两层嵌套加两处错误处理。

### 7.2 对称转移为什么重要

`await_suspend` 返回 `coroutine_handle` 时，编译器执行的是**尾调用式的跳转**，不是普通函数调用——当前协程的栈帧先释放，再跳到目标协程。

如果改成在 `await_suspend` 里写 `h.resume()`，那是一次真正的函数调用，会在栈上压一层。A 等 B、B 等 C、C 等 D……嵌套一万层就是一万层栈帧，**栈溢出**。

`std::noop_coroutine()` 是配套设施：它返回一个"什么都不做"的协程句柄，用于"没有等待者"的情况。因为 `await_suspend` 的返回类型是 `coroutine_handle<>`，不能返回"空"，所以需要这么个占位符来表示"跳回到调用方"。

---

## 8. 异常处理

协程体抛出的异常会被编译器插入的 `try/catch` 捕获，转交给 `promise.unhandled_exception()`。标准做法是存起来，在调用方取结果时重新抛出：

```cpp
void unhandled_exception() { error = std::current_exception(); }

// 取结果时
T await_resume() {
    if (error) std::rethrow_exception(error);
    return std::move(*result);
}
```

这样 `try/catch` 就能**跨协程边界**工作。实测（示例第 2、4 节）：

```text
  异常传播： 收到1 捕获到 -> 生成器内部抛出的异常

  异常穿过 co_await:
    在 co_await 处捕获: 任务内部失败
  返回值: -1
```

第二个例子里，`failing_task()` 内部抛出的异常，在**等待它的那个协程**的 `co_await` 处被 `catch` 住了：

```cpp
Task<int> caller_of_failing() {
    try {
        int v = co_await failing_task();
        co_return v;
    } catch (const std::exception& e) {
        co_return -1;
    }
}
```

这是协程相对回调的一大优势：回调风格里异常没法穿过异步边界，只能靠错误码或者 `error_code` 参数层层传递。

!!! warning "`unhandled_exception()` 里不要再抛"
    如果它自己抛出异常，程序直接 `std::terminate()`。存进 `exception_ptr` 是唯一稳妥的做法。

---

## 9. 陷阱

### 9.1 引用参数极易悬垂（最常见的坑）

```cpp
Generator<int> takes_reference(const std::vector<int>& v) {
    for (int x : v) co_yield x;
}

auto g = takes_reference({1, 2, 3});   // 未定义行为！
```

**协程帧保存的是参数的副本。引用参数复制的是"引用"本身，不是被引用的对象。** 那个临时 `vector` 在 `takes_reference({1,2,3})` 这条完整表达式结束时就销毁了，而协程要到之后才真正开始跑。

普通函数没这个问题，是因为它同步跑完就返回了，临时量的生命期覆盖了整个调用。协程会"活过"创建它的那条语句，所以规则变了。

两个解法：

```cpp
std::vector<int> keep{1, 2, 3};
auto g1 = takes_reference(keep);        // 具名对象，活得够久

Generator<int> takes_value(std::vector<int> v);   // 按值传参
auto g2 = takes_value({4, 5, 6});       // 容器被移动进协程帧，安全
```

**建议：协程一律按值接收参数**，除非你能确证被引用对象的生命期覆盖整个协程。这条规则同样适用于 lambda 协程的捕获——按引用捕获同样危险。

### 9.2 协程帧在堆上分配

每次调用协程通常伴随一次 `operator new`。编译器在能证明协程帧不逃逸时可以做 HALO（Heap Allocation eLision Optimization）优化省掉它，但**这不是标准保证的**，依赖优化等级和具体场景。

热路径上高频创建协程要留意这笔开销。promise 可以重载 `operator new` / `operator delete` 来接管分配（比如用内存池）。

### 9.3 忘记 `destroy()` 就是泄漏

`final_suspend` 返回 `suspend_always` 时，协程帧不会自动释放。**必须由 RAII 包装类在析构里调 `destroy()`**，并且移动构造/赋值时要用 `std::exchange` 清空源的 handle，否则双重释放。

反过来，返回 `suspend_never` 时帧自动销毁，但之后就不能再访问 promise 里的结果了——对生成器和 Task 都不合适。

### 9.4 各种语法限制

- 协程不能是 `constexpr`、`consteval`、构造函数、析构函数、`main`
- 不能写 `return`，只能 `co_return`
- 返回类型不能是 `auto`（编译器需要先知道返回类型才能找 `promise_type`）
- 可变参数函数（C 风格 `...`）不能是协程

### 9.5 C++20 标准库里什么协程类型都没有

这是最现实的障碍。`std::generator` 是 **C++23**（GCC 14 起支持）；`task`、`when_all`、`sync_wait` 这类东西**连 C++23 都没有**，还在 executors 提案里排队。

C++20 里用协程的三个选择：

1. 自己写（像本示例这样，几十行能跑起来，但要处理好各种边界情况）
2. 用第三方库：[cppcoro](https://github.com/lewissbaker/cppcoro)、[libunifex](https://github.com/facebookexperimental/libunifex)
3. 用已经集成了协程的框架：Boost.Asio（`co_spawn` + `use_awaitable`）、Folly、Seastar

生产环境优先选 2 或 3。自己写适合学习和简单场景。

---

## 10. 使用场景

### 10.1 惰性序列与无穷序列

生成器最直接的用途。尤其适合：

- **数据量大或未知**：逐行读文件、分页拉取 API、解析流式协议
- **只需要前几个结果**：搜索到第一个匹配就停
- **无穷序列**：斐波那契、素数筛、随机数流

### 10.2 递归数据结构的惰性遍历

树、图、嵌套 JSON 的遍历。协程让你用最自然的递归写法，得到可中断、不预先展开全部结果的遍历器。

### 10.3 异步 IO：把回调写成同步的样子

这是协程在工业界的主战场。对比：

```cpp
// 回调风格
read_file(path, [](auto data) {
    parse(data, [](auto obj) {
        save(obj, [](auto ok) { /* 三层了，错误处理呢？ */ });
    });
});

// 协程风格
Task<void> process(std::string path) {
    auto data = co_await read_file(path);
    auto obj  = co_await parse(data);
    co_await save(obj);
}
```

后者能用 `try/catch`、能用 `for` 循环、能用 RAII——控制流完整保留。

### 10.4 状态机

协议解析、游戏 AI、UI 交互流程这类天然的状态机，用协程写就是一个带 `co_await` 的顺序函数：

```cpp
Task<void> handshake() {
    co_await send(hello);
    auto resp = co_await recv();
    if (!verify(resp)) co_return;
    co_await send(auth);
    // ……状态转移就是代码的先后顺序
}
```

### 10.5 什么时候**不**该用

- **CPU 密集的并行计算**：协程是并发不是并行，不会用上多核。用线程池或并行算法。
- **简单的一次性变换**：用范围库的视图，比协程轻得多。
- **团队还不熟悉**：协程的调试体验（栈回溯、生命期问题）显著差于普通函数，引入前要有心理准备。

---

## 11. 代码示例

完整可运行代码见 [`cpp20_coroutines_demo.cpp`](./cpp20_coroutines_demo.cpp.html)：

```bash
g++ -std=c++20 -Wall -Wextra cpp20_coroutines_demo.cpp -o demo && ./demo

# 协程容易有隐蔽的生命期错误，建议也跑一遍 sanitizer
g++ -std=c++20 -Wall -Wextra -fsanitize=address,undefined -g \
    cpp20_coroutines_demo.cpp -o demo_san && ./demo_san
```

示例包含 5 个小节：生命周期全程追踪（每个 promise 回调都打日志）、完整的 `Generator<T>`（无穷序列/组合/递归树遍历/异常）、awaiter 协议实测、`Task<T>` 与对称转移、五个陷阱。

---

## 12. 速查表

**最小 promise_type 骨架**

```cpp
struct promise_type {
    X get_return_object() {
        return X{std::coroutine_handle<promise_type>::from_promise(*this)};
    }
    std::suspend_always initial_suspend() noexcept { return {}; }  // 惰性
    std::suspend_always final_suspend()   noexcept { return {}; }  // 手动 destroy
    void return_void();                     // 或 return_value(T)
    void unhandled_exception() { error = std::current_exception(); }
    std::suspend_always yield_value(T v);   // 需要 co_yield 时才要
};
```

**两个关键选择**

| 回调 | `suspend_always` | `suspend_never` |
|------|-----------------|----------------|
| `initial_suspend` | 惰性启动（生成器/Task 用这个） | 急切启动，创建即执行 |
| `final_suspend` | 帧保留，可读结果，须手动 `destroy()` | 帧自动销毁，之后不可访问 |

**awaiter 协议**

```cpp
bool await_ready();                              // true 则跳过挂起
? await_suspend(std::coroutine_handle<> h);      // void / bool / coroutine_handle<>
T await_resume();                                // co_await 表达式的值
```

**coroutine_handle 常用操作**

```cpp
h.resume();  h();          // 恢复
h.done()                   // 是否已到 final_suspend
h.destroy()                // 销毁协程帧
h.promise()                // 访问 promise 对象（需要 coroutine_handle<P>）
std::coroutine_handle<P>::from_promise(p)
std::noop_coroutine()      // 什么都不做的句柄，用于对称转移的终点
```

**陷阱对照**

| 症状 | 原因 | 对策 |
|------|------|------|
| 随机崩溃 / ASan 报 use-after-free | 引用参数悬垂 | 协程参数按值传 |
| 内存持续增长 | 忘了 `destroy()` | RAII 包装 handle |
| 双重释放 | 移动后源 handle 未清空 | 移动时 `std::exchange(o.h_, {})` |
| 深层嵌套 `co_await` 爆栈 | `await_suspend` 里用了 `resume()` | 改为返回 `coroutine_handle` 做对称转移 |
| 编译报 "no member named promise_type" | 返回类型里没定义 | 加嵌套 `promise_type` 或特化 `coroutine_traits` |
| 编译报 "return 语句不能出现在协程中" | 写了 `return` | 改成 `co_return` |
| 协程体没执行 | `initial_suspend` 是 `suspend_always` | 需要显式 `resume()` 驱动 |

**与其他 C++20 特性的关系**

- 协程的 `promise_type` 可以用[概念](./cpp20_concepts_tutorial.md)约束，得到更好的报错
- 生成器和[范围库](./cpp20_ranges_tutorial.md)是互补的：视图适合"对已有数据做变换"，生成器适合"按需产出数据"
- C++23 的 `std::generator` 直接满足 `std::ranges::view`，两者会合流
