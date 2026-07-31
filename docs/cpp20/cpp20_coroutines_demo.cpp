// C++20 协程（Coroutines）示例
//
// 编译：g++ -std=c++20 -Wall -Wextra cpp20_coroutines_demo.cpp -o demo && ./demo
// 环境：g++ 13.3 / Ubuntu 24.04，零警告
//
// 配套文档：cpp20_coroutines_tutorial.md
//
// 说明：C++20 只提供了协程的「语言机制」，标准库里没有现成的 generator/task
//      （std::generator 要到 C++23）。所以下面这些类型都得自己写——这正是
//      C++20 协程上手门槛高的原因，也是本示例的重点。

#include <coroutine>
#include <exception>
#include <iostream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

static void title(const char* s) {
    std::cout << "\n========== " << s << " ==========\n";
}

// ============================================================
// 1. 生命周期追踪：把编译器插入的每个回调都打出来
// ============================================================
namespace part1 {

static int step = 0;
static void log(const std::string& s) {
    std::cout << "    [" << ++step << "] " << s << "\n";
}

struct Traced {
    struct promise_type {
        promise_type() { log("promise_type 构造"); }
        ~promise_type() { log("promise_type 析构"); }

        Traced get_return_object() {
            log("get_return_object()  <- 生成返回给调用者的对象");
            return Traced{std::coroutine_handle<promise_type>::from_promise(*this)};
        }

        std::suspend_always initial_suspend() noexcept {
            log("initial_suspend() -> suspend_always（协程体还没开始跑）");
            return {};
        }

        std::suspend_always final_suspend() noexcept {
            log("final_suspend() -> suspend_always（协程体已跑完，但帧还在）");
            return {};
        }

        std::suspend_always yield_value(int v) {
            value = v;
            log("yield_value(" + std::to_string(v) + ") 存值并挂起");
            return {};
        }

        void return_void() { log("return_void()"); }

        void unhandled_exception() {
            log("unhandled_exception()");
            std::terminate();
        }

        int value = 0;
    };

    using handle_t = std::coroutine_handle<promise_type>;
    handle_t h;

    explicit Traced(handle_t hh) : h(hh) {}
    Traced(const Traced&) = delete;
    Traced& operator=(const Traced&) = delete;
    ~Traced() {
        if (h) {
            log("~Traced() -> handle.destroy()");
            h.destroy();
        }
    }

    bool resume() {
        if (!h || h.done()) return false;
        log("调用方: handle.resume()");
        h.resume();
        return !h.done();
    }
    int value() const { return h.promise().value; }
};

static Traced counter() {
    log("  >>> 协程体开始执行");
    co_yield 1;
    log("  >>> 协程体从第一次挂起恢复");
    co_yield 2;
    log("  >>> 协程体从第二次挂起恢复，即将结束");
}

void run() {
    title("1. 协程生命周期追踪");
    std::cout << "  调用 counter() 之前，什么都还没发生\n";

    {
        Traced t = counter();
        std::cout << "  counter() 已返回，注意协程体一行都还没跑\n";

        while (t.resume()) {
            std::cout << "         -> 取到 yield 的值: " << t.value() << "\n";
        }
        std::cout << "  协程结束（h.done() == true），但帧还没销毁\n";
    }
    std::cout << "  离开作用域，Traced 析构 -> destroy() 释放协程帧\n";

    std::cout << "\n  顺序要点：\n";
    std::cout << "  - get_return_object() 在协程体执行之前就调用了\n";
    std::cout << "  - initial_suspend 返回 suspend_always 时，协程是「惰性」的\n";
    std::cout << "  - final_suspend 返回 suspend_always 时，帧不自动销毁，\n";
    std::cout << "    调用方才能安全地查询 done() 和读取最后的结果\n";
}

}  // namespace part1

// ============================================================
// 2. 一个能用的 Generator<T>（支持 range-for）
// ============================================================
namespace part2 {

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

        std::suspend_always yield_value(T v) {
            current = std::move(v);
            return {};
        }
        void return_void() {}
        void unhandled_exception() { error = std::current_exception(); }
    };

    using handle_t = std::coroutine_handle<promise_type>;

    explicit Generator(handle_t h) : h_(h) {}
    Generator(Generator&& o) noexcept : h_(std::exchange(o.h_, {})) {}
    Generator& operator=(Generator&& o) noexcept {
        if (this != &o) {
            if (h_) h_.destroy();
            h_ = std::exchange(o.h_, {});
        }
        return *this;
    }
    Generator(const Generator&) = delete;
    Generator& operator=(const Generator&) = delete;
    ~Generator() { if (h_) h_.destroy(); }

    // 输入迭代器：让 range-for 能用
    class iterator {
    public:
        iterator() = default;
        explicit iterator(handle_t h) : h_(h) { advance(); }

        const T& operator*() const { return h_.promise().current; }
        iterator& operator++() { advance(); return *this; }
        void operator++(int) { advance(); }

        bool operator==(std::default_sentinel_t) const { return !h_ || h_.done(); }

    private:
        void advance() {
            if (h_ && !h_.done()) {
                h_.resume();
                if (h_.done() && h_.promise().error) {
                    std::rethrow_exception(h_.promise().error);
                }
            }
        }
        handle_t h_{};
    };

    iterator begin() { return iterator{h_}; }
    std::default_sentinel_t end() { return {}; }

private:
    handle_t h_;
};

// 无穷序列：斐波那契
static Generator<long long> fibonacci() {
    long long a = 0, b = 1;
    while (true) {
        co_yield a;
        auto next = a + b;
        a = b;
        b = next;
    }
}

// 有限序列
static Generator<int> range(int begin, int end, int step = 1) {
    for (int i = begin; i < end; i += step) co_yield i;
}

// 生成器可以组合：把另一个生成器的输出再加工
static Generator<int> squares_of(Generator<int> src) {
    for (int v : src) co_yield v * v;
}

// 遍历二叉树 —— 递归结构的惰性遍历，这是生成器最闪光的场景
struct Node {
    int value;
    Node* left = nullptr;
    Node* right = nullptr;
};

static Generator<int> inorder(Node* n) {
    if (!n) co_return;
    for (int v : inorder(n->left)) co_yield v;
    co_yield n->value;
    for (int v : inorder(n->right)) co_yield v;
}

// 抛异常的生成器
static Generator<int> may_throw(bool do_throw) {
    co_yield 1;
    if (do_throw) throw std::runtime_error("生成器内部抛出的异常");
    co_yield 2;
}

void run() {
    title("2. Generator<T>：可惰性、可无穷、可组合");

    std::cout << "  斐波那契前 12 项（无穷生成器 + 手动截断）:";
    int n = 0;
    for (long long v : fibonacci()) {
        if (n++ >= 12) break;
        std::cout << ' ' << v;
    }
    std::cout << "\n";

    std::cout << "  range(0, 20, 3)                   :";
    for (int v : range(0, 20, 3)) std::cout << ' ' << v;
    std::cout << "\n";

    std::cout << "  squares_of(range(1, 7))           :";
    for (int v : squares_of(range(1, 7))) std::cout << ' ' << v;
    std::cout << "\n";

    // 中序遍历一棵树
    Node n1{1}, n3{3}, n2{2, &n1, &n3}, n5{5}, n7{7}, n6{6, &n5, &n7}, root{4, &n2, &n6};
    std::cout << "  二叉树中序遍历（递归生成器）      :";
    for (int v : inorder(&root)) std::cout << ' ' << v;
    std::cout << "\n";

    std::cout << "\n  注意最后这个：用普通函数写「惰性的中序遍历」需要手动维护一个栈，\n";
    std::cout << "  用回调又会失去「随时中断」的能力。协程让递归写法直接变成惰性的。\n";

    // 异常穿过协程边界
    std::cout << "\n  异常传播：";
    try {
        for (int v : may_throw(true)) std::cout << " 收到" << v;
        std::cout << " (不会到这)";
    } catch (const std::exception& e) {
        std::cout << " 捕获到 -> " << e.what() << "\n";
    }
    std::cout << "  协程体内的异常被 unhandled_exception() 存进 exception_ptr，\n";
    std::cout << "  在调用方 resume 时 rethrow，所以 try/catch 能跨协程边界工作。\n";
}

}  // namespace part2

// ============================================================
// 3. awaiter 协议：co_await 到底做了什么
// ============================================================
namespace part3 {

// 一个最小的 awaiter：三个函数就是全部协议
struct VerboseAwaiter {
    const char* name;
    bool ready;

    bool await_ready() const noexcept {
        std::cout << "      " << name << ".await_ready() -> "
                  << std::boolalpha << ready
                  << (ready ? "（不挂起，直接继续）" : "（要挂起）") << "\n";
        return ready;
    }

    void await_suspend(std::coroutine_handle<> h) const noexcept {
        std::cout << "      " << name << ".await_suspend() 被调用，"
                  << "这里可以把 handle 存起来交给别人\n";
        // 演示：立刻自己恢复。真实场景里会把 h 注册到 IO 完成回调 / 线程池。
        std::cout << "      " << name << ".await_suspend() 内立即 resume()\n";
        h.resume();
    }

    int await_resume() const noexcept {
        std::cout << "      " << name << ".await_resume() -> 返回 co_await 的结果值\n";
        return 42;
    }
};

struct Simple {
    struct promise_type {
        Simple get_return_object() {
            return Simple{std::coroutine_handle<promise_type>::from_promise(*this)};
        }
        std::suspend_never initial_suspend() noexcept { return {}; }
        std::suspend_always final_suspend() noexcept { return {}; }
        void return_void() {}
        void unhandled_exception() { std::terminate(); }
    };
    std::coroutine_handle<promise_type> h;
    explicit Simple(std::coroutine_handle<promise_type> hh) : h(hh) {}
    Simple(const Simple&) = delete;
    Simple& operator=(const Simple&) = delete;
    ~Simple() { if (h) h.destroy(); }
};

static Simple demo_awaits() {
    std::cout << "    协程体：即将 co_await 一个 ready=true 的 awaiter\n";
    int a = co_await VerboseAwaiter{"A", true};
    std::cout << "    协程体：拿到 a = " << a << "\n";

    std::cout << "    协程体：即将 co_await 一个 ready=false 的 awaiter\n";
    int b = co_await VerboseAwaiter{"B", false};
    std::cout << "    协程体：拿到 b = " << b << "\n";
}

void run() {
    title("3. awaiter 协议：co_await 的三个回调");

    std::cout << "  co_await expr 展开成大致：\n";
    std::cout << "    auto&& aw = <把 expr 变成 awaiter>;\n";
    std::cout << "    if (!aw.await_ready()) {        // 已经就绪就不用挂起\n";
    std::cout << "        <挂起协程，保存状态>;\n";
    std::cout << "        aw.await_suspend(handle);   // 把控制权交出去\n";
    std::cout << "        <返回到调用方或转移到别的协程>;\n";
    std::cout << "    }\n";
    std::cout << "    result = aw.await_resume();     // 恢复后取结果\n\n";

    Simple s = demo_awaits();
    (void)s;

    std::cout << "\n  await_suspend 的三种返回类型：\n";
    std::cout << "    void            : 挂起后把控制权还给调用方\n";
    std::cout << "    bool            : 返回 false 表示「算了不挂了」，立即继续执行\n";
    std::cout << "    coroutine_handle: 挂起当前协程，并立即恢复返回的那个协程\n";
    std::cout << "                      （对称转移 symmetric transfer，不增长调用栈）\n";
    std::cout << "\n  两个内置 awaiter：\n";
    std::cout << "    suspend_always : await_ready() 永远返回 false（一定挂起）\n";
    std::cout << "    suspend_never  : await_ready() 永远返回 true （从不挂起）\n";
}

}  // namespace part3

// ============================================================
// 4. Task<T>：可 co_await 的异步任务 + 对称转移
// ============================================================
namespace part4 {

template <typename T>
class Task {
public:
    struct promise_type {
        std::optional<T> result;
        std::exception_ptr error;
        // 谁在等我？我结束时要恢复他。
        std::coroutine_handle<> continuation;

        Task get_return_object() {
            return Task{std::coroutine_handle<promise_type>::from_promise(*this)};
        }

        // 惰性启动：创建 Task 时协程体不跑，被 co_await 时才跑
        std::suspend_always initial_suspend() noexcept { return {}; }

        // final_suspend 里做「对称转移」：直接跳到等待者，不经过调用栈
        struct FinalAwaiter {
            bool await_ready() const noexcept { return false; }

            std::coroutine_handle<> await_suspend(
                std::coroutine_handle<promise_type> h) noexcept {
                auto cont = h.promise().continuation;
                // 返回一个 handle，编译器会立刻恢复它；没有等待者就返回 noop
                return cont ? cont : std::noop_coroutine();
            }

            void await_resume() const noexcept {}
        };
        FinalAwaiter final_suspend() noexcept { return {}; }

        void return_value(T v) { result = std::move(v); }
        void unhandled_exception() { error = std::current_exception(); }
    };

    using handle_t = std::coroutine_handle<promise_type>;

    explicit Task(handle_t h) : h_(h) {}
    Task(Task&& o) noexcept : h_(std::exchange(o.h_, {})) {}
    Task(const Task&) = delete;
    Task& operator=(const Task&) = delete;
    ~Task() { if (h_) h_.destroy(); }

    // 让 Task 本身可以被 co_await
    bool await_ready() const noexcept { return !h_ || h_.done(); }

    std::coroutine_handle<> await_suspend(std::coroutine_handle<> awaiting) noexcept {
        h_.promise().continuation = awaiting;
        return h_;  // 对称转移：直接开始跑被等待的协程
    }

    T await_resume() {
        if (h_.promise().error) std::rethrow_exception(h_.promise().error);
        return std::move(*h_.promise().result);
    }

    // 供同步代码「驱动」这个任务
    T run_sync() {
        h_.resume();
        if (h_.promise().error) std::rethrow_exception(h_.promise().error);
        return std::move(*h_.promise().result);
    }

private:
    handle_t h_;
};

static Task<int> load_config() {
    std::cout << "    load_config 开始\n";
    co_return 100;
}

static Task<int> load_user_count() {
    std::cout << "    load_user_count 开始\n";
    co_return 7;
}

static Task<std::string> build_report() {
    std::cout << "    build_report 开始，准备 co_await 两个子任务\n";
    int cfg = co_await load_config();
    std::cout << "    build_report 拿到 config = " << cfg << "\n";
    int users = co_await load_user_count();
    std::cout << "    build_report 拿到 users = " << users << "\n";
    co_return "配置=" + std::to_string(cfg) + ", 用户数=" + std::to_string(users);
}

static Task<int> failing_task() {
    throw std::runtime_error("任务内部失败");
    co_return 0;  // 不可达，但需要它让函数成为协程
}

static Task<int> caller_of_failing() {
    try {
        int v = co_await failing_task();
        co_return v;
    } catch (const std::exception& e) {
        std::cout << "    在 co_await 处捕获: " << e.what() << "\n";
        co_return -1;
    }
}

void run() {
    title("4. Task<T>：可组合的异步任务");

    std::cout << "  创建 build_report() —— 惰性，此时协程体没跑:\n";
    Task<std::string> t = build_report();
    std::cout << "  调用 run_sync() 驱动它:\n";
    std::string report = t.run_sync();
    std::cout << "  最终结果: " << report << "\n";

    std::cout << "\n  异常穿过 co_await:\n";
    Task<int> ct = caller_of_failing();
    int code = ct.run_sync();   // 先求值，避免和下面的输出交错
    std::cout << "  返回值: " << code << "\n";

    std::cout << "\n  对称转移（symmetric transfer）为什么重要：\n";
    std::cout << "  await_suspend 返回 coroutine_handle 时，编译器不是「调用」它，\n";
    std::cout << "  而是尾调用式地跳过去。A 等 B、B 等 C……嵌套一万层也不会爆栈。\n";
    std::cout << "  如果在 await_suspend 里写 h.resume()，那就是真的函数调用，栈会一直涨。\n";
}

}  // namespace part4

// ============================================================
// 5. 陷阱
// ============================================================
namespace part5 {

using part2::Generator;

// 陷阱：协程参数是「按值拷贝进协程帧」的，但引用参数只拷贝引用本身
static Generator<int> takes_reference(const std::vector<int>& v) {
    for (int x : v) co_yield x;   // v 引用的对象必须活到协程结束
}

static Generator<int> takes_value(std::vector<int> v) {
    for (int x : v) co_yield x;   // v 被移动进协程帧，安全
}

void run() {
    title("5. 陷阱");

    std::cout << "  [陷阱 1] 协程的引用参数极易悬垂\n";
    std::cout << "    Generator<int> g = takes_reference({1,2,3});  // 临时 vector 立刻销毁 -> UB\n";
    {
        std::vector<int> keep{1, 2, 3};
        std::cout << "    正确：先有具名对象再传引用 ->";
        for (int x : takes_reference(keep)) std::cout << ' ' << x;
        std::cout << "\n";
    }
    {
        std::cout << "    更稳：参数按值传，容器被移动进协程帧 ->";
        for (int x : takes_value({4, 5, 6})) std::cout << ' ' << x;
        std::cout << "\n";
    }
    std::cout << "    原因：协程帧只保存参数的「副本」，引用参数复制的是引用，\n";
    std::cout << "    不会延长被引用对象的生命期。普通函数没这问题是因为它同步跑完就返回了。\n";

    std::cout << "\n  [陷阱 2] 协程帧在堆上分配\n";
    std::cout << "    每次调用协程通常伴随一次 operator new。编译器在能证明协程帧\n";
    std::cout << "    不逃逸时可以做 HALO 优化省掉它，但这不是标准保证的。\n";
    std::cout << "    热路径上高频创建协程要留意这笔开销。\n";

    std::cout << "\n  [陷阱 3] 忘记 destroy() 就是内存泄漏\n";
    std::cout << "    final_suspend 返回 suspend_always 时协程帧不会自动释放，\n";
    std::cout << "    必须由持有 handle 的 RAII 包装类在析构里 destroy()。\n";
    std::cout << "    返回 suspend_never 则帧自动销毁，但之后就不能再访问 promise 里的结果了。\n";

    std::cout << "\n  [陷阱 4] 协程函数不能是 constexpr / consteval / main / 构造/析构函数\n";
    std::cout << "    也不能有 return 语句（只能 co_return），返回类型不能是 auto 推导。\n";

    std::cout << "\n  [陷阱 5] C++20 标准库里没有任何现成的协程类型\n";
    std::cout << "    std::generator 是 C++23；task/when_all 之类连 C++23 都没有。\n";
    std::cout << "    C++20 里要么自己写（像本示例），要么用 cppcoro / libunifex / asio。\n";
}

}  // namespace part5

int main() {
    std::cout << "C++20 协程（Coroutines）示例\n";
    std::cout << "__cpp_impl_coroutine = " << __cpp_impl_coroutine << "\n";
    std::cout << "__cpp_lib_coroutine  = " << __cpp_lib_coroutine << "\n";

    part1::run();
    part2::run();
    part3::run();
    part4::run();
    part5::run();

    std::cout << "\n";
    return 0;
}
