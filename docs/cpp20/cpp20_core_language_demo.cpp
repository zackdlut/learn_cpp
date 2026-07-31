// C++20 核心语言特性示例
//
// 编译：g++ -std=c++20 -Wall -Wextra cpp20_core_language_demo.cpp -o demo && ./demo
// 环境：g++ 13.3 / Ubuntu 24.04，零警告
//
// 配套文档：cpp20_core_language_tutorial.md

#include <cctype>
#include <cmath>
#include <compare>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <memory>
#include <set>
#include <string>
#include <type_traits>
#include <vector>

static void title(const char* s) {
    std::cout << "\n========== " << s << " ==========\n";
}

// ============================================================
// 1. 指定初始化器（designated initializers）
// ============================================================
namespace part1 {

struct Config {
    int         port       = 8080;
    int         timeout_ms = 3000;
    bool        verbose    = false;
    const char* host       = "localhost";
};

struct Rect {
    int x, y, w, h;
};

static void show(const char* tag, const Config& c) {
    std::cout << "  " << std::left << std::setw(34) << tag
              << " host=" << std::setw(10) << c.host
              << " port=" << std::setw(6) << c.port
              << " timeout=" << std::setw(6) << c.timeout_ms
              << " verbose=" << std::boolalpha << c.verbose << "\n";
}

void run() {
    title("1. 指定初始化器");

    Config def{};
    show("Config{}", def);

    // 只写关心的字段，其余用默认值
    Config c1{.port = 9090};
    show("{.port = 9090}", c1);

    Config c2{.port = 443, .verbose = true};
    show("{.port=443, .verbose=true}", c2);

    // 跳过中间字段是允许的，但顺序必须和声明顺序一致
    Config c3{.timeout_ms = 500, .host = "example.com"};
    show("{.timeout_ms=500, .host=...}", c3);

    // 用在函数实参上，调用点自解释
    auto connect = [](const Config& c) {
        std::cout << "  connect() 收到 host=" << c.host << " port=" << c.port << "\n";
    };
    connect({.port = 6379, .host = "redis.local"});

    Rect r{.x = 1, .y = 2, .w = 30, .h = 40};
    std::cout << "  Rect{.x=1,.y=2,.w=30,.h=40} -> " << r.x << "," << r.y
              << "," << r.w << "," << r.h << "\n";

    std::cout << "\n  C++20 的限制（比 C 的指定初始化器严格），实测报错原文：\n";
    std::cout << "    - 顺序必须与成员声明顺序一致，{.y=2,.x=1} 报：\n";
    std::cout << "        error: designator order for field 'P::x' does not match\n";
    std::cout << "               declaration order in 'P'\n";
    std::cout << "    - 不能与位置初始化混用，{1, .y=2} 报：\n";
    std::cout << "        error: either all initializer clauses should be designated\n";
    std::cout << "               or none of them should be\n";
    std::cout << "    - 不支持数组的指定初始化：int a[3]={[1]=5} 编译错误\n";
    std::cout << "    - 不支持嵌套/范围语法 .a.b=1 或 [0 ... 9]=0（那些是 C 或 GNU 扩展）\n";
    std::cout << "    - 只能用于聚合类型（无用户声明的构造函数、无私有非静态成员等）\n";
}

}  // namespace part1

// ============================================================
// 2. 三路比较运算符 <=>
// ============================================================
namespace part2 {

// 只写一行 = default，就得到全部六个比较运算符
struct Version {
    int major = 0;
    int minor = 0;
    int patch = 0;
    auto operator<=>(const Version&) const = default;
};

// 自定义 <=>：按字段优先级比较
struct Employee {
    std::string name;
    int level = 0;

    // 先按 level 降序，再按 name 升序
    std::strong_ordering operator<=>(const Employee& o) const {
        if (auto c = o.level <=> level; c != 0) return c;   // 注意 o 在左，实现降序
        return name <=> o.name;
    }
    bool operator==(const Employee& o) const = default;
};

// 三种比较类别
struct StrongT { int v; auto operator<=>(const StrongT&) const = default; };
struct WeakT {
    std::string s;
    // 忽略大小写比较 -> 等价但不相同 -> weak_ordering
    std::weak_ordering operator<=>(const WeakT& o) const {
        auto lower = [](std::string x) {
            for (auto& ch : x) ch = static_cast<char>(std::tolower(ch));
            return x;
        };
        return lower(s) <=> lower(o.s);
    }
    bool operator==(const WeakT& o) const { return (*this <=> o) == 0; }
};

static const char* order_name(std::strong_ordering) { return "strong_ordering"; }
static const char* order_name(std::weak_ordering) { return "weak_ordering"; }
static const char* order_name(std::partial_ordering) { return "partial_ordering"; }

void run() {
    title("2. 三路比较运算符 <=>");

    Version a{1, 2, 3}, b{1, 3, 0};
    std::cout << "  Version{1,2,3} vs {1,3,0}: "
              << std::boolalpha
              << " <  " << (a < b)
              << " >  " << (a > b)
              << " == " << (a == b)
              << " != " << (a != b)
              << " <= " << (a <= b)
              << " >= " << (a >= b) << "\n";
    std::cout << "  以上六个运算符全部来自一行 `auto operator<=>(const Version&) const = default;`\n";

    // <=> 直接使用
    auto r = a <=> b;
    std::cout << "\n  (a <=> b) < 0 ? " << (r < 0) << "   类别: "
              << order_name(a <=> b) << "\n";

    std::cout << "\n  三种比较类别：\n";
    std::cout << "    " << std::left << std::setw(18) << order_name(StrongT{1} <=> StrongT{2})
              << " 等价即相同，可替换（int、string）\n";
    std::cout << "    " << std::setw(18) << order_name(WeakT{"a"} <=> WeakT{"A"})
              << " 等价但不相同（忽略大小写的字符串）\n";
    std::cout << "    " << std::setw(18) << order_name(1.0 <=> 2.0)
              << " 可能不可比（浮点的 NaN）\n";

    // 浮点的 partial_ordering
    double nan = std::nan("");
    auto pr = nan <=> 1.0;
    std::cout << "\n  NaN <=> 1.0 : ";
    std::cout << "(<0)=" << (pr < 0) << " (>0)=" << (pr > 0) << " (==0)=" << (pr == 0)
              << " unordered=" << (pr == std::partial_ordering::unordered) << "\n";
    std::cout << "  这就是 partial_ordering 存在的原因：三个结果之外还有「不可比」。\n";

    // 自定义排序规则
    std::set<Employee> team{
        {"Alice", 3}, {"Bob", 5}, {"Carol", 3}, {"Dave", 1},
    };
    std::cout << "\n  按 level 降序 + name 升序（自定义 <=>）:\n    ";
    for (const auto& e : team) std::cout << e.name << "(L" << e.level << ") ";
    std::cout << "\n";

    std::cout << "\n  C++17 要写全部 6 个运算符（或用 std::rel_ops / boost::operators），\n";
    std::cout << "  而且极易出现「< 和 == 逻辑不一致」的 bug。\n";
}

}  // namespace part2

// ============================================================
// 3. constexpr 的扩展、consteval、constinit
// ============================================================
namespace part3 {

// --- constexpr 里现在可以用 new/delete、vector、string ---
constexpr int sum_via_vector(int n) {
    std::vector<int> v;              // C++20 起 vector 可用于 constexpr
    for (int i = 1; i <= n; ++i) v.push_back(i);
    int s = 0;
    for (int x : v) s += x;
    return s;                        // v 在此析构，「瞬时分配」必须在编译期释放干净
}

constexpr int raw_new_demo(int n) {
    int* p = new int[n];             // C++20 起 constexpr 中可以 new
    for (int i = 0; i < n; ++i) p[i] = i * i;
    int s = 0;
    for (int i = 0; i < n; ++i) s += p[i];
    delete[] p;                      // 必须释放，否则不是常量表达式
    return s;
}

// --- constexpr 里可以 try/catch（但不能真的抛出） ---
constexpr int with_try(int x) {
    try {
        return x * 2;
    } catch (...) {
        return -1;
    }
}

// --- constexpr 虚函数 ---
struct Base {
    constexpr virtual ~Base() = default;
    constexpr virtual int value() const { return 1; }
};
struct Derived : Base {
    constexpr int value() const override { return 42; }
};
constexpr int virtual_in_constexpr() {
    Derived d;
    const Base& b = d;
    return b.value();                // 编译期的虚函数分派
}

// --- constexpr union 成员切换 ---
union U { int i; float f; };
constexpr float union_switch() {
    U u{};
    u.i = 1;
    u.f = 2.5f;                      // C++20 起允许在 constexpr 中改变活跃成员
    return u.f;
}

// --- consteval：必须在编译期求值 ---
consteval int must_be_compile_time(int x) { return x * x; }

// --- constexpr 对比：既可编译期也可运行期 ---
constexpr int maybe_compile_time(int x) { return x * x; }

// --- constinit：保证静态初始化，但变量本身可变 ---
constexpr int compute_seed() { return 7 * 13; }
constinit int g_seed = compute_seed();    // 编译期初始化，运行期可改
constinit const char* g_name = "cpp20";

void run() {
    title("3. constexpr 扩展 / consteval / constinit");

    constexpr int a = sum_via_vector(100);
    static_assert(a == 5050);
    std::cout << "  constexpr 里用 std::vector : sum_via_vector(100) = " << a
              << "（编译期算出）\n";

    constexpr int b = raw_new_demo(5);
    static_assert(b == 30);
    std::cout << "  constexpr 里用 new/delete  : raw_new_demo(5)     = " << b << "\n";

    constexpr int c = with_try(21);
    std::cout << "  constexpr 里用 try/catch   : with_try(21)        = " << c << "\n";

    constexpr int d = virtual_in_constexpr();
    static_assert(d == 42);
    std::cout << "  constexpr 里的虚函数分派   : virtual_in_constexpr() = " << d << "\n";

    constexpr float e = union_switch();
    std::cout << "  constexpr 里切换 union 成员: union_switch()      = " << e << "\n";

    std::cout << "\n  「瞬时分配」规则：constexpr 求值期间 new 出来的内存，\n";
    std::cout << "  必须在同一次求值结束前 delete 掉，不能「泄漏」到运行期。\n";
    std::cout << "  所以 constexpr vector 能用，但不能把它作为 constexpr 变量保存下来：\n";
    std::cout << "    constexpr std::vector<int> v{1,2,3};  // 编译错误\n";

    std::cout << "\n  consteval vs constexpr：\n";
    constexpr int ce = must_be_compile_time(9);
    std::cout << "    consteval must_be_compile_time(9) = " << ce << "（只能编译期）\n";
    int runtime_x = 9;
    std::cout << "    constexpr maybe_compile_time(运行期变量) = "
              << maybe_compile_time(runtime_x) << "（退化为运行期调用）\n";
    std::cout << "    把运行期变量传给 consteval 函数会编译失败（实测原文）：\n";
    std::cout << "      error: 'runtime_x' is not a constant expression\n";
    std::cout << "    用途：强制某个计算绝不泄漏到运行期（如编译期校验的字面量工厂）\n";

    std::cout << "\n  constinit：\n";
    std::cout << "    g_seed 初值 = " << g_seed << "（编译期完成初始化）\n";
    g_seed = 100;
    std::cout << "    g_seed 可以改 = " << g_seed << "（这点和 constexpr 不同）\n";
    std::cout << "    作用：杜绝「静态初始化顺序灾难」——保证这个变量在程序启动前\n";
    std::cout << "    就已经有值，不依赖任何运行期的动态初始化顺序。\n";
    std::cout << "    对比：constexpr 变量是 const 的；constinit 变量可变。\n";
}

}  // namespace part3

// ============================================================
// 4. 新的标准属性
// ============================================================
namespace part4 {

// --- [[no_unique_address]]：允许空成员不占空间 ---
struct Empty {};

struct WithoutAttr {
    Empty e;
    int   v;
};

struct WithAttr {
    [[no_unique_address]] Empty e;
    int v;
};

// 典型用途：容器里存放通常为空的分配器/比较器/删除器
template <typename T, typename Alloc>
struct MyVectorOld {
    T* data = nullptr;
    std::size_t size = 0;
    Alloc alloc;
};

template <typename T, typename Alloc>
struct MyVectorNew {
    T* data = nullptr;
    std::size_t size = 0;
    [[no_unique_address]] Alloc alloc;
};

// --- [[likely]] / [[unlikely]] ---
static int classify(int x) {
    if (x > 0) [[likely]] {
        return 1;
    } else if (x == 0) [[unlikely]] {
        return 0;
    }
    return -1;
}

// --- [[nodiscard("原因")]]：C++20 允许带说明 ---
[[nodiscard("忽略返回值会导致资源泄漏")]]
static int* acquire() { return new int(42); }

void run() {
    title("4. 新的标准属性");

    std::cout << "  [[no_unique_address]] 的实测效果：\n";
    std::cout << "    sizeof(Empty)        = " << sizeof(Empty)
              << "（空类至少占 1 字节，保证不同对象地址不同）\n";
    std::cout << "    sizeof(WithoutAttr)  = " << sizeof(WithoutAttr)
              << "（1 字节成员 + 3 字节填充 + 4 字节 int）\n";
    std::cout << "    sizeof(WithAttr)     = " << sizeof(WithAttr)
              << "（空成员被折叠掉了）\n";

    std::cout << "\n    容器场景（Alloc 是空的无状态分配器）：\n";
    std::cout << "      sizeof(MyVectorOld<int, std::allocator<int>>) = "
              << sizeof(MyVectorOld<int, std::allocator<int>>) << "\n";
    std::cout << "      sizeof(MyVectorNew<int, std::allocator<int>>) = "
              << sizeof(MyVectorNew<int, std::allocator<int>>) << "\n";
    std::cout << "    这正是标准库容器过去必须用「私有继承空基类」这种技巧的原因，\n";
    std::cout << "    现在一个属性就解决了（EBO 的正规替代品）。\n";

    std::cout << "\n  [[likely]] / [[unlikely]]：\n";
    std::cout << "    classify(5)=" << classify(5)
              << "  classify(0)=" << classify(0)
              << "  classify(-5)=" << classify(-5) << "\n";
    std::cout << "    只影响代码布局（把热路径排在一起，减少分支预测失败与 icache 未命中），\n";
    std::cout << "    不改变语义。标错了只是慢一点，不会错。\n";
    std::cout << "    注意：属性放在语句上，语法是 `if (c) [[likely]] { ... }`。\n";
    std::cout << "    别滥用——现代 CPU 的分支预测器通常比人的直觉准，\n";
    std::cout << "    只在有 profile 数据支撑时才标。\n";

    std::cout << "\n  [[nodiscard(\"原因\")]]：\n";
    int* p = acquire();
    delete p;
    std::cout << "    忽略 acquire() 的返回值时，编译器会带上你写的原因：\n";
    std::cout << "      warning: ignoring return value of 'int* acquire()',\n";
    std::cout << "               declared with attribute 'nodiscard':\n";
    std::cout << "               '忽略返回值会导致资源泄漏' [-Wunused-result]\n";
}

}  // namespace part4

// ============================================================
// 5. using enum
// ============================================================
namespace part5 {

enum class Color { Red, Green, Blue, Yellow };

static const char* to_string_old(Color c) {
    switch (c) {
        case Color::Red:    return "Red";
        case Color::Green:  return "Green";
        case Color::Blue:   return "Blue";
        case Color::Yellow: return "Yellow";
    }
    return "?";
}

static const char* to_string_new(Color c) {
    switch (c) {
        using enum Color;          // 把枚举项引入当前作用域
        case Red:    return "Red";
        case Green:  return "Green";
        case Blue:   return "Blue";
        case Yellow: return "Yellow";
    }
    return "?";
}

// 也可以只引入单个枚举项
static bool is_warm(Color c) {
    using Color::Red;
    using Color::Yellow;
    return c == Red || c == Yellow;
}

void run() {
    title("5. using enum");

    for (Color c : {Color::Red, Color::Green, Color::Blue, Color::Yellow}) {
        std::cout << "  " << std::left << std::setw(8) << to_string_new(c)
                  << " 与旧写法一致? " << std::boolalpha
                  << (std::string(to_string_old(c)) == to_string_new(c))
                  << "   is_warm=" << is_warm(c) << "\n";
    }

    std::cout << "\n  `using enum Color;` 把所有枚举项引入当前作用域，\n";
    std::cout << "  省掉 switch 里每个 case 重复的 `Color::` 前缀。\n";
    std::cout << "  `using Color::Red;` 则只引入单个。\n";
    std::cout << "  注意作用域：放在 switch 的复合语句里，只在这个 switch 内生效，\n";
    std::cout << "  不会污染外层——这是它比 C++17 时代「干脆用非限定 enum」更安全的地方。\n";
}

}  // namespace part5

// ============================================================
// 6. lambda 的变化
// ============================================================
namespace part6 {

struct Widget {
    int value = 10;

    // C++20：[=] 隐式捕获 this 已被弃用，应显式写 [=, this] 或 [&]
    auto make_reader() const {
        return [=, this] { return value; };
    }

    // [*this] 按值捕获整个对象 —— 注意这其实是 C++17 的特性
    auto make_snapshot() const {
        return [*this] { return value; };
    }
};

// C++20：模板 lambda（显式模板参数列表）
static void template_lambda() {
    auto first_of = []<typename T>(const std::vector<T>& v) -> T {
        return v.empty() ? T{} : v.front();
    };
    std::cout << "  模板 lambda first_of(vector<int>)    = " << first_of(std::vector<int>{7, 8}) << "\n";
    std::cout << "  模板 lambda first_of(vector<string>) = " << first_of(std::vector<std::string>{"ab"}) << "\n";

    // 拿到参数包的类型，C++17 的泛型 lambda 做不到
    auto count_args = []<typename... Ts>(Ts&&... ts) {
        return sizeof...(ts);
    };
    std::cout << "  模板 lambda count_args(1,'a',\"x\")    = " << count_args(1, 'a', "x") << "\n";
}

void run() {
    title("6. lambda 的变化");

    Widget w;
    auto reader = w.make_reader();
    auto snapshot = w.make_snapshot();
    w.value = 99;
    std::cout << "  改 w.value=99 之后：\n";
    std::cout << "    [=, this] 捕获（存的是 this 指针）-> " << reader() << "\n";
    std::cout << "    [*this]   捕获（存的是对象副本）  -> " << snapshot() << "\n";
    std::cout << "    注意 [*this] 其实是 C++17 就有的特性，不是 C++20 新增。\n";

    std::cout << "\n  C++20 对 lambda 的实际改动：\n";
    template_lambda();

    // 无状态 lambda 可默认构造、可赋值
    auto cmp = [](int a, int b) { return a > b; };
    using Cmp = decltype(cmp);
    static_assert(std::is_default_constructible_v<Cmp>);
    std::set<int, Cmp> s;               // C++17 里必须把 lambda 实例传进去
    for (int x : {3, 1, 4, 1, 5}) s.insert(x);
    std::cout << "  无状态 lambda 可默认构造，能直接当模板参数用：\n    set<int, decltype(cmp)> = ";
    for (int x : s) std::cout << x << ' ';
    std::cout << "\n";

    // 初始化捕获里的包展开
    auto make_sum = [](auto... args) {
        return [... xs = args] { return (xs + ... + 0); };
    };
    std::cout << "  初始化捕获里展开参数包 [...xs = args]: " << make_sum(1, 2, 3, 4)() << "\n";

    std::cout << "\n  [=] 隐式捕获 this 在 C++20 被弃用：\n";
    std::cout << "    写 [=]{ return value; } 会得到 -Wdeprecated 警告，\n";
    std::cout << "    因为它悄悄捕获了 this 指针（悬垂风险），应显式写 [=, this] 或 [*this]。\n";
}

}  // namespace part6

// ============================================================
// 7. 其他小扩展
// ============================================================
namespace part7 {

// explicit(bool)：条件性 explicit
template <typename T>
struct Wrapper {
    // T 能隐式转成 int 时，这个构造函数才是隐式的
    explicit(!std::is_convertible_v<T, int>) Wrapper(T v) : value(v) {}
    T value;
};

// 聚合类型的括号初始化
struct Agg { int a; double b; };

// 位域的默认成员初始值
struct Flags {
    unsigned ready : 1 = 1;
    unsigned error : 1 = 0;
    unsigned count : 6 = 12;
};

void run() {
    title("7. 其他小扩展");

    // --- char8_t ---
    const char8_t* u8 = u8"你好";
    std::cout << "  char8_t: u8\"...\" 的类型现在是 const char8_t*，不再是 const char*\n";
    std::cout << "    sizeof(char8_t) = " << sizeof(char8_t)
              << "，与 char 不同型（这是个破坏性改动）\n";
    std::cout << "    字节数 = " << std::u8string(u8).size() << "\n";
    std::cout << "    代价：cout << u8\"x\" 在 C++20 里编译失败，需要 reinterpret_cast\n";

    // --- 聚合类型的括号初始化 ---
    Agg a1{1, 2.5};      // 一直支持
    Agg a2(3, 4.5);      // C++20 新增：括号也能初始化聚合
    std::cout << "\n  聚合的括号初始化: Agg(3, 4.5) -> a=" << a2.a << " b=" << a2.b
              << "（花括号版 a=" << a1.a << "）\n";
    std::cout << "    意义：make_unique/emplace 内部用的是 T(args...)，\n";
    std::cout << "    以前对聚合类型不work，C++20 起可以了：\n";
    auto p = std::make_unique<Agg>(5, 6.5);
    std::cout << "      make_unique<Agg>(5, 6.5) -> a=" << p->a << " b=" << p->b << "\n";

    // --- explicit(bool) ---
    Wrapper<int> wi = 42;            // int 可转 int -> 隐式构造可用
    Wrapper<std::string> ws{"abc"};  // string 不可转 int -> 必须显式
    std::cout << "\n  explicit(bool) 条件性 explicit:\n";
    std::cout << "    Wrapper<int> wi = 42;          可以（explicit(false)）-> " << wi.value << "\n";
    std::cout << "    Wrapper<string> ws = \"abc\";    不行（explicit(true)），必须用 {} -> "
              << ws.value << "\n";
    std::cout << "    标准库用它统一了 pair/tuple/optional 一大堆构造函数重载。\n";

    // --- 位域默认初始值 ---
    Flags f{};
    std::cout << "\n  位域默认成员初始值: ready=" << f.ready
              << " error=" << f.error << " count=" << f.count << "\n";

    // --- 范围 for 带初始化语句 ---
    std::cout << "\n  范围 for 带初始化语句:\n";
    for (std::vector<int> tmp{1, 2, 3}; int x : tmp) {
        std::cout << "    x=" << x << "\n";
    }
    std::cout << "    tmp 的作用域被限制在循环内，解决了「对临时容器做范围 for」的悬垂问题。\n";

    // --- 更多小改动 ---
    std::cout << "\n  其他：\n";
    std::cout << "    - 允许在 constexpr 上下文中用 dynamic_cast / typeid\n";
    std::cout << "    - typename 在更多位置可省略（依赖类型的推导变宽松）\n";
    std::cout << "    - 结构化绑定可以加 static / thread_local，也能被 lambda 捕获\n";
    std::cout << "      （C++17 技术上禁止捕获，是个缺陷，C++20 修正了）\n";
    std::cout << "    - 允许 new 表达式推导数组长度：new int[]{1,2,3}\n";
}

}  // namespace part7

int main() {
    std::cout << "C++20 核心语言特性示例\n";
    std::cout << "__cpp_designated_initializers = " << __cpp_designated_initializers << "\n";
    std::cout << "__cpp_impl_three_way_comparison = " << __cpp_impl_three_way_comparison << "\n";
    std::cout << "__cpp_consteval = " << __cpp_consteval << "\n";
    std::cout << "__cpp_constinit = " << __cpp_constinit << "\n";

    part1::run();
    part2::run();
    part3::run();
    part4::run();
    part5::run();
    part6::run();
    part7::run();

    std::cout << "\n";
    return 0;
}
