// 用户自定义字面量（User-Defined Literals, UDL）配套示例
// 编译：g++ -std=c++20 -Wall -Wextra udl_demo.cpp -o udl_demo

#include <chrono>
#include <complex>
#include <cstdint>
#include <iostream>
#include <string>
#include <string_view>

// ---------------------------------------------------------------------------
// 1. 最小示例：三类 cooked（熟）字面量运算符
// ---------------------------------------------------------------------------
namespace demo1 {

// 整数字面量：参数只能是 unsigned long long
std::string operator""_tag(unsigned long long v) {
    return "int:" + std::to_string(v);
}

// 浮点字面量：参数只能是 long double
std::string operator""_tag(long double v) {
    return "float:" + std::to_string(static_cast<double>(v));
}

// 字符串字面量：参数固定为 (const char*, std::size_t)
std::string operator""_tag(const char* s, std::size_t len) {
    return "str(" + std::to_string(len) + "):" + std::string(s, len);
}

// 字符字面量
std::string operator""_tag(char c) { return std::string("char:") + c; }

void run() {
    std::cout << "--- 1. cooked 字面量 ---\n";
    std::cout << 42_tag << '\n';
    std::cout << 3.14_tag << '\n';
    std::cout << "hello"_tag << '\n';
    std::cout << 'A'_tag << '\n';
}

}  // namespace demo1

// ---------------------------------------------------------------------------
// 2. 典型用法：带单位的强类型
// ---------------------------------------------------------------------------
namespace units {

class Length {
public:
    constexpr explicit Length(long double meters) : meters_(meters) {}
    constexpr long double meters() const { return meters_; }

private:
    long double meters_;
};

constexpr Length operator+(Length a, Length b) {
    return Length(a.meters() + b.meters());
}
constexpr bool operator<(Length a, Length b) { return a.meters() < b.meters(); }

std::ostream& operator<<(std::ostream& os, Length l) {
    return os << static_cast<double>(l.meters()) << "m";
}

inline namespace literals {
// 每个后缀通常都要写「整数 + 浮点」两个重载，否则 1_km 与 1.0_km 只有一个能用
constexpr Length operator""_m(long double v) { return Length(v); }
constexpr Length operator""_m(unsigned long long v) {
    return Length(static_cast<long double>(v));
}
constexpr Length operator""_km(long double v) { return Length(v * 1000.0L); }
constexpr Length operator""_km(unsigned long long v) {
    return Length(static_cast<long double>(v) * 1000.0L);
}
constexpr Length operator""_cm(long double v) { return Length(v / 100.0L); }
constexpr Length operator""_cm(unsigned long long v) {
    return Length(static_cast<long double>(v) / 100.0L);
}
}  // namespace literals

void run() {
    std::cout << "\n--- 2. 单位强类型 ---\n";
    constexpr Length total = 1_km + 250_m + 30.5_cm;
    std::cout << "1km + 250m + 30.5cm = " << total << '\n';

    // 全部在编译期算完
    static_assert(1_km < 2_km);
    static_assert((100_cm).meters() == 1.0L);

    std::cout << "编译期常量：" << static_cast<double>(total.meters()) << " 米\n";
}

}  // namespace units

// ---------------------------------------------------------------------------
// 3. raw（生）字面量：拿到源码里原始的字符序列
// ---------------------------------------------------------------------------
namespace raw_demo {

// 参数只有一个 const char*，以 '\0' 结尾，内容是字面量在源码中的原始拼写
constexpr unsigned long long operator""_bin(const char* text) {
    unsigned long long result = 0;
    for (; *text != '\0'; ++text) {
        if (*text == '\'') continue;  // 跳过数字分隔符
        result = result * 2 + static_cast<unsigned long long>(*text - '0');
    }
    return result;
}

// 用 raw 形式可以接收超出 unsigned long long 范围的数字而不溢出
std::string operator""_bignum(const char* text) {
    return std::string("big:") + text;
}

void run() {
    std::cout << "\n--- 3. raw 字面量 ---\n";
    std::cout << "1011'0001_bin = " << 1011'0001_bin << '\n';
    static_assert(1111_bin == 15);
    std::cout << 123456789012345678901234567890_bignum << '\n';
}

}  // namespace raw_demo

// ---------------------------------------------------------------------------
// 4. 字面量运算符模板：字符逐个变成模板参数，可在编译期校验
// ---------------------------------------------------------------------------
namespace tmpl_demo {

template <char... Cs>
constexpr unsigned long long operator""_b() {
    static_assert(((Cs == '0' || Cs == '1' || Cs == '\'') && ...),
                  "二进制字面量只能包含 0 和 1");
    unsigned long long result = 0;
    auto push = [&result](char c) {
        if (c != '\'') result = result * 2 + static_cast<unsigned long long>(c - '0');
    };
    (push(Cs), ...);
    return result;
}

void run() {
    std::cout << "\n--- 4. 字面量运算符模板 ---\n";
    std::cout << "1010_b = " << 1010_b << '\n';
    static_assert(1000'0000_b == 128);
    // 1012_b;  // 编译期报错：二进制字面量只能包含 0 和 1
}

}  // namespace tmpl_demo

// ---------------------------------------------------------------------------
// 5. consteval + 抛异常：把「格式错误」变成编译错误
// ---------------------------------------------------------------------------
namespace check_demo {

constexpr std::uint8_t hex_value(char c) {
    if (c >= '0' && c <= '9') return static_cast<std::uint8_t>(c - '0');
    if (c >= 'a' && c <= 'f') return static_cast<std::uint8_t>(c - 'a' + 10);
    if (c >= 'A' && c <= 'F') return static_cast<std::uint8_t>(c - 'A' + 10);
    throw "非法的十六进制字符";
}

// consteval 强制只能在编译期求值，抛异常 == 编译失败
consteval std::uint32_t operator""_rgb(const char* s, std::size_t len) {
    if (len != 6) throw "颜色必须是 6 位十六进制，如 \"ff8800\"_rgb";
    std::uint32_t v = 0;
    for (std::size_t i = 0; i < len; ++i) v = (v << 4) | hex_value(s[i]);
    return v;
}

void run() {
    std::cout << "\n--- 5. 编译期校验 ---\n";
    constexpr std::uint32_t orange = "ff8800"_rgb;
    std::cout << std::hex << "0x" << orange << std::dec << '\n';
    // constexpr auto bad = "ff88"_rgb;    // 编译失败：位数不对
    // constexpr auto bad2 = "ffzz00"_rgb; // 编译失败：非法字符
}

}  // namespace check_demo

// ---------------------------------------------------------------------------
// 6. C++20：以字符串字面量作为非类型模板参数
// ---------------------------------------------------------------------------
namespace cpp20_demo {

template <std::size_t N>
struct FixedString {
    char data[N]{};
    constexpr FixedString(const char (&s)[N]) {
        for (std::size_t i = 0; i < N; ++i) data[i] = s[i];
    }
    constexpr std::string_view view() const { return {data, N - 1}; }
};

template <FixedString S>
constexpr std::string_view operator""_fixed() {
    return S.view();
}

void run() {
    std::cout << "\n--- 6. C++20 字符串模板参数 ---\n";
    constexpr std::string_view name = "user-defined-literal"_fixed;
    std::cout << name << " (长度 " << name.size() << ")\n";
}

}  // namespace cpp20_demo

// ---------------------------------------------------------------------------
// 7. 标准库自带的字面量
// ---------------------------------------------------------------------------
namespace std_demo {

void run() {
    using namespace std::string_literals;
    using namespace std::string_view_literals;
    using namespace std::chrono_literals;
    using namespace std::complex_literals;

    std::cout << "\n--- 7. 标准库字面量 ---\n";

    auto s = "abc"s;      // std::string，可以直接 +
    auto sv = "abc"sv;    // std::string_view，零拷贝
    std::cout << (s + "def") << " / " << sv.substr(1) << '\n';

    // 含内嵌 '\0' 的字符串，普通 const char* 会被截断
    auto with_nul = "a\0b"s;
    std::cout << "\"a\\0b\"s 的长度 = " << with_nul.size() << '\n';

    auto timeout = 1500ms + 2s;
    std::cout << "1500ms + 2s = " << timeout.count() << "ms\n";

    auto z = 1.0 + 2.0i;
    std::cout << "1.0 + 2.0i = " << z << '\n';
}

}  // namespace std_demo

int main() {
    demo1::run();
    units::run();
    raw_demo::run();
    tmpl_demo::run();
    check_demo::run();
    cpp20_demo::run();
    std_demo::run();
    return 0;
}
