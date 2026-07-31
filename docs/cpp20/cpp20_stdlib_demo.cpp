// C++20 标准库其他新特性示例
//
// 编译：g++ -std=c++20 -Wall -Wextra -pthread cpp20_stdlib_demo.cpp -o demo && ./demo
// 环境：g++ 13.3 / Ubuntu 24.04，零警告
//
// 配套文档：cpp20_stdlib_tutorial.md

#include <algorithm>
#include <array>
#include <atomic>
#include <barrier>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <format>
#include <iomanip>
#include <iostream>
#include <latch>
#include <map>
#include <numbers>
#include <numeric>
#include <semaphore>
#include <set>
#include <source_location>
#include <span>
#include <string>
#include <string_view>
#include <syncstream>
#include <thread>
#include <vector>

static void title(const char* s) {
    std::cout << "\n========== " << s << " ==========\n";
}

// ============================================================
// 1. std::span：连续内存的非拥有视图
// ============================================================
namespace part1 {

// C++17 想同时接受 C 数组 / vector / array，要么写模板，要么写三个重载，
// 要么退回 (T* ptr, size_t n) 这种容易配错的二元组。
static int sum_old(const int* p, std::size_t n) {
    int s = 0;
    for (std::size_t i = 0; i < n; ++i) s += p[i];
    return s;
}

// C++20：一个函数吃下所有连续容器，且自带长度
static int sum_new(std::span<const int> s) {
    int t = 0;
    for (int v : s) t += v;
    return t;
}

// span 是可写视图（不带 const 时）
static void double_all(std::span<int> s) {
    for (int& v : s) v *= 2;
}

void run() {
    title("1. std::span");

    int raw[]{1, 2, 3, 4, 5};
    std::vector<int> vec{1, 2, 3, 4, 5};
    std::array<int, 5> arr{1, 2, 3, 4, 5};

    std::cout << "  同一个 sum_new(span<const int>) 接受三种容器:\n";
    std::cout << "    C 数组  -> " << sum_new(raw) << "\n";
    std::cout << "    vector  -> " << sum_new(vec) << "\n";
    std::cout << "    array   -> " << sum_new(arr) << "\n";
    std::cout << "    C++17 的写法要传两个参数: sum_old(raw, 5) -> "
              << sum_old(raw, 5) << "（长度可能传错）\n";

    // 子视图
    std::span<int> sp{vec};
    std::cout << "\n  子视图（都不拷贝数据）:\n";
    std::cout << "    first(2) 和 = " << sum_new(sp.first(2)) << "\n";
    std::cout << "    last(2)  和 = " << sum_new(sp.last(2)) << "\n";
    std::cout << "    subspan(1,3) 和 = " << sum_new(sp.subspan(1, 3)) << "\n";

    // 可写
    double_all(sp.subspan(1, 3));
    std::cout << "    double_all(subspan(1,3)) 后 vec = ";
    for (int v : vec) std::cout << v << ' ';
    std::cout << "（原容器真的被改了）\n";

    // 静态范围 vs 动态范围
    std::span<int, 5> fixed{arr};          // 长度编译期已知
    std::span<int> dynamic{vec};           // 长度运行期决定
    std::cout << "\n  静态范围 span<int,5>  sizeof = " << sizeof(fixed)
              << "（只存指针，长度在类型里）\n";
    std::cout << "  动态范围 span<int>    sizeof = " << sizeof(dynamic)
              << "（指针 + 长度）\n";

    std::cout << "\n  span 是 borrowed_range，可以安全地进 ranges 管道。\n";
    std::cout << "  但它不拥有数据：源容器 resize / 析构后，span 就悬垂了。\n";
}

}  // namespace part1

// ============================================================
// 2. std::source_location
// ============================================================
namespace part2 {

// 默认实参在「调用点」求值，所以能拿到调用者的位置——
// 这是它取代 __FILE__/__LINE__ 宏的关键。
static void log_impl(std::string_view msg,
                     const std::source_location loc = std::source_location::current()) {
    std::cout << std::format("    {}:{} [{}] {}\n",
                             loc.file_name(), loc.line(), loc.function_name(), msg);
}

template <typename T>
static void check(bool cond, T&& what,
                  const std::source_location loc = std::source_location::current()) {
    if (!cond) {
        std::cout << std::format("    断言失败于 {}:{} -> {}\n",
                                 loc.line(), loc.column(), what);
    }
}

static void caller_a() { log_impl("来自 caller_a"); }
static void caller_b() { log_impl("来自 caller_b"); }

void run() {
    title("2. std::source_location");

    std::cout << "  同一个 log_impl，自动记录不同的调用位置:\n";
    caller_a();
    caller_b();
    log_impl("来自 run()");

    std::cout << "\n  用于断言:\n";
    check(1 + 1 == 3, "1+1 应该等于 3");

    auto here = std::source_location::current();
    std::cout << std::format("\n  current() 的四个字段:\n");
    std::cout << std::format("    file_name()     = {}\n", here.file_name());
    std::cout << std::format("    line()          = {}\n", here.line());
    std::cout << std::format("    column()        = {}\n", here.column());
    std::cout << std::format("    function_name() = {}\n", here.function_name());

    std::cout << "\n  相比 __FILE__ / __LINE__ 宏的优势:\n";
    std::cout << "    - 不是宏，遵守作用域和命名空间规则\n";
    std::cout << "    - 作为默认实参能拿到「调用者」的位置，宏做不到\n";
    std::cout << "      （宏展开在定义处，除非把整个日志函数写成宏）\n";
    std::cout << "    - 多一个 function_name()，宏要用非标准的 __PRETTY_FUNCTION__\n";
    std::cout << "    - 可以作为普通对象传递、存储\n";
}

}  // namespace part2

// ============================================================
// 3. <bit>：位操作
// ============================================================
namespace part3 {

void run() {
    title("3. <bit> 位操作");

    std::uint32_t v = 0b0000'1011'0000'0000'0000'0000'0000'0000u;
    std::cout << std::format("  样本 v = 0x{:08X}\n", v);
    std::cout << std::format("    popcount(v)      = {}   （置位数）\n", std::popcount(v));
    std::cout << std::format("    countl_zero(v)   = {}   （前导 0 的个数）\n", std::countl_zero(v));
    std::cout << std::format("    countr_zero(v)   = {}  （尾部 0 的个数）\n", std::countr_zero(v));
    std::cout << std::format("    countl_one(v)    = {}   （前导 1 的个数）\n", std::countl_one(v));
    std::cout << std::format("    bit_width(v)     = {}  （表示它需要几位）\n", std::bit_width(v));

    std::cout << "\n  2 的幂相关（写内存池 / 哈希表时天天要用）:\n";
    for (unsigned x : {1u, 7u, 8u, 100u, 1024u}) {
        std::cout << std::format("    x={:5}  has_single_bit={:5}  bit_ceil={:5}  bit_floor={:5}\n",
                                 x, std::has_single_bit(x), std::bit_ceil(x), std::bit_floor(x));
    }

    std::cout << "\n  循环移位（C++17 里手写 (x<<n)|(x>>(32-n))，n=0 时是 UB）:\n";
    std::uint8_t b = 0b1001'0110;
    std::cout << std::format("    b        = {:08b}\n", b);
    std::cout << std::format("    rotl(b,3)= {:08b}\n", std::rotl(b, 3));
    std::cout << std::format("    rotr(b,3)= {:08b}\n", std::rotr(b, 3));

    std::cout << "\n  bit_cast：类型双关的合法做法\n";
    float f = 1.0f;
    auto bits = std::bit_cast<std::uint32_t>(f);
    std::cout << std::format("    bit_cast<uint32_t>(1.0f) = 0x{:08X}\n", bits);
    std::cout << std::format("    再 bit_cast 回来          = {}\n", std::bit_cast<float>(bits));
    std::cout << "    C++17 常见的三种写法都有问题：\n";
    std::cout << "      union 读非活跃成员  -> 严格来说是 UB（C 允许，C++ 不允许）\n";
    std::cout << "      reinterpret_cast    -> 违反严格别名规则\n";
    std::cout << "      memcpy              -> 合法，但不能用于 constexpr\n";
    std::cout << "    bit_cast 合法且是 constexpr 的。\n";
    static_assert(std::bit_cast<std::uint32_t>(1.0f) == 0x3F800000u);

    std::cout << "\n  字节序:\n";
    std::cout << std::format("    endian::native == endian::little ? {}\n",
                             std::endian::native == std::endian::little);
    std::cout << "    终于不用再靠宏或运行期探测来判断字节序了。\n";
}

}  // namespace part3

// ============================================================
// 4. <numbers> 数学常数
// ============================================================
namespace part4 {

void run() {
    title("4. <numbers> 数学常数");

    std::cout << std::setprecision(15);
    std::cout << "  pi         = " << std::numbers::pi << "\n";
    std::cout << "  e          = " << std::numbers::e << "\n";
    std::cout << "  sqrt2      = " << std::numbers::sqrt2 << "\n";
    std::cout << "  sqrt3      = " << std::numbers::sqrt3 << "\n";
    std::cout << "  ln2        = " << std::numbers::ln2 << "\n";
    std::cout << "  ln10       = " << std::numbers::ln10 << "\n";
    std::cout << "  log2e      = " << std::numbers::log2e << "\n";
    std::cout << "  log10e     = " << std::numbers::log10e << "\n";
    std::cout << "  inv_pi     = " << std::numbers::inv_pi << "\n";
    std::cout << "  inv_sqrtpi = " << std::numbers::inv_sqrtpi << "\n";
    std::cout << "  egamma     = " << std::numbers::egamma << "  （欧拉-马歇罗尼常数）\n";
    std::cout << "  phi        = " << std::numbers::phi << "  （黄金比例）\n";
    std::cout << std::setprecision(6);

    std::cout << "\n  它们是变量模板，可以取不同精度:\n";
    std::cout << std::format("    pi_v<float>       = {:.9f}\n", std::numbers::pi_v<float>);
    std::cout << std::format("    pi_v<double>      = {:.17f}\n", std::numbers::pi_v<double>);
    std::cout << std::format("    pi_v<long double> = {:.21f}\n",
                             static_cast<double>(std::numbers::pi_v<long double>));

    std::cout << "\n  取代了 M_PI —— 后者是 POSIX 而非 C++ 标准，\n";
    std::cout << "  MSVC 上要先 #define _USE_MATH_DEFINES 才有，且只有 double 精度。\n";
}

}  // namespace part4

// ============================================================
// 5. 并发：jthread + stop_token
// ============================================================
namespace part5 {

void run() {
    title("5. std::jthread 与 stop_token");

    std::cout << "  std::thread 的两个老问题:\n";
    std::cout << "    1) 忘记 join/detach，析构时直接 std::terminate\n";
    std::cout << "    2) 没有标准的「请求停止」机制，要自己搞 atomic<bool> 标志\n";

    // jthread：析构自动 request_stop + join
    std::cout << "\n  jthread 自动 join:\n";
    {
        std::jthread t([] {
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            std::osyncstream(std::cout) << "    工作线程结束\n";
        });
        std::cout << "    离开作用域时 jthread 会自动 join，不用手写\n";
    }
    std::cout << "    （上面这个块结束时已经 join 完了）\n";

    // stop_token：协作式取消
    std::cout << "\n  stop_token 协作式取消:\n";
    std::atomic<int> loops{0};
    {
        std::jthread worker([&loops](std::stop_token st) {
            // 只要 lambda 的第一个参数是 stop_token，jthread 就会自动传进来
            while (!st.stop_requested()) {
                ++loops;
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            std::osyncstream(std::cout) << "    工作线程收到停止请求，干净退出\n";
        });
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
        std::cout << "    主线程请求停止\n";
        worker.request_stop();
        // 析构时也会自动 request_stop()，这里显式调用只为演示
    }
    std::cout << std::format("    工作线程共循环了 {} 次\n", loops.load());

    // stop_callback：停止时执行回调
    std::cout << "\n  stop_callback:\n";
    std::stop_source src;
    std::stop_callback cb(src.get_token(), [] {
        std::cout << "    stop_callback 被触发（可用于唤醒阻塞中的等待）\n";
    });
    src.request_stop();
}

}  // namespace part5

// ============================================================
// 6. 并发：latch / barrier / counting_semaphore
// ============================================================
namespace part6 {

void run() {
    title("6. latch / barrier / semaphore");

    // --- latch：一次性的倒计时门闩 ---
    std::cout << "  latch（一次性倒计时，到 0 就永久打开）:\n";
    constexpr int kWorkers = 4;
    std::latch ready{kWorkers};
    std::latch go{1};
    std::vector<std::jthread> ts;

    for (int i = 0; i < kWorkers; ++i) {
        ts.emplace_back([i, &ready, &go] {
            std::osyncstream(std::cout) << std::format("    工人 {} 准备就绪\n", i);
            ready.count_down();      // 报告「我好了」
            go.wait();               // 等发令枪
            std::osyncstream(std::cout) << std::format("    工人 {} 开始干活\n", i);
        });
    }
    ready.wait();                     // 等所有人就绪
    std::cout << "    全部就绪，发令\n";
    go.count_down();                  // 发令
    ts.clear();                       // jthread 析构自动 join

    // --- barrier：可重复使用的集合点 ---
    std::cout << "\n  barrier（可重复使用，每一轮所有线程到齐后执行完成函数）:\n";
    std::atomic<int> round{0};
    std::barrier sync_point{kWorkers, [&round]() noexcept {
        std::osyncstream(std::cout) << std::format("      —— 第 {} 轮全部完成 ——\n",
                                                   ++round);
    }};
    {
        std::vector<std::jthread> bs;
        for (int i = 0; i < kWorkers; ++i) {
            bs.emplace_back([i, &sync_point] {
                for (int r = 0; r < 3; ++r) {
                    std::osyncstream(std::cout) << std::format("      线程 {} 完成第 {} 阶段\n",
                                                               i, r + 1);
                    sync_point.arrive_and_wait();
                }
            });
        }
    }
    std::cout << "    barrier 适合「分阶段并行计算」：每阶段所有线程必须同步。\n";

    // --- counting_semaphore：限流 ---
    std::cout << "\n  counting_semaphore（限制同时访问的线程数）:\n";
    std::counting_semaphore<3> sem{3};      // 最多 3 个同时进入
    std::atomic<int> concurrent{0};
    std::atomic<int> peak{0};
    {
        std::vector<std::jthread> ss;
        for (int i = 0; i < 8; ++i) {
            ss.emplace_back([&] {
                sem.acquire();
                int cur = ++concurrent;
                int prev = peak.load();
                while (cur > prev && !peak.compare_exchange_weak(prev, cur)) {}
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
                --concurrent;
                sem.release();
            });
        }
    }
    std::cout << std::format("    8 个线程竞争 3 个许可，实测并发峰值 = {}\n", peak.load());
    std::cout << "    binary_semaphore 是 counting_semaphore<1> 的别名。\n";
    std::cout << "    和 mutex 的区别：semaphore 可以在 A 线程 acquire、B 线程 release。\n";
}

}  // namespace part6

// ============================================================
// 7. atomic 的扩展
// ============================================================
namespace part7 {

void run() {
    title("7. atomic 的扩展");

    // --- atomic 的 wait / notify ---
    std::cout << "  atomic::wait / notify（无需 condition_variable 的轻量等待）:\n";
    std::atomic<int> flag{0};
    std::jthread producer([&flag] {
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        flag.store(1);
        flag.notify_all();
    });
    std::cout << "    消费者调用 flag.wait(0) 阻塞...\n";
    flag.wait(0);                     // 阻塞直到 flag != 0
    std::cout << std::format("    被唤醒，flag = {}\n", flag.load());
    std::cout << "    比 condition_variable 轻：不需要配一个 mutex。\n";

    // --- atomic_ref：给非原子对象临时加原子语义 ---
    std::cout << "\n  atomic_ref（对已有的普通变量施加原子操作）:\n";
    std::vector<int> data(4, 0);
    {
        std::vector<std::jthread> ts;
        for (int i = 0; i < 4; ++i) {
            ts.emplace_back([&data] {
                for (int k = 0; k < 1000; ++k) {
                    std::atomic_ref<int> ref{data[0]};   // 只对 data[0] 加原子语义
                    ref.fetch_add(1, std::memory_order_relaxed);
                }
            });
        }
    }
    std::cout << std::format("    4 线程各 +1000 次，data[0] = {}（无竞态）\n", data[0]);
    std::cout << "    价值：数组/结构体本身保持普通类型（可以整块 memcpy、可以传给 C API），\n";
    std::cout << "    只在需要并发访问的地方临时套一层 atomic_ref。\n";
    std::cout << "    C++17 里只能把整个数组声明成 vector<atomic<int>>，代价大得多。\n";

    // --- 浮点的 fetch_add ---
    std::cout << "\n  浮点原子的 fetch_add（C++17 只有整数和指针有）:\n";
    std::atomic<double> acc{0.0};
    {
        std::vector<std::jthread> ts;
        for (int i = 0; i < 4; ++i) {
            ts.emplace_back([&acc] {
                for (int k = 0; k < 1000; ++k) acc.fetch_add(0.5);
            });
        }
    }
    std::cout << std::format("    4 线程各累加 1000 次 0.5，结果 = {}\n", acc.load());

    std::cout << "\n  其他 atomic 扩展:\n";
    std::cout << "    - std::atomic<std::shared_ptr<T>>：取代已弃用的 atomic_load(&sp) 系列\n";
    std::cout << "    - ATOMIC_FLAG_INIT 弃用，atomic_flag 现在默认构造就是清零状态\n";
    std::cout << "    - atomic_flag 增加了 test()（以前只能 test_and_set）\n";
    std::atomic_flag af;              // C++20 起默认即清零
    std::cout << std::format("    atomic_flag 默认构造后 test() = {}\n", af.test());
}

}  // namespace part7

// ============================================================
// 8. osyncstream 与其他小扩展
// ============================================================
namespace part8 {

void run() {
    title("8. osyncstream 与其他小扩展");

    // --- osyncstream ---
    std::cout << "  std::osyncstream（多线程输出不再交错）:\n";
    {
        std::vector<std::jthread> ts;
        for (int i = 0; i < 3; ++i) {
            ts.emplace_back([i] {
                // 整条消息在析构时一次性原子写出
                std::osyncstream(std::cout)
                    << "    线程 " << i << " 的一整行输出不会被打断\n";
            });
        }
    }
    std::cout << "    直接用 cout << a << b << c 时，三段可能被别的线程插进来。\n";

    // --- 字符串的 starts_with / ends_with ---
    std::cout << "\n  string / string_view 的 starts_with / ends_with:\n";
    std::string path = "/usr/local/lib/libfoo.so";
    std::cout << std::format("    \"{}\"\n", path);
    std::cout << std::format("    starts_with(\"/usr\")   = {}\n", path.starts_with("/usr"));
    std::cout << std::format("    ends_with(\".so\")      = {}\n", path.ends_with(".so"));
    std::cout << "    C++17 要写 s.rfind(p, 0) == 0 或 s.compare(...) 这种绕的写法。\n";

    // --- 关联容器的 contains ---
    std::cout << "\n  关联容器的 contains():\n";
    std::map<std::string, int> m{{"a", 1}, {"b", 2}};
    std::set<int> s{1, 2, 3};
    std::cout << std::format("    map.contains(\"a\") = {}   set.contains(9) = {}\n",
                             m.contains("a"), s.contains(9));
    std::cout << "    取代 m.find(k) != m.end() 和 m.count(k) > 0。\n";

    // --- erase / erase_if ---
    std::cout << "\n  统一的 std::erase / std::erase_if:\n";
    std::vector<int> v{1, 2, 3, 4, 5, 6, 7, 8};
    std::erase_if(v, [](int x) { return x % 3 == 0; });
    std::cout << "    erase_if(vector, x%3==0) -> ";
    for (int x : v) std::cout << x << ' ';
    std::cout << "\n";
    std::cout << "    取代了 erase-remove 惯用法 v.erase(remove_if(...), v.end())。\n";
    std::map<int, std::string> mm{{1, "a"}, {2, "b"}, {3, "c"}};
    std::erase_if(mm, [](const auto& kv) { return kv.first % 2 == 1; });
    std::cout << std::format("    对 map 也适用，剩余 {} 项\n", mm.size());

    // --- ssize ---
    std::cout << "\n  std::ssize（有符号长度）:\n";
    std::vector<int> vv{1, 2, 3};
    std::cout << std::format("    v.size()  类型 = size_t   值 = {}\n", vv.size());
    std::cout << std::format("    ssize(v)  类型 = ptrdiff_t 值 = {}\n", std::ssize(vv));
    std::cout << "    用途：for (int i = 0; i < ssize(v) - 1; ++i) 在空容器时不会因\n";
    std::cout << "    无符号回绕变成天文数字。\n";

    // --- midpoint / lerp ---
    std::cout << "\n  std::midpoint / std::lerp:\n";
    int big1 = 2000000000, big2 = 2000000001;
    std::cout << std::format("    midpoint({}, {}) = {}（不会溢出，(a+b)/2 会）\n",
                             big1, big2, std::midpoint(big1, big2));
    std::cout << std::format("    lerp(0.0, 10.0, 0.25) = {}\n", std::lerp(0.0, 10.0, 0.25));

    // --- to_array ---
    std::cout << "\n  std::to_array:\n";
    auto a1 = std::to_array({1, 2, 3});
    auto a2 = std::to_array("abc");
    std::cout << std::format("    to_array({{1,2,3}}) -> array<int,{}>\n", a1.size());
    std::cout << std::format("    to_array(\"abc\")     -> array<char,{}>（含结尾 \\0）\n",
                             a2.size());

    // --- shift_left / shift_right ---
    std::cout << "\n  std::shift_left / shift_right:\n";
    std::vector<int> sh{1, 2, 3, 4, 5};
    std::shift_left(sh.begin(), sh.end(), 2);
    std::cout << "    shift_left(v, 2) -> ";
    for (int x : sh) std::cout << x << ' ';
    std::cout << "（后两个位置的值未指定）\n";

    // --- constexpr 算法 ---
    std::cout << "\n  大量算法变成 constexpr:\n";
    constexpr auto sorted = [] {
        std::array<int, 5> a{5, 3, 1, 4, 2};
        std::sort(a.begin(), a.end());
        return a;
    }();
    static_assert(sorted[0] == 1 && sorted[4] == 5);
    std::cout << "    编译期 std::sort 的结果: ";
    for (int x : sorted) std::cout << x << ' ';
    std::cout << "\n";
    std::cout << "    <algorithm> 里几乎所有算法、std::string / std::vector 的大部分\n";
    std::cout << "    成员函数在 C++20 都成了 constexpr。\n";
}

}  // namespace part8

// ============================================================
// 9. 特性测试宏
// ============================================================
namespace part9 {

void run() {
    title("9. 特性测试宏");

    std::cout << "  <version> 头提供全部库特性测试宏，语言特性宏由编译器直接定义。\n";
    std::cout << "  用途：写能同时在多个标准/编译器上编译的代码。\n\n";

    auto show = [](const char* name, long value) {
        std::cout << std::format("    {:<34} {}\n", name, value);
    };

#ifdef __cpp_concepts
    show("__cpp_concepts", __cpp_concepts);
#endif
#ifdef __cpp_impl_coroutine
    show("__cpp_impl_coroutine", __cpp_impl_coroutine);
#endif
#ifdef __cpp_modules
    show("__cpp_modules", __cpp_modules);
#else
    std::cout << "    __cpp_modules                      未定义（需 -fmodules-ts）\n";
#endif
#ifdef __cpp_lib_ranges
    show("__cpp_lib_ranges", __cpp_lib_ranges);
#endif
#ifdef __cpp_lib_format
    show("__cpp_lib_format", __cpp_lib_format);
#endif
#ifdef __cpp_lib_span
    show("__cpp_lib_span", __cpp_lib_span);
#endif
#ifdef __cpp_lib_source_location
    show("__cpp_lib_source_location", __cpp_lib_source_location);
#endif
#ifdef __cpp_lib_bit_cast
    show("__cpp_lib_bit_cast", __cpp_lib_bit_cast);
#endif
#ifdef __cpp_lib_jthread
    show("__cpp_lib_jthread", __cpp_lib_jthread);
#endif
#ifdef __cpp_lib_atomic_ref
    show("__cpp_lib_atomic_ref", __cpp_lib_atomic_ref);
#endif
#ifdef __cpp_lib_constexpr_vector
    show("__cpp_lib_constexpr_vector", __cpp_lib_constexpr_vector);
#endif
#ifdef __cpp_lib_three_way_comparison
    show("__cpp_lib_three_way_comparison", __cpp_lib_three_way_comparison);
#endif

    std::cout << "\n  典型用法:\n";
    std::cout << "    #if defined(__cpp_lib_format) && __cpp_lib_format >= 201907L\n";
    std::cout << "        std::cout << std::format(\"{}\\n\", x);\n";
    std::cout << "    #else\n";
    std::cout << "        std::cout << x << '\\n';\n";
    std::cout << "    #endif\n";
    std::cout << "\n  比检查 __cplusplus 精确得多——编译器对 C++20 的支持是「逐特性」推进的，\n";
    std::cout << "  声称 __cplusplus == 202002L 不等于每个特性都能用。\n";
}

}  // namespace part9

int main() {
    std::cout << "C++20 标准库其他新特性示例\n";

    part1::run();
    part2::run();
    part3::run();
    part4::run();
    part5::run();
    part6::run();
    part7::run();
    part8::run();
    part9::run();

    std::cout << "\n";
    return 0;
}
