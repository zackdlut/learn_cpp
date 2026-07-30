// C++11 内存模型与并发 配套示例
// 编译：g++ -std=c++11 -Wall -Wextra -pthread cpp11_concurrency_demo.cpp
//           -o /tmp/cpp11_concurrency_demo
// 运行：/tmp/cpp11_concurrency_demo
//
// 说明：
//   - 本文件只使用 C++11 特性，不使用 C++14/17/20 的任何设施
//   - 所有等待都有明确的退出条件，不存在死锁 / 永久阻塞（死锁只在注释与文档里讨论）
//   - 多线程输出用 g_print_mutex 串行化，保证每行完整不交错
//   - 结果不确定的地方都标注了「（每次运行可能不同）」

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <exception>
#include <functional>
#include <future>
#include <iostream>
#include <memory>
#include <mutex>
#include <queue>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

// ---------------------------------------------------------------------------
// 公共工具：串行化打印 + 计时
// ---------------------------------------------------------------------------
namespace util
{

std::mutex g_print_mutex;

// 一次加锁写完一整行，避免多线程 << 交错成乱码
void say(const std::string& line)
{
    std::lock_guard<std::mutex> lk(g_print_mutex);
    std::cout << line << '\n';
}

typedef std::chrono::steady_clock clock_type;

long long ms_since(const clock_type::time_point& start)
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(clock_type::now() - start)
        .count();
}

// C++11 没有 std::to_string 的通用版本问题，但用 ostringstream 拼接更灵活
template <typename T>
std::string str(const T& v)
{
    std::ostringstream oss;
    oss << v;
    return oss.str();
}

}  // namespace util

// ---------------------------------------------------------------------------
// 1. 内存模型与数据竞争：非原子 ++ 会丢更新，atomic 不会
// ---------------------------------------------------------------------------
namespace demo1_memory_model
{

const int kThreads = 4;
const int kPerThread = 200000;

// 有数据竞争的计数器：多个线程同时对同一个 int 做 ++
// ++ 展开成「读 - 加 - 写」三步，两个线程可能读到同一个旧值，于是一次更新被覆盖
int g_plain = 0;

// volatile 只保证「每次都真的去内存读写、不被优化掉」，
// 它既不提供原子性也不提供顺序保证，所以同样会丢更新
volatile int g_volatile = 0;

std::atomic<int> g_atomic(0);

void bump_plain()
{
    for (int i = 0; i < kPerThread; ++i)
    {
        ++g_plain;
    }
}

void bump_volatile()
{
    for (int i = 0; i < kPerThread; ++i)
    {
        g_volatile = g_volatile + 1;
    }
}

void bump_atomic()
{
    for (int i = 0; i < kPerThread; ++i)
    {
        // 计数器只关心「不丢更新」，不需要给别的数据建立顺序，用 relaxed 最快
        g_atomic.fetch_add(1, std::memory_order_relaxed);
    }
}

void run_group(void (*fn)())
{
    std::vector<std::thread> ts;
    for (int i = 0; i < kThreads; ++i)
    {
        ts.push_back(std::thread(fn));
    }
    for (std::size_t i = 0; i < ts.size(); ++i)
    {
        ts[i].join();
    }
}

void run()
{
    std::cout << "--- 1. 内存模型与数据竞争 ---\n";

    const int expected = kThreads * kPerThread;

    run_group(&bump_plain);
    run_group(&bump_volatile);
    run_group(&bump_atomic);

    std::cout << "期望结果            = " << expected << '\n';
    std::cout << "int      ++         = " << g_plain << "\t（数据竞争 = UB，每次运行可能不同）\n";
    std::cout << "volatile ++         = " << g_volatile
              << "\t（volatile 不是同步工具，照样丢更新，每次运行可能不同）\n";
    std::cout << "atomic<int> fetch_add = " << g_atomic.load() << "\t（永远等于期望值）\n";

    // 演示 relaxed 的另一个正确用途：停止标志的轮询
    // 这里不需要 acquire/release，因为我们只关心这一个 bool 本身，
    // 不需要用它来「发布」其它数据
    std::atomic<bool> stop(false);
    std::atomic<long long> spins(0);
    std::thread worker([&stop, &spins] {
        while (!stop.load(std::memory_order_relaxed))
        {
            spins.fetch_add(1, std::memory_order_relaxed);
            std::this_thread::yield();
        }
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    stop.store(true, std::memory_order_relaxed);
    worker.join();
    std::cout << "relaxed 停止标志：worker 轮询 " << spins.load()
              << " 次后退出（每次运行可能不同）\n";
}

}  // namespace demo1_memory_model

// ---------------------------------------------------------------------------
// 2. std::atomic：lock-free 情况、release-acquire 配对、CAS 循环
// ---------------------------------------------------------------------------
namespace demo2_atomic
{

struct Pair8
{
    int a;
    int b;
};

struct Quad16
{
    long long a;
    long long b;
};

struct Big24
{
    double x;
    double y;
    double z;
};

// release-acquire 配对的经典用法：用一个 atomic<bool> 发布一整块普通数据
// data 是普通 int 数组，没有任何原子性，但因为
//   写线程：写 data  →  ready.store(true, release)
//   读线程：ready.load(acquire) == true  →  读 data
// 构成 synchronizes-with，从而 happens-before，所以读线程一定看到完整的 data
int g_payload[4] = {0, 0, 0, 0};
std::atomic<bool> g_ready(false);

void producer()
{
    g_payload[0] = 11;
    g_payload[1] = 22;
    g_payload[2] = 33;
    g_payload[3] = 44;
    g_ready.store(true, std::memory_order_release);  // 之前所有写在此处「发布」
}

void consumer(int* out_sum)
{
    // 自旋等待，有明确退出条件：producer 必定会把 ready 置为 true
    while (!g_ready.load(std::memory_order_acquire))
    {
        std::this_thread::yield();
    }
    // 到这里可以安全读 g_payload：acquire 之后的读能看到 release 之前的所有写
    *out_sum = g_payload[0] + g_payload[1] + g_payload[2] + g_payload[3];
}

// 用 CAS 循环实现 atomic 没有直接提供的操作：fetch_max
// compare_exchange_weak 允许「虚假失败」（spurious failure），
// 所以必须写在 while 循环里；失败时 expected 会被自动更新为当前值
void fetch_max(std::atomic<int>& target, int value)
{
    int expected = target.load(std::memory_order_relaxed);
    while (expected < value
           && !target.compare_exchange_weak(expected, value, std::memory_order_acq_rel,
                                            std::memory_order_relaxed))
    {
        // 循环体为空：失败时 expected 已被 CAS 写成最新值，直接重试
    }
}

void run()
{
    std::cout << "\n--- 2. std::atomic 与 memory_order ---\n";

    std::atomic<char> ac(0);
    std::atomic<int> ai(0);
    std::atomic<long long> all(0);
    std::atomic<double> ad(0);
    std::atomic<void*> ap(0);
    std::atomic<Pair8> a8;
    std::atomic<Quad16> a16;
    std::atomic<Big24> a24;

    std::cout << "sizeof / is_lock_free（x86-64, g++ 13）：\n";
    std::cout << "  atomic<char>      size=" << sizeof(ac) << "  lock_free=" << ac.is_lock_free()
              << '\n';
    std::cout << "  atomic<int>       size=" << sizeof(ai) << "  lock_free=" << ai.is_lock_free()
              << '\n';
    std::cout << "  atomic<long long> size=" << sizeof(all) << "  lock_free=" << all.is_lock_free()
              << '\n';
    std::cout << "  atomic<double>    size=" << sizeof(ad) << "  lock_free=" << ad.is_lock_free()
              << '\n';
    std::cout << "  atomic<void*>     size=" << sizeof(ap) << "  lock_free=" << ap.is_lock_free()
              << '\n';
    std::cout << "  atomic<Pair8>     size=" << sizeof(a8) << "  lock_free=" << a8.is_lock_free()
              << "  （8 字节的平凡可复制类型仍是 lock-free）\n";
    // 下面两个类型不调用 is_lock_free()：16/24 字节时 GCC 无法在编译期折叠这个查询，
    // 会退化成对 libatomic 的 __atomic_is_lock_free 调用，需要额外 -latomic 才能链接。
    // 这本身就说明了「它们不是 lock-free」。
    std::cout << "  atomic<Quad16>    size=" << sizeof(a16) << "  align=" << alignof(Quad16)
              << "  （16 字节要 cmpxchg16b，默认未开启 → 非 lock-free）\n";
    std::cout << "  atomic<Big24>     size=" << sizeof(a24) << "  align=" << alignof(Big24)
              << "  （24 字节 → 退化成加锁实现，锁在 libstdc++ 的全局锁表里，对象本身不变大）\n";

    // release-acquire 传递普通数据
    int sum = -1;
    std::thread t_cons(&consumer, &sum);
    std::thread t_prod(&producer);
    t_prod.join();
    t_cons.join();
    std::cout << "release-acquire 发布数组：consumer 读到的和 = " << sum
              << "（恒为 110，非原子数据也安全）\n";

    // CAS 循环：4 个线程并发提交候选值，结果恒为最大值
    std::atomic<int> peak(0);
    int candidates[8] = {17, 3, 42, 9, 42, 5, 31, 12};
    std::vector<std::thread> ts;
    for (int i = 0; i < 4; ++i)
    {
        ts.push_back(std::thread([&peak, &candidates, i] {
            fetch_max(peak, candidates[i * 2]);
            fetch_max(peak, candidates[i * 2 + 1]);
        }));
    }
    for (std::size_t i = 0; i < ts.size(); ++i)
    {
        ts[i].join();
    }
    std::cout << "CAS 循环实现的 fetch_max 结果 = " << peak.load() << "（恒为 42）\n";

    // RMW 操作一览：返回的都是「操作前」的旧值
    std::atomic<int> rmw(10);
    std::cout << "fetch_add(5) 返回旧值 " << rmw.fetch_add(5) << "，现在 = " << rmw.load() << '\n';
    std::cout << "fetch_sub(3) 返回旧值 " << rmw.fetch_sub(3) << "，现在 = " << rmw.load() << '\n';
    std::cout << "exchange(99)  返回旧值 " << rmw.exchange(99) << "，现在 = " << rmw.load() << '\n';

    int expect = 99;
    bool ok = rmw.compare_exchange_strong(expect, 100);
    std::cout << "CAS(99 -> 100) 成功=" << ok << "，现在 = " << rmw.load() << '\n';
    expect = 99;  // 故意给错的期望值
    ok = rmw.compare_exchange_strong(expect, 200);
    std::cout << "CAS(99 -> 200) 成功=" << ok << "，expect 被改写为实际值 " << expect << '\n';

    // atomic_thread_fence：不绑定到某个具体变量的独立屏障
    // 下面两段等价：release store  ==  relaxed store 前面加 release fence
    std::atomic<int> flag(0);
    g_payload[0] = 55;
    std::atomic_thread_fence(std::memory_order_release);
    flag.store(1, std::memory_order_relaxed);
    std::cout << "atomic_thread_fence(release) + relaxed store 等价于 release store，flag = "
              << flag.load() << '\n';
}

}  // namespace demo2_atomic

// ---------------------------------------------------------------------------
// 3. atomic_flag 自旋锁
// ---------------------------------------------------------------------------
namespace demo3_spinlock
{

// std::atomic_flag 是标准保证「一定 lock-free」的唯一类型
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
        // 必须用 acquire：保证「进入临界区之后的读」不会被重排到加锁之前
        while (flag_.test_and_set(std::memory_order_acquire))
        {
            // 提示 CPU 这是自旋等待，减少流水线惩罚与功耗。
            // C++11 没有标准的 pause，退而用 yield 把 CPU 让给持锁线程
            std::this_thread::yield();
        }
    }

    void unlock()
    {
        // 必须用 release：保证「临界区内的写」在别人拿到锁之前全部可见
        flag_.clear(std::memory_order_release);
    }

private:
    std::atomic_flag flag_;

    SpinLock(const SpinLock&);
    SpinLock& operator=(const SpinLock&);
};

void run()
{
    std::cout << "\n--- 3. atomic_flag 自旋锁 ---\n";

    SpinLock spin;
    long long shared = 0;  // 普通变量：靠自旋锁保护
    const int kThreads = 4;
    const int kPerThread = 50000;

    std::vector<std::thread> ts;
    for (int i = 0; i < kThreads; ++i)
    {
        ts.push_back(std::thread([&spin, &shared] {
            for (int k = 0; k < kPerThread; ++k)
            {
                // lock_guard 只要求类型有 lock()/unlock()，自定义锁也能用
                std::lock_guard<SpinLock> lk(spin);
                ++shared;
            }
        }));
    }
    for (std::size_t i = 0; i < ts.size(); ++i)
    {
        ts[i].join();
    }

    std::cout << "自旋锁保护下的累加结果 = " << shared << "（期望 "
              << (kThreads * kPerThread) << "，恒等）\n";
    std::cout << "注意：如果 lock 用 relaxed，计数依然对（test_and_set 本身原子），\n";
    std::cout << "      但临界区内对其它数据的读写就失去顺序保证，会读到过期值\n";
}

}  // namespace demo3_spinlock

// ---------------------------------------------------------------------------
// 4. 单生产者单消费者（SPSC）无锁环形缓冲区
// ---------------------------------------------------------------------------
namespace demo4_spsc_ring
{

// 只有一个生产者写 head_、一个消费者写 tail_，所以不需要 CAS，
// 一对 release/acquire 就够了：
//   push：写数据 → release store head_       pop：acquire load head_ → 读数据
//   pop： 读数据 → release store tail_       push：acquire load tail_ → 判断是否满
template <typename T, std::size_t N>
class SpscRing
{
public:
    SpscRing() : head_(0), tail_(0)
    {
    }

    bool push(const T& value)
    {
        const std::size_t head = head_.load(std::memory_order_relaxed);  // 只有我写，relaxed 够
        const std::size_t next = (head + 1) & (N - 1);
        if (next == tail_.load(std::memory_order_acquire))
        {
            return false;  // 满：留一个空位区分「满」和「空」
        }
        buffer_[head] = value;
        head_.store(next, std::memory_order_release);  // 发布：数据写完了才让对方看见
        return true;
    }

    bool pop(T& out)
    {
        const std::size_t tail = tail_.load(std::memory_order_relaxed);
        if (tail == head_.load(std::memory_order_acquire))
        {
            return false;  // 空
        }
        out = buffer_[tail];
        tail_.store((tail + 1) & (N - 1), std::memory_order_release);
        return true;
    }

private:
    T buffer_[N];
    std::atomic<std::size_t> head_;  // 生产者写，消费者读
    std::atomic<std::size_t> tail_;  // 消费者写，生产者读
};

void run()
{
    std::cout << "\n--- 4. SPSC 无锁环形缓冲区 ---\n";

    SpscRing<int, 64> ring;  // 容量必须是 2 的幂，才能用位与代替取模
    const int kCount = 100000;

    std::thread producer([&ring] {
        for (int i = 1; i <= kCount; ++i)
        {
            while (!ring.push(i))  // 满了就让出 CPU，等消费者取走
            {
                std::this_thread::yield();
            }
        }
    });

    long long total = 0;
    int received = 0;
    // 退出条件明确：生产者必定推入 kCount 个元素，收满即退出，不会永久阻塞
    while (received < kCount)
    {
        int value = 0;
        if (ring.pop(value))
        {
            total += value;
            ++received;
        }
        else
        {
            std::this_thread::yield();
        }
    }
    producer.join();

    const long long expected = static_cast<long long>(kCount) * (kCount + 1) / 2;
    std::cout << "收到 " << received << " 个元素，求和 = " << total << "（期望 " << expected
              << "，恒等）\n";
}

}  // namespace demo4_spsc_ring

// ---------------------------------------------------------------------------
// 5. std::thread：参数传递、RAII、thread_local、hardware_concurrency
// ---------------------------------------------------------------------------
namespace demo5_thread
{

// 线程参数会被「拷贝/移动到线程自己的存储」再传给可调用对象，
// 所以哪怕形参是 int&，直接传变量也编译不过 / 改不到原变量，必须 std::ref
void add_ten(int& target)
{
    target += 10;
}

void take_by_value(int copy)
{
    copy += 10;  // 改的是线程内部那份拷贝
}

// C++20 才有 std::jthread，C++11 只能自己写 RAII 包装
class joining_thread
{
public:
    joining_thread()
    {
    }

    // 变参完美转发：和 std::thread 的构造函数签名一致
    // 注意：真实工程里应加 SFINAE 排除「用另一个 joining_thread 构造」的情形
    template <typename Callable, typename... Args>
    explicit joining_thread(Callable&& f, Args&&... args)
        : thread_(std::forward<Callable>(f), std::forward<Args>(args)...)
    {
    }

    explicit joining_thread(std::thread t) : thread_(std::move(t))
    {
    }

    // move-only：和 std::thread 一样，线程所有权不能被拷贝
    joining_thread(joining_thread&& other) : thread_(std::move(other.thread_))
    {
    }

    joining_thread& operator=(joining_thread&& other)
    {
        if (joinable())
        {
            thread_.join();
        }
        thread_ = std::move(other.thread_);
        return *this;
    }

    ~joining_thread()
    {
        if (thread_.joinable())
        {
            thread_.join();  // 无论正常返回还是抛异常，都不会 terminate
        }
    }

    bool joinable() const
    {
        return thread_.joinable();
    }

    std::thread::id get_id() const
    {
        return thread_.get_id();
    }

private:
    std::thread thread_;

    joining_thread(const joining_thread&);
    joining_thread& operator=(const joining_thread&);
};

// thread_local：每个线程一份独立实例
thread_local int t_call_count = 0;

// 非 POD 的 thread_local：首次使用时构造，线程退出时析构
struct TlsTracer
{
    std::string owner;

    TlsTracer() : owner("(未命名)")
    {
        util::say("  [TLS] 构造，线程 id 哈希 = "
                  + util::str(std::hash<std::thread::id>()(std::this_thread::get_id()) % 1000)
                  + "（每次运行可能不同）");
    }

    ~TlsTracer()
    {
        util::say("  [TLS] 析构，owner = " + owner);
    }
};

thread_local TlsTracer t_tracer;

void tls_worker(const std::string& name)
{
    t_tracer.owner = name;  // 第一次触碰 t_tracer 才会构造它
    for (int i = 0; i < 3; ++i)
    {
        ++t_call_count;
    }
    util::say("  [TLS] " + name + " 看到的 t_call_count = " + util::str(t_call_count)
              + "（每个线程都是 3，互不影响）");
}

void run()
{
    std::cout << "\n--- 5. std::thread ---\n";

    std::cout << "hardware_concurrency() = " << std::thread::hardware_concurrency()
              << "（只是提示值，可能为 0）\n";

    // 参数传递：值 vs std::ref
    int value = 1;
    std::thread t1(&take_by_value, value);
    t1.join();
    std::cout << "按值传参后 value = " << value << "（线程改的是拷贝，外面不变）\n";

    std::thread t2(&add_ten, std::ref(value));
    t2.join();
    std::cout << "std::ref 传参后 value = " << value << "（真的改到了原变量）\n";

    // move-only：thread 只能移动，不能拷贝
    std::thread t3([] { std::this_thread::sleep_for(std::chrono::milliseconds(5)); });
    std::thread t4 = std::move(t3);  // 所有权转移
    std::cout << "移动后原 thread joinable = " << t3.joinable() << "，新 thread joinable = "
              << t4.joinable() << '\n';
    t4.join();

    // RAII 守卫：作用域结束自动 join
    {
        joining_thread guard([] {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            util::say("  joining_thread 里的任务完成");
        });
        std::cout << "joining_thread 已启动，离开作用域时会自动 join\n";
    }
    std::cout << "已自动 join（若忘记 join 且未 detach，~thread 会调用 std::terminate）\n";

    // 线程内的异常必须在线程内接住，否则整个进程 terminate
    std::thread t5([] {
        try
        {
            throw std::runtime_error("线程内部的错误");
        }
        catch (const std::exception& e)
        {
            util::say(std::string("  线程内自己接住了异常：") + e.what());
        }
    });
    t5.join();

    // thread_local：两个线程并发跑，所以下面 6 行的先后顺序每次运行可能不同
    std::cout << "thread_local 演示（worker-A / worker-B 两块输出的先后顺序每次运行可能不同）：\n";
    std::thread w1(&tls_worker, "worker-A");
    std::thread w2(&tls_worker, "worker-B");
    w1.join();
    w2.join();
    std::cout << "主线程的 t_call_count = " << t_call_count << "（主线程从未 ++ 过，仍是 0）\n";
}

}  // namespace demo5_thread

// ---------------------------------------------------------------------------
// 6. mutex / unique_lock / std::lock / condition_variable / call_once
// ---------------------------------------------------------------------------
namespace demo6_mutex_cv
{

// ---- 6.1 std::lock 一次性加两把锁，避免加锁顺序不一致导致的死锁 ----
class Account
{
public:
    Account(const std::string& name, long long balance) : name_(name), balance_(balance)
    {
    }

    const std::string& name() const
    {
        return name_;
    }

    long long balance() const
    {
        std::lock_guard<std::mutex> lk(mutex_);
        return balance_;
    }

    // 关键：std::lock 用「try-and-back-off」算法一次性锁住两把锁，
    // 要么全部成功，要么全部释放重试，因此不存在部分持锁的中间状态 → 不会死锁
    friend void transfer(Account& from, Account& to, long long amount)
    {
        if (&from == &to)
        {
            return;  // 自己转给自己会重复加同一把锁 → 未定义行为
        }
        std::lock(from.mutex_, to.mutex_);
        // adopt_lock：锁已经拿到了，lock_guard 只负责析构时解锁
        std::lock_guard<std::mutex> lk1(from.mutex_, std::adopt_lock);
        std::lock_guard<std::mutex> lk2(to.mutex_, std::adopt_lock);
        from.balance_ -= amount;
        to.balance_ += amount;
    }

private:
    std::string name_;
    mutable std::mutex mutex_;
    long long balance_;
};

// ---- 6.2 线程安全队列：condition_variable + 优雅退出 ----
template <typename T>
class BlockingQueue
{
public:
    BlockingQueue() : stopped_(false)
    {
    }

    void push(const T& value)
    {
        {
            std::lock_guard<std::mutex> lk(mutex_);
            queue_.push(value);
        }
        // 在锁外 notify 可以避免「被唤醒的线程立刻又因为拿不到锁而阻塞」
        cv_.notify_one();
    }

    // 返回 false 表示「已停止且队列已空」，消费者据此退出，不会永久阻塞
    bool wait_pop(T& out)
    {
        std::unique_lock<std::mutex> lk(mutex_);
        // 带谓词的 wait 等价于 while (!pred()) cv_.wait(lk);
        // 它同时解决两个问题：
        //   虚假唤醒 spurious wakeup —— 没人 notify 也可能返回，谓词会把你送回去继续等
        //   丢失唤醒 lost wakeup     —— 条件在你 wait 之前就满足了，谓词会让你根本不进入等待
        cv_.wait(lk, [this] { return stopped_ || !queue_.empty(); });
        if (queue_.empty())
        {
            return false;  // 只可能是 stopped_ == true
        }
        out = queue_.front();
        queue_.pop();
        return true;
    }

    void stop()
    {
        {
            std::lock_guard<std::mutex> lk(mutex_);
            stopped_ = true;
        }
        cv_.notify_all();  // 所有等待者都要被叫醒去检查 stopped_，只 notify_one 会漏
    }

private:
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::queue<T> queue_;
    bool stopped_;
};

// ---- 6.3 call_once 单例 vs magic static 单例 ----
class OnceConfig
{
public:
    static OnceConfig& instance()
    {
        // call_once 保证 init 恰好执行一次；即使 init 抛异常，
        // once_flag 不会被标记为已完成，下一个线程会重试
        std::call_once(flag_, &OnceConfig::init);
        return *instance_;
    }

    int version() const
    {
        return version_;
    }

    static int init_times()
    {
        return init_times_.load();
    }

private:
    OnceConfig() : version_(11)
    {
    }

    static void init()
    {
        instance_ = new OnceConfig();
        init_times_.fetch_add(1);
    }

    int version_;
    static std::once_flag flag_;
    static OnceConfig* instance_;
    static std::atomic<int> init_times_;
};

std::once_flag OnceConfig::flag_;
OnceConfig* OnceConfig::instance_ = 0;
std::atomic<int> OnceConfig::init_times_(0);

// magic static：C++11 起「函数内 static 局部变量的初始化」本身就是线程安全的，
// 编译器自动生成 guard 变量 + 一次性初始化逻辑，这是更简洁的首选写法
class MagicConfig
{
public:
    static MagicConfig& instance()
    {
        static MagicConfig singleton;  // 线程安全，无需 call_once
        return singleton;
    }

    int version() const
    {
        return version_;
    }

    static int init_times()
    {
        return init_times_.load();
    }

private:
    MagicConfig() : version_(11)
    {
        init_times_.fetch_add(1);
    }

    int version_;
    static std::atomic<int> init_times_;
};

std::atomic<int> MagicConfig::init_times_(0);

void run()
{
    std::cout << "\n--- 6. mutex / condition_variable / call_once ---\n";

    // unique_lock 的三个标签
    std::mutex m;
    {
        std::unique_lock<std::mutex> lk(m, std::defer_lock);  // 先不加锁
        std::cout << "defer_lock 构造后 owns_lock = " << lk.owns_lock() << '\n';
        lk.lock();
        std::cout << "手动 lock() 后 owns_lock = " << lk.owns_lock() << '\n';
        lk.unlock();  // 中途可以放开，lock_guard 做不到
        std::cout << "手动 unlock() 后 owns_lock = " << lk.owns_lock() << '\n';
    }
    {
        std::unique_lock<std::mutex> lk(m, std::try_to_lock);  // 试着加锁，拿不到不阻塞
        std::cout << "try_to_lock 是否拿到锁 = " << lk.owns_lock() << '\n';
    }

    // std::lock 避免双锁死锁：两个方向的转账同时进行，总额必须守恒
    Account alice("alice", 1000);
    Account bob("bob", 1000);
    std::vector<std::thread> movers;
    for (int i = 0; i < 4; ++i)
    {
        // 一半线程 alice -> bob，另一半 bob -> alice，加锁顺序天然相反
        if (i % 2 == 0)
        {
            movers.push_back(std::thread([&alice, &bob] {
                for (int k = 0; k < 2000; ++k)
                {
                    transfer(alice, bob, 1);
                }
            }));
        }
        else
        {
            movers.push_back(std::thread([&alice, &bob] {
                for (int k = 0; k < 2000; ++k)
                {
                    transfer(bob, alice, 1);
                }
            }));
        }
    }
    for (std::size_t i = 0; i < movers.size(); ++i)
    {
        movers[i].join();
    }
    std::cout << "std::lock 双向转账后：alice=" << alice.balance() << " bob=" << bob.balance()
              << " 总额=" << (alice.balance() + bob.balance()) << "（恒为 2000，无死锁）\n";

    // 生产者-消费者 + 优雅退出
    BlockingQueue<int> queue;
    std::atomic<long long> consumed_sum(0);
    std::atomic<int> consumed_count(0);

    const int kProducers = 3;
    const int kItemsEach = 5;
    const int kConsumers = 2;

    std::vector<std::thread> consumers;
    for (int i = 0; i < kConsumers; ++i)
    {
        consumers.push_back(std::thread([&queue, &consumed_sum, &consumed_count] {
            int item = 0;
            while (queue.wait_pop(item))  // stop() 后队列排空即返回 false
            {
                consumed_sum.fetch_add(item);
                consumed_count.fetch_add(1);
            }
        }));
    }

    std::vector<std::thread> producers;
    for (int p = 0; p < kProducers; ++p)
    {
        producers.push_back(std::thread([&queue, p] {
            for (int k = 1; k <= kItemsEach; ++k)
            {
                queue.push(p * 100 + k);
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }));
    }
    for (std::size_t i = 0; i < producers.size(); ++i)
    {
        producers[i].join();
    }
    queue.stop();  // 生产结束，通知所有消费者收尾
    for (std::size_t i = 0; i < consumers.size(); ++i)
    {
        consumers[i].join();
    }

    // 期望：0*100+(1..5) + 1*100+(1..5) + 2*100+(1..5) = 15 + 515 + 1015 = 1545
    std::cout << "生产者-消费者：消费 " << consumed_count.load() << " 项，和 = "
              << consumed_sum.load() << "（期望 15 项 / 1545，恒等）\n";

    // 两种单例：多线程同时抢初始化，都只初始化一次
    std::vector<std::thread> racers;
    std::atomic<int> version_sum(0);
    for (int i = 0; i < 8; ++i)
    {
        racers.push_back(std::thread([&version_sum] {
            version_sum.fetch_add(OnceConfig::instance().version());
            version_sum.fetch_add(MagicConfig::instance().version());
        }));
    }
    for (std::size_t i = 0; i < racers.size(); ++i)
    {
        racers[i].join();
    }
    std::cout << "8 线程抢单例：call_once 初始化次数 = " << OnceConfig::init_times()
              << "，magic static 初始化次数 = " << MagicConfig::init_times()
              << "，version 累加 = " << version_sum.load() << "（期望 16*11=176）\n";
}

}  // namespace demo6_mutex_cv

// ---------------------------------------------------------------------------
// 7. future / promise / packaged_task / async / exception_ptr
// ---------------------------------------------------------------------------
namespace demo7_future
{

int slow_square(int n, int delay_ms)
{
    std::this_thread::sleep_for(std::chrono::milliseconds(delay_ms));
    return n * n;
}

// 老式做法：手工用 exception_ptr 跨线程搬运异常。future 内部干的就是这件事
void worker_with_exception_ptr(std::exception_ptr* slot)
{
    try
    {
        throw std::logic_error("工作线程里出错了");
    }
    catch (...)
    {
        // current_exception 把「当前正在处理的异常对象」的所有权装进可拷贝的智能指针
        *slot = std::current_exception();
    }
}

void run()
{
    std::cout << "\n--- 7. future / promise / packaged_task / async ---\n";

    // 7.1 promise 传值
    {
        std::promise<int> prom;
        std::future<int> fut = prom.get_future();
        std::thread t([&prom] {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            prom.set_value(42);  // 写入共享状态并唤醒等待者
        });
        std::cout << "promise 传值：fut.get() = " << fut.get() << '\n';
        std::cout << "  get() 之后 fut.valid() = " << fut.valid() << "（值只能取一次）\n";
        t.join();
    }

    // 7.2 promise 传异常
    {
        std::promise<int> prom;
        std::future<int> fut = prom.get_future();
        std::thread t([&prom] {
            try
            {
                throw std::runtime_error("promise 里抛出的异常");
            }
            catch (...)
            {
                prom.set_exception(std::current_exception());
            }
        });
        try
        {
            fut.get();  // 在这里重新抛出
        }
        catch (const std::exception& e)
        {
            std::cout << "promise 传异常：主线程接到 \"" << e.what() << "\"\n";
        }
        t.join();
    }

    // 7.3 wait_for / future_status
    {
        std::promise<int> prom;
        std::future<int> fut = prom.get_future();
        std::thread t([&prom] {
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            prom.set_value(7);
        });
        std::future_status st = fut.wait_for(std::chrono::milliseconds(5));
        std::cout << "wait_for(5ms) 状态 = " << (st == std::future_status::timeout ? "timeout"
                                                                                  : "ready")
                  << '\n';
        std::cout << "再等结果 = " << fut.get() << '\n';
        t.join();
    }

    // 7.4 shared_future：多个消费者共享同一个结果
    {
        std::promise<std::string> prom;
        std::shared_future<std::string> shared = prom.get_future().share();
        std::vector<std::thread> readers;
        for (int i = 0; i < 3; ++i)
        {
            readers.push_back(std::thread([shared, i] {  // 按值拷贝一份 shared_future
                util::say("  reader-" + util::str(i) + " 读到：" + shared.get());
            }));
        }
        prom.set_value("广播给所有人的结果");
        for (std::size_t i = 0; i < readers.size(); ++i)
        {
            readers[i].join();
        }
        std::cout << "shared_future：3 个 reader 都拿到了同一份结果"
                     "（上面三行的先后顺序每次运行可能不同）\n";
    }

    // 7.5 std::async 的两种策略
    {
        std::future<int> f_async = std::async(std::launch::async, &slow_square, 6, 10);
        std::cout << "launch::async 结果 = " << f_async.get() << "（在别的线程真并发跑）\n";

        std::future<int> f_defer = std::async(std::launch::deferred, &slow_square, 7, 0);
        std::cout << "launch::deferred 已创建，但函数还没开始跑\n";
        std::cout << "launch::deferred 结果 = " << f_defer.get() << "（get() 时才在当前线程执行）\n";
    }

    // 7.6 async 返回的 future 析构会阻塞 → 临时 future 导致意外串行化
    {
        const int kDelay = 60;

        util::clock_type::time_point t0 = util::clock_type::now();
        std::async(std::launch::async, &slow_square, 2, kDelay);  // 临时 future 立刻析构 → 阻塞
        std::async(std::launch::async, &slow_square, 3, kDelay);
        const long long serial_ms = util::ms_since(t0);

        t0 = util::clock_type::now();
        std::future<int> a = std::async(std::launch::async, &slow_square, 2, kDelay);
        std::future<int> b = std::async(std::launch::async, &slow_square, 3, kDelay);
        a.get();
        b.get();
        const long long parallel_ms = util::ms_since(t0);

        std::cout << "不接住返回值（临时 future 析构阻塞）：" << serial_ms << " ms   ≈ 2 x "
                  << kDelay << " ms，被串行化了（毫秒数每次运行略有浮动）\n";
        std::cout << "接住返回值（两个任务真并发）      ：" << parallel_ms << " ms   ≈ 1 x "
                  << kDelay << " ms（毫秒数每次运行略有浮动）\n";
    }

    // 7.7 exception_ptr 手工跨线程搬运异常
    {
        std::exception_ptr slot;
        std::thread t(&worker_with_exception_ptr, &slot);
        t.join();
        if (slot)
        {
            try
            {
                std::rethrow_exception(slot);  // 在主线程「复活」这个异常
            }
            catch (const std::exception& e)
            {
                std::cout << "exception_ptr：主线程 rethrow 后接到 \"" << e.what() << "\"\n";
            }
        }

        // make_exception_ptr：不需要真的 throw 也能造一个
        std::exception_ptr made = std::make_exception_ptr(std::domain_error("凭空造的异常"));
        try
        {
            std::rethrow_exception(made);
        }
        catch (const std::exception& e)
        {
            std::cout << "make_exception_ptr：" << e.what() << '\n';
        }
    }
}

}  // namespace demo7_future

// ---------------------------------------------------------------------------
// 8. 基于 packaged_task 的极简线程池
// ---------------------------------------------------------------------------
namespace demo8_thread_pool
{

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

    ~ThreadPool()
    {
        shutdown();
    }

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
            tasks_.push([task] { (*task)(); });  // 调用 packaged_task 会把结果写入共享状态
        }
        cv_.notify_one();
        return future;
    }

    void shutdown()
    {
        {
            std::lock_guard<std::mutex> lk(mutex_);
            if (stopped_)
            {
                return;
            }
            stopped_ = true;
        }
        cv_.notify_all();
        for (std::size_t i = 0; i < workers_.size(); ++i)
        {
            if (workers_[i].joinable())
            {
                workers_[i].join();
            }
        }
    }

    std::size_t size() const
    {
        return workers_.size();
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
                    return;  // stopped_ 且没有剩余任务 → 线程退出
                }
                task = tasks_.front();
                tasks_.pop();
            }
            // 注意：在锁外执行任务。持锁执行用户回调是死锁的常见来源
            task();
        }
    }

    std::vector<std::thread> workers_;
    std::queue<std::function<void()> > tasks_;
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    bool stopped_;

    ThreadPool(const ThreadPool&);
    ThreadPool& operator=(const ThreadPool&);
};

void run()
{
    std::cout << "\n--- 8. packaged_task 极简线程池 ---\n";

    ThreadPool pool(4);
    std::cout << "线程池工作线程数 = " << pool.size() << '\n';

    // 提交 8 个平方任务
    std::vector<std::future<int> > results;
    for (int i = 1; i <= 8; ++i)
    {
        results.push_back(pool.submit(std::bind(
            [](int n) -> int {
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
                return n * n;
            },
            i)));
    }

    std::ostringstream oss;
    int sum = 0;
    for (std::size_t i = 0; i < results.size(); ++i)
    {
        const int v = results[i].get();  // 按提交顺序取，输出顺序确定
        oss << v << ' ';
        sum += v;
    }
    std::cout << "任务结果（按提交顺序）：" << oss.str() << "\n";
    std::cout << "求和 = " << sum << "（1^2+...+8^2 = 204，恒等）\n";

    // 任务抛异常：异常被存进共享状态，在 get() 处重新抛出，不会杀掉工作线程
    std::future<int> bad = pool.submit(
        std::bind([](int) -> int { throw std::runtime_error("任务内部失败"); }, 0));
    try
    {
        bad.get();
    }
    catch (const std::exception& e)
    {
        std::cout << "任务抛异常，get() 处重新抛出：\"" << e.what() << "\"\n";
    }

    // 线程池还活着，可以继续用
    std::future<std::string> alive =
        pool.submit([]() -> std::string { return "线程池未受影响"; });
    std::cout << "异常之后再提交任务：" << alive.get() << '\n';

    pool.shutdown();
    std::cout << "shutdown 完成\n";
}

}  // namespace demo8_thread_pool

// ---------------------------------------------------------------------------
// 9. 伪共享（false sharing）对比测量
// ---------------------------------------------------------------------------
namespace demo9_false_sharing
{

const int kThreads = 4;
const int kIters = 2000000;

// 紧密排布：4 个计数器挤在同一条 64 字节 cache line 上
struct Packed
{
    std::atomic<long long> counters[kThreads];
};

// 手工填充：每个计数器独占一条 cache line
// C++11 有 alignas，但对「数组元素间距」的控制更直观的写法是显式填充
struct alignas(64) PaddedCounter
{
    std::atomic<long long> value;
    char padding[64 - sizeof(std::atomic<long long>)];
};

struct Padded
{
    PaddedCounter counters[kThreads];
};

template <typename Layout>
long long measure(Layout& layout)
{
    util::clock_type::time_point t0 = util::clock_type::now();
    std::vector<std::thread> ts;
    for (int i = 0; i < kThreads; ++i)
    {
        ts.push_back(std::thread([&layout, i] {
            for (int k = 0; k < kIters; ++k)
            {
                layout.counters[i].fetch_add(1, std::memory_order_relaxed);
            }
        }));
    }
    for (std::size_t i = 0; i < ts.size(); ++i)
    {
        ts[i].join();
    }
    return util::ms_since(t0);
}

long long measure_padded(Padded& layout)
{
    util::clock_type::time_point t0 = util::clock_type::now();
    std::vector<std::thread> ts;
    for (int i = 0; i < kThreads; ++i)
    {
        ts.push_back(std::thread([&layout, i] {
            for (int k = 0; k < kIters; ++k)
            {
                layout.counters[i].value.fetch_add(1, std::memory_order_relaxed);
            }
        }));
    }
    for (std::size_t i = 0; i < ts.size(); ++i)
    {
        ts[i].join();
    }
    return util::ms_since(t0);
}

void run()
{
    std::cout << "\n--- 9. 伪共享对比 ---\n";

    std::cout << "sizeof(Packed) = " << sizeof(Packed) << " 字节，"
              << kThreads << " 个计数器挤在 1~2 条 cache line 上\n";
    std::cout << "sizeof(Padded) = " << sizeof(Padded) << " 字节，每个计数器独占 64 字节\n";

    Packed packed;
    for (int i = 0; i < kThreads; ++i)
    {
        packed.counters[i].store(0);
    }
    Padded padded;
    for (int i = 0; i < kThreads; ++i)
    {
        padded.counters[i].value.store(0);
    }

    const long long packed_ms = measure(packed);
    const long long padded_ms = measure_padded(padded);

    std::cout << kThreads << " 线程 x " << kIters << " 次 relaxed fetch_add：\n";
    std::cout << "  紧密排布（伪共享）= " << packed_ms << " ms（每次运行可能不同）\n";
    std::cout << "  独占 cache line   = " << padded_ms << " ms（每次运行可能不同）\n";
    if (padded_ms > 0)
    {
        std::cout << "  加速比 ≈ " << (static_cast<double>(packed_ms) / padded_ms) << " 倍"
                  << "（每次运行不同；受 CPU、核数、调度、是否开优化影响很大）\n";
    }
}

}  // namespace demo9_false_sharing

// ---------------------------------------------------------------------------

int main()
{
    const util::clock_type::time_point start = util::clock_type::now();

    demo1_memory_model::run();
    demo2_atomic::run();
    demo3_spinlock::run();
    demo4_spsc_ring::run();
    demo5_thread::run();
    demo6_mutex_cv::run();
    demo7_future::run();
    demo8_thread_pool::run();
    demo9_false_sharing::run();

    std::cout << "\n=== 全部示例完成，总耗时 " << util::ms_since(start) << " ms ===\n";
    return 0;
}
