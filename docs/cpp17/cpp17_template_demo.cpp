// C++17 模板与编译期编程 配套示例
// 编译：g++ -std=c++17 -Wall -Wextra docs/cpp17/cpp17_template_demo.cpp -o /tmp/cpp17_template_demo
// 运行：/tmp/cpp17_template_demo

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iostream>
#include <map>
#include <mutex>
#include <numeric>
#include <sstream>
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
// 1. 折叠表达式
// ===========================================================================
namespace demo1_fold
{

// 一元左折叠：(... op pack) 展开为 ((a1 op a2) op a3) op a4
template <typename... Ts>
auto sum_left(Ts... values)
{
    return (... + values);
}

// 一元右折叠：(pack op ...) 展开为 a1 op (a2 op (a3 op a4))
template <typename... Ts>
auto sum_right(Ts... values)
{
    return (values + ...);
}

// 二元左折叠：(init op ... op pack)，带初值，因此空包也安全
template <typename... Ts>
auto sum_with_init(Ts... values)
{
    return (0 + ... + values);
}

// 二元右折叠：(pack op ... op init)
template <typename... Ts>
std::string concat_right(Ts... parts)
{
    return (std::string{parts} + ... + std::string{"<end>"});
}

// 左右折叠的差别，用减法就能看出来
template <typename... Ts>
auto sub_left(Ts... values)
{
    return (... - values);   // ((1-2)-3)-4
}
template <typename... Ts>
auto sub_right(Ts... values)
{
    return (values - ...);   // 1-(2-(3-4))
}

// 空包的默认值：只有 && || , 三个运算符允许一元折叠遇到空包
template <typename... Ts>
constexpr bool all_true(Ts... flags)
{
    return (... && flags);   // 空包 -> true
}
template <typename... Ts>
constexpr bool any_true(Ts... flags)
{
    return (... || flags);   // 空包 -> false
}

// 逗号折叠：对每个参数执行一个动作（C++17 之前要用初始化列表数组的技巧）
template <typename... Ts>
void print_all(const Ts&... args)
{
    ((std::cout << args << ' '), ...);
}

// C++11/14 的老写法：靠数组初始化的副作用来展开包
template <typename... Ts>
void print_all_cpp11(const Ts&... args)
{
    using expander = int[];
    (void)expander{0, ((std::cout << args << ' '), 0)...};
}

// 折叠 + 逗号：把所有参数塞进容器
template <typename Container, typename... Ts>
void push_all(Container& c, Ts&&... values)
{
    (c.push_back(std::forward<Ts>(values)), ...);
}

// 折叠 && ：判断某个值是否等于任意一个候选（相当于变参版的 ==）
template <typename T, typename... Candidates>
constexpr bool is_one_of(const T& value, const Candidates&... candidates)
{
    return ((value == candidates) || ...);
}

// 用折叠实现一个类型安全的 printf 风格拼接
template <typename... Ts>
std::string join(const Ts&... parts)
{
    std::ostringstream oss;
    (oss << ... << parts);   // 二元左折叠，init 是 oss
    return oss.str();
}

void run()
{
    title("1. 折叠表达式");

    std::cout << "  (... + values) 一元左折叠 sum_left(1,2,3,4)   = " << sum_left(1, 2, 3, 4)
              << '\n';
    std::cout << "  (values + ...) 一元右折叠 sum_right(1,2,3,4)  = " << sum_right(1, 2, 3, 4)
              << '\n';
    std::cout << "  减法能看出结合方向的差别：\n";
    std::cout << "    sub_left(1,2,3,4)  = ((1-2)-3)-4 = " << sub_left(1, 2, 3, 4) << '\n';
    std::cout << "    sub_right(1,2,3,4) = 1-(2-(3-4)) = " << sub_right(1, 2, 3, 4) << '\n';

    std::cout << "  (0 + ... + values) 二元折叠，空包也安全: sum_with_init() = "
              << sum_with_init() << '\n';
    std::cout << "  concat_right(\"a\",\"b\") = " << concat_right("a", "b") << '\n';

    // 空包的三个特例
    static_assert(all_true() == true, "空包的 && 折叠 -> true");
    static_assert(any_true() == false, "空包的 || 折叠 -> false");
    std::cout << "  空包默认值: (... && pack) -> true , (... || pack) -> false , "
                 "(... , pack) -> void()\n";
    std::cout << "  其他运算符的一元折叠遇到空包是编译错误，所以变参求和要用二元形式\n";

    std::cout << "  逗号折叠 print_all(1, \"two\", 3.5): ";
    print_all(1, "two", 3.5);
    std::cout << '\n';
    std::cout << "  C++11 的等价老写法（数组初始化技巧）: ";
    print_all_cpp11(1, "two", 3.5);
    std::cout << '\n';

    std::vector<int> v;
    push_all(v, 10, 20, 30);
    std::cout << "  push_all(v, 10,20,30) -> v.size() = " << v.size()
              << " , 累加 = " << std::accumulate(v.begin(), v.end(), 0) << '\n';

    static_assert(is_one_of(3, 1, 2, 3, 4), "3 在候选里");
    static_assert(!is_one_of(9, 1, 2, 3, 4), "9 不在候选里");
    std::cout << "  is_one_of(3, 1,2,3,4) = " << std::boolalpha << is_one_of(3, 1, 2, 3, 4)
              << std::noboolalpha << "   (变参版的 == 判断)\n";

    std::cout << "  join(\"id=\", 42, \" ok=\", true) = " << join("id=", 42, " ok=", true) << '\n';
}

}  // namespace demo1_fold

// ===========================================================================
// 2. auto 非类型模板参数
// ===========================================================================
namespace demo2_auto_nttp
{

// C++14：类型和值必须分开写两个参数
template <typename T, T Value>
struct ConstantCpp14
{
    static constexpr T value = Value;
};

// C++17：一个 auto 搞定，类型自动从实参推导
template <auto Value>
struct Constant
{
    static constexpr auto value = Value;
    using type                  = decltype(Value);
};

// 变参版本：一串各不相同类型的编译期常量
template <auto... Values>
struct ValueList
{
    static constexpr std::size_t size = sizeof...(Values);
    static constexpr auto        sum() { return (Values + ...); }
};

// 实用场景一：把成员指针作为模板参数，做编译期的字段映射
struct Record
{
    int         id;
    std::string name;
};

template <auto MemberPtr>
auto get_field(const Record& r)
{
    return r.*MemberPtr;
}

// 实用场景二：编译期枚举分派
enum class Backend
{
    Cpu,
    Gpu
};

template <auto B>
std::string describe_backend()
{
    if constexpr (B == Backend::Cpu)
    {
        return "在 CPU 上执行";
    }
    else
    {
        return "在 GPU 上执行";
    }
}

void run()
{
    title("2. auto 非类型模板参数");

    std::cout << "  C++14 要写两个参数: ConstantCpp14<int, 42>::value = "
              << ConstantCpp14<int, 42>::value << '\n';
    std::cout << "  C++17 只写一个:     Constant<42>::value        = " << Constant<42>::value
              << '\n';

    static_assert(std::is_same_v<Constant<42>::type, int>, "推导为 int");
    static_assert(std::is_same_v<Constant<'x'>::type, char>, "推导为 char");
    static_assert(std::is_same_v<Constant<42U>::type, unsigned int>, "推导为 unsigned");
    static_assert(std::is_same_v<Constant<Backend::Gpu>::type, Backend>, "推导为枚举类型");
    std::cout << "  同一个模板可以吃不同类型: Constant<42> 是 int, Constant<'x'> 是 char, "
                 "Constant<Backend::Gpu> 是枚举\n";

    static_assert(ValueList<1, 2, 3, 4>::size == 4, "四个值");
    static_assert(ValueList<1, 2, 3, 4>::sum() == 10, "求和为 10");
    std::cout << "  template <auto...> 变参: ValueList<1,2,3,4>::sum() = "
              << ValueList<1, 2, 3, 4>::sum() << '\n';

    const Record r{7, "zack"};
    std::cout << "  成员指针作模板参数: get_field<&Record::id>(r)   = "
              << get_field<&Record::id>(r) << '\n';
    std::cout << "                      get_field<&Record::name>(r) = "
              << get_field<&Record::name>(r) << '\n';

    std::cout << "  编译期枚举分派: describe_backend<Backend::Gpu>() = "
              << describe_backend<Backend::Gpu>() << '\n';

    std::cout << "  注意：C++17 的非类型模板参数仍不能是浮点数、字符串字面量、类类型\n";
    std::cout << "        （浮点与「字面类类型」要到 C++20）\n";
}

}  // namespace demo2_auto_nttp

// ===========================================================================
// 3. 类模板参数推导（CTAD）
// ===========================================================================
namespace demo3_ctad
{

// 隐式推导指引：编译器从构造函数自动生成
template <typename T>
class Box
{
public:
    explicit Box(T value) : value_(std::move(value)) {}
    const T& get() const { return value_; }

private:
    T value_;
};

// 需要显式推导指引的典型情况：构造函数参数类型和成员类型不是一回事
template <typename T>
class Buffer
{
public:
    template <typename Iter>
    Buffer(Iter first, Iter last) : data_(first, last)
    {
    }
    std::size_t size() const { return data_.size(); }
    const T&    front() const { return data_.front(); }

private:
    std::vector<T> data_;
};

// 显式推导指引：从迭代器的 value_type 推出 T
template <typename Iter>
Buffer(Iter, Iter) -> Buffer<typename std::iterator_traits<Iter>::value_type>;

// 推导指引也常用来「掰正」推导结果，例如让 const char* 变成 std::string
template <typename T>
struct Named
{
    T value;
};
Named(const char*) -> Named<std::string>;

void run()
{
    title("3. 类模板参数推导（CTAD）");

    // 以前必须写模板实参，或者靠 make_xxx 工厂函数
    const Box<int> b_old(42);
    const Box      b_new(42);   // C++17：从构造函数实参推导出 Box<int>
    static_assert(std::is_same_v<decltype(b_new), const Box<int>>, "推导为 Box<int>");
    std::cout << "  Box b(42) 推导为 Box<int>，值 = " << b_new.get()
              << "（旧写法 " << b_old.get() << "）\n";

    // 标准库因此少了很多 make_ 工厂函数
    const std::pair p{1, std::string{"one"}};
    static_assert(std::is_same_v<decltype(p), const std::pair<int, std::string>>, "pair 推导");
    std::cout << "  std::pair p{1, \"one\"s} 取代 make_pair -> (" << p.first << ", " << p.second
              << ")\n";

    const std::tuple t{1, 2.5, 'c'};
    static_assert(std::is_same_v<decltype(t), const std::tuple<int, double, char>>, "tuple 推导");
    std::cout << "  std::tuple t{1, 2.5, 'c'} 取代 make_tuple\n";

    const std::vector v{1, 2, 3};
    static_assert(std::is_same_v<decltype(v), const std::vector<int>>, "vector 推导");
    std::cout << "  std::vector v{1,2,3} -> vector<int>，size = " << v.size() << '\n';

    // 最实用的一个：锁不用再写模板实参
    std::mutex m;
    {
        std::lock_guard lock(m);   // C++14 要写 std::lock_guard<std::mutex> lock(m);
        std::cout << "  std::lock_guard lock(m) 不用再写 <std::mutex>\n";
    }

    // 显式推导指引
    const int raw[] = {5, 6, 7};
    const Buffer buf(std::begin(raw), std::end(raw));
    static_assert(std::is_same_v<decltype(buf), const Buffer<int>>, "靠推导指引得到 Buffer<int>");
    std::cout << "  显式推导指引: Buffer(first, last) -> Buffer<int>，size = " << buf.size()
              << " , front = " << buf.front() << '\n';

    const Named n{"hello"};
    static_assert(std::is_same_v<decltype(n), const Named<std::string>>, "掰成 std::string");
    std::cout << "  推导指引掰正类型: Named{\"hello\"} -> Named<std::string>，值 = " << n.value
              << '\n';

    // 陷阱一：vector 的 initializer_list 构造函数优先级最高
    const std::vector v1{5};      // 一个元素 5
    const std::vector v2(5, 0);   // 五个 0
    std::cout << "  陷阱: vector v1{5} 是 1 个元素(size=" << v1.size()
              << ") , vector v2(5,0) 是 5 个元素(size=" << v2.size() << ")\n";

    // 陷阱二：拷贝优先于包裹
    const std::vector<int> src{1, 2, 3};
    const std::vector      copy{src};   // 是 vector<int>（拷贝），不是 vector<vector<int>>
    static_assert(std::is_same_v<decltype(copy), const std::vector<int>>, "拷贝优先");
    std::cout << "  陷阱: vector copy{src} 推导为 vector<int>（拷贝），不是 vector<vector<int>>\n";

    std::cout << "  陷阱: CTAD 只在声明变量/new 表达式时生效，"
                 "写函数参数类型或返回类型时仍要写完整实参\n";
    std::cout << "  陷阱: C++17 的别名模板和聚合类都不支持 CTAD（聚合 CTAD 是 C++20）\n";
}

}  // namespace demo3_ctad

// ===========================================================================
// 4. 编译期 if（if constexpr）
// ===========================================================================
namespace demo4_if_constexpr
{

// ---- C++14 的三种老办法 ----
namespace old_ways
{
// 办法一：函数重载 + tag dispatch
std::string to_text_impl(int v, std::true_type) { return "整数:" + std::to_string(v); }
template <typename T>
std::string to_text_impl(const T& v, std::false_type)
{
    return "其他:" + std::string(v);
}
template <typename T>
std::string to_text(const T& v)
{
    return to_text_impl(v, std::is_integral<T>{});
}

// 办法二：SFINAE（enable_if），两个重载条件必须互斥，写错就是歧义或找不到
template <typename T>
typename std::enable_if<std::is_integral<T>::value, std::string>::type describe(T v)
{
    return "integral " + std::to_string(v);
}
template <typename T>
typename std::enable_if<!std::is_integral<T>::value, std::string>::type describe(T)
{
    return "non-integral";
}
}  // namespace old_ways

// ---- C++17：一个函数搞定 ----
template <typename T>
std::string to_text(const T& value)
{
    if constexpr (std::is_integral_v<T>)
    {
        return "整数:" + std::to_string(value);
    }
    else if constexpr (std::is_floating_point_v<T>)
    {
        return "浮点:" + std::to_string(value);
    }
    else if constexpr (std::is_same_v<T, std::string>)
    {
        return "字符串:" + value;
    }
    else if constexpr (std::is_pointer_v<T>)
    {
        // 关键点：这一句里的 *value 只有 T 真是指针时才会被实例化。
        // 换成普通 if，非指针类型走到这里编译就会失败。
        return "指针指向:" + to_text(*value);
    }
    else
    {
        // 想在 else 里报错，不能直接写 static_assert(false, ...)——那会在
        // 模板定义时就触发。必须让条件依赖模板参数。
        static_assert(!sizeof(T*), "不支持的类型");
        return {};
    }
}

// 递归展开 tuple：if constexpr 让「递归终止条件」不再需要一个额外的特化
template <std::size_t I = 0, typename... Ts>
void print_tuple(const std::tuple<Ts...>& t)
{
    if constexpr (I < sizeof...(Ts))
    {
        if constexpr (I > 0)
        {
            std::cout << ", ";
        }
        std::cout << std::get<I>(t);
        print_tuple<I + 1>(t);
    }
}

// 编译期分派会真的删掉代码：这个函数对 int 只会剩一条 return
template <typename T>
constexpr int branch_count()
{
    if constexpr (std::is_integral_v<T>)
    {
        return 1;
    }
    else if constexpr (std::is_floating_point_v<T>)
    {
        return 2;
    }
    else
    {
        return 3;
    }
}

// 丢弃分支「不实例化」的证明：这个类型没有 size() 成员
struct NoSize
{
    int value = 5;
};
struct HasSize
{
    std::size_t size() const { return 99; }
};

template <typename T, typename = void>
struct has_size : std::false_type
{
};
template <typename T>
struct has_size<T, std::void_t<decltype(std::declval<const T&>().size())>> : std::true_type
{
};

template <typename T>
std::size_t size_or_zero(const T& obj)
{
    if constexpr (has_size<T>::value)
    {
        return obj.size();   // 对 NoSize 而言这句根本不会被实例化
    }
    else
    {
        return 0;
    }
}

void run()
{
    title("4. 编译期 if（if constexpr）");

    std::cout << "  to_text(42)        = " << to_text(42) << '\n';
    std::cout << "  to_text(3.5)       = " << to_text(3.5) << '\n';
    std::cout << "  to_text(\"abc\"s)    = " << to_text(std::string{"abc"}) << '\n';
    const int  n  = 7;
    const int* pn = &n;
    std::cout << "  to_text(&n)        = " << to_text(pn) << "   (递归展开指针)\n";

    std::cout << "  C++14 老办法对比: tag dispatch -> " << old_ways::to_text(42)
              << " , enable_if -> " << old_ways::describe(42) << '\n';
    std::cout << "    两种老办法都要写多个函数，而且 SFINAE 的条件必须严格互斥\n";

    std::cout << "  递归打印 tuple: (";
    print_tuple(std::make_tuple(1, "two", 3.5));
    std::cout << ")\n";
    std::cout << "    if constexpr 让递归终止不再需要额外的特化或重载\n";

    static_assert(branch_count<int>() == 1, "整型走第一个分支");
    static_assert(branch_count<double>() == 2, "浮点走第二个分支");
    static_assert(branch_count<std::string>() == 3, "其他走第三个分支");

    std::cout << "  丢弃分支不会被实例化的证明：\n";
    std::cout << "    size_or_zero(HasSize{}) = " << size_or_zero(HasSize{}) << '\n';
    std::cout << "    size_or_zero(NoSize{})  = " << size_or_zero(NoSize{})
              << "   (NoSize 没有 size()，但因为分支被丢弃所以能编译)\n";

    std::cout << "  易错点：if constexpr 的丢弃只对「依赖模板参数」的分支成立。\n";
    std::cout << "          非模板函数里的 if constexpr，两个分支都要能编译通过。\n";
}

}  // namespace demo4_if_constexpr

// ===========================================================================
// 5. constexpr lambda 与 [*this] 捕获
// ===========================================================================
namespace demo5_constexpr_lambda
{

// C++17 起，只要 lambda 体满足 constexpr 函数的要求，它的 operator() 隐式就是 constexpr，
// 于是 lambda 可以被传进 constexpr 函数、在编译期调用。
template <typename F>
constexpr int apply_twice(int value, F func)
{
    return func(func(value));
}

// 编译期用 lambda 生成查找表
template <std::size_t N, typename F>
constexpr std::array<int, N> make_table(F func)
{
    std::array<int, N> table{};
    for (std::size_t i = 0; i < N; ++i)
    {
        table[i] = func(static_cast<int>(i));
    }
    return table;
}

// [*this] 捕获：拷贝整个对象，而不是拷贝 this 指针
class Task
{
public:
    explicit Task(std::string name) : name_(std::move(name)) {}

    // 捕获 this：lambda 里存的是指针，对象销毁后调用就是悬垂
    std::function<std::string()> make_dangling_callback() const
    {
        return [this] { return "this 捕获: " + name_; };
    }

    // 捕获 *this：C++17 起把整个 Task 拷贝进闭包，对象销毁后仍然安全
    std::function<std::string()> make_safe_callback() const
    {
        return [*this] { return "*this 捕获: " + name_; };
    }

private:
    std::string name_;
};

void run()
{
    title("5. constexpr lambda 与 [*this] 捕获");

    // lambda 隐式 constexpr
    constexpr auto square = [](int x) { return x * x; };
    static_assert(square(5) == 25, "lambda 在编译期求值");
    std::cout << "  constexpr auto square = [](int x){ return x*x; };  square(5) = " << square(5)
              << "   (static_assert 已在编译期验证)\n";

    // 传给 constexpr 函数模板，整体在编译期算完
    constexpr auto inc     = [](int x) { return x + 3; };
    constexpr int  applied = apply_twice(10, inc);
    static_assert(applied == 16, "10 + 3 + 3");
    std::cout << "  apply_twice(10, [](int x){return x+3;}) = " << applied << "   (编译期完成)\n";

    // 编译期生成查找表：这是 constexpr lambda 最实用的场景
    constexpr auto squares = make_table<8>([](int i) { return i * i; });
    static_assert(squares[7] == 49, "表已在编译期算好");
    std::cout << "  编译期查找表 make_table<8>([](int i){return i*i;}) = ";
    for (const int v : squares)
    {
        std::cout << v << ' ';
    }
    std::cout << "\n    (整张表在编译期算好，运行期是常量数据，不占初始化时间)\n";

    // 泛型 lambda 也可以是 constexpr
    constexpr auto add = [](auto a, auto b) { return a + b; };
    static_assert(add(2, 3) == 5, "整数");
    static_assert(add(2.5, 0.5) == 3.0, "浮点");
    std::cout << "  泛型 lambda 同样可以 constexpr: add(2,3)=" << add(2, 3) << " , add(2.5,0.5)="
              << add(2.5, 0.5) << '\n';

    // [*this] 捕获
    std::function<std::string()> safe;
    std::function<std::string()> dangling;
    {
        const Task task{"备份任务"};
        safe     = task.make_safe_callback();
        dangling = task.make_dangling_callback();
        std::cout << "  对象存活时: " << dangling() << " / " << safe() << '\n';
    }
    // 这里 task 已经销毁：调用 safe() 是安全的（闭包里有一份拷贝）；
    // 调用 dangling() 是未定义行为，所以本示例不再调用它。
    std::cout << "  对象销毁后: " << safe() << "   ([*this] 拷贝了整个对象，安全)\n";
    std::cout << "              [this] 版本此时已经悬垂，调用是未定义行为，故不演示\n";
    std::cout << "  典型场景：异步回调、把 lambda 存进 std::function 或投递到线程池\n";
}

}  // namespace demo5_constexpr_lambda

int main()
{
    std::cout << "===== C++17 模板与编译期编程 =====\n";
    demo1_fold::run();
    demo2_auto_nttp::run();
    demo3_ctad::run();
    demo4_if_constexpr::run();
    demo5_constexpr_lambda::run();
    std::cout << "\n全部示例结束。\n";
    return 0;
}
