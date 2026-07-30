// C++11 编译期计算与变参模板配套示例
// 编译：g++ -std=c++11 -Wall -Wextra cpp11_constexpr_template_demo.cpp -o /tmp/cpp11_ct_demo
// 运行：/tmp/cpp11_ct_demo
//
// 全文只使用 C++11 特性：没有折叠表达式、没有 std::index_sequence、没有 std::void_t、
// 没有 _t / _v 后缀的标准别名、constexpr 函数体只有单条 return。

#include <cstddef>
#include <cstring>
#include <iostream>
#include <iterator>
#include <list>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

// ---------------------------------------------------------------------------
// 1. constexpr：编译期求值与运行期求值共用同一份代码
// ---------------------------------------------------------------------------
namespace demo1_constexpr
{

// C++11 的 constexpr 函数体只能有一条 return 语句：循环要写成递归，if 要写成三目运算符
constexpr unsigned long long factorial(unsigned n)
{
    return n <= 1 ? 1ULL : n * factorial(n - 1);
}

constexpr int fib(int n)
{
    return n < 2 ? n : fib(n - 1) + fib(n - 2);
}

// 对比：C++98 时代表达同一个计算只能用模板元编程 + enum hack
template <unsigned N>
struct FactorialTMP
{
    enum
    {
        value = N * FactorialTMP<N - 1>::value
    };
};

template <>
struct FactorialTMP<0>
{
    enum
    {
        value = 1
    };
};

// constexpr 递归同样能算浮点：手写 sin 的泰勒展开，后面用来做编译期查表
constexpr double const_abs(double x)
{
    return x < 0.0 ? -x : x;
}

constexpr double int_pow(double base, int exp)
{
    return exp == 0 ? 1.0 : base * int_pow(base, exp - 1);
}

constexpr double factorial_d(int n)
{
    return n <= 1 ? 1.0 : static_cast<double>(n) * factorial_d(n - 1);
}

// 第 k 项：(-1)^k * x^(2k+1) / (2k+1)!
constexpr double sin_term(double x, int k)
{
    return (k % 2 == 0 ? 1.0 : -1.0) * int_pow(x, 2 * k + 1) / factorial_d(2 * k + 1);
}

constexpr double sin_series(double x, int k)
{
    return k < 0 ? 0.0 : sin_term(x, k) + sin_series(x, k - 1);
}

constexpr double const_sin(double x)
{
    return sin_series(x, 9);  // 取前 10 项，|x| <= pi/2 时精度足够
}

// 字面量类型（literal type）：constexpr 构造函数 + constexpr 成员函数
class Point
{
public:
    constexpr Point(double x, double y) : x_(x), y_(y)
    {
    }

    // C++11 中 constexpr 成员函数隐含 const，这里的 const 写了也只是显式化；C++14 起不再隐含
    constexpr double x() const
    {
        return x_;
    }

    constexpr double y() const
    {
        return y_;
    }

private:
    double x_;
    double y_;
};

constexpr double dist2(const Point& a, const Point& b)
{
    return (a.x() - b.x()) * (a.x() - b.x()) + (a.y() - b.y()) * (a.y() - b.y());
}

// ---- 编译期断言：证明上面这些确实在编译期算完了 ----
static_assert(factorial(10) == 3628800ULL, "factorial(10) 必须在编译期求值");
static_assert(FactorialTMP<10>::value == 3628800, "TMP 版本结果应当一致");
static_assert(fib(20) == 6765, "fib(20) == 6765");
static_assert(const_abs(const_sin(0.0)) < 1e-15, "sin(0) == 0");
static_assert(const_abs(const_sin(1.5707963267948966) - 1.0) < 1e-9, "sin(pi/2) 约等于 1");
static_assert(dist2(Point(0.0, 0.0), Point(3.0, 4.0)) == 25.0, "3-4-5 直角三角形");

// constexpr 变量 vs const 变量
constexpr int kBufferSize = 16 * fib(6);                    // 编译期常量，可以当数组维度
const int kPointerBits = static_cast<int>(sizeof(void*)) * 8;  // 恰好也是常量，但语义只保证不可改

void run()
{
    std::cout << "--- 1. constexpr 编译期求值 ---\n";

    // 数组维度是「必须是编译期常量」的语境，用它二次证明
    int table[factorial(5)] = {};
    std::cout << "  int table[factorial(5)] 元素个数 = " << sizeof(table) / sizeof(table[0])
              << '\n';

    // 同一个函数，实参是运行期值时就退化成普通函数调用
    volatile int hidden = 20;  // volatile 阻止编译器把它当成常量
    int n = hidden;
    std::cout << "  编译期：fib(20) = " << fib(20) << "（已由 static_assert 证明）\n";
    std::cout << "  运行期：fib(n)  = " << fib(n) << "，n = " << n << "（同一函数，运行期调用）\n";

    std::cout << "  kBufferSize  = " << kBufferSize << "（constexpr，可做数组维度）\n";
    std::cout << "  kPointerBits = " << kPointerBits << "（const，只保证不可修改）\n";

    constexpr Point a(1.5, 2.5);
    constexpr Point b(4.5, 6.5);
    std::cout << "  编译期构造 Point 并求距离平方：dist2 = " << dist2(a, b) << '\n';
    std::cout << "  编译期泰勒展开 sin(1.0) = " << const_sin(1.0) << '\n';
}

}  // namespace demo1_constexpr

// ---------------------------------------------------------------------------
// 2. noexcept：说明符、运算符，以及它对标准库优化的影响
// ---------------------------------------------------------------------------
namespace demo2_noexcept
{

int g_copy_count = 0;
int g_move_count = 0;

void may_throw()
{
    throw std::runtime_error("boom");
}

void never_throw() noexcept
{
}

// noexcept 运算符：编译期判断表达式是否「可能抛异常」，表达式本身不会被求值
static_assert(!noexcept(may_throw()), "may_throw 可能抛异常");
static_assert(noexcept(never_throw()), "never_throw 标了 noexcept");
static_assert(noexcept(1 + 1), "内建运算不抛异常");
static_assert(!noexcept(new int), "operator new 可能抛 bad_alloc");

// 条件式 noexcept：是否 noexcept 取决于模板参数
template <typename T>
class Wrapper
{
public:
    // noexcept(noexcept(...)) 的「完美传播」惯用法：内层是运算符，外层是说明符
    void work() noexcept(noexcept(std::declval<T&>().work()))
    {
        value_.work();
    }

private:
    T value_;
};

struct QuietWorker
{
    void work() noexcept
    {
    }
};

struct NoisyWorker
{
    void work()
    {
    }
};

static_assert(noexcept(std::declval<Wrapper<QuietWorker>&>().work()), "内层的 noexcept 应当传播出来");
static_assert(!noexcept(std::declval<Wrapper<NoisyWorker>&>().work()), "内层可能抛，外层不能保证");

// 移动构造是否 noexcept，直接决定 std::vector 扩容时走移动还是退化成拷贝
class SafeMove
{
public:
    SafeMove() : payload_(32, 'x')
    {
    }

    SafeMove(const SafeMove& other) : payload_(other.payload_)
    {
        ++g_copy_count;
    }

    SafeMove(SafeMove&& other) noexcept : payload_(std::move(other.payload_))
    {
        ++g_move_count;
    }

    SafeMove& operator=(const SafeMove& other)
    {
        payload_ = other.payload_;
        return *this;
    }

    SafeMove& operator=(SafeMove&& other) noexcept
    {
        payload_ = std::move(other.payload_);
        return *this;
    }

private:
    std::string payload_;
};

class RiskyMove
{
public:
    RiskyMove() : payload_(32, 'y')
    {
    }

    RiskyMove(const RiskyMove& other) : payload_(other.payload_)
    {
        ++g_copy_count;
    }

    // 故意不标 noexcept：vector 为了保住强异常保证，只能改用拷贝
    RiskyMove(RiskyMove&& other) : payload_(std::move(other.payload_))
    {
        ++g_move_count;
    }

    RiskyMove& operator=(const RiskyMove& other)
    {
        payload_ = other.payload_;
        return *this;
    }

    RiskyMove& operator=(RiskyMove&& other)
    {
        payload_ = std::move(other.payload_);
        return *this;
    }

private:
    std::string payload_;
};

static_assert(std::is_nothrow_move_constructible<SafeMove>::value, "SafeMove 的移动应当是 noexcept");
static_assert(!std::is_nothrow_move_constructible<RiskyMove>::value, "RiskyMove 的移动可能抛");

// 析构函数隐式 noexcept
struct Plain
{
    ~Plain()
    {
    }
};

static_assert(noexcept(std::declval<Plain&>().~Plain()), "析构函数默认就是 noexcept");

template <typename T>
void grow(const char* name)
{
    g_copy_count = 0;
    g_move_count = 0;

    std::vector<T> v;
    v.reserve(1);
    v.push_back(T());
    v.push_back(T());  // 必然触发一次重新分配，需要搬迁已有的 1 个元素

    std::cout << "    " << name << "：扩容后 拷贝构造 " << g_copy_count << " 次，移动构造 "
              << g_move_count << " 次\n";
}

void run()
{
    std::cout << "\n--- 2. noexcept 说明符与运算符 ---\n";

    std::cout << std::boolalpha;
    std::cout << "  noexcept(may_throw())   = " << noexcept(may_throw()) << '\n';
    std::cout << "  noexcept(never_throw()) = " << noexcept(never_throw()) << '\n';

    SafeMove s;
    RiskyMove r;
    // move_if_noexcept：移动不抛时给出右值引用，否则退回 const 左值引用（也就是拷贝）
    std::cout << "  move_if_noexcept(SafeMove)  产出右值引用: "
              << std::is_rvalue_reference<decltype(std::move_if_noexcept(s))>::value << '\n';
    std::cout << "  move_if_noexcept(RiskyMove) 产出右值引用: "
              << std::is_rvalue_reference<decltype(std::move_if_noexcept(r))>::value << '\n';

    std::cout << "  vector 扩容时的实际行为：\n";
    grow<SafeMove>("SafeMove ");
    grow<RiskyMove>("RiskyMove");
    std::cout << std::noboolalpha;
}

}  // namespace demo2_noexcept

// ---------------------------------------------------------------------------
// 3. 变参模板：递归展开、初始化列表展开、模式展开、完美转发
// ---------------------------------------------------------------------------
namespace demo3_variadic
{

// (a) 递归 + 终止重载：C++11 最常用的套路
void print()
{
    std::cout << '\n';
}

template <typename T, typename... Rest>
void print(const T& first, const Rest&... rest)
{
    std::cout << first;
    if (sizeof...(rest) != 0)
    {
        std::cout << ", ";
    }
    print(rest...);  // 每次少一个参数，编译器为每种包长度实例化一个版本
}

// (b) 初始化列表展开：保证从左到右求值，而且不需要终止重载
template <typename... Ts>
void print_initlist(const Ts&... args)
{
    // 开头那个 0 是为了让空包时数组长度仍然 >= 1（C++ 不允许零长数组）
    int dummy[] = {0, ((std::cout << args << ' '), 0)...};
    (void)dummy;  // 消除 -Wunused-variable
    std::cout << '\n';
}

template <typename... Ts>
void print_initlist2(const Ts&... args)
{
    // 变体：直接构造一个临时 initializer_list，(void) 消除 -Wunused-value
    (void)std::initializer_list<int>{((std::cout << args << ' '), 0)...};
    std::cout << '\n';
}

// (c) 模式展开：对包里每个元素施加同一个变换，整体作为实参列表
int twice(int v)
{
    return v * 2;
}

int sum3(int a, int b, int c)
{
    return a + b + c;
}

template <typename... Ts>
int sum3_of_twice(Ts... args)
{
    return sum3(twice(args)...);  // 展开成 sum3(twice(a), twice(b), twice(c))
}

// 求和也得靠递归：C++17 才有折叠表达式 (args + ...)
int sum()
{
    return 0;
}

template <typename T, typename... Rest>
T sum(T first, Rest... rest)
{
    return first + sum(rest...);
}

// (d) 完美转发：C++11 没有 std::make_unique，正好自己写一个
template <typename T, typename... Args>
std::unique_ptr<T> MakeUnique(Args&&... args)
{
    return std::unique_ptr<T>(new T(std::forward<Args>(args)...));
}

struct Widget
{
    Widget(int id, const std::string& name) : id_(id), name_(name)
    {
    }

    int id_;
    std::string name_;
};

template <typename... Ts>
std::size_t count_args(const Ts&...)
{
    return sizeof...(Ts);
}

void run()
{
    std::cout << "\n--- 3. 变参模板的三种展开技术 ---\n";

    std::cout << "  递归展开              : ";
    print(1, "hello", 2.5, 'z');

    std::cout << "  初始化列表展开        : ";
    print_initlist(1, "hello", 2.5, 'z');

    std::cout << "  initializer_list 变体 : ";
    print_initlist2(10, 20, 30);

    std::cout << "  空包也能工作          : ";
    print_initlist();

    std::cout << "  模式展开 sum3(twice(1),twice(2),twice(3)) = " << sum3_of_twice(1, 2, 3) << '\n';
    std::cout << "  递归求和 sum(1..5) = " << sum(1, 2, 3, 4, 5) << '\n';
    std::cout << "  sizeof...(Ts) = " << count_args(1, 2, 3, 4) << '\n';

    std::unique_ptr<Widget> w = MakeUnique<Widget>(7, std::string("forwarded"));
    std::cout << "  完美转发构造 Widget: id=" << w->id_ << ", name=" << w->name_ << '\n';
}

}  // namespace demo3_variadic

// ---------------------------------------------------------------------------
// 4. 手写 Tuple：递归继承 + get<N> 索引访问
// ---------------------------------------------------------------------------
namespace demo4_tuple
{

template <typename... Ts>
class Tuple;

// 递归终点：空 Tuple
template <>
class Tuple<>
{
};

// 每一层只存一个 Head，剩下的丢给基类
template <typename Head, typename... Tail>
class Tuple<Head, Tail...> : public Tuple<Tail...>
{
public:
    Tuple() : Tuple<Tail...>(), head_()
    {
    }

    Tuple(const Head& h, const Tail&... t) : Tuple<Tail...>(t...), head_(h)
    {
    }

    Head& head()
    {
        return head_;
    }

    const Head& head() const
    {
        return head_;
    }

private:
    Head head_;
};

// 类型层面的「第 N 个元素」：顺着继承链把 N 一路减到 0
template <std::size_t N, typename TupleT>
struct TupleElement;

template <typename Head, typename... Tail>
struct TupleElement<0, Tuple<Head, Tail...> >
{
    typedef Head type;
    typedef Tuple<Head, Tail...> holder;  // 真正持有这个元素的那一层
};

template <std::size_t N, typename Head, typename... Tail>
struct TupleElement<N, Tuple<Head, Tail...> > : TupleElement<N - 1, Tuple<Tail...> >
{
};

// get<N> 只是把 Tuple 向上转型到「持有第 N 个元素的那一层基类」，再取它的 head_
template <std::size_t N, typename... Ts>
typename TupleElement<N, Tuple<Ts...> >::type& get(Tuple<Ts...>& t)
{
    typedef typename TupleElement<N, Tuple<Ts...> >::holder Holder;
    return static_cast<Holder&>(t).head();
}

template <std::size_t N, typename... Ts>
const typename TupleElement<N, Tuple<Ts...> >::type& get(const Tuple<Ts...>& t)
{
    typedef typename TupleElement<N, Tuple<Ts...> >::holder Holder;
    return static_cast<const Holder&>(t).head();
}

template <typename... Ts>
Tuple<Ts...> MakeTuple(const Ts&... args)
{
    return Tuple<Ts...>(args...);
}

static_assert(std::is_same<TupleElement<1, Tuple<int, double, char> >::type, double>::value,
              "第 1 个元素应当是 double");
static_assert(std::is_base_of<Tuple<char>, Tuple<int, double, char> >::value,
              "长包的 Tuple 必然继承自它的所有后缀");

void run()
{
    std::cout << "\n--- 4. 手写 Tuple（递归继承 + get<N>）---\n";

    Tuple<int, double, std::string> t(42, 3.14, std::string("tuple"));
    std::cout << "  get<0> = " << get<0>(t) << ", get<1> = " << get<1>(t)
              << ", get<2> = " << get<2>(t) << '\n';

    get<0>(t) = 100;
    std::cout << "  get<0> 返回引用，可写：" << get<0>(t) << '\n';

    Tuple<char, int, double> layout('a', 1, 2.0);
    const char* base = reinterpret_cast<const char*>(&layout);
    std::cout << "  sizeof(Tuple<char,int,double>) = " << sizeof(layout) << '\n';
    std::cout << "  元素相对偏移：char@"
              << (reinterpret_cast<const char*>(&get<0>(layout)) - base) << ", int@"
              << (reinterpret_cast<const char*>(&get<1>(layout)) - base) << ", double@"
              << (reinterpret_cast<const char*>(&get<2>(layout)) - base)
              << "（基类子对象排在前面，所以顺序是反的）\n";

    Tuple<int, int> made = MakeTuple(1, 2);
    std::cout << "  MakeTuple(1, 2) -> get<1> = " << get<1>(made) << '\n';
}

}  // namespace demo4_tuple

// ---------------------------------------------------------------------------
// 5. 手写 IndexSeq / MakeIndexSeq：apply 的原理与编译期查表
// ---------------------------------------------------------------------------
namespace demo5_indexseq
{

using demo4_tuple::get;
using demo4_tuple::Tuple;

// C++14 才有 std::index_sequence，C++11 得自己造
template <std::size_t... Is>
struct IndexSeq
{
};

template <std::size_t N, std::size_t... Is>
struct MakeIndexSeqHelper : MakeIndexSeqHelper<N - 1, N - 1, Is...>
{
};

template <std::size_t... Is>
struct MakeIndexSeqHelper<0, Is...>
{
    typedef IndexSeq<Is...> type;
};

template <std::size_t N>
struct MakeIndexSeq
{
    typedef typename MakeIndexSeqHelper<N>::type type;
};

static_assert(std::is_same<MakeIndexSeq<3>::type, IndexSeq<0, 1, 2> >::value,
              "MakeIndexSeq<3> 应当展开成 IndexSeq<0,1,2>");

// apply 的原理：把索引包展开成 get<0>(t), get<1>(t), ... 一串实参
template <typename F, typename... Ts, std::size_t... Is>
auto apply_impl(F f, const Tuple<Ts...>& t, IndexSeq<Is...>) -> decltype(f(get<Is>(t)...))
{
    return f(get<Is>(t)...);
}

template <typename F, typename... Ts>
auto apply(F f, const Tuple<Ts...>& t)
    -> decltype(apply_impl(f, t, typename MakeIndexSeq<sizeof...(Ts)>::type()))
{
    return apply_impl(f, t, typename MakeIndexSeq<sizeof...(Ts)>::type());
}

std::string describe(int id, const std::string& name, double score)
{
    return "id=" + std::to_string(id) + " name=" + name + " score=" + std::to_string(score);
}

// 编译期查表：用索引包把 constexpr 函数的结果铺进一个 constexpr 数组
constexpr int fib(int n)
{
    return n < 2 ? n : fib(n - 1) + fib(n - 2);
}

template <typename Seq>
struct FibTable;

template <std::size_t... Is>
struct FibTable<IndexSeq<Is...> >
{
    static constexpr int values[sizeof...(Is)] = {fib(static_cast<int>(Is))...};
};

// C++11 里 constexpr 静态成员仍然需要一处类外定义
template <std::size_t... Is>
constexpr int FibTable<IndexSeq<Is...> >::values[sizeof...(Is)];

typedef FibTable<MakeIndexSeq<16>::type> Fib16;

static_assert(Fib16::values[10] == 55, "查表结果在编译期就必须是对的");
static_assert(Fib16::values[15] == 610, "fib(15) == 610");

void run()
{
    std::cout << "\n--- 5. 手写 IndexSeq、apply 与编译期查表 ---\n";

    Tuple<int, std::string, double> row(7, std::string("alice"), 91.5);
    std::cout << "  apply(describe, tuple) = " << apply(describe, row) << '\n';

    std::cout << "  编译期斐波那契表 Fib16::values = ";
    for (std::size_t i = 0; i < 16; ++i)
    {
        std::cout << Fib16::values[i] << (i + 1 == 16 ? '\n' : ' ');
    }
    std::cout << "  表里的数据在编译期就写死在只读段，运行期只有一次访存\n";
}

}  // namespace demo5_indexseq

// ---------------------------------------------------------------------------
// 6. 手写类型特征：integral_constant 与三个最基础的 traits
// ---------------------------------------------------------------------------
namespace demo6_traits
{

// 所有谓词型 traits 的共同基类：把「一个编译期常量」包装成一个类型
template <typename T, T v>
struct IntegralConstant
{
    static constexpr T value = v;
    typedef T value_type;
    typedef IntegralConstant<T, v> type;

    constexpr operator T() const  // 隐式转换，让对象本身能当值用
    {
        return v;
    }
};

template <typename T, T v>
constexpr T IntegralConstant<T, v>::value;

typedef IntegralConstant<bool, true> TrueType;
typedef IntegralConstant<bool, false> FalseType;

// IsPointer：主模板说「不是」，偏特化说「是」
template <typename T>
struct IsPointer : FalseType
{
};

template <typename T>
struct IsPointer<T*> : TrueType
{
};

template <typename T>
struct IsPointer<T* const> : TrueType
{
};

template <typename T>
struct IsPointer<T* volatile> : TrueType
{
};

template <typename T>
struct IsPointer<T* const volatile> : TrueType
{
};

// RemoveConst：类型变换型 traits，输出 ::type
template <typename T>
struct RemoveConst
{
    typedef T type;
};

template <typename T>
struct RemoveConst<const T>
{
    typedef T type;
};

// IsSame：靠「两个参数相同」这个偏特化实现
template <typename A, typename B>
struct IsSame : FalseType
{
};

template <typename T>
struct IsSame<T, T> : TrueType
{
};

// C++11 没有 _t 后缀的标准别名，但可以自己用别名模板补上
template <typename T>
using RemoveConstT = typename RemoveConst<T>::type;

template <typename T>
using RemoveRefT = typename std::remove_reference<T>::type;

static_assert(IsPointer<int*>::value, "int* 是指针");
static_assert(IsPointer<const char* const>::value, "顶层 const 的指针也是指针");
static_assert(!IsPointer<int>::value, "int 不是指针");
static_assert(IsSame<RemoveConstT<const int>, int>::value, "去掉 const 后应当是 int");
static_assert(IsSame<RemoveRefT<int&&>, int>::value, "去掉引用后应当是 int");
static_assert(!IsSame<int, unsigned>::value, "int 与 unsigned 是不同类型");

// 与标准库结果对齐
static_assert(IsPointer<double*>::value == std::is_pointer<double*>::value, "应与标准库一致");
static_assert(TrueType::value && !FalseType::value, "TrueType/FalseType 的 value");

void run()
{
    std::cout << "\n--- 6. 手写类型特征 ---\n";
    std::cout << std::boolalpha;
    std::cout << "  IsPointer<int*>::value            = " << IsPointer<int*>::value << '\n';
    std::cout << "  IsPointer<int>::value             = " << IsPointer<int>::value << '\n';
    std::cout << "  IsSame<int, signed int>::value    = " << (IsSame<int, signed int>::value)
              << '\n';
    std::cout << "  IntegralConstant 可隐式转换成值   = " << TrueType() << '\n';
    std::cout << "  std::is_trivially_copyable<Point> 之类的属性 traits 见第 7 节\n";
    std::cout << std::noboolalpha;
}

}  // namespace demo6_traits

// ---------------------------------------------------------------------------
// 7. SFINAE：enable_if 的三种用法、成员探测、标签分派
// ---------------------------------------------------------------------------
namespace demo7_sfinae
{

// std::enable_if 的全部实现就这几行
template <bool B, typename T = void>
struct EnableIf
{
};

template <typename T>
struct EnableIf<true, T>
{
    typedef T type;
};

// 用法一：放在返回类型里
template <typename T>
typename EnableIf<std::is_integral<T>::value, std::string>::type kind_of(T v)
{
    return "整数 " + std::to_string(v);
}

template <typename T>
typename EnableIf<std::is_floating_point<T>::value, std::string>::type kind_of(T v)
{
    return "浮点 " + std::to_string(v);
}

// 用法二：放在额外的模板参数上（不污染返回类型，适合构造函数）
template <typename T, typename EnableIf<std::is_integral<T>::value>::type* = nullptr>
std::string only_integer(T v)
{
    return "只接受整数：" + std::to_string(v);
}

// 用法三：放在多出来的默认实参上（老代码里常见）
template <typename T>
std::string only_pointer(T p, typename EnableIf<std::is_pointer<T>::value>::type* = nullptr)
{
    return p != nullptr ? "非空指针" : "空指针";
}

// 按类型特性选择实现：POD 走 memcpy，非 POD 逐个拷贝构造
template <typename T>
typename EnableIf<std::is_trivially_copyable<T>::value, const char*>::type copy_policy()
{
    return "memcpy 整块搬运";
}

template <typename T>
typename EnableIf<!std::is_trivially_copyable<T>::value, const char*>::type copy_policy()
{
    return "逐个调用拷贝构造";
}

// ---- 成员探测（detection idiom）写法 A：decltype + 逗号表达式 + 重载优先级 ----
template <typename T>
class HasSize
{
    // 能通过 .size() 的类型才能形成这个 decltype，否则替换失败（SFINAE）而非报错
    template <typename U>
    static auto probe(int) -> decltype(std::declval<const U&>().size(), std::true_type());

    // 兜底：省略号形参的转换序列最差，只有上面那个不可行时才会被选中
    template <typename U>
    static std::false_type probe(...);

public:
    static const bool value = decltype(probe<T>(0))::value;
};

// ---- 成员探测写法 B：手写 void_t + 偏特化 ----
// C++11 没有 std::void_t；用 struct 而非别名模板可以绕开 CWG 1558 的实现差异
template <typename... Ts>
struct MakeVoid
{
    typedef void type;
};

template <typename T, typename = void>
struct HasValueType : std::false_type
{
};

template <typename T>
struct HasValueType<T, typename MakeVoid<typename T::value_type>::type> : std::true_type
{
};

struct NoSize
{
};

static_assert(HasSize<std::string>::value, "std::string 有 size()");
static_assert(HasSize<std::vector<int> >::value, "vector 有 size()");
static_assert(!HasSize<int>::value, "int 没有成员函数");
static_assert(!HasSize<NoSize>::value, "NoSize 没有 size()");
static_assert(HasValueType<std::vector<double> >::value, "vector 有 value_type");
static_assert(!HasValueType<double>::value, "double 没有 value_type");

// ---- 标签分派（tag dispatching）：用重载而不是 enable_if 做分发 ----
template <typename Iter>
typename std::iterator_traits<Iter>::difference_type distance_impl(Iter first, Iter last,
                                                                  std::random_access_iterator_tag)
{
    return last - first;  // O(1)
}

template <typename Iter>
typename std::iterator_traits<Iter>::difference_type distance_impl(Iter first, Iter last,
                                                                  std::input_iterator_tag)
{
    typename std::iterator_traits<Iter>::difference_type n = 0;
    for (; first != last; ++first)
    {
        ++n;
    }
    return n;  // O(n)
}

template <typename Iter>
typename std::iterator_traits<Iter>::difference_type my_distance(Iter first, Iter last)
{
    // 用一个空标签对象把「类型信息」转成「重载决议信息」
    return distance_impl(first, last, typename std::iterator_traits<Iter>::iterator_category());
}

void run()
{
    std::cout << "\n--- 7. SFINAE、enable_if 与成员探测 ---\n";

    std::cout << "  kind_of(42)        = " << kind_of(42) << '\n';
    std::cout << "  kind_of(1.5)       = " << kind_of(1.5) << '\n';
    std::cout << "  only_integer(7)    = " << only_integer(7) << '\n';

    int x = 0;
    std::cout << "  only_pointer(&x)   = " << only_pointer(&x) << '\n';

    std::cout << "  copy_policy<int>()          = " << copy_policy<int>() << '\n';
    std::cout << "  copy_policy<std::string>()  = " << copy_policy<std::string>() << '\n';

    std::cout << std::boolalpha;
    std::cout << "  HasSize<std::string> = " << HasSize<std::string>::value
              << "，HasSize<int> = " << HasSize<int>::value << '\n';
    std::cout << std::noboolalpha;

    std::vector<int> vec(1000);
    std::list<int> lst(1000);
    std::cout << "  my_distance(vector) = " << my_distance(vec.begin(), vec.end())
              << "（random_access_iterator_tag，走指针相减）\n";
    std::cout << "  my_distance(list)   = " << my_distance(lst.begin(), lst.end())
              << "（bidirectional 退化到 input_iterator_tag，走逐个递增）\n";
}

}  // namespace demo7_sfinae

// ---------------------------------------------------------------------------
// 8. static_assert 在元编程中的应用：把报错前移到接口边界
// ---------------------------------------------------------------------------
namespace demo8_static_assert
{

// 不加约束时，错误会在模板内部深处爆炸；加了 static_assert 就能给出一句人话
template <typename T>
T checked_average(const std::vector<T>& v)
{
    static_assert(std::is_arithmetic<T>::value, "checked_average 只接受算术类型");
    static_assert(!std::is_same<T, bool>::value, "bool 上求平均没有意义");

    T total = T();
    for (std::size_t i = 0; i < v.size(); ++i)
    {
        total += v[i];
    }
    return v.empty() ? T() : static_cast<T>(total / static_cast<T>(v.size()));
}

// 约束「必须有 size()」，配合第 7 节的探测器
template <typename T>
std::size_t checked_size(const T& c)
{
    static_assert(demo7_sfinae::HasSize<T>::value, "checked_size 要求类型提供 size() 成员");
    return c.size();
}

// C++11 的 static_assert 必须带消息串（C++17 起才可省略）
static_assert(sizeof(int) >= 4, "本项目假定 int 至少 32 位");

void run()
{
    std::cout << "\n--- 8. static_assert 约束模板参数 ---\n";

    std::vector<double> v;
    v.push_back(1.0);
    v.push_back(2.0);
    v.push_back(6.0);
    std::cout << "  checked_average({1,2,6}) = " << checked_average(v) << '\n';
    std::cout << "  checked_size(std::string(\"hello\")) = " << checked_size(std::string("hello"))
              << '\n';
    std::cout << "  换成 checked_average<std::string> 会直接报出中文提示，而不是几百行模板展开\n";
}

}  // namespace demo8_static_assert

// ---------------------------------------------------------------------------
// 9. 相关小特性：long long、>>、extern template
// ---------------------------------------------------------------------------
namespace demo9_misc
{

// long long 从「编译器扩展」正式进标准，至少 64 位
static_assert(sizeof(long long) >= 8, "long long 至少 64 位");

// C++98 里 >> 会被词法分析当成右移运算符，必须写成 > >
std::vector<std::vector<int> > cpp98_style;
std::vector<std::vector<int>> cpp11_style;

template <typename T>
struct Registry
{
    Registry() : value()
    {
        ++instances;
    }

    static int instances;
    T value;
};

template <typename T>
int Registry<T>::instances = 0;

// 显式实例化声明：告诉编译器「别在这个 TU 里实例化，别的 TU 会给出定义」
// 真实工程中这行放头文件，下面那行放唯一一个 .cpp；同一 TU 内声明必须在定义之前
extern template struct Registry<int>;

// 显式实例化定义：在这里一次性把 Registry<int> 实例化出来
template struct Registry<int>;

void run()
{
    std::cout << "\n--- 9. long long / >> / extern template ---\n";

    long long big = 9223372036854775807LL;
    unsigned long long ubig = 18446744073709551615ULL;
    std::cout << "  LLONG_MAX  = " << big << '\n';
    std::cout << "  ULLONG_MAX = " << ubig << '\n';

    cpp98_style.push_back(std::vector<int>(2, 1));
    cpp11_style.push_back(std::vector<int>(3, 2));
    std::cout << "  vector<vector<int>> 不再需要在 >> 中间加空格，两种写法同一个类型: "
              << std::boolalpha
              << std::is_same<decltype(cpp98_style), decltype(cpp11_style)>::value
              << std::noboolalpha << '\n';

    Registry<int> a;
    Registry<int> b;
    std::cout << "  Registry<int>::instances = " << Registry<int>::instances
              << "（该模板由显式实例化定义提供，其他 TU 不再重复实例化）\n";
    (void)a;
    (void)b;
}

}  // namespace demo9_misc

int main()
{
    demo1_constexpr::run();
    demo2_noexcept::run();
    demo3_variadic::run();
    demo4_tuple::run();
    demo5_indexseq::run();
    demo6_traits::run();
    demo7_sfinae::run();
    demo8_static_assert::run();
    demo9_misc::run();
    return 0;
}
