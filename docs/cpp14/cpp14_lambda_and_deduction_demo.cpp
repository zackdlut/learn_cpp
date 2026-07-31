// C++14 泛型 lambda 与类型推导 配套示例
// 编译：g++ -std=c++14 -Wall -Wextra docs/cpp14/cpp14_lambda_and_deduction_demo.cpp -o /tmp/cpp14_ld_demo
// 运行：/tmp/cpp14_ld_demo

#include <algorithm>
#include <cstddef>
#include <functional>
#include <iostream>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

// ---------------------------------------------------------------------------
// 0. 工具：编译期「类型 -> 名字」特化表
//
// 不用 typeid：它会丢掉引用和顶层 const，而本篇最关心的恰好就是
// 「auto 推成了 int 还是 int&」这类信息。
// ---------------------------------------------------------------------------
namespace tn
{

template <typename T>
struct TypeName
{
    static std::string get() { return "<未登记类型>"; }
};

#define TN_NAMED(type, literal)                                                                    \
    template <>                                                                                    \
    struct TypeName<type>                                                                          \
    {                                                                                              \
        static std::string get() { return literal; }                                               \
    }
#define TN_REGISTER(type) TN_NAMED(type, #type)

TN_REGISTER(void);
TN_REGISTER(bool);
TN_REGISTER(char);
TN_REGISTER(int);
TN_REGISTER(unsigned int);
TN_REGISTER(long);
TN_REGISTER(long long);
TN_REGISTER(unsigned long);
TN_REGISTER(float);
TN_REGISTER(double);
TN_REGISTER(std::string);
TN_REGISTER(std::nullptr_t);

#undef TN_REGISTER
#undef TN_NAMED

template <typename T>
struct TypeName<const T>
{
    static std::string get() { return "const " + TypeName<T>::get(); }
};

template <typename T>
struct TypeName<T&>
{
    static std::string get() { return TypeName<T>::get() + "&"; }
};

template <typename T>
struct TypeName<T&&>
{
    static std::string get() { return TypeName<T>::get() + "&&"; }
};

template <typename T>
struct TypeName<T*>
{
    static std::string get() { return TypeName<T>::get() + "*"; }
};

// 「常量指针」要单独处理，否则会被 TypeName<const T> 渲染成有歧义的 "const int*"
template <typename T>
struct TypeName<T* const>
{
    static std::string get() { return TypeName<T>::get() + "* const"; }
};

template <typename T>
struct TypeName<std::vector<T>>
{
    static std::string get() { return "std::vector<" + TypeName<T>::get() + ">"; }
};

template <typename T>
std::string name()
{
    return TypeName<T>::get();
}

}  // namespace tn

namespace
{

void title(const char* text)
{
    std::cout << "\n--- " << text << " ---\n";
}

// 一个能数出拷贝/移动次数的类型，用来证明「移动捕获真的没有拷贝」
struct Tracked
{
    static int copies;
    static int moves;

    std::string tag;

    explicit Tracked(std::string t) : tag(std::move(t)) {}
    Tracked(const Tracked& other) : tag(other.tag) { ++copies; }
    Tracked(Tracked&& other) noexcept : tag(std::move(other.tag)) { ++moves; }
    Tracked& operator=(const Tracked&) = delete;
    Tracked& operator=(Tracked&&) = delete;
    ~Tracked() = default;

    static void reset()
    {
        copies = 0;
        moves  = 0;
    }
};

int Tracked::copies = 0;
int Tracked::moves  = 0;

}  // namespace

// ===========================================================================
// 1. 泛型 lambda：参数写 auto，闭包类的 operator() 变成模板
// ===========================================================================
namespace demo1_generic_lambda
{

// C++11 想要「对任意类型都能用」的可调用对象，只能手写一个类模板：
// 逻辑被推到远离使用点的地方，还要自己写尾置返回类型。
struct AddFunctor
{
    template <typename A, typename B>
    auto operator()(A&& a, B&& b) const -> decltype(std::forward<A>(a) + std::forward<B>(b))
    {
        return std::forward<A>(a) + std::forward<B>(b);
    }
};

int free_add(int a, int b)
{
    return a + b;
}

void run()
{
    title("1. 泛型 lambda");

    // 1.1 一个 lambda 对象，多种实参类型：编译器为每次调用实例化一份 operator()
    auto add = [](auto a, auto b) { return a + b; };
    std::cout << "  add(1, 2)                = " << add(1, 2) << '\n';
    std::cout << "  add(1.5, 2.25)           = " << add(1.5, 2.25) << '\n';
    std::cout << "  add(std::string, const char*) = " << add(std::string("cpp"), "14") << '\n';

    AddFunctor legacy;
    std::cout << "  C++11 手写仿函数 legacy(1, 2) = " << legacy(1, 2)
              << "   (行为相同，代码量差一个量级)\n";

    // 1.2 每个 auto 都是独立的模板参数，可以推出不同类型
    auto probe_two = [](auto a, auto b) {
        std::cout << "    a -> " << tn::name<decltype(a)>() << " , b -> "
                  << tn::name<decltype(b)>() << '\n';
    };
    std::cout << "  probe_two(1, 2.5):\n";
    probe_two(1, 2.5);
    std::cout << "  probe_two('c', 7L):\n";
    probe_two('c', 7L);

    // 1.3 auto 参数走的是「按值模板推导」：剥引用、剥顶层 const、数组/函数退化
    int        arr[3]  = {1, 2, 3};
    const int  ci      = 42;
    const int& cr      = ci;
    auto       by_val  = [](auto x) { return tn::name<decltype(x)>(); };
    auto       by_fwd  = [](auto&& x) { return tn::name<decltype(x)>(); };

    std::cout << "  [](auto x)  收到 int arr[3] -> " << by_val(arr) << "   (数组退化)\n";
    std::cout << "  [](auto x)  收到 const int  -> " << by_val(ci) << "   (顶层 const 被剥)\n";
    std::cout << "  [](auto x)  收到 const int& -> " << by_val(cr) << "   (引用也被剥)\n";
    std::cout << "  [](auto&& x) 收到 const int& -> " << by_fwd(cr) << "   (转发引用全保留)\n";
    std::cout << "  [](auto&& x) 收到 右值 int   -> " << by_fwd(7) << '\n';

    // 1.4 无捕获的泛型 lambda 仍可转成函数指针：转换函数本身也是模板
    int (*fp)(int, int) = [](auto a, auto b) { return a + b; };
    std::cout << "  转成 int(*)(int,int) 后调用 = " << fp(20, 22) << "   (无捕获才可以)\n";
    std::cout << "  与普通函数指针一致，free_add(20, 22) = " << free_add(20, 22) << '\n';

    // 1.5 变参泛型 lambda + 完美转发：C++14 才能写出的「透明包装器」
    auto forward_to = [](auto&& callable, auto&&... args) -> decltype(auto) {
        return std::forward<decltype(callable)>(callable)(
            std::forward<decltype(args)>(args)...);
    };
    std::cout << "  forward_to(free_add, 3, 4) = " << forward_to(free_add, 3, 4) << '\n';

    // 1.6 递归 lambda：把自己当参数传进去，不需要 std::function 的堆分配和间接调用
    auto factorial = [](auto&& self, int n) -> long long {
        return n <= 1 ? 1 : n * self(self, n - 1);
    };
    std::cout << "  递归 lambda factorial(10) = " << factorial(factorial, 10) << '\n';

    // 1.7 实用场景：一个比较器同时服务于多种容器
    auto by_size = [](const auto& lhs, const auto& rhs) { return lhs.size() < rhs.size(); };
    std::vector<std::string> words{"gamma", "a", "beta"};
    std::vector<std::vector<int>> rows{{1, 2, 3}, {1}, {1, 2}};
    std::sort(words.begin(), words.end(), by_size);
    std::sort(rows.begin(), rows.end(), by_size);
    std::cout << "  同一个 by_size 排 vector<string>: " << words[0] << ' ' << words[1] << ' '
              << words[2] << '\n';
    std::cout << "  同一个 by_size 排 vector<vector<int>>: 长度 " << rows[0].size() << ' '
              << rows[1].size() << ' ' << rows[2].size() << '\n';
}

}  // namespace demo1_generic_lambda

// ===========================================================================
// 2. 初始化捕获（generalized lambda capture）
// ===========================================================================
namespace demo2_init_capture
{

struct Session
{
    std::string endpoint{"tcp://127.0.0.1:9000"};
    int         retries{3};

    // C++11 在成员函数里想「按值捕获一个成员」，只能先在外面复制一份局部变量，
    // 否则 [=] 捕获的是 this，lambda 存活期超过对象就是悬垂。
    std::function<std::string()> make_describer_cpp11() const
    {
        std::string endpoint_copy = endpoint;
        int         retries_copy  = retries;
        return [endpoint_copy, retries_copy] {
            return endpoint_copy + " x" + std::to_string(retries_copy);
        };
    }

    // C++14：捕获列表里直接算，不污染外层作用域，也不捕获 this
    std::function<std::string()> make_describer_cpp14() const
    {
        return [ep = endpoint, r = retries] { return ep + " x" + std::to_string(r); };
    }
};

int compute_budget()
{
    return 1000;
}

void run()
{
    title("2. 初始化捕获 [name = expr]");

    // 2.1 移动捕获：C++11 做不到，只可移动类型根本进不了闭包
    auto payload = std::make_unique<std::string>("only-movable-payload");
    auto owner   = [p = std::move(payload)] { return *p; };
    std::cout << "  移动捕获 unique_ptr 后调用 = " << owner() << '\n';
    std::cout << "  原 unique_ptr 是否已被掏空 = " << (payload == nullptr ? "是" : "否") << '\n';

    // 2.2 移动捕获对性能的意义：拷贝 0 次
    Tracked::reset();
    Tracked heavy{"heavy"};
    auto    moved_in = [t = std::move(heavy)] { return t.tag; };
    std::cout << "  [t = std::move(heavy)] -> 拷贝 " << Tracked::copies << " 次, 移动 "
              << Tracked::moves << " 次, 值 = " << moved_in() << '\n';

    Tracked::reset();
    Tracked again{"again"};
    auto    copied_in = [again] { return again.tag; };
    std::cout << "  [again]（C++11 唯一选择） -> 拷贝 " << Tracked::copies << " 次, 移动 "
              << Tracked::moves << " 次, 值 = " << copied_in() << '\n';

    // 2.3 捕获「算出来的值」：昂贵计算只做一次，且不需要外层临时变量
    auto quota = [half = compute_budget() / 2] { return half; };
    std::cout << "  [half = compute_budget()/2] = " << quota() << '\n';

    // 2.4 同名捕获：等号右边求的是外层的 x，左边是闭包成员
    int x = 10;
    auto shifted = [x = x + 1] { return x; };
    std::cout << "  外层 x = " << x << " , [x = x + 1] 内部 x = " << shifted() << '\n';

    // 2.5 初始化捕获的成员类型按 auto 规则推导，因此会退化。
    //     注意非 mutable 的 lambda 其 operator() 是 const 的，body 里看到的成员多一层 const。
    int  raw[4]  = {9, 8, 7, 6};
    auto decayed = [a = raw] { return tn::name<decltype(a)>(); };
    auto mutable_decayed = [a = raw]() mutable { return tn::name<decltype(a)>(); };
    auto kept            = [&a = raw] { return sizeof(a) / sizeof(a[0]); };
    std::cout << "  [a = raw] 在非 mutable lambda 里 = " << decayed()
              << "   (数组退化成指针，且 operator() const 又加了一层 const)\n";
    std::cout << "  [a = raw] 在 mutable lambda 里   = " << mutable_decayed()
              << "   (成员本身的类型)\n";
    std::cout << "  [&a = raw] 仍是数组引用，长度 = " << kept() << '\n';

    // 2.6 mutable + 初始化捕获 = 带私有状态的可调用对象
    auto ticket = [n = 0]() mutable { return ++n; };
    std::cout << "  [n = 0]() mutable 连续调用: " << ticket() << ' ' << ticket() << ' '
              << ticket() << '\n';

    // 2.7 引用捕获一个表达式的结果（C++11 只能捕获变量名）
    Session session;
    auto    bump = [&r = session.retries] { r += 1; };
    bump();
    bump();
    std::cout << "  [&r = session.retries] 两次自增后 retries = " << session.retries << '\n';

    // 2.8 成员函数里安全地按值捕获成员：不捕获 this，闭包可以比对象活得久
    std::function<std::string()> describe;
    {
        Session temp;
        describe = temp.make_describer_cpp14();
    }
    std::cout << "  对象已析构，闭包仍可用 = " << describe() << '\n';
    std::cout << "  C++11 等价写法结果       = " << Session{}.make_describer_cpp11()() << '\n';
}

}  // namespace demo2_init_capture

// ===========================================================================
// 3. 函数返回类型推导
// ===========================================================================
namespace demo3_return_deduction
{

const std::string& shared_text()
{
    static const std::string text = "shared-text";
    return text;
}

// auto 走模板推导规则：引用和顶层 const 都被剥掉，这里返回的是一个副本
auto by_value_return()
{
    return shared_text();
}

// 想要「原封不动」就写 decltype(auto)，见第 4 节
decltype(auto) exact_return()
{
    return shared_text();
}

// 多个 return 语句必须推出完全相同的类型
auto pick(bool flag)
{
    if (flag)
    {
        return 1;
    }
    return 2;
}

// 递归：只要递归调用之前已经有一个 return 把类型定下来就合法
auto factorial(int n)
{
    if (n <= 1)
    {
        return 1LL;
    }
    return n * factorial(n - 1);
}

// auto& 返回：可写的访问器，不必写出容器的 reference 类型
template <typename Container>
auto& first_of(Container& c)
{
    return *c.begin();
}

// 没有 return 语句就推成 void
auto no_return_at_all()
{
}

// 前向声明合法，但在看到定义之前不能调用
auto declared_before_defined();

// C++11 写法：同一个逻辑要把表达式写两遍
template <typename A, typename B>
auto sum_cpp11(A a, B b) -> decltype(a + b)
{
    return a + b;
}

// C++14 写法
template <typename A, typename B>
auto sum_cpp14(A a, B b)
{
    return a + b;
}

auto declared_before_defined()
{
    return std::string{"defined-later"};
}

void run()
{
    title("3. 函数返回类型推导 auto f()");

    std::cout << "  auto by_value_return()   -> " << tn::name<decltype(by_value_return())>()
              << "   (const 与引用都被剥掉，发生拷贝)\n";
    std::cout << "  decltype(auto) exact_return() -> "
              << tn::name<decltype(exact_return())>() << "   (原样保留)\n";

    static_assert(std::is_same<decltype(by_value_return()), std::string>::value,
                  "auto 返回按值推导");
    static_assert(std::is_same<decltype(exact_return()), const std::string&>::value,
                  "decltype(auto) 保留引用");
    static_assert(std::is_same<decltype(no_return_at_all()), void>::value, "无 return 推成 void");

    std::cout << "  pick(true) = " << pick(true) << " , pick(false) = " << pick(false)
              << "   (两个 return 类型一致才合法)\n";
    std::cout << "  递归函数 factorial(20) = " << factorial(20) << '\n';
    std::cout << "  declared_before_defined() = " << declared_before_defined() << '\n';

    std::vector<int> data{5, 6, 7};
    first_of(data) = 99;
    std::cout << "  auto& first_of(data) = 99 后，data[0] = " << data[0] << '\n';
    std::cout << "  first_of 的返回类型 = " << tn::name<decltype(first_of(data))>() << '\n';

    std::cout << "  sum_cpp11(1, 2.5) = " << sum_cpp11(1, 2.5) << " , sum_cpp14(1, 2.5) = "
              << sum_cpp14(1, 2.5) << "   (结果相同，写法省一半)\n";
    static_assert(std::is_same<decltype(sum_cpp11(1, 2.5)), decltype(sum_cpp14(1, 2.5))>::value,
                  "两种写法推出同一类型");
}

}  // namespace demo3_return_deduction

// ===========================================================================
// 4. decltype(auto)
// ===========================================================================
namespace demo4_decltype_auto
{

int g_counter = 0;

int& ref_to_counter()
{
    return g_counter;
}

int value_of_counter()
{
    return g_counter;
}

// 同一个 return 表达式，只差一对括号，返回类型就从 int 变成 int&
decltype(auto) without_parens()
{
    return g_counter;  // 未加括号的 id-expression -> decltype 规则给出 int
}

decltype(auto) with_parens()
{
    return (g_counter);  // 加了括号是左值表达式 -> int&
}

// 透明转发包装器：C++14 之前无法写出「返回类型和被包装函数完全一致」的版本
template <typename F, typename... Args>
decltype(auto) transparent(F&& f, Args&&... args)
{
    return std::forward<F>(f)(std::forward<Args>(args)...);
}

// 用 auto 写同一个包装器：引用被吃掉，调用方拿到的是副本
template <typename F, typename... Args>
auto decaying(F&& f, Args&&... args)
{
    return std::forward<F>(f)(std::forward<Args>(args)...);
}

void run()
{
    title("4. decltype(auto)");

    std::cout << "  decltype(auto) 不加括号 return g_counter;  -> "
              << tn::name<decltype(without_parens())>() << '\n';
    std::cout << "  decltype(auto) 加括号   return (g_counter); -> "
              << tn::name<decltype(with_parens())>() << "   <- 只差一对括号\n";
    static_assert(std::is_same<decltype(without_parens()), int>::value, "id-expression -> int");
    static_assert(std::is_same<decltype(with_parens()), int&>::value, "括号表达式 -> int&");

    with_parens() = 7;
    std::cout << "  with_parens() = 7 之后 g_counter = " << g_counter << '\n';

    // 透明包装：被包装函数返回 int&，包装器也返回 int&
    std::cout << "  transparent(ref_to_counter) 返回 -> "
              << tn::name<decltype(transparent(ref_to_counter))>() << '\n';
    std::cout << "  decaying(ref_to_counter)    返回 -> "
              << tn::name<decltype(decaying(ref_to_counter))>() << "   (引用丢了)\n";
    static_assert(std::is_same<decltype(transparent(ref_to_counter)), int&>::value, "保留引用");
    static_assert(std::is_same<decltype(decaying(ref_to_counter)), int>::value, "退化成值");

    transparent(ref_to_counter) = 123;
    std::cout << "  transparent(ref_to_counter) = 123 之后 g_counter = " << g_counter << '\n';
    std::cout << "  value_of_counter() 经 transparent 转发 = "
              << transparent(value_of_counter) << "   (返回值类型的函数照样正确)\n";

    // 变量声明处的 decltype(auto)
    int  v = 1;
    int& r = v;
    auto           a = r;    // int：auto 剥引用
    decltype(auto) b = r;    // int&：decltype 保留引用
    decltype(auto) c = (v);  // int&：括号让它成为左值表达式
    b = 55;
    std::cout << "  auto a = r;            -> " << tn::name<decltype(a)>() << " , a = " << a
              << '\n';
    std::cout << "  decltype(auto) b = r;  -> " << tn::name<decltype(b)>()
              << " , b = 55 使 v = " << v << '\n';
    std::cout << "  decltype(auto) c = (v);-> " << tn::name<decltype(c)>() << " , c = " << c
              << '\n';
}

}  // namespace demo4_decltype_auto

int main()
{
    std::cout << "===== C++14 泛型 lambda 与类型推导 =====\n";
    demo1_generic_lambda::run();
    demo2_init_capture::run();
    demo3_return_deduction::run();
    demo4_decltype_auto::run();
    std::cout << "\n全部示例结束。\n";
    return 0;
}
