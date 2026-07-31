// C++14 字面量与聚合初始化 配套示例
// 编译：g++ -std=c++14 -Wall -Wextra docs/cpp14/cpp14_literals_and_init_demo.cpp -o /tmp/cpp14_lit_demo
// 运行：/tmp/cpp14_lit_demo

#include <bitset>
#include <chrono>
#include <complex>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

namespace
{

void title(const char* text)
{
    std::cout << "\n--- " << text << " ---\n";
}

template <typename T>
std::string bits(T value)
{
    return std::bitset<sizeof(T) * 8>(static_cast<unsigned long long>(value)).to_string();
}

}  // namespace

// ===========================================================================
// 1. 二进制字面量 0b / 0B
// ===========================================================================
namespace demo1_binary
{

// 硬件寄存器的位域：0b 写法让「哪几位」一目了然，0x 写法要在脑子里换算
constexpr std::uint8_t kModeMask    = 0b0000'0111;   // 低 3 位是工作模式
constexpr std::uint8_t kSpeedMask   = 0b0001'1000;   // 第 3~4 位是速率
constexpr std::uint8_t kFlagEnable  = 0b0010'0000;   // 第 5 位：使能
constexpr std::uint8_t kFlagVerbose = 0b0100'0000;   // 第 6 位：详细日志
constexpr std::uint8_t kFlagReset   = 0b1000'0000;   // 第 7 位：复位

// 同一个常量的四种写法，值完全相同
constexpr int kAsBinary = 0b1010'0001;
constexpr int kAsOctal  = 0241;
constexpr int kAsDecimal = 161;
constexpr int kAsHex    = 0xA1;

static_assert(kAsBinary == kAsOctal && kAsBinary == kAsDecimal && kAsBinary == kAsHex,
              "四种进制写法是同一个值");
static_assert(0b1111'1111 == 255, "8 位全 1");
static_assert(0B1000'0000'0000'0000 == 32768, "大写 0B 同样合法");

std::uint8_t configure(std::uint8_t mode, std::uint8_t speed, bool verbose)
{
    std::uint8_t reg = 0b0000'0000;
    reg |= static_cast<std::uint8_t>(mode & kModeMask);
    reg |= static_cast<std::uint8_t>((speed << 3) & kSpeedMask);
    reg |= kFlagEnable;
    if (verbose)
    {
        reg |= kFlagVerbose;
    }
    return reg;
}

void run()
{
    title("1. 二进制字面量 0b / 0B");

    std::cout << "  0b1010'0001 = " << kAsBinary << " , 0241 = " << kAsOctal << " , 0xA1 = "
              << kAsHex << "   (同一个值)\n";

    std::cout << "  kModeMask    = " << bits(kModeMask) << "  (低 3 位)\n";
    std::cout << "  kSpeedMask   = " << bits(kSpeedMask) << "  (第 3~4 位)\n";
    std::cout << "  kFlagVerbose = " << bits(kFlagVerbose) << "  (第 6 位)\n";

    const std::uint8_t reg = configure(0b101, 0b10, true);
    std::cout << "  configure(mode=0b101, speed=0b10, verbose) = " << bits(reg) << " (0x"
              << std::hex << std::uppercase << static_cast<int>(reg) << std::dec
              << std::nouppercase << ")\n";
    std::cout << "    -> mode  = " << bits(static_cast<std::uint8_t>(reg & kModeMask)) << '\n';
    std::cout << "    -> 使能位 = " << std::boolalpha << ((reg & kFlagEnable) != 0)
              << " , 复位位 = " << ((reg & kFlagReset) != 0) << std::noboolalpha << '\n';

    // 位模式类的常量，二进制字面量的可读性优势最大
    constexpr std::uint32_t kAlternating = 0b0101'0101'0101'0101'0101'0101'0101'0101;
    std::cout << "  0b0101...（32 位交替） = 0x" << std::hex << std::uppercase << kAlternating
              << std::dec << std::nouppercase << " = " << bits(kAlternating) << '\n';
}

}  // namespace demo1_binary

// ===========================================================================
// 2. 数字分位符 '
// ===========================================================================
namespace demo2_separator
{

void run()
{
    title("2. 数字分位符 '");

    // 十进制按 3 位分组，是最常见的约定
    constexpr long long kBudget = 1'234'567'890;
    std::cout << "  1'234'567'890 = " << kBudget << '\n';

    // 十六进制按 4 位（16 位一组）分组，正好对应半个字
    constexpr std::uint32_t kMagic = 0xDEAD'BEEF;
    std::cout << "  0xDEAD'BEEF = " << std::hex << std::uppercase << kMagic << std::dec
              << std::nouppercase << " (十进制 " << kMagic << ")\n";

    // 二进制按 4 位或 8 位分组
    constexpr std::uint16_t kPattern = 0b1100'0011'1010'0101;
    std::cout << "  0b1100'0011'1010'0101 = " << kPattern << " = " << bits(kPattern) << '\n';

    // 八进制：分隔符在前导 0 之后
    constexpr int kPerm = 0'644;
    std::cout << "  0'644（八进制文件权限） = " << kPerm << '\n';

    // 浮点数：整数部分、小数部分、指数部分都能分组
    constexpr double kPi       = 3.141'592'653'589'793;
    constexpr double kAvogadro = 6.022'140'76e23;
    constexpr double kBig      = 1'000e1'0;
    std::cout << std::setprecision(16);
    std::cout << "  3.141'592'653'589'793 = " << kPi << '\n';
    std::cout << std::setprecision(10);
    std::cout << "  6.022'140'76e23 = " << kAvogadro << '\n';
    std::cout << "  1'000e1'0（指数里也能分组） = " << kBig << '\n';
    std::cout << std::setprecision(6);

    // 分隔符不参与数值，也不改变类型
    static_assert(1'000'000 == 1000000, "分隔符不影响数值");
    static_assert(std::is_same<decltype(1'000u), unsigned int>::value, "分隔符不影响类型");
    static_assert(0xFF'FF == 65535, "");

    // 和二进制字面量、后缀都能自由组合
    constexpr auto kMask = 0b1111'0000'1111'0000ULL;
    std::cout << "  0b1111'0000'1111'0000ULL = " << kMask << " (类型带 ULL 后缀)\n";

    // 一个真实场景：把「多少纳秒」写清楚
    constexpr long long kTimeoutNs = 1'500'000'000;   // 1.5 秒，一眼能数出位数
    std::cout << "  1'500'000'000 ns = " << kTimeoutNs / 1'000'000 << " ms\n";

    std::cout << "  非法写法（本文件未包含，会编译失败）：\n";
    std::cout << "    0x'FF   -> error: digit separator after base indicator\n";
    std::cout << "    1.'5    -> error: digit separator adjacent to decimal point\n";
    std::cout << "    1'000'  -> error: 分隔符不能结尾\n";
}

}  // namespace demo2_separator

// ===========================================================================
// 3. 聚合类成员初始化（NSDMI + 聚合初始化）
// ===========================================================================
namespace demo3_aggregate
{

// C++14 起：有默认成员初始化器（NSDMI）也仍然是聚合类型，
// 于是「带默认值的配置结构体」不需要写任何构造函数。
struct Config
{
    std::string host       = "127.0.0.1";
    int         port       = 8080;
    bool        tls        = false;
    int         timeout_ms = 3'000;
};

// C++11 想要同样的用法，只能自己写构造函数并把默认值抄一遍
struct ConfigCpp11
{
    std::string host;
    int         port;
    bool        tls;
    int         timeout_ms;

    explicit ConfigCpp11(std::string h    = "127.0.0.1",
                         int         p    = 8080,
                         bool        t    = false,
                         int         tout = 3000)
        : host(std::move(h)), port(p), tls(t), timeout_ms(tout)
    {
    }
};

// 下面这些都会让类**不再是聚合类型**，从而无法聚合初始化
struct NotAggregate1
{
    int x;
    NotAggregate1() {}   // 用户提供的构造函数
};

struct NotAggregate2
{
    int x;

private:
    int hidden = 0;      // 非 public 的非静态数据成员
};

struct NotAggregate3
{
    int x;
    virtual ~NotAggregate3() = default;   // 虚函数
};

// C++14 里有基类也不是聚合（C++17 放宽为允许 public 基类）
struct Base
{
    int b = 1;
};
struct DerivedNotAggregate : Base
{
    int d = 2;
};

std::string describe(const Config& c)
{
    return c.host + ':' + std::to_string(c.port) + (c.tls ? " tls" : " plain") + " timeout=" +
           std::to_string(c.timeout_ms) + "ms";
}

void run()
{
    title("3. 聚合类成员初始化");

    // 只写想改的字段，其余走 NSDMI 默认值
    const Config c1{};
    const Config c2{"10.0.0.1"};
    const Config c3{"10.0.0.1", 9090};
    const Config c4{"10.0.0.1", 9090, true};
    const Config c5{"10.0.0.1", 9090, true, 500};

    std::cout << "  Config{}                          -> " << describe(c1) << '\n';
    std::cout << "  Config{\"10.0.0.1\"}                -> " << describe(c2) << '\n';
    std::cout << "  Config{\"10.0.0.1\", 9090}          -> " << describe(c3) << '\n';
    std::cout << "  Config{\"10.0.0.1\", 9090, true}    -> " << describe(c4) << '\n';
    std::cout << "  Config{\"10.0.0.1\", 9090, true, 500} -> " << describe(c5) << '\n';
    std::cout << "  同样的写法在 -std=c++11 下编译失败：\n"
              << "    error: no matching function for call to 'Config::Config("
              << "<brace-enclosed initializer list>)'\n";

    const ConfigCpp11 old{"10.0.0.1", 9090};
    std::cout << "  C++11 手写构造函数版 -> " << old.host << ':' << old.port
              << "   (默认值抄了两遍，且要写 explicit 防隐式转换)\n";

    // 聚合初始化仍然禁止窄化转换，这是它比构造函数默认参数更安全的地方
    std::cout << "  Config{\"h\", 8080.5} 会编译失败：narrowing conversion from double to int\n";

    // 聚合初始化可以嵌套，也可以用于数组
    const Config pool[2]{{"a.example", 1}, {"b.example", 2, true}};
    std::cout << "  Config 数组: " << describe(pool[0]) << " | " << describe(pool[1]) << '\n';

    // 未列出的成员：有 NSDMI 用 NSDMI，没有 NSDMI 则值初始化（内置类型置零）。
    // 有意思的是 -Wmissing-field-initializers 只对「没有 NSDMI 的 c」报警，
    // 对有 NSDMI 的 b 保持沉默 —— 正好说明「省略 b 是设计意图，省略 c 可能是忘了」。
    // 这里压住警告只为让本示例零警告编译，去掉 pragma 就能看到它。
    struct Mixed
    {
        int a;
        int b = 7;
        int c;
    };
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
    const Mixed m{1};
#pragma GCC diagnostic pop
    std::cout << "  struct Mixed{int a; int b = 7; int c;}; Mixed{1} -> a=" << m.a << " b=" << m.b
              << " c=" << m.c << "   (b 走 NSDMI, c 被值初始化为 0)\n";
    std::cout << "    -Wmissing-field-initializers 只对没有 NSDMI 的 c 报警，对 b 不报\n";

    // 哪些写法会破坏聚合性
    std::cout << "  以下都不是聚合类型，无法 {} 聚合初始化：\n";
    std::cout << "    有用户提供的构造函数 / 有非 public 数据成员 / 有虚函数 / (C++14) 有基类\n";
    const DerivedNotAggregate d{};
    std::cout << "    DerivedNotAggregate 只能 {} 值初始化: b=" << d.b << " d=" << d.d
              << "   (C++17 起可写 {{1}, 2})\n";
}

}  // namespace demo3_aggregate

// ===========================================================================
// 4. 标准库自定义字面量
// ===========================================================================
namespace demo4_std_udl
{

void run()
{
    title("4. 标准库自定义字面量");

    // 4.1 <string> 的 s：让 "..." 直接是 std::string
    {
        using namespace std::literals::string_literals;

        auto plain = "hello";       // const char*
        auto real  = "hello"s;      // std::string
        static_assert(std::is_same<decltype(plain), const char*>::value, "");
        static_assert(std::is_same<decltype(real), std::string>::value, "");

        std::cout << "  auto plain = \"hello\";  类型是 const char*\n";
        std::cout << "  auto real  = \"hello\"s; 类型是 std::string，size = " << real.size()
                  << '\n';

        // 最实用的一点：拼接不再需要先造一个 std::string
        std::cout << "  \"a\"s + \"b\" + \"c\" = " << ("a"s + "b" + "c")
                  << "   （\"a\" + \"b\" 是指针相加，编译错误）\n";

        // s 字面量能正确处理嵌入的 '\0'，const char* 到这里就断了
        const auto with_null = "ab\0cd"s;
        std::cout << "  \"ab\\0cd\"s 的 size = " << with_null.size()
                  << "   (const char* 版本只会看到 2)\n";
    }

    // 4.2 <chrono> 的 h / min / s / ms / us / ns
    {
        using namespace std::literals::chrono_literals;

        auto timeout  = 250ms;
        auto interval = 2h + 30min;
        auto tiny     = 500ns;

        std::cout << "  250ms 的 count() = " << timeout.count() << " , 类型是 "
                  << "std::chrono::milliseconds\n";
        std::cout << "  2h + 30min = "
                  << std::chrono::duration_cast<std::chrono::minutes>(interval).count()
                  << " min   (单位换算在编译期完成)\n";
        std::cout << "  500ns 转成 microseconds（会截断，需要显式 duration_cast） = "
                  << std::chrono::duration_cast<std::chrono::microseconds>(tiny).count()
                  << " us\n";

        static_assert(std::is_same<decltype(250ms), std::chrono::milliseconds>::value,
                      "250ms 就是 milliseconds");
        static_assert(1s == 1000ms, "编译期单位换算");
        static_assert(1h == 3600s, "编译期单位换算");

        // 对比 C++11：同样的意思要写一长串
        const std::chrono::milliseconds timeout_cpp11(250);
        std::cout << "  C++11 写法 std::chrono::milliseconds(250) -> " << timeout_cpp11.count()
                  << "ms   (250ms 三个字符搞定)\n";

        // 直接喂给标准库接口，单位错误由类型系统拦住
        const auto t0 = std::chrono::steady_clock::now();
        std::this_thread::sleep_for(2ms);
        const auto elapsed = std::chrono::steady_clock::now() - t0;
        std::cout << "  sleep_for(2ms) 实际耗时 >= 2ms: " << std::boolalpha
                  << (elapsed >= 2ms) << std::noboolalpha << '\n';
    }

    // 4.3 <complex> 的 i / if / il
    {
        using namespace std::literals::complex_literals;

        const auto z  = 1.0 + 2.0i;    // complex<double>
        const auto zf = 3.0f + 4.0if;  // complex<float>

        std::cout << "  1.0 + 2.0i = " << z << " , 模 = " << std::abs(z) << '\n';
        std::cout << "  3.0f + 4.0if = " << zf << " , 模 = " << std::abs(zf) << '\n';
        static_assert(std::is_same<decltype(2.0i), std::complex<double>>::value, "i -> double");
        static_assert(std::is_same<decltype(2.0if), std::complex<float>>::value, "if -> float");
        static_assert(std::is_same<decltype(2.0il), std::complex<long double>>::value,
                      "il -> long double");
    }

    // 4.4 一次性引入全部：using namespace std::literals;
    {
        using namespace std::literals;
        std::cout << "  using namespace std::literals; 之后 \"x\"s / 5ms / 2i 都可用: "
                  << ("x"s + "y") << " , " << (5ms).count() << "ms , " << (2.0i) << '\n';
    }

    // 4.5 用户自己的 UDL 必须以下划线开头（不带下划线的后缀是标准保留的）
    std::cout << "  用户自定义后缀必须写成 _xx；不带下划线的后缀由标准保留\n";
}

}  // namespace demo4_std_udl

// ===========================================================================
// 5. [[deprecated]] 属性
// ===========================================================================
namespace demo5_deprecated
{

[[deprecated("请改用 encode_v2(data, options)")]] std::string encode_v1(const std::string& data)
{
    return "v1:" + data;
}

std::string encode_v2(const std::string& data, int /*options*/)
{
    return "v2:" + data;
}

[[deprecated]] typedef int LegacyHandle;

struct [[deprecated("请改用 NewCfg")]] LegacyCfg
{
    int value = 1;
};

[[deprecated("全局开关即将移除")]] int g_legacy_switch = 0;

namespace [[deprecated("整个命名空间将在 3.0 移除")]] legacy_api
{
int ping()
{
    return 1;
}
}  // namespace legacy_api

void run()
{
    title("5. [[deprecated]] 属性");

    // 这里故意用 pragma 压住警告，否则本示例无法做到「零警告编译」。
    // 把 pragma 去掉重新编译，就能看到下面注释里写的那些 -Wdeprecated-declarations 警告。
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    const LegacyHandle handle = 7;
    const LegacyCfg    cfg{};
    std::cout << "  encode_v1(\"payload\") = " << encode_v1("payload") << '\n';
    std::cout << "  encode_v2(\"payload\", 0) = " << encode_v2("payload", 0) << '\n';
    std::cout << "  LegacyHandle handle = " << handle << " , LegacyCfg::value = " << cfg.value
              << '\n';
    std::cout << "  g_legacy_switch = " << g_legacy_switch << " , legacy_api::ping() = "
              << legacy_api::ping() << '\n';
#pragma GCC diagnostic pop

    std::cout << "  去掉 #pragma 后，g++ 13.3 会报出这些警告：\n";
    std::cout << "    warning: 'LegacyHandle' is deprecated [-Wdeprecated-declarations]\n";
    std::cout << "    warning: 'std::string encode_v1(...)' is deprecated: "
              << "请改用 encode_v2(data, options)\n";
    std::cout << "    warning: 'LegacyCfg' is deprecated: 请改用 NewCfg\n";
    std::cout << "    warning: 'g_legacy_switch' is deprecated: 全局开关即将移除\n";
    std::cout << "    warning: 'legacy_api' is deprecated: 整个命名空间将在 3.0 移除\n";
    std::cout << "  注意：标准允许标注枚举项，但 g++ 13.3 对枚举项报 "
              << "'attribute ignored [-Wattributes]'\n";
}

}  // namespace demo5_deprecated

int main()
{
    std::cout << "===== C++14 字面量与聚合初始化 =====\n";
    demo1_binary::run();
    demo2_separator::run();
    demo3_aggregate::run();
    demo4_std_udl::run();
    demo5_deprecated::run();
    std::cout << "\n全部示例结束。\n";
    return 0;
}
