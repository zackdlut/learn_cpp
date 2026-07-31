// C++14 放松的 constexpr 与变量模板 配套示例
// 编译：g++ -std=c++14 -Wall -Wextra docs/cpp14/cpp14_constexpr_and_variable_template_demo.cpp -o /tmp/cpp14_cx_demo
// 运行：/tmp/cpp14_cx_demo

#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <string>
#include <type_traits>
#include <vector>

namespace
{

void title(const char* text)
{
    std::cout << "\n--- " << text << " ---\n";
}

}  // namespace

// ===========================================================================
// 1. 放松的 constexpr：同一个算法的 C++11 写法与 C++14 写法
// ===========================================================================
namespace demo1_relaxed
{

// ---- 1.1 阶乘：C++11 只能一条 return，于是循环写成递归 ----
constexpr long long factorial_cpp11(int n)
{
    return n <= 1 ? 1 : n * factorial_cpp11(n - 1);
}

// C++14：局部变量 + for 循环 + 就地修改，读起来就是普通函数
constexpr long long factorial_cpp14(int n)
{
    long long result = 1;
    for (int i = 2; i <= n; ++i)
    {
        result *= i;
    }
    return result;
}

// ---- 1.2 最大公约数：C++11 靠三目嵌套，C++14 直接 while ----
constexpr int gcd_cpp11(int a, int b)
{
    return b == 0 ? a : gcd_cpp11(b, a % b);
}

constexpr int gcd_cpp14(int a, int b)
{
    while (b != 0)
    {
        const int t = b;
        b           = a % b;
        a           = t;
    }
    return a;
}

// ---- 1.3 素数判定：C++11 需要一个辅助函数把循环变量伪装成参数 ----
constexpr bool has_divisor_from(int n, int d)
{
    return d * d > n ? false : (n % d == 0 ? true : has_divisor_from(n, d + 1));
}

constexpr bool is_prime_cpp11(int n)
{
    return n < 2 ? false : !has_divisor_from(n, 2);
}

// C++14：辅助函数没了，逻辑一眼可读
constexpr bool is_prime_cpp14(int n)
{
    if (n < 2)
    {
        return false;
    }
    for (int d = 2; d * d <= n; ++d)
    {
        if (n % d == 0)
        {
            return false;
        }
    }
    return true;
}

// ---- 1.4 编译期生成查找表：C++11 几乎无法做到 ----
// std::array 的非 const operator[] 到 C++17 才是 constexpr，所以 C++14 里
// 自己包一层裸数组。它是字面类型（无自定义构造、析构平凡、成员都是字面类型）。
template <std::size_t N>
struct Table
{
    int values[N];

    constexpr int  operator[](std::size_t i) const { return values[i]; }
    constexpr std::size_t size() const { return N; }
};

template <std::size_t N>
constexpr Table<N> make_prime_table()
{
    Table<N>    t{};      // 聚合初始化，全部置零
    std::size_t filled = 0;
    for (int candidate = 2; filled < N; ++candidate)
    {
        if (is_prime_cpp14(candidate))
        {
            t.values[filled] = candidate;   // 就地修改：C++14 明确允许
            ++filled;
        }
    }
    return t;
}

// ---- 1.5 编译期排序：C++14 放松之后才现实 ----
template <std::size_t N>
constexpr Table<N> sorted(Table<N> t)
{
    for (std::size_t i = 0; i + 1 < N; ++i)
    {
        for (std::size_t j = 0; j + 1 < N - i; ++j)
        {
            if (t.values[j] > t.values[j + 1])
            {
                const int tmp    = t.values[j];
                t.values[j]      = t.values[j + 1];
                t.values[j + 1]  = tmp;
            }
        }
    }
    return t;
}

// ---- 1.6 编译期字符串哈希：FNV-1a，需要循环 ----
constexpr std::uint64_t fnv1a(const char* s)
{
    std::uint64_t hash = 14695981039346656037ULL;
    while (*s != '\0')
    {
        hash ^= static_cast<std::uint64_t>(static_cast<unsigned char>(*s));
        hash *= 1099511628211ULL;
        ++s;
    }
    return hash;
}

// ---- 1.7 浮点数值算法：牛顿迭代求平方根 ----
constexpr double abs_c(double v)
{
    return v < 0.0 ? -v : v;
}

// C++11 版本：迭代必须写成递归，还要把状态全部塞进参数
constexpr double sqrt_cpp11(double x, double guess, int depth)
{
    return depth == 0 || abs_c(guess * guess - x) < 1e-12
               ? guess
               : sqrt_cpp11(x, (guess + x / guess) / 2.0, depth - 1);
}

constexpr double sqrt_cpp14(double x)
{
    if (x < 0.0)
    {
        return -1.0;
    }
    double guess = x > 1.0 ? x : 1.0;
    for (int i = 0; i < 40; ++i)
    {
        const double next = (guess + x / guess) / 2.0;
        if (abs_c(next - guess) < 1e-15)
        {
            return next;
        }
        guess = next;
    }
    return guess;
}

// ---- 1.8 constexpr 非静态成员函数不再隐式 const（N3598）----
struct Accumulator
{
    int total = 0;
    int count = 0;

    // C++11：constexpr 成员函数隐式为 const，这个函数根本写不出来
    constexpr void add(int v)
    {
        total += v;
        ++count;
    }

    constexpr int average() const { return count == 0 ? 0 : total / count; }
};

constexpr int average_of_three()
{
    Accumulator acc{};
    acc.add(10);
    acc.add(20);
    acc.add(60);
    return acc.average();
}

// 编译期断言：下面每一条通过编译，就是「真的在编译期算完了」的证明
static_assert(factorial_cpp11(20) == factorial_cpp14(20), "两种写法结果一致");
static_assert(factorial_cpp14(20) == 2432902008176640000LL, "20! 的值");
static_assert(gcd_cpp11(1071, 462) == gcd_cpp14(1071, 462), "gcd 一致");
static_assert(gcd_cpp14(1071, 462) == 21, "gcd(1071,462) = 21");
static_assert(is_prime_cpp11(997) && is_prime_cpp14(997), "997 是素数");
static_assert(!is_prime_cpp14(1000), "1000 不是素数");
static_assert(average_of_three() == 30, "constexpr 成员函数可以修改成员");
static_assert(fnv1a("cpp14") != fnv1a("cpp11"), "不同字符串哈希不同");
static_assert(sqrt_cpp14(2.0) > 1.41421356 && sqrt_cpp14(2.0) < 1.41421357, "sqrt(2) 精度");

constexpr Table<12> kPrimes       = make_prime_table<12>();
constexpr Table<5>  kUnsortedSeed = Table<5>{{42, 7, 19, 3, 25}};
constexpr Table<5>  kSorted       = sorted(kUnsortedSeed);

static_assert(kPrimes[0] == 2 && kPrimes[11] == 37, "编译期素数表");
static_assert(kSorted[0] == 3 && kSorted[4] == 42, "编译期排序");

// 编译期算出来的值可以当数组长度、模板实参、case 标签用
int  runtime_array[kPrimes[5]];   // 长度 = 第 6 个素数 = 13
enum : std::uint64_t
{
    kRouteKey = fnv1a("/api/v1/users")
};

void run()
{
    title("1. 放松的 constexpr");

    std::cout << "  factorial_cpp11(20) = " << factorial_cpp11(20) << '\n';
    std::cout << "  factorial_cpp14(20) = " << factorial_cpp14(20) << "   (循环写法，结果相同)\n";
    std::cout << "  gcd_cpp14(1071, 462) = " << gcd_cpp14(1071, 462) << '\n';
    std::cout << "  is_prime_cpp14(997) = " << std::boolalpha << is_prime_cpp14(997) << '\n';

    std::cout << "  编译期素数表 kPrimes =";
    for (std::size_t i = 0; i < kPrimes.size(); ++i)
    {
        std::cout << ' ' << kPrimes[i];
    }
    std::cout << '\n';

    std::cout << "  编译期排序 {42,7,19,3,25} ->";
    for (std::size_t i = 0; i < kSorted.size(); ++i)
    {
        std::cout << ' ' << kSorted[i];
    }
    std::cout << '\n';

    std::cout << "  sizeof(runtime_array)/sizeof(int) = " << sizeof(runtime_array) / sizeof(int)
              << "   (数组长度来自 kPrimes[5])\n";
    std::cout << "  fnv1a(\"/api/v1/users\") = 0x" << std::hex << std::uppercase
              << static_cast<std::uint64_t>(kRouteKey) << std::dec << std::nouppercase << '\n';

    std::cout << std::setprecision(15);
    std::cout << "  sqrt_cpp14(2.0) = " << sqrt_cpp14(2.0) << '\n';
    std::cout << "  sqrt_cpp11(2.0, 2.0, 40) = " << sqrt_cpp11(2.0, 2.0, 40)
              << "   (递归版，状态全塞进参数)\n";
    std::cout << std::setprecision(6);

    std::cout << "  constexpr 成员函数修改成员后 average = " << average_of_three()
              << "   (C++11 不可能：constexpr 成员隐式 const)\n";

    // 同一个 constexpr 函数在运行期语境里就是普通函数
    int n = 0;
    std::cout << "  请注意：运行期调用也完全合法。输入用变量模拟：n = " << n << '\n';
    std::cout << "  is_prime_cpp14(n + 991) 运行期求值 = " << is_prime_cpp14(n + 991) << '\n';
    std::cout << std::noboolalpha;
}

}  // namespace demo1_relaxed

// ===========================================================================
// 2. 变量模板
// ===========================================================================
namespace demo2_variable_template
{

// ---- 2.1 C++14：一行就够 ----
template <typename T>
constexpr T pi = T(3.1415926535897932384626433832795028841971693993751L);

// ---- 2.2 C++11 的两种替代方案 ----
// 方案 A：函数模板 —— 每次用都要写括号，写不进需要「变量」的地方
template <typename T>
constexpr T pi_fn()
{
    return T(3.1415926535897932384626433832795028841971693993751L);
}

// 方案 B：类模板的静态成员 —— 声明与定义分离，用起来要写 ::value
template <typename T>
struct PiHolder
{
    static constexpr T value = T(3.1415926535897932384626433832795028841971693993751L);
};
template <typename T>
constexpr T PiHolder<T>::value;   // C++14 及之前必须有类外定义（C++17 起 inline 变量免了）

// ---- 2.3 变量模板可以特化 ----
template <typename T>
constexpr const char* type_tag = "unknown";
template <>
constexpr const char* type_tag<int> = "int";
template <>
constexpr const char* type_tag<double> = "double";
template <>
constexpr const char* type_tag<std::string> = "std::string";

// ---- 2.4 最重要的用途：给 traits 写 _v 简写（C++17 标准库才自带）----
template <typename T>
constexpr bool is_pointer_v = std::is_pointer<T>::value;
template <typename T>
constexpr bool is_integral_v = std::is_integral<T>::value;
template <typename A, typename B>
constexpr bool is_same_v = std::is_same<A, B>::value;

// 用起来的差别：::value 消失了
static_assert(is_pointer_v<int*>, "int* 是指针");
static_assert(!is_pointer_v<int>, "int 不是指针");
static_assert(is_same_v<int, signed int>, "int 与 signed int 同类型");

// ---- 2.5 也能带非类型模板参数 ----
template <std::size_t N>
constexpr std::size_t power_of_two = std::size_t{1} << N;

static_assert(power_of_two<10> == 1024, "2^10");
static_assert(power_of_two<20> == 1048576, "2^20");

// ---- 2.6 非 constexpr 的变量模板：每个实例化各有一份存储 ----
template <typename T>
int instance_counter = 0;

// ---- 2.7 类内的变量模板 = 静态成员变量模板 ----
struct Limits
{
    template <typename T>
    static constexpr T max_ratio = T(1) / T(3);
};

void run()
{
    title("2. 变量模板");

    std::cout << std::setprecision(20);
    std::cout << "  pi<float>       = " << pi<float> << '\n';
    std::cout << "  pi<double>      = " << pi<double> << '\n';
    std::cout << "  pi<long double> = " << pi<long double> << "   (精度随 T 变化)\n";
    std::cout << std::setprecision(6);

    std::cout << "  C++11 方案 A：pi_fn<double>()        = " << std::setprecision(15)
              << pi_fn<double>() << '\n';
    std::cout << "  C++11 方案 B：PiHolder<double>::value = " << PiHolder<double>::value
              << std::setprecision(6) << '\n';
    static_assert(pi<double> == pi_fn<double>(), "三种写法值相同");
    static_assert(pi<double> == PiHolder<double>::value, "三种写法值相同");

    std::cout << "  type_tag<int>         = " << type_tag<int> << '\n';
    std::cout << "  type_tag<std::string> = " << type_tag<std::string> << '\n';
    std::cout << "  type_tag<char>        = " << type_tag<char> << "   (未特化，走主模板)\n";

    std::cout << "  is_pointer_v<int*> = " << std::boolalpha << is_pointer_v<int*>
              << " , is_integral_v<double> = " << is_integral_v<double>
              << "   (不用再写 ::value)\n";
    std::cout << std::noboolalpha;

    std::cout << "  power_of_two<10> = " << power_of_two<10> << " , power_of_two<20> = "
              << power_of_two<20> << '\n';

    // 非 constexpr 变量模板：int 的计数和 std::string 的计数互不干扰
    ++instance_counter<int>;
    ++instance_counter<int>;
    ++instance_counter<std::string>;
    std::cout << "  instance_counter<int> = " << instance_counter<int>
              << " , instance_counter<std::string> = " << instance_counter<std::string>
              << "   (各自独立的存储)\n";

    std::cout << std::setprecision(15);
    std::cout << "  Limits::max_ratio<double> = " << Limits::max_ratio<double> << '\n';
    std::cout << std::setprecision(6);

    // 变量模板与放松的 constexpr 合起来用：编译期算出的常量按类型参数化
    std::cout << "  pi<double> * 2 的编译期值 = " << std::setprecision(15) << pi<double> * 2
              << std::setprecision(6) << '\n';
}

}  // namespace demo2_variable_template

// ===========================================================================
// 3. 两个特性合用：编译期构建、运行期零开销
// ===========================================================================
namespace demo3_together
{

using demo1_relaxed::fnv1a;

// 用编译期哈希把「字符串分派」变成 switch —— 运行期没有任何字符串比较
constexpr std::uint64_t operator"" _hash(const char* s, std::size_t)
{
    return fnv1a(s);
}

const char* route(const std::string& path)
{
    switch (fnv1a(path.c_str()))
    {
        case "/health"_hash:
            return "HealthHandler";
        case "/api/v1/users"_hash:
            return "UserHandler";
        case "/api/v1/orders"_hash:
            return "OrderHandler";
        default:
            return "NotFound";
    }
}

void run()
{
    title("3. 合用：编译期哈希 + switch 分派");

    const std::vector<std::string> paths{"/health", "/api/v1/users", "/api/v1/orders", "/nope"};
    for (const auto& p : paths)
    {
        std::cout << "  route(\"" << p << "\") -> " << route(p) << '\n';
    }
    std::cout << "  case 标签是编译期常量，运行期没有一次字符串比较\n";
}

}  // namespace demo3_together

int main()
{
    std::cout << "===== C++14 放松的 constexpr 与变量模板 =====\n";
    demo1_relaxed::run();
    demo2_variable_template::run();
    demo3_together::run();
    std::cout << "\n全部示例结束。\n";
    return 0;
}
