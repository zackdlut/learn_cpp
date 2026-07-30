// Lambda 表达式配套示例
// 编译：g++ -std=c++20 -Wall -Wextra lambda_demo.cpp -o lambda_demo

#include <algorithm>
#include <array>
#include <concepts>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <numeric>
#include <ranges>
#include <string>
#include <utility>
#include <variant>
#include <vector>

// ---------------------------------------------------------------------------
// 1. 基础语法：各部分的作用
// ---------------------------------------------------------------------------
namespace demo1_basic
{

void run()
{
    std::cout << "--- 1. 基础语法 ---\n";

    // 最简形式：无捕获、无参数，参数列表都可以省略
    auto hello = [] { std::cout << "hello lambda\n"; };
    hello();

    // 带参数 + 显式返回类型
    auto add = [](int a, int b) -> int { return a + b; };
    std::cout << "add(3, 4)  = " << add(3, 4) << '\n';

    // 不写 -> 时返回类型由 return 语句推导，这里推导为 double
    auto half = [](int x) { return x / 2.0; };
    std::cout << "half(7)    = " << half(7) << '\n';

    // 立即调用（IIFE）：把一段初始化逻辑封起来，结果赋给 const 变量
    const int table_size = [] {
        int n = 1;
        while (n < 1000)
        {
            n *= 2;
        }
        return n;
    }();
    std::cout << "table_size = " << table_size << '\n';
}

}  // namespace demo1_basic

// ---------------------------------------------------------------------------
// 2. 捕获方式：值 / 引用 / 默认捕获 / mutable
// ---------------------------------------------------------------------------
namespace demo2_capture
{

void run()
{
    std::cout << "\n--- 2. 捕获方式 ---\n";

    int x = 10;
    int y = 20;

    auto by_value = [x] { return x; };          // 创建的瞬间拷贝一份
    auto by_ref = [&x] { return x; };           // 绑定到外面那个 x
    auto mixed = [=, &y] { return x + y; };     // 默认按值，y 例外
    auto all_by_ref = [&] { return x + y; };    // 全部按引用

    x = 100;
    y = 200;

    std::cout << "by_value()   = " << by_value() << "\t(冻结在创建时的 10)\n";
    std::cout << "by_ref()     = " << by_ref() << "\t(看到最新的 100)\n";
    std::cout << "mixed()      = " << mixed() << "\t(10 + 200)\n";
    std::cout << "all_by_ref() = " << all_by_ref() << "\t(100 + 200)\n";

    // mutable：允许修改「按值捕获的副本」，不影响外部变量
    int counter = 0;
    auto bump_copy = [counter]() mutable { return ++counter; };
    auto bump_ref = [&counter] { return ++counter; };

    std::cout << "bump_copy(): " << bump_copy() << ' ' << bump_copy() << ' ' << bump_copy()
              << "  -> 外部 counter = " << counter << '\n';
    std::cout << "bump_ref() : " << bump_ref() << ' ' << bump_ref() << ' ' << bump_ref()
              << "  -> 外部 counter = " << counter << '\n';

    // lambda 是普通对象：拷贝它就会拷贝它的状态
    auto copy_of_bump = bump_copy;
    std::cout << "拷贝出来的 bump_copy 继续调用: " << copy_of_bump() << " (从副本的 3 继续)\n";
}

}  // namespace demo2_capture

// ---------------------------------------------------------------------------
// 3. 闭包类：lambda 只是编译器生成的类的语法糖
// ---------------------------------------------------------------------------
namespace demo3_closure
{

// 手写一个与 [x, &y](int n) mutable { x += n; y += n; return x; } 等价的类
class ClosureEquivalent
{
public:
    ClosureEquivalent(int x, int& y) : x_(x), y_(y) {}

    // 对应 mutable：没有 mutable 时这里是 const 成员函数
    int operator()(int n)
    {
        x_ += n;
        y_ += n;
        return x_;
    }

private:
    int x_;    // 按值捕获 -> 值成员
    int& y_;   // 按引用捕获 -> 引用成员
};

void run()
{
    std::cout << "\n--- 3. 闭包类等价展开 ---\n";

    int x = 1;
    int y = 100;
    auto lam = [x, &y](int n) mutable {
        x += n;
        y += n;
        return x;
    };
    ClosureEquivalent manual(x, y);

    std::cout << "lambda   : " << lam(5) << ", 外部 y = " << y << '\n';
    y = 100;
    std::cout << "手写类   : " << manual(5) << ", 外部 y = " << y << '\n';

    // 捕获内容决定闭包对象的大小
    int a = 0;
    long long b = 0;
    std::cout << "sizeof([]{})        = " << sizeof([] {}) << "  (无状态，空类占 1 字节)\n";
    std::cout << "sizeof([a]{})       = " << sizeof([a] { return a; }) << '\n';
    std::cout << "sizeof([&a]{})      = " << sizeof([&a] { return a; }) << "  (引用按指针存)\n";
    std::cout << "sizeof([a, &b]{})   = " << sizeof([a, &b] { return a + b; })
              << "  (4 字节 + 4 填充 + 8)\n";

    // 每个 lambda 表达式都是独立的类型，即使写得一模一样
    auto f1 = [] {};
    auto f2 = [] {};
    std::cout << "两个写法相同的 lambda 类型是否相同: "
              << (std::is_same_v<decltype(f1), decltype(f2)> ? "是" : "否") << '\n';
}

}  // namespace demo3_closure

// ---------------------------------------------------------------------------
// 4. 初始化捕获（C++14）：捕获表达式结果、移动捕获、重命名
// ---------------------------------------------------------------------------
namespace demo4_init_capture
{

class Widget
{
public:
    explicit Widget(std::string name) : name_(std::move(name)) {}

    // 捕获 *this 得到当前对象的一份快照，比捕获 this 更安全
    auto snapshot_printer() const
    {
        return [*this] { std::cout << "  快照里的 name = " << name_ << '\n'; };
    }

    // 捕获 this 只存指针，对象析构后调用就是悬垂访问
    auto live_printer() const
    {
        return [this] { std::cout << "  实时读取 name = " << name_ << '\n'; };
    }

    void rename(std::string name) { name_ = std::move(name); }

private:
    std::string name_;
};

// C++20：把参数包捕获进 lambda
template <typename... Ts>
auto make_deferred_sum(Ts... args)
{
    return [... captured = std::move(args)] { return (captured + ...); };
}

void run()
{
    std::cout << "\n--- 4. 初始化捕获 ---\n";

    // 移动捕获：只能移动的类型（unique_ptr）也能进 lambda
    auto owned = std::make_unique<int>(42);
    auto reader = [p = std::move(owned)] { return *p; };
    std::cout << "移动捕获 unique_ptr: " << reader()
              << "，原指针是否已置空: " << (owned == nullptr ? "是" : "否") << '\n';

    // 捕获表达式结果：只算一次，而不是每次调用都算
    auto tagged = [prefix = std::string("id-")](int n) { return prefix + std::to_string(n); };
    std::cout << "捕获表达式结果: " << tagged(7) << '\n';

    // 重命名 + 捕获成员的引用，避免捕获整个 this
    std::vector<int> data{1, 2, 3};
    auto push = [&v = data](int n) { v.push_back(n); };
    push(4);
    std::cout << "按引用重命名捕获后 data.size() = " << data.size() << '\n';

    // [*this] 与 [this] 的差别
    Widget w("原始名字");
    auto snap = w.snapshot_printer();
    auto live = w.live_printer();
    w.rename("改过的名字");
    snap();
    live();

    std::cout << "C++20 参数包捕获: " << make_deferred_sum(1, 2, 3, 4)() << '\n';
}

}  // namespace demo4_init_capture

// ---------------------------------------------------------------------------
// 5. 泛型 lambda（C++14）与模板 lambda（C++20）
// ---------------------------------------------------------------------------
namespace demo5_generic
{

// 完美转发的泛型 lambda 惯用写法
auto forwarding_logger = []<typename F, typename... Args>(F&& f, Args&&... args) {
    return std::invoke(std::forward<F>(f), std::forward<Args>(args)...);
};

void run()
{
    std::cout << "\n--- 5. 泛型 / 模板 lambda ---\n";

    // C++14：auto 参数，等价于成员模板 operator()
    auto twice = [](auto v) { return v + v; };
    std::cout << "twice(21)      = " << twice(21) << '\n';
    std::cout << "twice(1.25)    = " << twice(1.25) << '\n';
    std::cout << "twice(\"ab\"s)   = " << twice(std::string("ab")) << '\n';

    // 变参泛型 lambda + 折叠表达式
    auto sum = [](auto... xs) { return (xs + ...); };
    std::cout << "sum(1,2,3,4,5) = " << sum(1, 2, 3, 4, 5) << '\n';

    // C++20：显式模板参数列表，可以拿到类型名字用于约束和内部声明
    auto first_or = []<typename T>(const std::vector<T>& v, T fallback) -> T {
        return v.empty() ? fallback : v.front();
    };
    std::vector<int> nums{9, 8, 7};
    std::vector<int> empty;
    std::cout << "first_or(nums, -1)  = " << first_or(nums, -1) << '\n';
    std::cout << "first_or(empty, -1) = " << first_or(empty, -1) << '\n';

    // C++20：lambda 也能带 requires 约束
    auto only_integral = []<std::integral T>(T v) { return v * 2; };
    std::cout << "only_integral(5)    = " << only_integral(5) << '\n';

    std::cout << "转发调用 add(2,3)   = " << forwarding_logger([](int a, int b) { return a + b; }, 2, 3)
              << '\n';
}

}  // namespace demo5_generic

// ---------------------------------------------------------------------------
// 6. constexpr lambda（C++17 起默认隐式 constexpr）
// ---------------------------------------------------------------------------
namespace demo6_constexpr
{

// lambda 的结果可以直接用在编译期上下文
constexpr auto square = [](int n) { return n * n; };
static_assert(square(12) == 144);

// 无捕获 lambda 在 C++20 起是字面类型，可以做模板参数默认值
template <auto Fn = [](int n) { return n + 1; }>
constexpr int apply_once(int n)
{
    return Fn(n);
}

void run()
{
    std::cout << "\n--- 6. constexpr lambda ---\n";

    constexpr int n = square(5);
    std::cout << "编译期求值 square(5) = " << n << '\n';
    std::cout << "默认模板参数 lambda  = " << apply_once(41) << '\n';

    // 编译期构造查表数组
    constexpr auto table = [] {
        std::array<int, 8> t{};
        for (std::size_t i = 0; i < t.size(); ++i)
        {
            t[i] = static_cast<int>(i * i);
        }
        return t;
    }();
    static_assert(table[7] == 49);
    std::cout << "编译期生成的平方表: ";
    for (int v : table)
    {
        std::cout << v << ' ';
    }
    std::cout << '\n';
}

}  // namespace demo6_constexpr

// ---------------------------------------------------------------------------
// 7. 递归 lambda 的三种写法
// ---------------------------------------------------------------------------
namespace demo7_recursion
{

void run()
{
    std::cout << "\n--- 7. 递归 lambda ---\n";

    // 写法 A：std::function，写起来直观，但有类型擦除开销、不能 constexpr
    std::function<int(int)> fact_a = [&fact_a](int n) { return n < 2 ? 1 : n * fact_a(n - 1); };
    std::cout << "std::function 版 5! = " << fact_a(5) << '\n';

    // 写法 B：把自己作为第一个参数传进去，零开销，但调用要多写一次自身
    auto fact_b = [](auto&& self, int n) -> int { return n < 2 ? 1 : n * self(self, n - 1); };
    std::cout << "自传参版 5!         = " << fact_b(fact_b, 5) << '\n';

    // 写法 C：用一个小包装器（Y 组合子）把写法 B 的丑陋之处藏起来
    auto fix = [](auto f) {
        return [f](auto&&... args) { return f(f, std::forward<decltype(args)>(args)...); };
    };
    auto fact_c = fix([](auto&& self, int n) -> int { return n < 2 ? 1 : n * self(self, n - 1); });
    std::cout << "Y 组合子版 5!       = " << fact_c(5) << '\n';

    // C++23 起可以直接用「显式对象参数」：
    //   auto fact = [](this auto const& self, int n) -> int { ... self(n - 1) ... };
}

}  // namespace demo7_recursion

// ---------------------------------------------------------------------------
// 8. 与标准库算法 / ranges 配合
// ---------------------------------------------------------------------------
namespace demo8_algorithms
{

struct Employee
{
    std::string name;
    int age;
    double salary;
};

void run()
{
    std::cout << "\n--- 8. 配合标准库 ---\n";

    std::vector<Employee> staff{
        {"Alice", 31, 9800.0}, {"Bob", 45, 7200.0}, {"Carol", 28, 11500.0}, {"Dave", 45, 6100.0}};

    // 自定义排序：先按年龄降序，年龄相同按薪资降序
    std::sort(staff.begin(), staff.end(), [](const Employee& a, const Employee& b) {
        return std::tie(b.age, b.salary) < std::tie(a.age, a.salary);
    });
    std::cout << "排序结果: ";
    for (const auto& e : staff)
    {
        std::cout << e.name << '(' << e.age << ") ";
    }
    std::cout << '\n';

    // 捕获阈值做条件统计
    const int threshold = 30;
    auto older = std::count_if(staff.begin(), staff.end(),
                               [threshold](const Employee& e) { return e.age > threshold; });
    std::cout << "年龄大于 " << threshold << " 的人数: " << older << '\n';

    // transform + accumulate
    std::vector<double> salaries(staff.size());
    std::transform(staff.begin(), staff.end(), salaries.begin(),
                   [](const Employee& e) { return e.salary; });
    double total = std::accumulate(salaries.begin(), salaries.end(), 0.0,
                                   [](double acc, double s) { return acc + s; });
    std::cout << "薪资总额: " << total << '\n';

    // ranges：lambda 作为 view 的谓词和投影
    auto names = staff | std::views::filter([](const Employee& e) { return e.salary > 7000.0; }) |
                 std::views::transform([](const Employee& e) { return e.name; });
    std::cout << "薪资 > 7000 的人: ";
    for (const auto& n : names)
    {
        std::cout << n << ' ';
    }
    std::cout << '\n';

    // 无捕获 lambda 可以作为 map 的比较器类型（C++20 起可默认构造）
    auto by_length = [](const std::string& a, const std::string& b) {
        return std::pair{a.size(), a} < std::pair{b.size(), b};
    };
    std::map<std::string, int, decltype(by_length)> lengths;
    for (const auto& e : staff)
    {
        lengths[e.name] = static_cast<int>(e.name.size());
    }
    std::cout << "按长度排序的 map: ";
    for (const auto& [k, v] : lengths)
    {
        std::cout << k << '=' << v << ' ';
    }
    std::cout << '\n';
}

}  // namespace demo8_algorithms

// ---------------------------------------------------------------------------
// 9. 无捕获 lambda 到函数指针的隐式转换
// ---------------------------------------------------------------------------
namespace demo9_function_pointer
{

using Callback = int (*)(const void*, const void*);

void run()
{
    std::cout << "\n--- 9. 转换为函数指针 ---\n";

    // 无捕获 lambda 有一个到函数指针的隐式转换，可以对接 C API
    int arr[] = {5, 2, 9, 1, 7};
    Callback cmp = [](const void* a, const void* b) {
        int lhs = *static_cast<const int*>(a);
        int rhs = *static_cast<const int*>(b);
        return (lhs > rhs) - (lhs < rhs);
    };
    std::qsort(arr, std::size(arr), sizeof(int), cmp);

    std::cout << "qsort + lambda 结果: ";
    for (int v : arr)
    {
        std::cout << v << ' ';
    }
    std::cout << '\n';

    // 一旦有捕获就不能转函数指针，只能用 std::function 之类做类型擦除
    int base = 100;
    std::function<int(int)> with_state = [base](int n) { return base + n; };
    std::cout << "有捕获的必须走 std::function: " << with_state(23) << '\n';
}

}  // namespace demo9_function_pointer

// ---------------------------------------------------------------------------
// 10. 常见陷阱
// ---------------------------------------------------------------------------
namespace demo10_pitfalls
{

// 陷阱 1：返回捕获了局部变量引用的 lambda —— 调用时引用已悬垂
// 错误示范（不要这样写）：
//   auto make_bad() { int local = 42; return [&local] { return local; }; }
auto make_good()
{
    int local = 42;
    return [local] { return local; };  // 按值捕获，闭包自带一份数据
}

// 陷阱 2：算法按值接收函数对象，mutable lambda 的状态改动可能丢失
void mutable_state_lost()
{
    std::vector<int> v{1, 2, 3, 4};
    int outside = 0;

    auto counter = [n = 0](int) mutable { ++n; return n; };
    std::for_each(v.begin(), v.end(), counter);  // 操作的是 counter 的副本
    std::cout << "  for_each 后原 lambda 再调用一次得到: " << counter(0) << " (副本的计数丢了)\n";

    // 拿回状态的两种办法：用 for_each 的返回值，或者捕获外部变量
    auto returned = std::for_each(v.begin(), v.end(), [n = 0](int) mutable { ++n; return n; });
    std::cout << "  用 for_each 返回值拿回状态: " << returned(0) << '\n';
    std::for_each(v.begin(), v.end(), [&outside](int) { ++outside; });
    std::cout << "  捕获外部变量: outside = " << outside << '\n';
}

class Session
{
public:
    // 陷阱 3：[=] 里的成员访问其实是通过 this 指针，不是拷贝成员
    // C++20 起 [=] 隐式捕获 this 已被弃用，要写清楚 [=, this] 或 [*this]
    auto risky_task() { return [=, this] { return id_; }; }
    auto safe_task() const { return [*this] { return id_; }; }

private:
    int id_ = 7;
};

void run()
{
    std::cout << "\n--- 10. 常见陷阱 ---\n";
    std::cout << "  按值捕获的 lambda 逃出作用域仍安全: " << make_good()() << '\n';
    mutable_state_lost();

    Session s;
    std::cout << "  [=, this] 版本: " << s.risky_task()() << "  (依赖 s 存活)\n";
    std::cout << "  [*this] 版本  : " << s.safe_task()() << "  (自带对象拷贝)\n";

    // 陷阱 4：std::function 可能堆分配 + 间接调用，热路径上优先用 auto / 模板参数
    auto direct = [](int n) { return n * 2; };                  // 零开销，可内联
    std::function<int(int)> erased = [](int n) { return n * 2; };  // 类型擦除
    std::cout << "  sizeof(lambda) = " << sizeof(direct)
              << ", sizeof(std::function) = " << sizeof(erased) << '\n';
}

}  // namespace demo10_pitfalls

// ---------------------------------------------------------------------------
// 11. 工程常用套路
// ---------------------------------------------------------------------------
namespace demo11_idioms
{

// 套路 1：作用域守卫，析构时执行捕获的清理动作
template <typename F>
class ScopeGuard
{
public:
    explicit ScopeGuard(F f) : f_(std::move(f)) {}
    ~ScopeGuard() { f_(); }

    ScopeGuard(const ScopeGuard&) = delete;
    ScopeGuard& operator=(const ScopeGuard&) = delete;

private:
    F f_;
};

// 套路 2：把多个 lambda 合成一个重载集，用于 std::visit
template <typename... Fs>
struct Overloaded : Fs...
{
    using Fs::operator()...;
};

void run()
{
    std::cout << "\n--- 11. 常用套路 ---\n";

    // 自定义 deleter
    auto deleter = [](int* p) {
        std::cout << "  deleter 释放了值为 " << *p << " 的资源\n";
        delete p;
    };
    {
        std::unique_ptr<int, decltype(deleter)> res(new int(99), deleter);
        std::cout << "  资源持有值: " << *res << '\n';
    }

    // 重载集 + variant
    using Value = std::variant<int, double, std::string>;
    Overloaded printer{[](int v) { std::cout << "  int: " << v << '\n'; },
                       [](double v) { std::cout << "  double: " << v << '\n'; },
                       [](const std::string& v) { std::cout << "  string: " << v << '\n'; }};
    for (const Value& val : std::vector<Value>{42, 3.5, std::string("text")})
    {
        std::visit(printer, val);
    }

    // 作用域守卫
    {
        ScopeGuard guard([] { std::cout << "  离开作用域时执行清理\n"; });
        std::cout << "  作用域内部工作中……\n";
    }
}

}  // namespace demo11_idioms

int main()
{
    demo1_basic::run();
    demo2_capture::run();
    demo3_closure::run();
    demo4_init_capture::run();
    demo5_generic::run();
    demo6_constexpr::run();
    demo7_recursion::run();
    demo8_algorithms::run();
    demo9_function_pointer::run();
    demo10_pitfalls::run();
    demo11_idioms::run();
    return 0;
}
