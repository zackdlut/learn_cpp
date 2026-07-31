// C++17 语法简化 配套示例
// 编译：g++ -std=c++17 -Wall -Wextra docs/cpp17/cpp17_syntax_demo.cpp -o /tmp/cpp17_syntax_demo
// 运行：/tmp/cpp17_syntax_demo

#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <map>
#include <mutex>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace
{

void title(const char* text)
{
    std::cout << "\n--- " << text << " ---\n";
}

}  // namespace

// ===========================================================================
// 1. 结构化绑定
// ===========================================================================
namespace demo1_structured_bindings
{

// 情形三要求：所有非静态数据成员都是 public，且都在同一个类里
struct Point
{
    int x;
    int y;
};

struct Reading
{
    std::string sensor;
    double      value;
    bool        valid;
};

// 让自定义类型支持结构化绑定，需要「三件套」：
// tuple_size 特化、tuple_element 特化、get<I>（成员或 ADL 自由函数）
class Version
{
public:
    Version(int major, int minor, int patch) : major_(major), minor_(minor), patch_(patch) {}

    template <std::size_t I>
    int get() const
    {
        if constexpr (I == 0)
        {
            return major_;
        }
        else if constexpr (I == 1)
        {
            return minor_;
        }
        else
        {
            return patch_;
        }
    }

private:
    int major_;
    int minor_;
    int patch_;
};

}  // namespace demo1_structured_bindings

// 三件套里的两件必须在 std 命名空间里特化
namespace std
{
template <>
struct tuple_size<demo1_structured_bindings::Version> : integral_constant<size_t, 3>
{
};

template <size_t I>
struct tuple_element<I, demo1_structured_bindings::Version>
{
    using type = int;
};
}  // namespace std

namespace demo1_structured_bindings
{

std::map<std::string, int> make_scores()
{
    return {{"alice", 90}, {"bob", 82}, {"carol", 77}};
}

void run()
{
    title("1. 结构化绑定");

    // 情形一：数组
    int    coords[3] = {10, 20, 30};
    auto [cx, cy, cz] = coords;
    std::cout << "  数组: auto [cx, cy, cz] = coords; -> " << cx << ' ' << cy << ' ' << cz << '\n';

    // 情形二：tuple-like（tuple / pair / array）
    auto [id, name, score] = std::make_tuple(1, std::string{"zack"}, 99.5);
    std::cout << "  tuple: " << id << ' ' << name << ' ' << score << '\n';

    std::array<int, 2> arr{7, 8};
    auto [a0, a1] = arr;
    std::cout << "  array: " << a0 << ' ' << a1 << '\n';

    // 情形三：所有成员都 public 的类
    Reading r{"temp", 36.6, true};
    auto [sensor, value, valid] = r;
    std::cout << "  struct: " << sensor << ' ' << value << ' ' << std::boolalpha << valid
              << std::noboolalpha << '\n';

    // 自定义类型：靠 tuple_size / tuple_element / get 三件套
    Version v{1, 14, 2};
    auto [maj, min, pat] = v;
    std::cout << "  自定义类型 Version: " << maj << '.' << min << '.' << pat << '\n';

    // 值 / 引用 / 常引用：决定的是那个隐藏对象怎么初始化
    Point p{1, 2};

    auto [bx, by] = p;   // 隐藏对象是 p 的副本
    bx = 100;
    std::cout << "  auto [bx, by] = p;  改 bx 后 bx = " << bx << " 而 p.x = " << p.x
              << " , by = " << by << "   (改的是副本)\n";

    auto& [rx, ry] = p;  // 隐藏对象是 p 的引用
    rx = 100;
    std::cout << "  auto& [rx, ry] = p; 改 rx 后 p.x = " << p.x << "   (改的是本体)\n";

    const auto& [kx, ky] = p;
    std::cout << "  const auto& [kx, ky] = p; -> " << kx << ',' << ky << "   (只读，无拷贝)\n";

    // decltype 给出的是「被绑定成员的类型」，不是引用类型
    static_assert(std::is_same_v<decltype(bx), int>, "值绑定 -> int");
    static_assert(std::is_same_v<decltype(rx), int>, "引用绑定的 decltype 仍是 int");
    static_assert(std::is_same_v<decltype(kx), const int>, "const 绑定 -> const int");
    std::cout << "  decltype(rx) 是 int 而不是 int&（绑定名不是引用变量，是成员的别名）\n";

    // 最常用的场景：遍历 map
    const auto scores = make_scores();
    std::cout << "  遍历 map: ";
    for (const auto& [who, point] : scores)
    {
        std::cout << who << '=' << point << ' ';
    }
    std::cout << "\n    (C++11 要写 kv.first / kv.second，还容易漏掉 pair<const K,V> 的 const)\n";

    // 与 std::tie 的差别
    int         tie_id    = 0;
    std::string tie_name;
    std::tie(tie_id, tie_name) = std::make_tuple(2, std::string{"tie"});
    std::cout << "  std::tie 需要预先声明变量并要求可赋值: " << tie_id << ' ' << tie_name << '\n';
    std::cout << "  结构化绑定则是声明，支持只可移动类型，也不需要默认构造\n";

    // 接收多返回值：insert 返回 pair<iterator, bool>
    std::map<std::string, int> m;
    if (auto [it, inserted] = m.emplace("key", 1); inserted)
    {
        std::cout << "  emplace 成功，值 = " << it->second << '\n';
    }

    // C++17 的限制
    std::cout << "  C++17 的限制：\n";
    std::cout << "    - 不能加 constexpr（error: structured binding declaration cannot be "
                 "'constexpr'）\n";
    std::cout << "    - 加 static 是 C++20 才允许（g++ 报 -Wc++20-extensions）\n";
    std::cout << "    - 不能只绑定一部分，个数必须完全匹配（没有 std::ignore 的等价物）\n";
    std::cout << "    - 标准上不能被 lambda 捕获（C++20 才放开；不过 g++ 13 未诊断）\n";
}

}  // namespace demo1_structured_bindings

// ===========================================================================
// 2. 带初始值设定项的 if / switch
// ===========================================================================
namespace demo2_init_statement
{

std::map<std::string, int> registry{{"host", 1}, {"port", 8080}};

enum class Status
{
    Ok,
    Retry,
    Fatal
};

Status classify(int code)
{
    if (code == 0)
    {
        return Status::Ok;
    }
    return code < 500 ? Status::Retry : Status::Fatal;
}

std::mutex g_mutex;
int        g_shared = 0;

void run()
{
    title("2. 带初始值设定项的 if / switch");

    // C++14：it 泄漏到外层作用域，后面还能不小心用到
    {
        auto it = registry.find("port");
        if (it != registry.end())
        {
            std::cout << "  C++14 写法: port = " << it->second << '\n';
        }
        // it 在这里仍然可见
    }

    // C++17：it 的作用域被收紧到 if / else 之内
    if (auto it = registry.find("port"); it != registry.end())
    {
        std::cout << "  C++17 写法: port = " << it->second << "   (it 只在 if 内可见)\n";
    }
    else
    {
        std::cout << "  未找到 port\n";
    }

    // else 分支同样能看到初始化的变量
    if (auto it = registry.find("missing"); it != registry.end())
    {
        std::cout << "  找到了 " << it->second << '\n';
    }
    else
    {
        std::cout << "  else 分支也能用 it: it == end() 为 " << std::boolalpha
                  << (it == registry.end()) << std::noboolalpha << '\n';
    }

    // switch 也支持
    switch (const Status s = classify(404); s)
    {
        case Status::Ok:
            std::cout << "  switch: 成功\n";
            break;
        case Status::Retry:
            std::cout << "  switch: 可重试（s 只在 switch 内可见）\n";
            break;
        case Status::Fatal:
            std::cout << "  switch: 致命错误\n";
            break;
    }

    // 与锁配合：把「加锁 + 判断」写在一起，锁的作用域也被收紧
    if (std::lock_guard<std::mutex> lock(g_mutex); g_shared == 0)
    {
        g_shared = 42;
        std::cout << "  if (lock_guard lock(m); cond) 形式，锁与判断同作用域，g_shared = "
                  << g_shared << '\n';
    }

    // 也能配合结构化绑定，这是 C++17 最常见的组合写法
    if (auto [it, ok] = registry.emplace("timeout", 3000); ok)
    {
        std::cout << "  组合写法 if (auto [it, ok] = m.emplace(...); ok) -> 插入了 "
                  << it->first << '=' << it->second << '\n';
    }
}

}  // namespace demo2_init_statement

// ===========================================================================
// 3. inline 变量
// ===========================================================================
namespace demo3_inline_variable
{

// 头文件里可以直接定义全局常量，多个 TU 包含也不会重复定义，
// 且所有 TU 看到的是同一个对象（同一个地址）。
inline constexpr int         kMaxRetries = 5;
inline const std::string     kAppName    = "learn_cpp";
inline std::int64_t          g_counter   = 0;   // 非 const 的全局状态也可以

// C++14 的三种变通做法，都有缺点
namespace cpp14_workarounds
{
// A. static：每个 TU 一份副本，地址不同，浪费空间且可能语义错误
static const int kByStatic = 5;
// B. extern 声明 + 某个 .cpp 里定义：要维护两处，头文件里看不到值
// C. 函数返回引用：每次调用有函数调用开销（虽然通常会被内联）
inline const std::string& app_name()
{
    static const std::string name = "learn_cpp";
    return name;
}
}  // namespace cpp14_workarounds

struct Config
{
    // C++17：类内 static 成员可以就地定义，不需要类外再写一遍
    inline static int         instances = 0;
    inline static std::string prefix    = "cfg::";

    // static constexpr 成员在 C++17 里隐式就是 inline，
    // 因此下面这个即使被 ODR-use（取地址）也不需要类外定义。
    static constexpr int kVersion = 17;

    Config() { ++instances; }
};

void run()
{
    title("3. inline 变量");

    std::cout << "  inline constexpr int kMaxRetries = " << kMaxRetries << '\n';
    std::cout << "  inline const std::string kAppName = " << kAppName << '\n';

    g_counter += 3;
    std::cout << "  inline 的非 const 全局变量 g_counter = " << g_counter
              << "   (所有 TU 共享同一个对象)\n";

    Config c1;
    Config c2;
    std::cout << "  类内 inline static: Config::instances = " << Config::instances
              << " , prefix = " << Config::prefix << '\n';

    // 取地址 = ODR-use。C++14 里这需要一句类外定义 `constexpr int Config::kVersion;`，
    // 否则链接报 undefined reference；C++17 起不需要。
    const int* p = &Config::kVersion;
    std::cout << "  取 static constexpr 成员的地址成功，*p = " << *p
              << "   (C++17 起隐式 inline，无需类外定义)\n";

    std::cout << "  C++14 的变通做法及其缺点：\n";
    std::cout << "    static const     -> 每个 TU 一份副本，地址不同（本 TU 的值 "
              << cpp14_workarounds::kByStatic << "）\n";
    std::cout << "    extern + 一处定义 -> 要维护两处，头文件里看不到值\n";
    std::cout << "    函数返回静态引用  -> " << cpp14_workarounds::app_name()
              << "（能用，但语法绕）\n";
}

}  // namespace demo3_inline_variable

// ===========================================================================
// 4. 新的标准属性
// ===========================================================================
namespace demo4_attributes
{

// [[nodiscard]] 标在函数上
[[nodiscard]] int compute_checksum(const std::string& s)
{
    int sum = 0;
    for (const char ch : s)
    {
        sum += static_cast<unsigned char>(ch);
    }
    return sum;
}

// 也能标在类型上：所有返回该类型的函数都自动受保护
struct [[nodiscard]] ErrorCode
{
    int value;
    explicit operator bool() const { return value != 0; }
};

ErrorCode write_all(const std::string& data)
{
    return ErrorCode{data.empty() ? 1 : 0};
}

// [[maybe_unused]]：参数、局部变量、函数、成员都能标
void handle([[maybe_unused]] int debug_id, const std::string& payload)
{
    [[maybe_unused]] const std::size_t original_size = payload.size();
    std::cout << "  handle(): payload = " << payload << '\n';
}

// [[fallthrough]]：告诉编译器「这里的贯穿是故意的」
std::string classify(int n)
{
    std::string trace;
    switch (n)
    {
        case 1:
            trace += "one->";
            [[fallthrough]];   // 有意贯穿，不会触发 -Wimplicit-fallthrough
        case 2:
            trace += "two";
            break;
        case 3:
            trace += "three";
            break;
        default:
            trace += "other";
            break;
    }
    return trace;
}

void run()
{
    title("4. 新的标准属性");

    // 正确用法：返回值被使用
    const int sum = compute_checksum("cpp17");
    std::cout << "  compute_checksum(\"cpp17\") = " << sum << '\n';

    if (const ErrorCode ec = write_all("data"); !ec)
    {
        std::cout << "  write_all(\"data\") 成功\n";
    }

    handle(7, "hello");
    std::cout << "  classify(1) = " << classify(1) << "   ([[fallthrough]] 使 1 贯穿到 2)\n";
    std::cout << "  classify(3) = " << classify(3) << '\n';

    // 故意忽略返回值：用 pragma 压住警告，否则本示例无法零警告编译
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-result"
    compute_checksum("ignored");
    write_all("ignored");
#pragma GCC diagnostic pop

    std::cout << "  去掉 #pragma 后，g++ 13.3 会报：\n";
    std::cout << "    warning: ignoring return value of 'int compute_checksum(...)', "
                 "declared with attribute 'nodiscard' [-Wunused-result]\n";
    std::cout << "    warning: ignoring returned value of type 'ErrorCode', "
                 "declared with attribute 'nodiscard' [-Wunused-result]\n";
    std::cout << "  去掉 [[fallthrough]] 后（需 -Wimplicit-fallthrough）：\n";
    std::cout << "    warning: this statement may fall through [-Wimplicit-fallthrough=]\n";
    std::cout << "  [[maybe_unused]] 抑制的是 -Wunused-parameter / -Wunused-variable\n";
}

}  // namespace demo4_attributes

// ===========================================================================
// 5. 嵌套命名空间与其他小语法
// ===========================================================================
// C++17：一行写完，不用套三层大括号
namespace company::product::detail
{

int magic()
{
    return 17;
}

}  // namespace company::product::detail

// C++14 的等价写法要写成三层嵌套：
// namespace company { namespace product { namespace detail { ... } } }

namespace demo5_misc
{

// C++17：static_assert 的消息可以省略
static_assert(sizeof(int) >= 4);
static_assert(sizeof(void*) == 8, "本示例假定 64 位平台");

// C++17：模板模板参数可以用 typename（以前只能用 class）
template <template <typename...> typename Container, typename T>
Container<T> make_one(T value)
{
    return Container<T>{value};
}

// C++17：using 声明可以包展开，多重继承时合并基类的成员
struct Walk
{
    std::string act() const { return "walk"; }
};
struct Swim
{
    std::string act(int) const { return "swim"; }
};

template <typename... Bases>
struct Combined : Bases...
{
    using Bases::act...;   // C++17 的包展开 using 声明
};

void run()
{
    title("5. 嵌套命名空间与其他小语法");

    std::cout << "  namespace company::product::detail 一行声明 -> magic() = "
              << company::product::detail::magic() << '\n';

    // __has_include：C++17 标准化，用来做「头文件存在性」的条件编译
#if __has_include(<optional>)
    std::cout << "  __has_include(<optional>) 为真 -> 可以直接用 std::optional\n";
#else
    std::cout << "  没有 <optional>，需要回退到自己的实现\n";
#endif
#if __has_include(<tbb/tbb.h>)
    std::cout << "  __has_include(<tbb/tbb.h>) 为真 -> 并行算法有 TBB 后端\n";
#else
    std::cout << "  __has_include(<tbb/tbb.h>) 为假 -> 本机没装 TBB\n";
#endif

    std::cout << "  static_assert 可以省略消息（C++17）\n";

    const auto v = make_one<std::vector>(42);
    std::cout << "  模板模板参数写 typename（C++17）: make_one<std::vector>(42).front() = "
              << v.front() << '\n';

    const Combined<Walk, Swim> creature;
    std::cout << "  using Bases::act...; 合并重载 -> " << creature.act() << " / "
              << creature.act(1) << '\n';
}

}  // namespace demo5_misc

int main()
{
    std::cout << "===== C++17 语法简化 =====\n";
    demo1_structured_bindings::run();
    demo2_init_statement::run();
    demo3_inline_variable::run();
    demo4_attributes::run();
    demo5_misc::run();
    std::cout << "\n全部示例结束。\n";
    return 0;
}
