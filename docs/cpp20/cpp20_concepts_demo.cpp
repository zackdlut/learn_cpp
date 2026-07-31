// C++20 概念（Concepts）示例
//
// 编译：g++ -std=c++20 -Wall -Wextra cpp20_concepts_demo.cpp -o demo && ./demo
// 环境：g++ 13.3 / Ubuntu 24.04，零警告
//
// 配套文档：cpp20_concepts_tutorial.md

#include <concepts>
#include <iostream>
#include <iomanip>
#include <list>
#include <map>
#include <string>
#include <type_traits>
#include <vector>

// ============================================================
// 辅助：小节标题
// ============================================================
static void title(const char* s) {
    std::cout << "\n========== " << s << " ==========\n";
}

// ============================================================
// 1. 概念的定义：四种 requirements
// ============================================================
namespace part1 {

// 概念本质上就是一个「编译期返回 bool 的常量表达式」，
// 只不过它可以被当作约束使用，并且参与重载偏序。
template <typename T>
concept Small = sizeof(T) <= 4;

// requires 表达式里可以写四类要求
template <typename T>
concept Container = requires(T c, const T cc) {
    // (a) 简单要求：这个表达式必须能通过编译，不关心结果
    c.begin();
    c.end();
    c.clear();

    // (b) 类型要求：这个类型必须存在
    typename T::value_type;
    typename T::iterator;

    // (c) 复合要求：约束表达式的返回类型，且可要求 noexcept
    { c.size() } -> std::convertible_to<std::size_t>;
    { cc.empty() } noexcept -> std::same_as<bool>;

    // (d) 嵌套要求：在 requires 表达式内部再加一个布尔条件
    requires !std::is_void_v<typename T::value_type>;
};

template <typename T>
void describe(const char* name) {
    std::cout << "  " << std::left << std::setw(14) << name
              << " Small=" << std::boolalpha << std::setw(6) << Small<T>
              << " Container=" << Container<T> << "\n";
}

void run() {
    title("1. 概念定义：四种 requirements");

    describe<int>("int");
    describe<std::vector<int>>("vector<int>");
    describe<std::list<double>>("list<double>");
    describe<std::string>("string");

    // 概念可以直接当 bool 用（它就是个 constexpr bool 变量模板）
    static_assert(Small<char>);
    static_assert(!Small<double>);
    static_assert(Container<std::vector<int>>);
    static_assert(!Container<int>);
    std::cout << "\n  概念本身就是 constexpr bool，可直接用于 static_assert / if constexpr\n";

    if constexpr (Container<std::vector<int>>) {
        std::cout << "  if constexpr (Container<vector<int>>) 分支被选中\n";
    }
}

}  // namespace part1

// ============================================================
// 2. 四种施加约束的写法（等价）
// ============================================================
namespace part2 {

template <typename T>
concept Integral = std::is_integral_v<T>;

// 写法一：requires 子句放在模板参数列表之后
template <typename T>
    requires Integral<T>
T f1(T x) { return x + 1; }

// 写法二：尾置 requires 子句（放在函数签名之后）
template <typename T>
T f2(T x) requires Integral<T> { return x + 2; }

// 写法三：约束的模板参数（把 typename 换成概念名）
template <Integral T>
T f3(T x) { return x + 3; }

// 写法四：简写函数模板（约束的 auto 参数）
Integral auto f4(Integral auto x) { return x + 4; }

void run() {
    title("2. 四种施加约束的写法");
    std::cout << "  f1(10) = " << f1(10) << "   (requires 子句)\n";
    std::cout << "  f2(10) = " << f2(10) << "   (尾置 requires)\n";
    std::cout << "  f3(10) = " << f3(10) << "   (约束的模板参数)\n";
    std::cout << "  f4(10) = " << f4(10) << "   (简写函数模板 auto)\n";
    std::cout << "\n  四种写法语义完全等价，都会参与约束偏序。\n";
    std::cout << "  f4 的返回类型 `Integral auto` 还额外校验了返回值类型。\n";
}

}  // namespace part2

// ============================================================
// 3. 约束偏序（subsumption）：编译器如何挑「更特化」的重载
// ============================================================
namespace part3 {

template <typename T>
concept Integral = std::is_integral_v<T>;

// SignedIntegral 用「合取」的方式包含了 Integral，
// 于是编译器能证明 SignedIntegral 蕴含（subsume）Integral，前者更特化。
template <typename T>
concept SignedIntegral = Integral<T> && std::is_signed_v<T>;

template <typename T>
void call(T) { std::cout << "  [无约束模板] "; }

template <Integral T>
void call(T) { std::cout << "  [Integral]    "; }

template <SignedIntegral T>
void call(T) { std::cout << "  [SignedIntegral] "; }

// 反例：用 type_traits 直接写而不经过概念，无法建立蕴含关系。
// 下面两个概念在编译器看来是两个「原子约束」，彼此无关。
template <typename T>
concept AtomA = std::is_integral_v<T>;
template <typename T>
concept AtomB = std::is_integral_v<T> && std::is_signed_v<T>;

void run() {
    title("3. 约束偏序：更特化的重载胜出");

    std::cout << "call(3.14)  ->";
    call(3.14);
    std::cout << "double 只满足无约束版本\n";

    std::cout << "call(42u)   ->";
    call(42u);
    std::cout << "unsigned 满足 Integral，比无约束版本更特化\n";

    std::cout << "call(42)    ->";
    call(42);
    std::cout << "int 三个都满足，SignedIntegral 最特化\n";

    std::cout << "\n  关键：SignedIntegral 定义为 `Integral<T> && ...`，\n";
    std::cout << "  编译器按合取式逐项比对原子约束，才能判定蕴含关系。\n";
    std::cout << "  若写成 `std::is_integral_v<T> && std::is_signed_v<T>` 展开在两处，\n";
    std::cout << "  则是不同的原子约束，偏序建立不起来，会报「调用有歧义」。\n";
    std::cout << "  AtomA/AtomB 同时可用时是否蕴含：" << std::boolalpha
              << "见文档说明（此处仅定义未重载，避免编译期歧义）\n";
    static_assert(AtomA<int> && AtomB<int>);
}

}  // namespace part3

// ============================================================
// 4. requires requires：临时的、就地的约束
// ============================================================
namespace part4 {

// 第一个 requires 是「requires 子句」，第二个是「requires 表达式」。
// 适合一次性的约束，不值得单独起个概念名。
template <typename T>
    requires requires(T a, T b) { a + b; }
auto sum(T a, T b) { return a + b; }

// 检测成员函数是否存在（替代 C++17 的 void_t 探测）
template <typename T>
concept HasSerialize = requires(const T& t) {
    { t.serialize() } -> std::convertible_to<std::string>;
};

struct Json {
    std::string serialize() const { return "{\"k\":1}"; }
};
struct Plain {
    int v = 7;
};

template <typename T>
std::string dump(const T& t) {
    if constexpr (HasSerialize<T>) {
        return "serialize() -> " + t.serialize();
    } else {
        return "无 serialize()，回退到默认表示";
    }
}

void run() {
    title("4. requires requires 与成员探测");
    std::cout << "  sum(3, 4)          = " << sum(3, 4) << "\n";
    std::cout << "  sum(string, string)= " << sum(std::string("ab"), std::string("cd")) << "\n";
    std::cout << "  HasSerialize<Json> = " << std::boolalpha << HasSerialize<Json> << "\n";
    std::cout << "  HasSerialize<Plain>= " << HasSerialize<Plain> << "\n";
    std::cout << "  dump(Json{})  : " << dump(Json{}) << "\n";
    std::cout << "  dump(Plain{}) : " << dump(Plain{}) << "\n";
}

}  // namespace part4

// ============================================================
// 5. 与 C++17 SFINAE 的对比
// ============================================================
namespace part5 {

// --- C++17 写法：enable_if ---
template <typename T, typename = std::enable_if_t<std::is_integral_v<T>>>
T old_style(T x) { return x * 2; }

// --- C++20 写法 ---
template <std::integral T>
T new_style(T x) { return x * 2; }

void run() {
    title("5. 与 C++17 SFINAE 的对比");
    std::cout << "  C++17: template <typename T, typename = enable_if_t<is_integral_v<T>>>\n";
    std::cout << "  C++20: template <std::integral T>\n";
    std::cout << "  old_style(21) = " << old_style(21)
              << "   new_style(21) = " << new_style(21) << "\n";
    std::cout << "\n  行为一致，但三个关键差别：\n";
    std::cout << "  (1) 可读性：约束直接写在签名上，不再藏在默认模板参数里\n";
    std::cout << "  (2) 错误信息：违反约束时编译器直接指出「不满足哪个概念」\n";
    std::cout << "  (3) 偏序：enable_if 只能靠 tag dispatch 或标签排序，概念天然支持\n";
    std::cout << "\n  传 double 给 new_style 的报错节选（实测 g++ 13.3，逐字摘录）：\n";
    std::cout << "    error: no matching function for call to 'new_style(double)'\n";
    std::cout << "    note: candidate: 'template<class T> requires integral<T> T new_style(T)'\n";
    std::cout << "    note: constraints not satisfied\n";
    std::cout << "    note: required for the satisfaction of 'integral<T>' [with T = double]\n";
    std::cout << "    note: the expression 'is_integral_v<_Tp> [with _Tp = double]'\n";
    std::cout << "          evaluated to 'false'\n";
}

}  // namespace part5

// ============================================================
// 6. 标准概念库 <concepts>
// ============================================================
namespace part6 {

struct NoCopy {
    NoCopy() = default;
    NoCopy(const NoCopy&) = delete;
    NoCopy& operator=(const NoCopy&) = delete;
    NoCopy(NoCopy&&) = default;
    NoCopy& operator=(NoCopy&&) = default;
};

struct NoDefault {
    explicit NoDefault(int) {}
};

template <typename T>
static void row(const char* name) {
    std::cout << "  " << std::left << std::setw(16) << name
              << std::boolalpha
              << " default_initializable=" << std::setw(5) << std::default_initializable<T>
              << " copyable=" << std::setw(5) << std::copyable<T>
              << " movable=" << std::setw(5) << std::movable<T>
              << " equality_comparable=" << std::equality_comparable<T>
              << "\n";
}

void run() {
    title("6. 标准概念库 <concepts>");
    row<int>("int");
    row<std::string>("string");
    row<NoCopy>("NoCopy");
    row<NoDefault>("NoDefault");

    std::cout << "\n  常用标准概念分组：\n";
    std::cout << "    核心语言   : same_as, derived_from, convertible_to, common_with\n";
    std::cout << "    算术       : integral, signed_integral, unsigned_integral, floating_point\n";
    std::cout << "    对象/生命期: destructible, constructible_from, default_initializable,\n";
    std::cout << "                 move_constructible, copy_constructible, movable, copyable,\n";
    std::cout << "                 semiregular, regular\n";
    std::cout << "    比较       : equality_comparable, totally_ordered, three_way_comparable\n";
    std::cout << "    可调用     : invocable, regular_invocable, predicate, relation\n";
    std::cout << "    迭代器     : input_iterator, forward_iterator, ...（在 <iterator> 中）\n";
    std::cout << "    范围       : range, view, sized_range, ...（在 <ranges> 中）\n";

    static_assert(std::regular<int>);
    static_assert(std::semiregular<std::string>);
    static_assert(!std::copyable<NoCopy>);
    static_assert(std::movable<NoCopy>);
}

}  // namespace part6

// ============================================================
// 7. 实战：用概念给算法分层派发
// ============================================================
namespace part7 {

// 按迭代器能力选择不同实现——C++17 要靠 iterator_category 的 tag dispatch，
// C++20 直接用概念重载，并且偏序自动挑最强的那个。
template <std::input_iterator It>
std::string advance_strategy(It, It) {
    return "input_iterator      : 只能逐个 ++，distance 是 O(n)";
}

template <std::forward_iterator It>
std::string advance_strategy(It, It) {
    return "forward_iterator    : 可多趟遍历，仍需逐个 ++";
}

template <std::random_access_iterator It>
std::string advance_strategy(It, It) {
    return "random_access_iterator: 直接 it += n，distance 是 O(1)";
}

// 用概念约束「值类型」，而不只是迭代器本身
template <std::ranges::range R>
    requires std::integral<std::ranges::range_value_t<R>>
long long sum_integrals(const R& r) {
    long long s = 0;
    for (auto v : r) s += v;
    return s;
}

void run() {
    title("7. 实战：概念驱动的算法分层派发");

    std::vector<int> v{1, 2, 3, 4, 5};
    std::list<int> l{1, 2, 3};
    std::cout << "  vector<int>::iterator -> " << advance_strategy(v.begin(), v.end()) << "\n";
    std::cout << "  list<int>::iterator   -> " << advance_strategy(l.begin(), l.end()) << "\n";

    std::cout << "\n  sum_integrals(vector<int>) = " << sum_integrals(v) << "\n";
    std::cout << "  sum_integrals(list<int>)   = " << sum_integrals(l) << "\n";

    // 约束值类型：vector<string> 不满足，会在编译期被拒绝
    std::cout << "\n  sum_integrals 要求 range_value_t 是整型；\n";
    std::cout << "  传 vector<string> 会报「constraints not satisfied」，且指出是\n";
    std::cout << "  std::integral<std::ranges::range_value_t<R>> 这一条不满足。\n";

    std::map<std::string, int> m{{"a", 1}};
    std::cout << "\n  map 的迭代器能力：";
    std::cout << advance_strategy(m.begin(), m.end()) << "\n";
}

}  // namespace part7

// ============================================================
// 8. 概念约束类模板与成员函数
// ============================================================
namespace part8 {

// 概念不只能约束函数，也能约束类模板
template <std::totally_ordered T>
class SortedBox {
public:
    void add(T v) {
        auto it = data_.begin();
        while (it != data_.end() && *it < v) ++it;
        data_.insert(it, std::move(v));
    }

    // 成员函数级别的约束：只有 T 支持 operator<< 时才提供 print()
    void print() const
        requires requires(std::ostream& os, const T& t) { os << t; }
    {
        std::cout << "  [";
        for (std::size_t i = 0; i < data_.size(); ++i) {
            std::cout << (i ? ", " : "") << data_[i];
        }
        std::cout << "]\n";
    }

    std::size_t size() const { return data_.size(); }

private:
    std::vector<T> data_;
};

struct Opaque {
    int v;
    auto operator<=>(const Opaque&) const = default;
};

void run() {
    title("8. 概念约束类模板与成员函数");

    SortedBox<int> b;
    for (int x : {5, 1, 4, 2, 3}) b.add(x);
    std::cout << "  SortedBox<int> 插入 5,1,4,2,3 后：";
    b.print();

    SortedBox<Opaque> ob;
    ob.add(Opaque{3});
    ob.add(Opaque{1});
    std::cout << "  SortedBox<Opaque> size=" << ob.size()
              << "（Opaque 有 <=> 所以满足 totally_ordered）\n";
    std::cout << "  但 Opaque 没有 operator<<，调用 ob.print() 会编译失败：\n";
    std::cout << "    error: no matching function ... constraints not satisfied\n";
    std::cout << "  这就是「成员函数按需存在」——比 C++17 的 enable_if 成员优雅得多。\n";
}

}  // namespace part8

int main() {
    std::cout << "C++20 概念（Concepts）示例\n";
    std::cout << "__cpp_concepts = " << __cpp_concepts << "\n";

    part1::run();
    part2::run();
    part3::run();
    part4::run();
    part5::run();
    part6::run();
    part7::run();
    part8::run();

    std::cout << "\n";
    return 0;
}
