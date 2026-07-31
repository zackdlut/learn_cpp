// C++17 标准库其他新特性 配套示例
// 编译：g++ -std=c++17 -Wall -Wextra -pthread docs/cpp17/cpp17_stdlib_demo.cpp -o /tmp/cpp17_stdlib_demo
// 运行：/tmp/cpp17_stdlib_demo
//
// 注：GCC 的并行算法后端是 Intel TBB。没装 TBB 时 par / par_unseq 会静默退化为串行，
//     示例会在运行时报告当前后端状态。

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <execution>
#include <functional>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <map>
#include <memory_resource>
#include <mutex>
#include <new>
#include <numeric>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

// ---------------------------------------------------------------------------
// 全局分配计数器
// ---------------------------------------------------------------------------
namespace alloc_tracker
{
std::size_t allocations = 0;
void        reset() { allocations = 0; }
}  // namespace alloc_tracker

void* operator new(std::size_t size)
{
    ++alloc_tracker::allocations;
    if (void* ptr = std::malloc(size))
    {
        return ptr;
    }
    throw std::bad_alloc{};
}
void operator delete(void* ptr) noexcept { std::free(ptr); }
void operator delete(void* ptr, std::size_t) noexcept { std::free(ptr); }
void* operator new[](std::size_t size)
{
    ++alloc_tracker::allocations;
    if (void* ptr = std::malloc(size))
    {
        return ptr;
    }
    throw std::bad_alloc{};
}
void operator delete[](void* ptr) noexcept { std::free(ptr); }
void operator delete[](void* ptr, std::size_t) noexcept { std::free(ptr); }

// 带对齐参数的版本也要接管，否则会漏掉 pmr 的分配（它按 align_val_t 走）
void* operator new(std::size_t size, std::align_val_t align)
{
    ++alloc_tracker::allocations;
    if (void* ptr = std::aligned_alloc(static_cast<std::size_t>(align), size))
    {
        return ptr;
    }
    throw std::bad_alloc{};
}
void operator delete(void* ptr, std::align_val_t) noexcept { std::free(ptr); }
void operator delete(void* ptr, std::size_t, std::align_val_t) noexcept { std::free(ptr); }

namespace
{

void title(const char* text)
{
    std::cout << "\n--- " << text << " ---\n";
}

template <typename F>
double time_ms(F&& func)
{
    const auto start = std::chrono::steady_clock::now();
    func();
    const auto stop = std::chrono::steady_clock::now();
    return std::chrono::duration<double, std::milli>(stop - start).count();
}

}  // namespace

// ===========================================================================
// 1. 并行算法
// ===========================================================================
namespace demo1_parallel
{

void run()
{
    title("1. 并行算法");

    std::cout << "  硬件并发线程数: " << std::thread::hardware_concurrency() << '\n';
#if _GLIBCXX_USE_TBB_PAR_BACKEND
    std::cout << "  TBB 并行后端: 已启用，par / par_unseq 会真正并行\n";
#else
    std::cout << "  TBB 并行后端: 未启用（本机找不到 TBB 头文件）\n";
    std::cout << "    -> libstdc++ 会让 par / par_unseq 静默退化为串行执行，\n";
    std::cout << "       代码照样编译运行，但下面的耗时对比看不出加速。\n";
    std::cout << "       装上 TBB（apt install libtbb-dev）并链接 -ltbb 才有并行效果。\n";
#endif

    // 四种执行策略
    std::cout << "  四种执行策略（<execution> 头文件）：\n";
    std::cout << "    seq        顺序执行，等价于不带策略的老版本\n";
    std::cout << "    par        多线程并行，元素访问函数不能有数据竞争\n";
    std::cout << "    par_unseq  并行 + 向量化，函数还必须能「交错」执行（不能加锁、不能分配）\n";
    std::cout << "    unseq      仅向量化，单线程（这个是 C++20 加的）\n";

    constexpr std::size_t kCount = 2'000'000;
    std::vector<double>   data(kCount);
    std::mt19937          rng{42};
    std::uniform_real_distribution<double> dist{0.0, 1.0};
    for (auto& x : data)
    {
        x = dist(rng);
    }

    // sort
    {
        auto a = data;
        auto b = data;
        const double t_seq = time_ms([&] { std::sort(std::execution::seq, a.begin(), a.end()); });
        const double t_par = time_ms([&] { std::sort(std::execution::par, b.begin(), b.end()); });
        std::cout << "  sort " << kCount << " 个 double: seq " << std::fixed
                  << std::setprecision(1) << t_seq << " ms , par " << t_par << " ms"
                  << std::defaultfloat << '\n';
    }

    // reduce vs accumulate：这是最容易被忽略的一个新算法
    {
        const double t_acc =
            time_ms([&] { volatile double s = std::accumulate(data.begin(), data.end(), 0.0); (void)s; });
        const double t_red = time_ms(
            [&] { volatile double s = std::reduce(std::execution::par, data.begin(), data.end(), 0.0); (void)s; });
        std::cout << "  求和: accumulate " << std::fixed << std::setprecision(1) << t_acc
                  << " ms , reduce(par) " << t_red << " ms" << std::defaultfloat << '\n';
        std::cout << "    accumulate 语义上必须「从左到右」逐个累加，天生无法并行；\n";
        std::cout << "    reduce 不规定结合顺序，所以能并行——代价是浮点求和结果可能有微小差异\n";
    }

    // transform_reduce：map-reduce 一步到位
    {
        const double sum_of_squares = std::transform_reduce(
            std::execution::par, data.begin(), data.end(), 0.0, std::plus<>{},
            [](double x) { return x * x; });
        std::cout << "  transform_reduce（先变换再归约）平方和 = " << std::fixed
                  << std::setprecision(2) << sum_of_squares << std::defaultfloat << '\n';

        const std::vector<double> weights(kCount, 0.5);
        const double dot = std::transform_reduce(std::execution::par, data.begin(), data.end(),
                                                 weights.begin(), 0.0);
        std::cout << "  transform_reduce 双序列版（点积）= " << std::fixed << std::setprecision(2)
                  << dot << std::defaultfloat << '\n';
    }

    // 其他新算法
    {
        std::vector<int> src{1, 2, 3, 4, 5};
        std::vector<int> inclusive(src.size());
        std::vector<int> exclusive(src.size());
        std::inclusive_scan(src.begin(), src.end(), inclusive.begin());
        std::exclusive_scan(src.begin(), src.end(), exclusive.begin(), 0);
        std::cout << "  inclusive_scan(1,2,3,4,5) = ";
        for (const int v : inclusive) std::cout << v << ' ';
        std::cout << "  (含当前元素的前缀和)\n";
        std::cout << "  exclusive_scan(1,2,3,4,5) = ";
        for (const int v : exclusive) std::cout << v << ' ';
        std::cout << "  (不含当前元素)\n";
    }

    std::cout << "  注意事项：\n";
    std::cout << "    1) 传给并行算法的可调用对象抛异常时，会直接调用 std::terminate\n";
    std::cout << "    2) par 要求元素访问互不冲突；par_unseq 更严，函数里不能加锁、不能分配内存\n";
    std::cout << "    3) 数据量小的时候并行反而更慢（线程调度开销），要实测\n";
    std::cout << "    4) for_each 的并行版本不返回函数对象（因为没法合并多个线程的状态）\n";
}

}  // namespace demo1_parallel

// ===========================================================================
// 2. 基本字符串转换 to_chars / from_chars
// ===========================================================================
namespace demo2_charconv
{

void run()
{
    title("2. 基本字符串转换 to_chars / from_chars");

    // to_chars：数值 -> 文本
    {
        std::array<char, 32> buffer{};
        const auto [ptr, ec] = std::to_chars(buffer.data(), buffer.data() + buffer.size(), 12345);
        if (ec == std::errc{})
        {
            std::cout << "  to_chars(12345) -> \"" << std::string_view{buffer.data(),
                                                                       static_cast<std::size_t>(
                                                                           ptr - buffer.data())}
                      << "\"  (返回值用结构化绑定拆成 ptr 和 ec)\n";
        }
    }

    // 支持进制
    {
        std::array<char, 32> buffer{};
        const auto [ptr, ec] = std::to_chars(buffer.data(), buffer.data() + buffer.size(), 255, 16);
        (void)ec;
        std::cout << "  to_chars(255, 16) -> \""
                  << std::string_view{buffer.data(), static_cast<std::size_t>(ptr - buffer.data())}
                  << "\"  (第三个参数是进制，2~36)\n";
    }

    // 浮点：支持 general / scientific / fixed / hex 四种格式
    {
        std::array<char, 64> buffer{};
        const auto [ptr, ec] =
            std::to_chars(buffer.data(), buffer.data() + buffer.size(), 3.14159265358979);
        (void)ec;
        std::cout << "  to_chars(3.14159265358979) -> \""
                  << std::string_view{buffer.data(), static_cast<std::size_t>(ptr - buffer.data())}
                  << "\"  (默认是「最短且能精确往返」的表示)\n";
    }

    // from_chars：文本 -> 数值
    {
        const std::string_view text = "42abc";
        int                    value = 0;
        const auto [ptr, ec] = std::from_chars(text.data(), text.data() + text.size(), value);
        std::cout << "  from_chars(\"42abc\") -> 值 " << value << " , 停在 '" << *ptr
                  << "' 处（ptr 告诉你解析到哪里，不需要另一个「已消费长度」出参）\n";
        std::cout << "    错误码 ec == std::errc{} 表示成功: " << std::boolalpha
                  << (ec == std::errc{}) << std::noboolalpha << '\n';
    }

    // 错误处理：不抛异常
    {
        const std::string_view bad = "hello";
        int                    value = -1;
        const auto [ptr, ec] = std::from_chars(bad.data(), bad.data() + bad.size(), value);
        (void)ptr;
        std::cout << "  from_chars(\"hello\") -> ec == std::errc::invalid_argument : "
                  << std::boolalpha << (ec == std::errc::invalid_argument) << std::noboolalpha
                  << "（不抛异常）\n";

        const std::string_view overflow = "99999999999999999999";
        const auto [p2, ec2] =
            std::from_chars(overflow.data(), overflow.data() + overflow.size(), value);
        (void)p2;
        std::cout << "  from_chars(\"999...\") -> ec == std::errc::result_out_of_range : "
                  << std::boolalpha << (ec2 == std::errc::result_out_of_range) << std::noboolalpha
                  << '\n';
    }

    // 性能与分配对比
    constexpr int kRounds = 200'000;

    alloc_tracker::reset();
    const double t_stream = time_ms([&] {
        for (int i = 0; i < kRounds; ++i)
        {
            std::ostringstream oss;
            oss << i;
            volatile auto s = oss.str();
            (void)s;
        }
    });
    const std::size_t alloc_stream = alloc_tracker::allocations;

    alloc_tracker::reset();
    const double t_tostring = time_ms([&] {
        for (int i = 0; i < kRounds; ++i)
        {
            volatile auto s = std::to_string(i);
            (void)s;
        }
    });
    const std::size_t alloc_tostring = alloc_tracker::allocations;

    alloc_tracker::reset();
    const double t_tochars = time_ms([&] {
        std::array<char, 32> buffer{};
        for (int i = 0; i < kRounds; ++i)
        {
            const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), i);
            (void)result;
        }
    });
    const std::size_t alloc_tochars = alloc_tracker::allocations;

    std::cout << "  整数转字符串 " << kRounds << " 次的实测：\n";
    std::cout << std::fixed << std::setprecision(1);
    std::cout << "    ostringstream   : " << std::setw(7) << t_stream << " ms , 堆分配 "
              << alloc_stream << " 次\n";
    std::cout << "    std::to_string  : " << std::setw(7) << t_tostring << " ms , 堆分配 "
              << alloc_tostring << " 次\n";
    std::cout << "    std::to_chars   : " << std::setw(7) << t_tochars << " ms , 堆分配 "
              << alloc_tochars << " 次\n";
    std::cout << std::defaultfloat;

    std::cout << "  说明：这一组数字都很小，所以结果字符串都落在 SSO 缓冲区里，三种写法\n";
    std::cout << "        的堆分配次数都是 0——这里的差距来自别处。换成长字符串或大数值时，\n";
    std::cout << "        只有 to_chars 仍然保持零分配（它写进你给的缓冲区）。\n";
    std::cout << "  to_chars 快在哪：不分配内存、不抛异常、不查 locale、不走虚函数；\n";
    std::cout << "        而 ostringstream 每次都要构造流对象、初始化 locale 和格式状态\n";
    std::cout << "  注意：这是「与 locale 无关」的转换，小数点永远是 '.'，\n";
    std::cout << "        这正是 JSON / 配置文件 / 网络协议需要的行为\n";
}

}  // namespace demo2_charconv

// ===========================================================================
// 3. std::invoke 与 std::apply
// ===========================================================================
namespace demo3_invoke
{

struct Widget
{
    int value = 10;

    int scaled(int factor) const { return value * factor; }
    int twice() const { return value * 2; }
};

int free_add(int a, int b)
{
    return a + b;
}

struct Point
{
    int         x;
    int         y;
    std::string tag;

    Point(int px, int py, std::string t) : x(px), y(py), tag(std::move(t)) {}
};

void run()
{
    title("3. std::invoke 与 std::apply");

    // 「可调用对象」在 C++ 里有五种形态，调用语法各不相同
    Widget       w{7};
    const Widget cw{5};

    std::cout << "  C++ 里有五种「可调用对象」，语法各不相同：\n";
    std::cout << "    普通函数        free_add(1, 2)            = " << free_add(1, 2) << '\n';
    std::cout << "    lambda          [](int x){...}(3)         = "
              << [](int x) { return x + 1; }(3) << '\n';
    std::cout << "    成员函数指针    (w.*&Widget::scaled)(3)   = " << (w.*&Widget::scaled)(3)
              << "   <- 语法很别扭\n";
    std::cout << "    成员变量指针    w.*&Widget::value         = " << w.*&Widget::value << '\n';

    // std::invoke 把五种形态统一成一种写法
    std::cout << "  std::invoke 把它们统一成同一种写法：\n";
    std::cout << "    std::invoke(free_add, 1, 2)              = " << std::invoke(free_add, 1, 2)
              << '\n';
    std::cout << "    std::invoke(&Widget::scaled, w, 3)       = "
              << std::invoke(&Widget::scaled, w, 3) << '\n';
    std::cout << "    std::invoke(&Widget::value, w)           = "
              << std::invoke(&Widget::value, w) << '\n';
    std::cout << "    std::invoke([](int x){return x*x;}, 6)   = "
              << std::invoke([](int x) { return x * x; }, 6) << '\n';
    std::cout << "    对象参数可以是对象、引用、指针、reference_wrapper，invoke 都能处理: "
              << std::invoke(&Widget::twice, &cw) << " (传指针)\n";

    // 配套的类型工具
    static_assert(std::is_invocable_v<decltype(free_add), int, int>, "可用两个 int 调用");
    static_assert(!std::is_invocable_v<decltype(free_add), std::string>, "不能用 string 调用");
    static_assert(std::is_invocable_r_v<int, decltype(free_add), int, int>, "返回类型可转成 int");
    static_assert(std::is_same_v<std::invoke_result_t<decltype(free_add), int, int>, int>,
                  "返回类型是 int");
    std::cout << "  配套 traits: is_invocable_v / is_invocable_r_v / invoke_result_t\n";
    std::cout << "    （C++17 同时弃用了设计有缺陷的 std::result_of）\n";

    // std::apply：把 tuple 展开成实参
    const auto args = std::make_tuple(3, 4);
    std::cout << "  std::apply(free_add, std::make_tuple(3, 4)) = " << std::apply(free_add, args)
              << "   (C++14 要自己写 index_sequence 展开)\n";

    const auto triple = std::make_tuple(1, 2.5, std::string{"three"});
    std::cout << "  std::apply + 折叠表达式遍历 tuple: ";
    std::apply([](const auto&... items) { ((std::cout << items << ' '), ...); }, triple);
    std::cout << '\n';

    // std::make_from_tuple：用 tuple 里的元素构造对象
    const auto p = std::make_from_tuple<Point>(std::make_tuple(1, 2, std::string{"origin"}));
    std::cout << "  std::make_from_tuple<Point>(tuple) -> (" << p.x << ", " << p.y << ", " << p.tag
              << ")\n";
    std::cout << "    注意 make_from_tuple 用的是圆括号构造 T(args...)，所以 C++17 里目标类型\n";
    std::cout << "    必须有真正的构造函数——聚合类不行（带圆括号的聚合初始化是 C++20）\n";

    std::cout << "  典型场景：写泛型库时统一调用语法、把参数打包延迟调用（线程池、"
                 "定时器、序列化的 RPC 参数）\n";
}

}  // namespace demo3_invoke

// ===========================================================================
// 4. 多态分配器 std::pmr
// ===========================================================================
namespace demo4_pmr
{

void run()
{
    title("4. 多态分配器 std::pmr");

    std::cout << "  C++11 分配器的两个问题：\n";
    std::cout << "    1) 分配器是模板参数 -> vector<int, A> 和 vector<int, B> 是不同类型，"
                 "不能互相赋值、不能塞进同一个容器\n";
    std::cout << "    2) 换分配器要改遍所有类型声明\n";
    std::cout << "  pmr 的做法：把分配策略变成运行期的一个指针（memory_resource*），"
                 "类型不再受影响\n";

    constexpr std::size_t kElements = 1000;

    // 普通 vector：反复扩容，每次都要走 operator new
    alloc_tracker::reset();
    {
        std::vector<int> v;
        for (std::size_t i = 0; i < kElements; ++i)
        {
            v.push_back(static_cast<int>(i));
        }
    }
    const std::size_t alloc_plain = alloc_tracker::allocations;

    // monotonic_buffer_resource + 栈上缓冲区：全程零堆分配
    alloc_tracker::reset();
    {
        std::array<std::byte, 8192>       buffer{};
        std::pmr::monotonic_buffer_resource pool{buffer.data(), buffer.size()};
        std::pmr::vector<int>             v{&pool};
        for (std::size_t i = 0; i < kElements; ++i)
        {
            v.push_back(static_cast<int>(i));
        }
    }
    const std::size_t alloc_stack = alloc_tracker::allocations;

    // monotonic_buffer_resource 不给缓冲区：向上游要大块内存，切给容器用
    alloc_tracker::reset();
    {
        std::pmr::monotonic_buffer_resource pool;
        std::pmr::vector<int>               v{&pool};
        for (std::size_t i = 0; i < kElements; ++i)
        {
            v.push_back(static_cast<int>(i));
        }
    }
    const std::size_t alloc_monotonic = alloc_tracker::allocations;

    std::cout << "  push_back " << kElements << " 个 int 的实测堆分配次数：\n";
    std::cout << "    std::vector<int>                        : " << alloc_plain << " 次\n";
    std::cout << "    pmr::vector + 栈上 8KB monotonic buffer : " << alloc_stack
              << " 次（全在栈上，一次都没找系统要）\n";
    std::cout << "    pmr::vector + 默认 monotonic buffer     : " << alloc_monotonic
              << " 次（按几何级数向上游批发大块内存）\n";

    // 装字符串更明显：每个 string 自己也要分配一次
    static const char* const kLongText =
        "这是一个足够长以至于放不进 SSO 缓冲区的字符串，用来强制每个元素都发生一次堆分配";

    alloc_tracker::reset();
    {
        std::vector<std::string> v;
        for (int i = 0; i < 200; ++i)
        {
            v.emplace_back(kLongText);
        }
    }
    const std::size_t alloc_str_plain = alloc_tracker::allocations;

    alloc_tracker::reset();
    {
        std::array<std::byte, 65536>        buffer{};
        std::pmr::monotonic_buffer_resource pool{buffer.data(), buffer.size()};
        std::pmr::vector<std::pmr::string>  v{&pool};
        for (int i = 0; i < 200; ++i)
        {
            v.emplace_back(kLongText);
        }
    }
    const std::size_t alloc_str_pmr = alloc_tracker::allocations;

    std::cout << "  装 200 个长字符串（每个都超过 SSO，必须单独分配）：\n";
    std::cout << "    vector<string>                : " << alloc_str_plain << " 次堆分配\n";
    std::cout << "    pmr::vector<pmr::string> + 栈 : " << alloc_str_pmr
              << " 次   <- 分配器会自动传播给元素，连每个字符串的缓冲区也从栈上的池里切\n";

    std::cout << "  四种标准 memory_resource：\n";
    std::cout << "    monotonic_buffer_resource    只分配不回收，析构时整块释放。"
                 "最快，适合「一波流」的场景\n";
    std::cout << "    unsynchronized_pool_resource 按大小分池，可回收，单线程\n";
    std::cout << "    synchronized_pool_resource   同上，带锁，多线程可用\n";
    std::cout << "    null_memory_resource         任何分配都抛 bad_alloc，"
                 "用来断言「这段代码绝不能分配内存」\n";

    std::cout << "  典型场景：游戏每帧的临时对象、请求级别的内存池、"
                 "实时系统里避免 malloc 抖动、嵌入式的固定内存池\n";
    std::cout << "  代价：每次分配多一次虚函数调用（换来的是类型不再被分配器污染）\n";
}

}  // namespace demo4_pmr

// ===========================================================================
// 5. std::scoped_lock
// ===========================================================================
namespace demo5_scoped_lock
{

struct Account
{
    std::mutex mutex;
    int        balance;
};

// C++11/14 的写法：先 std::lock 再用 adopt_lock 接管，三行且容易写错
void transfer_cpp11(Account& from, Account& to, int amount)
{
    std::lock(from.mutex, to.mutex);
    std::lock_guard<std::mutex> lock_from{from.mutex, std::adopt_lock};
    std::lock_guard<std::mutex> lock_to{to.mutex, std::adopt_lock};
    from.balance -= amount;
    to.balance += amount;
}

// C++17：一行，且靠 CTAD 连模板实参都不用写
void transfer(Account& from, Account& to, int amount)
{
    std::scoped_lock lock{from.mutex, to.mutex};
    from.balance -= amount;
    to.balance += amount;
}

void run()
{
    title("5. std::scoped_lock");

    std::cout << "  问题：同时锁两把锁时，如果两个线程的加锁顺序相反就会死锁\n";
    std::cout << "    线程 A: lock(a); lock(b);\n";
    std::cout << "    线程 B: lock(b); lock(a);   <- 经典的 ABBA 死锁\n";
    std::cout << "  scoped_lock 内部用免死锁算法（回退重试）一次性获取所有锁\n";

    Account alice{{}, 1000};
    Account bob{{}, 1000};

    // 两个线程用相反的方向反复转账。如果加锁有顺序问题，这里会死锁。
    constexpr int kRounds = 20000;
    std::thread   t1{[&] {
        for (int i = 0; i < kRounds; ++i)
        {
            transfer(alice, bob, 1);
        }
    }};
    std::thread   t2{[&] {
        for (int i = 0; i < kRounds; ++i)
        {
            transfer(bob, alice, 1);
        }
    }};
    const double  elapsed = time_ms([&] {
        t1.join();
        t2.join();
    });

    std::cout << "  两个线程各转账 " << kRounds << " 次（方向相反），耗时 " << std::fixed
              << std::setprecision(1) << elapsed << " ms，没有死锁\n"
              << std::defaultfloat;
    std::cout << "    最终余额: alice = " << alice.balance << " , bob = " << bob.balance
              << " , 总额 = " << (alice.balance + bob.balance) << "（守恒）\n";

    // 单独跑一次 C++11 写法，确认行为一致
    transfer_cpp11(alice, bob, 100);
    std::cout << "  C++11 写法（std::lock + 两个 adopt_lock）结果相同，但要写三行且容易漏\n";
    std::cout << "    转账 100 后: alice = " << alice.balance << " , bob = " << bob.balance
              << '\n';
    alice.balance += 100;
    bob.balance -= 100;

    std::cout << "  三个锁类型的分工：\n";
    std::cout << "    lock_guard   : 单个互斥量，最轻，不能提前解锁\n";
    std::cout << "    scoped_lock  : 零个或多个互斥量，免死锁（C++17 新增）\n";
    std::cout << "    unique_lock  : 单个互斥量，可延迟加锁/提前解锁/移动，配合条件变量用\n";
    std::cout << "  提醒：scoped_lock 不带参数时什么都不锁（合法但通常是笔误），"
                 "只锁一把时和 lock_guard 等价\n";
}

}  // namespace demo5_scoped_lock

// ===========================================================================
// 6. 数学特殊函数
// ===========================================================================
namespace demo6_special_math
{

void run()
{
    title("6. 数学特殊函数");

    std::cout << std::fixed << std::setprecision(6);
    std::cout << "  C++17 把一批数学物理里常用的特殊函数纳入了 <cmath>：\n";
    std::cout << "    std::beta(2, 3)                  = " << std::beta(2.0, 3.0)
              << "   (贝塔函数)\n";
    std::cout << "    std::riemann_zeta(2)             = " << std::riemann_zeta(2.0)
              << "   (黎曼 ζ 函数，理论值 π²/6 = " << (M_PI * M_PI / 6.0) << ")\n";
    std::cout << "    std::comp_ellint_1(0.5)          = " << std::comp_ellint_1(0.5)
              << "   (第一类完全椭圆积分)\n";
    std::cout << "    std::cyl_bessel_j(0, 1.0)        = " << std::cyl_bessel_j(0.0, 1.0)
              << "   (第一类柱贝塞尔函数)\n";
    std::cout << "    std::sph_bessel(0, 1.0)          = " << std::sph_bessel(0U, 1.0)
              << "   (球贝塞尔函数，等于 sin(x)/x = " << (std::sin(1.0) / 1.0) << ")\n";
    std::cout << "    std::legendre(2, 0.5)            = " << std::legendre(2U, 0.5)
              << "   (勒让德多项式 P2(x) = (3x²-1)/2 = " << ((3 * 0.25 - 1) / 2) << ")\n";
    std::cout << "    std::hermite(3, 1.0)             = " << std::hermite(3U, 1.0)
              << "   (厄米多项式 H3(x) = 8x³-12x)\n";
    std::cout << "    std::laguerre(2, 1.0)            = " << std::laguerre(2U, 1.0)
              << "   (拉盖尔多项式)\n";
    std::cout << "    std::expint(1.0)                 = " << std::expint(1.0)
              << "   (指数积分)\n";
    std::cout << "    std::assoc_legendre(2, 1, 0.5)   = " << std::assoc_legendre(2U, 1U, 0.5)
              << "   (连带勒让德函数)\n";
    std::cout << std::defaultfloat;

    std::cout << "  一共 21 个函数（含 f / l 后缀的单精度、长双精度版本）。\n";
    std::cout << "  典型场景：物理仿真、信号处理、统计分布、天线与光学计算、金融数学\n";
    std::cout << "  注意：MSVC 曾长期不支持这一组函数，跨平台项目要先确认工具链\n";
}

}  // namespace demo6_special_math

// ===========================================================================
// 7. 标准库的一批小扩展
// ===========================================================================
namespace demo7_small_additions
{

struct Heavy
{
    std::string name;
    explicit Heavy(std::string n) : name(std::move(n))
    {
        std::cout << "      Heavy(\"" << name << "\") 被构造\n";
    }
};

void run()
{
    title("7. 标准库的一批小扩展");

    // std::clamp
    std::cout << "  std::clamp(value, lo, hi)  —— 取代手写的 min(max(...))\n";
    std::cout << "    clamp(15, 0, 10) = " << std::clamp(15, 0, 10)
              << " , clamp(-5, 0, 10) = " << std::clamp(-5, 0, 10)
              << " , clamp(7, 0, 10) = " << std::clamp(7, 0, 10) << '\n';

    // std::gcd / std::lcm
    std::cout << "  std::gcd / std::lcm（<numeric>）\n";
    std::cout << "    gcd(48, 18) = " << std::gcd(48, 18) << " , lcm(4, 6) = " << std::lcm(4, 6)
              << '\n';

    // std::as_const
    {
        std::vector<int> v{3, 1, 2};
        const auto&      cv = std::as_const(v);
        static_assert(std::is_same_v<decltype(cv), const std::vector<int>&>, "加上了 const");
        std::cout << "  std::as_const(v) 强制走 const 重载（比如拿 cbegin 而不是 begin），"
                     "v.size() = "
                  << cv.size() << '\n';
    }

    // std::size / std::data / std::empty
    {
        int                    raw[5] = {1, 2, 3, 4, 5};
        const std::vector<int> vec{1, 2, 3};
        std::cout << "  std::size / std::data / std::empty 对数组和容器都能用：\n";
        std::cout << "    std::size(raw) = " << std::size(raw)
                  << " , std::size(vec) = " << std::size(vec)
                  << " , std::empty(vec) = " << std::boolalpha << std::empty(vec)
                  << std::noboolalpha << '\n';
        std::cout << "    好处：写泛型代码时不用再为「数组还是容器」分两套\n";
    }

    // map::try_emplace 与 insert_or_assign
    {
        std::map<std::string, Heavy> registry;
        registry.emplace("a", Heavy{"first"});

        std::cout << "  map::try_emplace —— key 已存在时不构造实参（emplace 做不到这点）：\n";
        std::cout << "    对已存在的 key 调 try_emplace:\n";
        const auto [it1, ok1] = registry.try_emplace("a", "should-not-be-built");
        std::cout << "      插入成功? " << std::boolalpha << ok1 << std::noboolalpha
                  << " , 现有值 = " << it1->second.name
                  << "  <- 注意上面没有打印构造信息\n";

        std::cout << "    对新 key 调 try_emplace:\n";
        const auto [it2, ok2] = registry.try_emplace("b", "second");
        std::cout << "      插入成功? " << std::boolalpha << ok2 << std::noboolalpha
                  << " , 值 = " << it2->second.name << '\n';

        std::cout << "  map::insert_or_assign —— 有则改、无则插，且告诉你是哪一种：\n";
        std::map<std::string, int> counters;
        const auto [it3, inserted3] = counters.insert_or_assign("hits", 1);
        std::cout << "    第一次 insert_or_assign(\"hits\", 1): 是新插入吗 = " << std::boolalpha
                  << inserted3 << std::noboolalpha << " , 值 = " << it3->second << '\n';
        const auto [it4, inserted4] = counters.insert_or_assign("hits", 2);
        std::cout << "    第二次 insert_or_assign(\"hits\", 2): 是新插入吗 = " << std::boolalpha
                  << inserted4 << std::noboolalpha << " , 值 = " << it4->second
                  << "（覆盖了旧值）\n";
        std::cout << "    对比 operator[]：它要求值类型可默认构造，而且分不清是插入还是覆盖\n";
    }

    // 节点句柄 extract / merge
    {
        std::map<std::string, int> from{{"a", 1}, {"b", 2}, {"c", 3}};
        std::map<std::string, int> to{{"c", 30}};

        // extract：把节点摘出来，可以改 key 再放回去，全程不重新分配内存
        auto node = from.extract("a");
        node.key() = "renamed";   // 改 key！以前只能「删掉再插入」
        to.insert(std::move(node));

        std::cout << "  节点句柄 extract：把节点摘出来改 key 再插回，不重新分配内存\n";
        std::cout << "    改名后 to 包含: ";
        for (const auto& [k, v] : to) std::cout << k << '=' << v << ' ';
        std::cout << '\n';

        // merge：把另一个容器的节点整体搬过来，冲突的留在原容器
        to.merge(from);
        std::cout << "  merge：整体搬移节点（不拷贝不分配），key 冲突的留在源容器\n";
        std::cout << "    合并后 to = ";
        for (const auto& [k, v] : to) std::cout << k << '=' << v << ' ';
        std::cout << " , from 剩下 = ";
        for (const auto& [k, v] : from) std::cout << k << '=' << v << ' ';
        std::cout << "（c 冲突所以留下了）\n";
    }

    // emplace_back 返回引用
    {
        std::vector<std::string> v;
        auto&                    ref = v.emplace_back("hello");
        ref += " world";
        std::cout << "  emplace_back 现在返回新元素的引用（C++14 返回 void）: " << v.back()
                  << '\n';
    }

    // std::sample
    {
        const std::vector<int> population{1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
        std::vector<int>       picked;
        std::sample(population.begin(), population.end(), std::back_inserter(picked), 4,
                    std::mt19937{42});
        std::cout << "  std::sample —— 从序列里等概率抽取 n 个（不重复）: ";
        for (const int v : picked) std::cout << v << ' ';
        std::cout << '\n';
    }

    // std::void_t 与 _v 后缀
    {
        std::cout << "  std::void_t —— 写「检测某成员是否存在」的 trait 的标准工具\n";
        std::cout << "  所有 type traits 都有了 _v 后缀的变量模板：\n";
        std::cout << "    C++14: std::is_integral<T>::value  ->  C++17: std::is_integral_v<T>\n";
        static_assert(std::is_integral_v<int>, "");
        static_assert(std::conjunction_v<std::is_integral<int>, std::is_signed<int>>, "");
        std::cout << "    新增逻辑组合 traits: conjunction（与）/ disjunction（或）"
                     "/ negation（非）\n";
    }

    // shared_ptr 支持数组
    {
        std::shared_ptr<int[]> arr{new int[4]{1, 2, 3, 4}};
        std::cout << "  shared_ptr<T[]> 终于支持数组（会正确调用 delete[]，还能用 []）: "
                  << arr[0] << ' ' << arr[1] << ' ' << arr[2] << ' ' << arr[3] << '\n';
        std::cout << "    注意 make_shared<T[]> 要到 C++20\n";
    }

    // std::not_fn
    {
        const std::vector<int> data{1, 2, 3, 4, 5, 6};
        const auto             is_even = [](int x) { return x % 2 == 0; };
        const auto count = std::count_if(data.begin(), data.end(), std::not_fn(is_even));
        std::cout << "  std::not_fn(pred) 取代被弃用的 not1 / not2，奇数个数 = " << count << '\n';
    }

    // std::uncaught_exceptions
    {
        std::cout << "  std::uncaught_exceptions() 返回「未处理异常的个数」，"
                     "取代只返回 bool 的 uncaught_exception()\n";
        std::cout << "    当前值 = " << std::uncaught_exceptions()
                  << "（析构函数里可以据此判断「我是不是正在栈展开中被调用」）\n";
    }

    std::cout << "  同时被移除或弃用的：std::auto_ptr、std::random_shuffle、"
                 "std::bind1st/bind2nd、std::ptr_fun、std::not1/not2\n";
}

}  // namespace demo7_small_additions

int main()
{
    std::cout << "===== C++17 标准库其他新特性 =====\n";
    demo1_parallel::run();
    demo2_charconv::run();
    demo3_invoke::run();
    demo4_pmr::run();
    demo5_scoped_lock::run();
    demo6_special_math::run();
    demo7_small_additions::run();
    std::cout << "\n全部示例结束。\n";
    return 0;
}
