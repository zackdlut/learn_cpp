// C++14 标准库新特性 配套示例
// 编译：g++ -std=c++14 -Wall -Wextra -pthread docs/cpp14/cpp14_stdlib_demo.cpp -o /tmp/cpp14_std_demo
// 运行：/tmp/cpp14_std_demo

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <functional>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <numeric>
#include <set>
#include <shared_mutex>
#include <sstream>
#include <string>
#include <thread>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

// ---------------------------------------------------------------------------
// 0. 工具：全局 operator new 计数器
//
// 用来把「省了几次堆分配」变成可以打印的数字。只在明确开启的区间统计，
// 避免把 iostream 自己的分配也算进来。注意它不是线程安全的，只在单线程段用。
// ---------------------------------------------------------------------------
namespace alloc_stats
{

std::size_t calls   = 0;
std::size_t bytes   = 0;
bool        enabled = false;

void start()
{
    calls   = 0;
    bytes   = 0;
    enabled = true;
}

std::size_t stop()
{
    enabled = false;
    return calls;
}

}  // namespace alloc_stats

void* operator new(std::size_t n)
{
    if (alloc_stats::enabled)
    {
        ++alloc_stats::calls;
        alloc_stats::bytes += n;
    }
    void* p = std::malloc(n);
    if (p == nullptr)
    {
        throw std::bad_alloc();
    }
    return p;
}

void* operator new[](std::size_t n)
{
    return ::operator new(n);
}

// C++14 新增了「带大小的释放函数」（sized deallocation，N3778）。
// 定义了它，编译器就会在知道对象大小时调用这一版，分配器可以少存一份元数据。
void operator delete(void* p) noexcept
{
    std::free(p);
}

void operator delete(void* p, std::size_t) noexcept
{
    std::free(p);
}

void operator delete[](void* p) noexcept
{
    std::free(p);
}

void operator delete[](void* p, std::size_t) noexcept
{
    std::free(p);
}

namespace
{

void title(const char* text)
{
    std::cout << "\n--- " << text << " ---\n";
}

}  // namespace

// ===========================================================================
// 1. std::make_unique
// ===========================================================================
namespace demo1_make_unique
{

struct Widget
{
    int         id;
    std::string tag;

    Widget() : id(0), tag("default") {}
    Widget(int i, std::string t) : id(i), tag(std::move(t)) {}
};

// 「两个参数都要新建对象」是 C++11 的经典异常安全漏洞
void consume(std::unique_ptr<Widget> a, std::unique_ptr<Widget> b)
{
    std::cout << "    consume(" << a->tag << ", " << b->tag << ")\n";
}

void run()
{
    title("1. std::make_unique");

    // 1.1 基本用法：参数完美转发给构造函数
    auto w1 = std::make_unique<Widget>(1, "alpha");
    auto w2 = std::make_unique<Widget>();   // 无参构造
    std::cout << "  make_unique<Widget>(1, \"alpha\") -> id=" << w1->id << " tag=" << w1->tag
              << '\n';
    std::cout << "  make_unique<Widget>()            -> id=" << w2->id << " tag=" << w2->tag
              << '\n';

    // 1.2 异常安全：new 出现两次时，C++11 写法有泄漏窗口
    std::cout << "  C++11 写法 consume(unique_ptr<W>(new W), unique_ptr<W>(new W)):\n";
    std::cout << "    实参求值顺序未指定，可能是 new / new / 构造 / 构造，\n";
    std::cout << "    若第二个 new 之后抛异常，第一个裸指针还没被接管 -> 泄漏\n";
    std::cout << "  C++14 写法 consume(make_unique<W>(...), make_unique<W>(...)):\n";
    consume(std::make_unique<Widget>(2, "beta"), std::make_unique<Widget>(3, "gamma"));
    std::cout << "    每个裸指针在自己的函数调用里立刻被接管 -> 无泄漏窗口\n";

    // 1.3 数组形式：make_unique<T[]>(n) 会做值初始化
    auto arr = std::make_unique<int[]>(5);
    std::cout << "  make_unique<int[]>(5) 的元素（值初始化）=";
    for (int i = 0; i < 5; ++i)
    {
        std::cout << ' ' << arr[i];
    }
    std::cout << "   (new int[5] 不会置零)\n";

    // 1.4 make_unique 与 make_shared 的分配次数差别
    alloc_stats::start();
    {
        std::unique_ptr<Widget> a(new Widget(4, "raw-unique"));
    }
    const std::size_t n_raw_unique = alloc_stats::stop();

    alloc_stats::start();
    {
        auto a = std::make_unique<Widget>(5, "make-unique");
    }
    const std::size_t n_make_unique = alloc_stats::stop();

    alloc_stats::start();
    {
        std::shared_ptr<Widget> a(new Widget(6, "raw-shared"));
    }
    const std::size_t n_raw_shared = alloc_stats::stop();

    alloc_stats::start();
    {
        auto a = std::make_shared<Widget>(7, "make-shared");
    }
    const std::size_t n_make_shared = alloc_stats::stop();

    std::cout << "  堆分配次数实测（含 std::string 的 SSO 情况）:\n";
    std::cout << "    unique_ptr<W>(new W)  = " << n_raw_unique << '\n';
    std::cout << "    make_unique<W>(...)   = " << n_make_unique
              << "   (次数相同，赢的是异常安全，不是性能)\n";
    std::cout << "    shared_ptr<W>(new W)  = " << n_raw_shared << "   (对象 + 控制块，两次)\n";
    std::cout << "    make_shared<W>(...)   = " << n_make_shared
              << "   (对象与控制块合并，一次)\n";

    // 1.5 make_unique 做不到的事
    std::cout << "  make_unique 无法表达的情形（此时仍要用 unique_ptr(new ...)）:\n";
    std::cout << "    - 自定义删除器：unique_ptr<FILE, decltype(&fclose)>\n";
    std::cout << "    - 接管别人给的裸指针\n";
    std::cout << "    - 用花括号初始化列表：make_unique<vector<int>>({1,2,3}) 无法推导\n";
    auto vec = std::make_unique<std::vector<int>>(std::initializer_list<int>{1, 2, 3});
    std::cout << "      变通写法：显式写 std::initializer_list<int>{1,2,3}，size = " << vec->size()
              << '\n';
}

}  // namespace demo1_make_unique

// ===========================================================================
// 2. 元函数别名 _t
// ===========================================================================
namespace demo2_alias_t
{

// C++11：每次取 ::type 都要写 typename，噪音盖过逻辑
template <typename T>
typename std::remove_reference<typename std::remove_cv<T>::type>::type copy_of_cpp11(T&& v)
{
    return v;
}

// C++14：_t 别名把 typename 和 ::type 都消掉了
template <typename T>
std::remove_reference_t<std::remove_cv_t<T>> copy_of_cpp14(T&& v)
{
    return v;
}

// SFINAE 约束的写法差异
template <typename T>
typename std::enable_if<std::is_integral<T>::value, T>::type twice_cpp11(T v)
{
    return static_cast<T>(v * 2);
}

template <typename T>
std::enable_if_t<std::is_integral<T>::value, T> twice_cpp14(T v)
{
    return static_cast<T>(v * 2);
}

// C++14 标准库只给了 _t；_v 要到 C++17，但可以用变量模板自己补
template <typename T>
constexpr bool is_integral_v = std::is_integral<T>::value;

enum class Color : std::uint16_t
{
    Red,
    Green
};

void run()
{
    title("2. 元函数别名 _t");

    const int        i  = 21;
    const int&       ir = i;
    std::cout << "  copy_of_cpp11(ir) = " << copy_of_cpp11(ir) << " , copy_of_cpp14(ir) = "
              << copy_of_cpp14(ir) << "   (行为相同)\n";
    std::cout << "  twice_cpp11(21) = " << twice_cpp11(21) << " , twice_cpp14(21) = "
              << twice_cpp14(21) << '\n';

    // 每一对 _t 与 ::type 都是同一个类型
    static_assert(std::is_same<std::remove_reference_t<int&>,
                              typename std::remove_reference<int&>::type>::value,
                  "_t 就是 ::type 的别名");
    static_assert(std::is_same<std::decay_t<const int&>, int>::value, "decay_t");
    static_assert(std::is_same<std::conditional_t<true, int, double>, int>::value, "conditional_t");
    static_assert(std::is_same<std::common_type_t<int, double>, double>::value, "common_type_t");
    static_assert(std::is_same<std::underlying_type_t<Color>, std::uint16_t>::value,
                  "underlying_type_t");
    static_assert(std::is_same<std::make_signed_t<unsigned long>, long>::value, "make_signed_t");
    static_assert(std::is_same<std::tuple_element_t<1, std::tuple<int, char, double>>, char>::value,
                  "tuple_element_t");
    static_assert(std::is_same<std::result_of_t<std::plus<int>(int, int)>, int>::value,
                  "result_of_t");

    std::cout << "  以下写法在 C++14 中等价，右边少了 typename 和 ::type：\n";
    std::cout << "    typename std::remove_reference<T>::type   ->  std::remove_reference_t<T>\n";
    std::cout << "    typename std::enable_if<C, T>::type       ->  std::enable_if_t<C, T>\n";
    std::cout << "    typename std::decay<T>::type              ->  std::decay_t<T>\n";
    std::cout << "    typename std::tuple_element<N, T>::type   ->  std::tuple_element_t<N, T>\n";
    std::cout << "  is_integral_v<int> = " << std::boolalpha << is_integral_v<int>
              << "   (_v 是 C++17 的，C++14 里用变量模板自己写一行)\n";
    std::cout << std::noboolalpha;
}

}  // namespace demo2_alias_t

// ===========================================================================
// 3. 关联容器的异构查找
// ===========================================================================
namespace demo3_heterogeneous
{

// 一个「能和 std::string 比较、但不能隐式转成 std::string」的类型。
// 它能被用作查找键，本身就证明了查找过程没有构造临时 std::string。
struct KeyView
{
    const char* data;
    std::size_t size;
};

bool operator<(const KeyView& lhs, const std::string& rhs)
{
    return rhs.compare(0, std::string::npos, lhs.data, lhs.size) > 0;
}

bool operator<(const std::string& lhs, const KeyView& rhs)
{
    return lhs.compare(0, std::string::npos, rhs.data, rhs.size) < 0;
}

void run()
{
    title("3. 关联容器的异构查找");

    // 键故意超过 15 个字符，以绕开 std::string 的小字符串优化（SSO），
    // 这样「构造了一个临时 std::string」就一定伴随一次堆分配，可以被计数到。
    const char* probe = "a-very-long-lookup-key";

    const std::map<std::string, int>                classic{{probe, 1}, {"other-long-key-xxxx", 2}};
    const std::map<std::string, int, std::less<>>   transparent{{probe, 1},
                                                             {"other-long-key-xxxx", 2}};

    alloc_stats::start();
    const auto it1 = classic.find(probe);
    const std::size_t n_classic = alloc_stats::stop();

    alloc_stats::start();
    const auto it2 = transparent.find(probe);
    const std::size_t n_transparent = alloc_stats::stop();

    std::cout << "  map<string,int>              .find(const char*) 堆分配 " << n_classic
              << " 次   (构造了临时 std::string)\n";
    std::cout << "  map<string,int,std::less<>>  .find(const char*) 堆分配 " << n_transparent
              << " 次   (直接比较，零临时对象)\n";
    std::cout << "  两者都找到了同一个元素: " << (it1->second == it2->second ? "是" : "否")
              << " , value = " << it2->second << '\n';

    // 更强的证明：KeyView 无法转成 std::string，只有透明比较器能接受它
    const std::set<std::string, std::less<>> names{"alpha", "beta", "gamma"};
    const KeyView                            view{"beta", 4};
    const auto                               found = names.find(view);
    std::cout << "  set<string, std::less<>>.find(KeyView{\"beta\"}) -> "
              << (found != names.end() ? *found : std::string{"<未找到>"})
              << "   (KeyView 不能转成 string，用 std::less<string> 时这行编译不过)\n";

    // 支持异构查找的成员函数
    std::cout << "  transparent.count(probe)       = " << transparent.count(probe) << '\n';
    std::cout << "  transparent.lower_bound(probe) != end : " << std::boolalpha
              << (transparent.lower_bound(probe) != transparent.end()) << '\n';
    const auto range = transparent.equal_range(probe);
    std::cout << "  transparent.equal_range(probe) 的距离 = "
              << std::distance(range.first, range.second) << '\n';
    std::cout << std::noboolalpha;

    std::cout << "  注意：C++14 只覆盖有序容器（map/set/multimap/multiset）的\n";
    std::cout << "        find / count / lower_bound / upper_bound / equal_range；\n";
    std::cout << "        unordered_* 的异构查找要到 C++20，erase/extract 要到 C++23\n";
}

}  // namespace demo3_heterogeneous

// ===========================================================================
// 4. 通过类型寻址元组
// ===========================================================================
namespace demo4_get_by_type
{

// 给字段起「类型名」，用类型当索引，比数字索引可读得多
struct UserId
{
    long value;
};
struct UserName
{
    std::string value;
};
struct LoginCount
{
    int value;
};

using Record = std::tuple<UserId, UserName, LoginCount>;

void run()
{
    title("4. 通过类型寻址元组 std::get<T>");

    Record rec{UserId{1001}, UserName{"zack"}, LoginCount{42}};

    // C++11：只能用数字索引，改了字段顺序所有调用点都得跟着改
    std::cout << "  std::get<0>(rec).value = " << std::get<0>(rec).value << "   (数字索引)\n";

    // C++14：用类型索引，与字段顺序无关
    std::cout << "  std::get<UserId>(rec).value     = " << std::get<UserId>(rec).value << '\n';
    std::cout << "  std::get<UserName>(rec).value   = " << std::get<UserName>(rec).value << '\n';
    std::cout << "  std::get<LoginCount>(rec).value = " << std::get<LoginCount>(rec).value << '\n';

    // 可写
    std::get<LoginCount>(rec).value += 1;
    std::cout << "  自增后 LoginCount = " << std::get<LoginCount>(rec).value << '\n';

    // 对 std::pair 也适用（C++14）
    std::pair<int, std::string> p{7, "seven"};
    std::cout << "  std::get<std::string>(pair) = " << std::get<std::string>(p)
              << " , std::get<int>(pair) = " << std::get<int>(p) << '\n';

    std::cout << "  限制：类型在元组里出现多于一次时，std::get<T> 是编译错误\n";
    std::cout << "        std::tuple<int, int> t; std::get<int>(t);  // error: ambiguous\n";
    std::cout << "        所以这个特性适合「每个字段一个强类型」的设计，不适合裸 tuple<int,int>\n";
}

}  // namespace demo4_get_by_type

// ===========================================================================
// 5. std::shared_timed_mutex 与 std::shared_lock
// ===========================================================================
namespace demo5_shared_mutex
{

class Registry
{
public:
    // 读操作：共享锁，多个线程可同时进入
    std::string get(const std::string& key) const
    {
        std::shared_lock<std::shared_timed_mutex> lock(mutex_);
        const auto                                it = data_.find(key);
        std::this_thread::sleep_for(std::chrono::milliseconds(40));   // 模拟耗时读
        return it == data_.end() ? std::string{"<缺失>"} : it->second;
    }

    // 写操作：独占锁
    void set(const std::string& key, std::string value)
    {
        std::unique_lock<std::shared_timed_mutex> lock(mutex_);
        data_[key] = std::move(value);
    }

    bool try_get_for(const std::string& key, std::chrono::milliseconds timeout,
                     std::string& out) const
    {
        std::shared_lock<std::shared_timed_mutex> lock(mutex_, timeout);
        if (!lock.owns_lock())
        {
            return false;
        }
        const auto it = data_.find(key);
        out           = (it == data_.end() ? std::string{"<缺失>"} : it->second);
        return true;
    }

private:
    mutable std::shared_timed_mutex    mutex_;
    std::map<std::string, std::string> data_;
};

// 用普通 mutex 做同样的事：读也要排队
class ExclusiveRegistry
{
public:
    std::string get(const std::string& key) const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto                  it = data_.find(key);
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
        return it == data_.end() ? std::string{"<缺失>"} : it->second;
    }

    void set(const std::string& key, std::string value)
    {
        std::lock_guard<std::mutex> lock(mutex_);
        data_[key] = std::move(value);
    }

private:
    mutable std::mutex                 mutex_;
    std::map<std::string, std::string> data_;
};

template <typename R>
long long time_four_readers(const R& registry)
{
    const auto               t0 = std::chrono::steady_clock::now();
    std::vector<std::thread> readers;
    for (int i = 0; i < 4; ++i)
    {
        readers.emplace_back([&registry] { registry.get("host"); });
    }
    for (auto& t : readers)
    {
        t.join();
    }
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now() - t0)
        .count();
}

void run()
{
    title("5. std::shared_timed_mutex 与 std::shared_lock");

    Registry          shared_reg;
    ExclusiveRegistry excl_reg;
    shared_reg.set("host", "10.0.0.1");
    excl_reg.set("host", "10.0.0.1");

    std::cout << "  每个读操作内部 sleep 40ms，同时起 4 个读线程：\n";
    const long long shared_ms = time_four_readers(shared_reg);
    const long long excl_ms   = time_four_readers(excl_reg);
    std::cout << "    shared_timed_mutex + shared_lock 总耗时 = " << shared_ms
              << " ms   (4 个读并行，约等于一次读)\n";
    std::cout << "    普通 mutex + lock_guard       总耗时 = " << excl_ms
              << " ms   (4 个读串行，约等于四次读)\n";

    std::string out;
    const bool  ok = shared_reg.try_get_for("host", std::chrono::milliseconds(100), out);
    std::cout << "  try_get_for(100ms) 成功 = " << std::boolalpha << ok << " , 值 = " << out
              << std::noboolalpha << '\n';

    std::cout << "  要点：\n";
    std::cout << "    - C++14 只有带超时的 shared_timed_mutex；不带超时的 shared_mutex 是 C++17\n";
    std::cout << "    - shared_lock 是「共享所有权」的 RAII，unique_lock 才是独占\n";
    std::cout << "    - 临界区很短时它常常比普通 mutex 更慢（内部要维护读者计数）\n";
    std::cout << "    - 只在「读远多于写、且每次读耗时不短」时才有收益\n";
}

}  // namespace demo5_shared_mutex

// ===========================================================================
// 6. std::integer_sequence / index_sequence
// ===========================================================================
namespace demo6_integer_sequence
{

// C++14 之前，展开一个 tuple 到函数参数要自己手写「索引序列」的模板递归。
// 有了 index_sequence，标准库直接把索引包交给你。
template <typename F, typename Tuple, std::size_t... I>
auto apply_impl(F&& f, Tuple&& t, std::index_sequence<I...>)
    -> decltype(std::forward<F>(f)(std::get<I>(std::forward<Tuple>(t))...))
{
    return std::forward<F>(f)(std::get<I>(std::forward<Tuple>(t))...);
}

// 这就是 C++17 std::apply 的简化版
template <typename F, typename Tuple>
decltype(auto) apply14(F&& f, Tuple&& t)
{
    constexpr std::size_t n = std::tuple_size<std::decay_t<Tuple>>::value;
    return apply_impl(std::forward<F>(f), std::forward<Tuple>(t), std::make_index_sequence<n>{});
}

int sum3(int a, int b, int c)
{
    return a + b + c;
}

// 打印任意 tuple
template <typename Tuple, std::size_t... I>
void print_impl(const Tuple& t, std::index_sequence<I...>)
{
    // 用初始化列表的求值顺序保证「从左到右」
    const int dummy[] = {0, ((std::cout << (I == 0 ? "" : ", ") << std::get<I>(t)), 0)...};
    (void)dummy;
}

template <typename... Ts>
void print_tuple(const std::tuple<Ts...>& t)
{
    std::cout << '(';
    print_impl(t, std::make_index_sequence<sizeof...(Ts)>{});
    std::cout << ')';
}

// 用索引序列在编译期生成数组
template <std::size_t... I>
constexpr std::array<std::size_t, sizeof...(I)> squares_impl(std::index_sequence<I...>)
{
    return {{(I * I)...}};
}

template <std::size_t N>
constexpr std::array<std::size_t, N> squares()
{
    return squares_impl(std::make_index_sequence<N>{});
}

void run()
{
    title("6. std::integer_sequence / index_sequence");

    const auto args = std::make_tuple(1, 2, 3);
    std::cout << "  apply14(sum3, make_tuple(1,2,3)) = " << apply14(sum3, args)
              << "   (自己实现的 std::apply，C++17 才进标准)\n";

    std::cout << "  print_tuple(make_tuple(42, \"text\", 3.5)) = ";
    print_tuple(std::make_tuple(42, "text", 3.5));
    std::cout << '\n';

    constexpr auto sq = squares<8>();
    std::cout << "  编译期生成的平方表 squares<8>() =";
    for (const auto v : sq)
    {
        std::cout << ' ' << v;
    }
    std::cout << '\n';
    static_assert(sq[7] == 49, "编译期就算好了");

    std::cout << "  index_sequence 是 integer_sequence<std::size_t, ...> 的别名；\n";
    std::cout << "  make_index_sequence<N> 生成 0..N-1，由编译器内建，不是模板递归\n";
}

}  // namespace demo6_integer_sequence

// ===========================================================================
// 7. 其他较小的标准库改进
// ===========================================================================
namespace demo7_small
{

struct Sealed final
{
    int v = 1;
};

struct Open
{
    int v = 1;
};

class Buffer
{
public:
    explicit Buffer(std::size_t n) : data_(n, 0) {}

    // std::exchange 让「取旧值 + 设新值」变成一行，移动赋值的经典写法
    Buffer(Buffer&& other) noexcept : data_(std::move(other.data_)), generation_(std::exchange(other.generation_, 0))
    {
    }

    std::size_t generation() const { return generation_; }
    void        bump() { ++generation_; }

private:
    std::vector<unsigned char> data_;
    std::size_t                generation_ = 1;
};

void run()
{
    title("7. 其他较小的标准库改进");

    // 7.1 std::exchange：把「取出旧值 + 写入新值」合成一步
    int       a        = 5;
    const int previous = std::exchange(a, 9);
    std::cout << "  std::exchange(a=5, 9) 返回旧值 " << previous << " , a 现在是 " << a << '\n';

    Buffer b1(16);
    b1.bump();
    b1.bump();
    const std::size_t before = b1.generation();
    Buffer            b2(std::move(b1));
    std::cout << "  移动构造里用 std::exchange 重置源对象：源 generation " << before << " -> "
              << b1.generation() << " , 目标 = " << b2.generation() << '\n';

    // 7.2 std::quoted：带引号的字符串 I/O，能正确往返
    const std::string original = R"(路径 "C:\tmp\a b" 含引号与反斜杠)";
    std::ostringstream oss;
    oss << std::quoted(original);
    std::cout << "  std::quoted 写出 = " << oss.str() << '\n';

    std::istringstream iss(oss.str());
    std::string        round_trip;
    iss >> std::quoted(round_trip);
    std::cout << "  读回来是否与原串相同 = " << std::boolalpha << (round_trip == original)
              << std::noboolalpha << "   (普通 >> 会在空格处断开)\n";

    // 7.3 自由函数 cbegin / cend / crbegin / crend，可用于裸数组
    int raw[5] = {1, 2, 3, 4, 5};
    std::cout << "  std::cbegin/cend 作用于裸数组，累加 = "
              << std::accumulate(std::cbegin(raw), std::cend(raw), 0)
              << "   (成员函数写法对裸数组无能为力)\n";
    std::cout << "  std::crbegin 起的逆序遍历 =";
    for (auto it = std::crbegin(raw); it != std::crend(raw); ++it)
    {
        std::cout << ' ' << *it;
    }
    std::cout << '\n';

    // 7.4 std::make_reverse_iterator
    const std::vector<int> v{10, 20, 30};
    const auto             rit = std::make_reverse_iterator(v.end());
    std::cout << "  make_reverse_iterator(v.end()) 指向 " << *rit << '\n';

    // 7.5 std::is_final / std::is_null_pointer
    std::cout << "  is_final<Sealed> = " << std::boolalpha << std::is_final<Sealed>::value
              << " , is_final<Open> = " << std::is_final<Open>::value << '\n';
    std::cout << "  is_null_pointer<decltype(nullptr)> = "
              << std::is_null_pointer<decltype(nullptr)>::value << std::noboolalpha << '\n';

    // 7.6 双区间版本的 equal / mismatch / is_permutation：长度不同也安全
    const std::vector<int> lhs{1, 2, 3};
    const std::vector<int> rhs{1, 2, 3, 4};
    std::cout << "  C++11 三参数 equal(lhs.begin(), lhs.end(), rhs.begin()) = " << std::boolalpha
              << std::equal(lhs.begin(), lhs.end(), rhs.begin())
              << "   (只比前 3 个，长度不同也返回 true)\n";
    std::cout << "  C++14 四参数 equal(lhs.begin(), lhs.end(), rhs.begin(), rhs.end()) = "
              << std::equal(lhs.begin(), lhs.end(), rhs.begin(), rhs.end())
              << "   (长度不同直接 false，且不会读越界)\n";
    const std::vector<int> perm{3, 1, 2};
    std::cout << "  is_permutation(lhs, perm) = "
              << std::is_permutation(lhs.begin(), lhs.end(), perm.begin(), perm.end())
              << std::noboolalpha << '\n';

    // 7.7 透明比较器 std::less<>
    std::cout << "  std::less<>（即 std::less<void>）是异构比较的钥匙，"
              << "它有 is_transparent 成员类型\n";

    // 7.8 C++14 弃用/移除的东西
    std::cout << "  C++14 弃用清单：std::random_shuffle（用 std::shuffle）、std::auto_ptr"
              << "（用 unique_ptr）、\n";
    std::cout << "                  bind1st / bind2nd / ptr_fun / mem_fun（用 lambda 或 bind）\n";
}

}  // namespace demo7_small

int main()
{
    std::cout << "===== C++14 标准库新特性 =====\n";
    demo1_make_unique::run();
    demo2_alias_t::run();
    demo3_heterogeneous::run();
    demo4_get_by_type::run();
    demo5_shared_mutex::run();
    demo6_integer_sequence::run();
    demo7_small::run();
    std::cout << "\n全部示例结束。\n";
    return 0;
}
