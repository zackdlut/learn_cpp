// C++11 类型推导与语法简化 配套示例
// 编译：g++ -std=c++11 -Wall -Wextra docs/cpp11_type_deduction_demo.cpp -o /tmp/cpp11_td_demo
// 运行：/tmp/cpp11_td_demo

#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <initializer_list>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

// ---------------------------------------------------------------------------
// 0. 工具：编译期类型名字表
//
// 不用 typeid + abi::__cxa_demangle，而是手写「类型 -> 名字」的特化表。
// 好处：输出完全可控（能区分 int& / const int& / int&&），而 typeid 会
// 丢掉引用和顶层 const，恰好把本文最关心的信息抹掉。
// ---------------------------------------------------------------------------
namespace tn
{

inline std::string to_str(std::size_t n)
{
    std::ostringstream oss;
    oss << n;
    return oss.str();
}

// 主模板：没登记过的类型走这里
template <typename T>
struct TypeName
{
    static std::string get() { return "<未登记类型>"; }
};

// 登记一个类型和它要显示的名字
#define TN_NAMED(type, literal)                                                                    \
    template <>                                                                                    \
    struct TypeName<type>                                                                          \
    {                                                                                              \
        static std::string get() { return literal; }                                               \
    }

// 基础类型逐个全特化，显示名就是源码写法
#define TN_REGISTER(type) TN_NAMED(type, #type)

TN_REGISTER(void);
TN_REGISTER(bool);
TN_REGISTER(char);
TN_REGISTER(signed char);
TN_REGISTER(unsigned char);
TN_REGISTER(char16_t);
TN_REGISTER(char32_t);
TN_REGISTER(wchar_t);
TN_REGISTER(short);
TN_REGISTER(unsigned short);
TN_REGISTER(int);
TN_REGISTER(unsigned int);
TN_REGISTER(long);
TN_REGISTER(unsigned long);
TN_REGISTER(long long);
TN_REGISTER(unsigned long long);
TN_REGISTER(float);
TN_REGISTER(double);
TN_REGISTER(long double);
TN_REGISTER(std::string);
TN_REGISTER(std::nullptr_t);

#undef TN_REGISTER

// 修饰符：递归剥一层，再把符号拼回去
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

// 顶层 const 的指针要写成 T* const，不能写成 const T*
template <typename T>
struct TypeName<T* const>
{
    static std::string get() { return TypeName<T>::get() + "* const"; }
};

template <typename T, std::size_t N>
struct TypeName<T[N]>
{
    static std::string get() { return TypeName<T>::get() + "[" + to_str(N) + "]"; }
};

template <typename T, std::size_t N>
struct TypeName<T (&)[N]>
{
    static std::string get() { return TypeName<T>::get() + "(&)[" + to_str(N) + "]"; }
};

// 模板实参列表：变参模板递归展开成 "A, B, C"
template <typename... Ts>
struct TypeListName;

template <>
struct TypeListName<>
{
    static std::string get() { return ""; }
};

template <typename T>
struct TypeListName<T>
{
    static std::string get() { return TypeName<T>::get(); }
};

template <typename T, typename U, typename... Rest>
struct TypeListName<T, U, Rest...>
{
    static std::string get() { return TypeName<T>::get() + ", " + TypeListName<U, Rest...>::get(); }
};

// 函数类型 / 函数指针 / 函数引用
template <typename R, typename... Args>
struct TypeName<R(Args...)>
{
    static std::string get()
    {
        return TypeName<R>::get() + "(" + TypeListName<Args...>::get() + ")";
    }
};

template <typename R, typename... Args>
struct TypeName<R (*)(Args...)>
{
    static std::string get()
    {
        return TypeName<R>::get() + "(*)(" + TypeListName<Args...>::get() + ")";
    }
};

template <typename R, typename... Args>
struct TypeName<R (&)(Args...)>
{
    static std::string get()
    {
        return TypeName<R>::get() + "(&)(" + TypeListName<Args...>::get() + ")";
    }
};

// 常用标准库模板
template <typename T, typename A>
struct TypeName<std::vector<T, A>>
{
    static std::string get() { return "std::vector<" + TypeName<T>::get() + ">"; }
};

template <typename T>
struct TypeName<std::initializer_list<T>>
{
    static std::string get() { return "std::initializer_list<" + TypeName<T>::get() + ">"; }
};

template <typename A, typename B>
struct TypeName<std::pair<A, B>>
{
    static std::string get()
    {
        return "std::pair<" + TypeName<A>::get() + ", " + TypeName<B>::get() + ">";
    }
};

template <typename K, typename V, typename C, typename A>
struct TypeName<std::map<K, V, C, A>>
{
    static std::string get()
    {
        return "std::map<" + TypeName<K>::get() + ", " + TypeName<V>::get() + ">";
    }
};

template <typename T>
std::string name_of()
{
    return TypeName<T>::get();
}

// 把「源码字面写法」和「推导结果」对齐打印
inline void show(const char* decl, const std::string& deduced, const char* why = "")
{
    std::cout << "  " << std::left << std::setw(26) << decl << "-> " << std::setw(18) << deduced;
    if (why[0] != '\0')
    {
        std::cout << "  (" << why << ")";
    }
    std::cout << '\n';
}

}  // namespace tn

using tn::name_of;
using tn::show;

// ---------------------------------------------------------------------------
// 1. auto：推导规则复用模板实参推导
// ---------------------------------------------------------------------------
namespace demo1_auto
{

void plain_function(int)
{
}

void run()
{
    std::cout << "--- 1. auto 类型推导 ---\n";

    int i = 42;
    const int ci = i;
    const int& cr = ci;

    // 情形一：auto x（按值）—— 剥掉引用，再剥掉顶层 const
    auto a1 = i;
    auto a2 = ci;
    auto a3 = cr;
    std::cout << " [情形一] auto x = ...  按值，丢引用 + 丢顶层 const\n";
    show("auto a1 = i;", name_of<decltype(a1)>(), "源类型 int");
    show("auto a2 = ci;", name_of<decltype(a2)>(), "const 被剥掉，副本可改");
    show("auto a3 = cr;", name_of<decltype(a3)>(), "引用和 const 都被剥掉");
    static_assert(std::is_same<decltype(a1), int>::value, "auto a1 应为 int");
    static_assert(std::is_same<decltype(a2), int>::value, "auto a2 应为 int");
    static_assert(std::is_same<decltype(a3), int>::value, "auto a3 应为 int");

    // 情形二：auto& x —— 保留引用性，也保留初始化式的 const
    auto& b1 = i;
    auto& b2 = ci;
    auto& b3 = cr;
    std::cout << " [情形二] auto& x = ... 保留 const，不会退化\n";
    show("auto& b1 = i;", name_of<decltype(b1)>(), "T 推为 int");
    show("auto& b2 = ci;", name_of<decltype(b2)>(), "T 推为 const int");
    show("auto& b3 = cr;", name_of<decltype(b3)>(), "引用本身不参与推导");
    static_assert(std::is_same<decltype(b1), int&>::value, "auto& b1 应为 int&");
    static_assert(std::is_same<decltype(b2), const int&>::value, "auto& b2 应为 const int&");
    static_assert(std::is_same<decltype(b3), const int&>::value, "auto& b3 应为 const int&");

    // 情形三：auto&& x —— 转发引用，左值给出 T&，右值给出 T&&
    auto&& c1 = i;
    auto&& c2 = ci;
    auto&& c3 = 42;
    auto&& c4 = std::move(i);
    std::cout << " [情形三] auto&& x = ... 转发引用 + 引用折叠\n";
    show("auto&& c1 = i;", name_of<decltype(c1)>(), "左值: T=int&, int& && -> int&");
    show("auto&& c2 = ci;", name_of<decltype(c2)>(), "左值: T=const int&");
    show("auto&& c3 = 42;", name_of<decltype(c3)>(), "纯右值: T=int, 得 int&&");
    show("auto&& c4 = std::move(i);", name_of<decltype(c4)>(), "将亡值: 同上");
    static_assert(std::is_same<decltype(c1), int&>::value, "auto&& c1 应为 int&");
    static_assert(std::is_same<decltype(c2), const int&>::value, "auto&& c2 应为 const int&");
    static_assert(std::is_same<decltype(c3), int&&>::value, "auto&& c3 应为 int&&");

    // const auto& 是「只读绑定」的通用写法：任何东西都能绑上去且零拷贝
    const auto& d1 = i;
    const auto& d2 = 42;
    std::cout << " [组合]  const auto& 万能只读绑定\n";
    show("const auto& d1 = i;", name_of<decltype(d1)>(), "非 const 也能绑");
    show("const auto& d2 = 42;", name_of<decltype(d2)>(), "常引用可延长临时量寿命");
    static_assert(std::is_same<decltype(d2), const int&>::value, "const auto& d2 应为 const int&");

    // 数组与函数的退化（decay）：按值推导退化为指针，按引用推导保留原貌
    int arr[5] = {1, 2, 3, 4, 5};
    auto e1 = arr;
    auto& e2 = arr;
    auto e3 = plain_function;
    auto& e4 = plain_function;
    std::cout << " [退化]  数组 / 函数在按值推导时退化为指针\n";
    show("int arr[5]; auto e1=arr;", name_of<decltype(e1)>(), "数组退化成指针，长度信息丢失");
    show("auto& e2 = arr;", name_of<decltype(e2)>(), "引用保住了长度 5");
    show("auto e3 = plain_function;", name_of<decltype(e3)>(), "函数退化成函数指针");
    show("auto& e4 = plain_function;", name_of<decltype(e4)>(), "函数引用");
    static_assert(std::is_same<decltype(e1), int*>::value, "e1 应为 int*");
    static_assert(std::is_same<decltype(e2), int (&)[5]>::value, "e2 应为 int(&)[5]");
    std::cout << "  sizeof(e1) = " << sizeof(e1) << " (指针)，sizeof(e2) = " << sizeof(e2)
              << " (整个数组)\n";

    // 花括号初始化：= {...} 一定是 initializer_list
    auto f1 = {1, 2, 3};
    auto f2 = {1};
    std::cout << " [花括号] auto 与 std::initializer_list\n";
    show("auto f1 = {1, 2, 3};", name_of<decltype(f1)>(), "= {} 形式恒为 initializer_list");
    show("auto f2 = {1};", name_of<decltype(f2)>(), "单元素也一样");
    static_assert(std::is_same<decltype(f1), std::initializer_list<int>>::value,
                  "f1 应为 initializer_list<int>");

    // 直接花括号初始化 auto f3{1}：C++11 原文是 initializer_list<int>，
    // N3922 把它改成 int，GCC/Clang 把 N3922 当缺陷修复回溯应用到 -std=c++11。
    auto f3{1};
    std::cout << "  auto f3{1};  在本编译器上推导为 -> " << name_of<decltype(f3)>()
              << "  (N3922 已回溯生效；C++11 原文规定是 initializer_list<int>)\n";
    std::cout << "  f1.size() = " << f1.size() << "，f3 = " << f3 << '\n';

    // auto 的典型价值：迭代器与 lambda 这类「写不出或不想写」的类型
    std::map<std::string, std::vector<int>> index;
    index["odd"].push_back(1);
    index["even"].push_back(2);
    for (auto it = index.begin(); it != index.end(); ++it)  // C++98 要写 20 多个字符的类型名
    {
        std::cout << "  index[\"" << it->first << "\"].size() = " << it->second.size() << '\n';
    }
    auto twice = [](int n) { return n * 2; };  // 闭包类型无名，只能用 auto 接
    std::cout << "  twice(21) = " << twice(21) << "  (lambda 类型无法手写)\n";
}

}  // namespace demo1_auto

// ---------------------------------------------------------------------------
// 2. auto 的陷阱：隐藏拷贝、代理对象、丢引用
// ---------------------------------------------------------------------------
namespace demo2_auto_pitfalls
{

// 会记账的 key 类型，用来暴露「看不见的拷贝」
struct Key
{
    std::string text;
    static int copies;

    explicit Key(const char* s) : text(s) {}
    Key(const Key& other) : text(other.text) { ++copies; }
    Key& operator=(const Key& other)
    {
        text = other.text;
        ++copies;
        return *this;
    }
    bool operator<(const Key& other) const { return text < other.text; }
};

int Key::copies = 0;

struct Heavy
{
    std::vector<int> payload;
    static int copies;

    Heavy() : payload(1000, 7) {}
    Heavy(const Heavy& other) : payload(other.payload) { ++copies; }
    Heavy& operator=(const Heavy& other)
    {
        payload = other.payload;
        ++copies;
        return *this;
    }
};

int Heavy::copies = 0;

}  // namespace demo2_auto_pitfalls

// 把示例类型登记进名字表，这样输出里能看到 std::pair<const Key, int> 而不是「未登记类型」
namespace tn
{
TN_NAMED(demo2_auto_pitfalls::Key, "Key");
TN_NAMED(demo2_auto_pitfalls::Heavy, "Heavy");
}  // namespace tn

namespace demo2_auto_pitfalls
{

Heavy& shared_instance()
{
    static Heavy instance;
    return instance;
}

void run()
{
    std::cout << "\n--- 2. auto 的陷阱 ---\n";

    std::map<Key, int> scores;
    scores.insert(std::make_pair(Key("alpha"), 1));
    scores.insert(std::make_pair(Key("beta"), 2));
    scores.insert(std::make_pair(Key("gamma"), 3));

    // 陷阱 A：map 的 value_type 是 pair<const K, V>，写错一个 const 就变成每轮一次拷贝
    std::cout << " [A] map 遍历：写错 const 会导致每个元素构造一个临时 pair\n";
    std::cout << "  map<Key,int>::value_type = " << name_of<std::map<Key, int>::value_type>()
              << "  (注意 const)\n";

    int sum = 0;
    Key::copies = 0;
    for (const auto& entry : scores)
    {
        // 下面这一行就是 `for (const std::pair<Key,int>& kv : scores)` 展开后的样子：
        // 目标类型少了一个 const，只能先构造临时 pair 再绑定引用 -> 每轮一次 Key 拷贝。
        // 直接写成范围 for 的形式会被 GCC 的 -Wrange-loop-construct 拦下，这里手动展开。
        const std::pair<Key, int>& kv = entry;
        sum += kv.second;
    }
    std::cout << "  for (const std::pair<Key,int>& kv : scores)      拷贝次数 = " << Key::copies
              << "  (每个元素一次)\n";

    Key::copies = 0;
    for (const std::pair<const Key, int>& kv : scores)  // 类型完全匹配，直接绑定
    {
        sum += kv.second;
    }
    std::cout << "  for (const std::pair<const Key,int>& kv : ...)   拷贝次数 = " << Key::copies
              << "  (零拷贝，但要人肉写对)\n";

    Key::copies = 0;
    for (const auto& kv : scores)  // 不可能写错
    {
        sum += kv.second;
    }
    std::cout << "  for (const auto& kv : scores)                    拷贝次数 = " << Key::copies
              << "  (零拷贝，且写不错)\n";
    std::cout << "  sum = " << sum << "  (三轮各 6)\n";

    // 陷阱 B：auto 丢掉引用，返回引用的函数被悄悄拷贝
    std::cout << " [B] auto 丢引用：函数返回引用时会整份拷贝\n";
    Heavy::copies = 0;
    auto by_value = shared_instance();
    std::cout << "  auto  h = shared_instance();  拷贝次数 = " << Heavy::copies << "  -> "
              << name_of<decltype(by_value)>() << '\n';
    Heavy::copies = 0;
    auto& by_ref = shared_instance();
    std::cout << "  auto& h = shared_instance();  拷贝次数 = " << Heavy::copies << "  -> "
              << name_of<decltype(by_ref)>() << '\n';
    std::cout << "  by_value.payload.size() = " << by_value.payload.size()
              << "，by_ref.payload.size() = " << by_ref.payload.size() << '\n';

    // 陷阱 C：vector<bool> 的代理对象
    std::cout << " [C] vector<bool>：operator[] 返回代理对象，不是 bool&\n";
    std::vector<bool> flags(4, false);
    static_assert(!std::is_same<decltype(flags[0]), bool>::value, "vector<bool> 下标不是 bool");
    static_assert(!std::is_same<decltype(flags[0]), bool&>::value, "也不是 bool&");
    static_assert(std::is_same<std::vector<int>::reference, int&>::value, "vector<int> 才是 int&");

    auto proxy = flags[0];  // 拷贝了「指向第 0 个 bit」的代理，而不是拷贝 bool 值
    bool copy = flags[1];   // 这才是取值
    proxy = true;           // 通过代理改写了 flags[0]！
    copy = true;            // 只改自己
    std::cout << "  auto proxy = flags[0]; proxy = true;  -> flags[0] = " << flags[0]
              << "  (原容器被改了)\n";
    std::cout << "  bool copy  = flags[1]; copy  = true;  -> flags[1] = " << flags[1]
              << "，copy = " << copy << "  (原容器没变)\n";
    // for (auto& bit : flags) {}   // 编译失败：不能把 int& / bool& 绑到代理右值上
    for (auto&& bit : flags)  // auto&& 能同时接住真引用和代理右值
    {
        bit = true;
    }
    std::cout << "  for (auto&& bit : flags) bit = true;  -> flags[3] = " << flags[3]
              << "  (auto&& 能兼容代理)\n";
}

}  // namespace demo2_auto_pitfalls

// ---------------------------------------------------------------------------
// 3. decltype：不求值语境里的类型查询
// ---------------------------------------------------------------------------
namespace demo3_decltype
{

struct Point
{
    int x;
    const double y;
    Point() : x(0), y(0.0) {}
};

int& lvalue_ref();
int prvalue();
int&& xvalue();

// 尾置返回类型：返回类型依赖参数，而参数名在 auto 位置之后才可见
template <typename A, typename B>
auto add(const A& a, const B& b) -> decltype(a + b)
{
    return a + b;
}

// 没有默认构造函数的类型：靠 std::declval 在不求值语境里「假装」造一个
class NoDefaultCtor
{
public:
    explicit NoDefaultCtor(int seed) : seed_(seed) {}
    long scaled() const { return seed_ * 10L; }

private:
    int seed_;
};

typedef decltype(std::declval<NoDefaultCtor>().scaled()) ScaledType;

// decltype + SFINAE：探测「有没有 size() 成员」
namespace detail
{
template <typename U>
auto probe_size(U* p) -> decltype(p->size(), std::true_type());

template <typename>
std::false_type probe_size(...);
}  // namespace detail

template <typename T>
struct HasSizeMember : decltype(detail::probe_size<T>(nullptr))
{
};

void run()
{
    std::cout << "\n--- 3. decltype 类型查询 ---\n";

    int x = 0;
    const int cx = 1;
    int& rx = x;
    Point p;

    // 规则一：实参是 id-expression 或类成员访问 -> 直接给出声明时的类型
    std::cout << " [规则一] 未加括号的名字 / 成员访问 -> 声明类型本身\n";
    show("decltype(x)", name_of<decltype(x)>(), "声明就是 int");
    show("decltype(cx)", name_of<decltype(cx)>(), "顶层 const 保留");
    show("decltype(rx)", name_of<decltype(rx)>(), "引用性保留（auto 会剥掉）");
    show("decltype(p.x)", name_of<decltype(p.x)>(), "成员的声明类型");
    show("decltype(p.y)", name_of<decltype(p.y)>(), "const 成员");
    static_assert(std::is_same<decltype(rx), int&>::value, "decltype(rx) 应为 int&");

    // 规则二：其他表达式 -> 由值类别决定（左值 T&、将亡值 T&&、纯右值 T）
    std::cout << " [规则二] 其他表达式 -> 按值类别加引用\n";
    show("decltype((x))", name_of<decltype((x))>(), "括号使其成为左值表达式 -> T&");
    show("decltype((cx))", name_of<decltype((cx))>(), "同理，const int&");
    show("decltype((p.x))", name_of<decltype((p.x))>(), "多一层括号就变引用");
    show("decltype(x + 1)", name_of<decltype(x + 1)>(), "纯右值 -> T");
    show("decltype(x = 1)", name_of<decltype(x = 1)>(), "赋值返回左值 -> T&（未真的赋值）");
    show("decltype(++x)", name_of<decltype(++x)>(), "前置 ++ 是左值");
    show("decltype(x++)", name_of<decltype(x++)>(), "后置 ++ 是纯右值");
    show("decltype(*&x)", name_of<decltype(*&x)>(), "解引用是左值");
    show("decltype(std::move(x))", name_of<decltype(std::move(x))>(), "将亡值 -> T&&");
    show("decltype(lvalue_ref())", name_of<decltype(lvalue_ref())>(), "只声明未定义也能查");
    show("decltype(prvalue())", name_of<decltype(prvalue())>(), "不求值，不会链接错误");
    show("decltype(xvalue())", name_of<decltype(xvalue())>(), "返回 int&& 是将亡值");
    static_assert(std::is_same<decltype((x)), int&>::value, "decltype((x)) 应为 int&");
    static_assert(std::is_same<decltype(x), int>::value, "decltype(x) 应为 int");
    std::cout << "  x 的值仍是 " << x << "  (decltype 里的 x=1 和 ++x 都没有真的执行)\n";

    // 尾置返回类型
    std::cout << " [尾置返回] auto f(...) -> decltype(表达式)\n";
    std::cout << "  add(1, 2)        = " << add(1, 2) << "\t-> "
              << name_of<decltype(add(1, 2))>() << '\n';
    std::cout << "  add(1, 2.5)      = " << add(1, 2.5) << "\t-> "
              << name_of<decltype(add(1, 2.5))>() << "  (算术转换后是 double)\n";
    std::cout << "  add(std::string(\"ab\"), \"cd\") = " << add(std::string("ab"), "cd") << "\t-> "
              << name_of<decltype(add(std::string("a"), "b"))>() << '\n';
    static_assert(std::is_same<decltype(add(1, 2.5)), double>::value, "add(int,double) 应为 double");

    // declval
    std::cout << " [declval] 不求值地「构造」对象来问类型\n";
    show("declval<T>().scaled()", name_of<ScaledType>(), "T 无默认构造也能推");
    static_assert(std::is_same<ScaledType, long>::value, "scaled() 应返回 long");
    NoDefaultCtor real(4);
    std::cout << "  real.scaled() = " << real.scaled() << "  (运行期才真的构造对象)\n";

    // SFINAE 探测
    std::cout << " [SFINAE] 用 decltype 探测成员是否存在\n";
    std::cout << "  HasSizeMember<std::vector<int>>::value = " << HasSizeMember<std::vector<int>>()
              << '\n';
    std::cout << "  HasSizeMember<std::string>::value      = " << HasSizeMember<std::string>()
              << '\n';
    std::cout << "  HasSizeMember<int>::value              = " << HasSizeMember<int>() << '\n';
    static_assert(HasSizeMember<std::vector<int>>::value, "vector 有 size()");
    static_assert(!HasSizeMember<int>::value, "int 没有 size()");
}

}  // namespace demo3_decltype

// ---------------------------------------------------------------------------
// 4. 范围 for：等价展开、四种循环变量写法、自定义容器
// ---------------------------------------------------------------------------
namespace demo4_range_for
{

// 最小可用容器：成员 begin/end + 迭代器的 * / ++ / !=
class Fib
{
public:
    class iterator
    {
    public:
        iterator(int a, int b, int left) : a_(a), b_(b), left_(left) {}
        int operator*() const { return a_; }
        iterator& operator++()
        {
            const int next = a_ + b_;
            a_ = b_;
            b_ = next;
            --left_;
            return *this;
        }
        bool operator!=(const iterator& other) const { return left_ != other.left_; }

    private:
        int a_;
        int b_;
        int left_;
    };

    explicit Fib(int count) : count_(count) {}
    iterator begin() const { return iterator(1, 1, count_); }
    iterator end() const { return iterator(0, 0, 0); }

private:
    int count_;
};

// 没有成员 begin/end 的类型：靠 ADL 在同一命名空间找自由函数
struct RawBuffer
{
    int* data;
    std::size_t size;
};

int* begin(RawBuffer& b)
{
    return b.data;
}

int* end(RawBuffer& b)
{
    return b.data + b.size;
}

std::vector<int> make_temp()
{
    std::vector<int> v;
    v.push_back(10);
    v.push_back(20);
    return v;
}

void run()
{
    std::cout << "\n--- 4. 范围 for ---\n";

    std::vector<int> v;
    v.push_back(1);
    v.push_back(2);
    v.push_back(3);

    // 手写标准规定的等价展开（标准里的名字是 __range/__begin/__end，此处避开保留标识符）
    std::cout << " [等价展开] 编译器把范围 for 变成普通 for\n";
    {
        auto&& range_ = v;                  // 绑定范围表达式，延长临时对象寿命
        auto begin_ = range_.begin();       // C++11：__begin 与 __end 同类型
        auto end_ = range_.end();
        std::string joined;
        for (; begin_ != end_; ++begin_)
        {
            int& e = *begin_;
            joined += std::to_string(e);
        }
        std::cout << "  手写展开结果 = " << joined << '\n';
    }
    {
        std::string joined;
        for (int& e : v)
        {
            joined += std::to_string(e);
        }
        std::cout << "  范围 for 结果 = " << joined << "  (完全一致)\n";
    }

    // 四种循环变量写法
    std::cout << " [四种写法] 循环变量的类型选择\n";
    for (auto e : v)
    {
        e *= 100;  // 改的是副本
        (void) e;
    }
    std::cout << "  auto e        : v[0] = " << v[0] << "  (改副本，原容器不变)\n";
    for (auto& e : v)
    {
        e *= 10;  // 改本体
    }
    std::cout << "  auto& e       : v[0] = " << v[0] << "  (改本体)\n";
    for (const auto& e : v)
    {
        (void) e;
    }
    std::cout << "  const auto& e : 只读、零拷贝，日常首选\n";
    for (auto&& e : v)
    {
        e += 0;
    }
    std::cout << "  auto&& e      : 泛型代码首选，能接住代理对象\n";
    std::cout << "  在 vector<int> 上 auto&& e 的类型 = ";
    {
        std::vector<int>::iterator it = v.begin();
        std::cout << name_of<decltype(*it)>() << " -> auto&& 折叠为 int&\n";
    }

    // 自定义容器
    std::cout << " [自定义容器] 成员 begin/end + 迭代器三件套\n";
    std::cout << "  Fib(8): ";
    for (int n : Fib(8))
    {
        std::cout << n << ' ';
    }
    std::cout << '\n';

    // ADL 找到的自由函数 begin/end
    int storage[4] = {7, 8, 9, 10};
    RawBuffer buf;
    buf.data = storage;
    buf.size = 4;
    std::cout << " [ADL] 无成员 begin/end 时，在实参所在命名空间找自由函数\n";
    std::cout << "  RawBuffer: ";
    for (int n : buf)
    {
        std::cout << n << ' ';
    }
    std::cout << '\n';

    // 数组特例：编译器直接用 arr / arr + N，不查找 begin/end
    std::cout << " [数组] 内建数组是特例，不需要任何 begin/end\n";
    std::cout << "  storage: ";
    for (int n : storage)
    {
        std::cout << n << ' ';
    }
    std::cout << '\n';

    // 临时对象的生命周期
    std::cout << " [临时对象] auto&& range 能延长「范围表达式本身」的寿命\n";
    std::cout << "  for (int n : make_temp()): ";
    for (int n : make_temp())  // 安全：整个 vector 就是范围表达式，寿命被延长到循环结束
    {
        std::cout << n << ' ';
    }
    std::cout << '\n';
    // 危险写法（此处不写成可编译代码）：
    //   for (int n : make_temp().front())  -- 范围表达式是成员，容器本身不被延寿
    // C++11 的解法是先把容器落到一个具名变量上：
    std::vector<int> keep = make_temp();
    std::cout << "  先落到具名变量再遍历：keep.front() = " << keep.front() << '\n';

    // 迭代器失效
    std::cout << " [失效] 循环体内 push_back 会使 end 迭代器失效（此处只演示安全写法）\n";
    std::vector<int> src = v;
    std::vector<int> dst;
    for (const auto& e : src)  // 读 src、写 dst，不在遍历时改动 src
    {
        dst.push_back(e + 1);
    }
    std::cout << "  src.size() = " << src.size() << "，dst.size() = " << dst.size() << '\n';
}

}  // namespace demo4_range_for

// ---------------------------------------------------------------------------
// 5. nullptr：一个真正的空指针类型
// ---------------------------------------------------------------------------
namespace demo5_nullptr
{

struct Widget
{
    int field;
    void method() {}
};

std::string overloaded(int)
{
    return "命中 overloaded(int)";
}

std::string overloaded(const char*)
{
    return "命中 overloaded(const char*)";
}

// 模板实参推导：传进来的东西是什么类型
template <typename T>
std::string deduced(T)
{
    return name_of<T>();
}

void run()
{
    std::cout << "\n--- 5. nullptr ---\n";

    // 问题一：重载决议。0 / NULL 的类型是整数，会选中整数版本
    std::cout << " [重载决议] 字面 0 与 nullptr 选中不同的重载\n";
    std::cout << "  overloaded(0)       -> " << overloaded(0) << "  (0 是 int 字面量)\n";
    std::cout << "  overloaded(nullptr) -> " << overloaded(nullptr) << "  (只能转成指针)\n";
    std::cout << "  提示：overloaded(NULL) 在 g++ 上等价于 overloaded(0)，并触发"
                 " -Wconversion-null 警告\n";

    // 问题二：模板实参推导。0 会被推成 int，空指针语义彻底丢失
    std::cout << " [模板推导] 0 会被推成 int，nullptr 推成 std::nullptr_t\n";
    show("deduced(0)", deduced(0), "空指针语义丢失");
    show("deduced(nullptr)", deduced(nullptr), "类型自带「空指针」含义");
    show("deduced((char*) 0)", deduced((char*) 0), "只能靠强转补救");
    static_assert(std::is_same<decltype(nullptr), std::nullptr_t>::value, "nullptr 的类型");

    // nullptr_t 的转换能力
    std::cout << " [转换规则] 能变成任意指针 / 成员指针，不能变成整数\n";
    int* pi = nullptr;
    const char* pc = nullptr;
    void (*pf)() = nullptr;
    int Widget::*pm = nullptr;          // 数据成员指针
    void (Widget::*pmf)() = nullptr;    // 成员函数指针
    std::cout << "  int* / const char* / void(*)() / 成员指针 全部可由 nullptr 初始化: "
              << (pi == nullptr && pc == nullptr && pf == nullptr && pm == nullptr &&
                  pmf == nullptr)
              << '\n';
    static_assert(std::is_convertible<std::nullptr_t, int*>::value, "可转指针");
    static_assert(std::is_convertible<std::nullptr_t, int Widget::*>::value, "可转成员指针");
    static_assert(!std::is_convertible<std::nullptr_t, int>::value, "不可转整数");
    // bool 也不在「隐式转换」之列：bool b = nullptr; 非法，只有 bool b(nullptr); 这种
    // 直接初始化才允许，所以 is_convertible（考察隐式转换）为 false。
    static_assert(!std::is_convertible<std::nullptr_t, bool>::value, "不能隐式转 bool");
    static_assert(std::is_constructible<bool, std::nullptr_t>::value, "但可直接初始化 bool");

    std::cout << " [尺寸] sizeof(nullptr) = " << sizeof(nullptr) << "，sizeof(void*) = "
              << sizeof(void*) << "  (std::nullptr_t 与 void* 同宽)\n";
    std::cout << "  std::nullptr_t 声明在 <cstddef>，即 typedef decltype(nullptr) nullptr_t;\n";

    // 与真实指针的比较、以及在条件中的使用
    int value = 5;
    int* p = &value;
    std::cout << " [用法] p != nullptr 比 p != NULL 更明确：" << (p != nullptr) << '\n';
    p = nullptr;
    std::cout << "  置空后 if (p) 的结果：" << (p ? "真" : "假") << '\n';
}

}  // namespace demo5_nullptr

// ---------------------------------------------------------------------------
// 6. 别名声明与别名模板
// ---------------------------------------------------------------------------
namespace demo6_alias
{

// 函数指针：typedef 把名字埋在中间，using 让名字回到最左边
typedef int (*Handler98)(const char*, int);
using Handler11 = int (*)(const char*, int);

// C++98 只能用「类模板 + 嵌套 typedef」模拟带参数的别名
template <typename T>
struct StringMapTraits
{
    typedef std::map<std::string, T> type;
};

// C++11 别名模板：一行搞定，且不是新类型，只是同一类型的另一个名字
template <typename T>
using StringMap = std::map<std::string, T>;

// 关键差异：别名模板会立即展开，所以模板实参推导能穿透它
template <typename T>
std::size_t via_alias(const StringMap<T>& m)  // T 可推导
{
    return m.size();
}

template <typename T>
std::size_t via_traits(const typename StringMapTraits<T>::type& m)  // T 不可推导
{
    return m.size();
}

// 别名模板本身不能特化，但可以转发到能特化的类模板
template <typename T>
struct BestContainerImpl
{
    typedef std::vector<T> type;
};

template <>
struct BestContainerImpl<bool>
{
    typedef std::deque<bool> type;  // 避开 vector<bool> 的代理对象
};

template <typename T>
using BestContainer = typename BestContainerImpl<T>::type;

// C++14 才有 std::add_const_t / remove_reference_t，C++11 里自己补
template <typename T>
using AddConst = typename std::add_const<T>::type;

template <typename T>
using RemoveRef = typename std::remove_reference<T>::type;

int upper_len(const char* s, int n)
{
    (void) s;
    return n;
}

void run()
{
    std::cout << "\n--- 6. 别名声明与别名模板 ---\n";

    std::cout << " [等价性] using 与 typedef 声明的是同一个类型，不是新类型\n";
    static_assert(std::is_same<Handler98, Handler11>::value, "两种写法同类型");
    Handler11 h = &upper_len;
    std::cout << "  Handler11 h = &upper_len; h(\"abc\", 3) = " << h("abc", 3) << '\n';
    std::cout << "  typedef int (*Handler98)(const char*, int);   名字夹在中间\n";
    std::cout << "  using Handler11 = int (*)(const char*, int);  名字在最左边\n";

    std::cout << " [别名模板] 省掉 typename ...::type\n";
    StringMap<int> m;
    m["a"] = 1;
    m["b"] = 2;
    static_assert(std::is_same<StringMap<int>, StringMapTraits<int>::type>::value, "同一类型");
    std::cout << "  StringMap<int> = " << name_of<StringMap<int>>() << '\n';
    std::cout << "  via_alias(m)  = " << via_alias(m) << "  (T 由实参推导出来)\n";
    std::cout << "  via_traits<int>(m) = " << via_traits<int>(m)
              << "  (嵌套 typedef 是不可推导语境，必须显式给 T)\n";

    std::cout << " [转发特化] 别名模板不能特化 -> 转发给类模板\n";
    std::cout << "  BestContainer<int>  = " << name_of<BestContainer<int>>() << '\n';
    std::cout << "  BestContainer<bool> = "
              << (std::is_same<BestContainer<bool>, std::deque<bool>>::value ? "std::deque<bool>"
                                                                            : "?")
              << "  (特化后换成 deque)\n";
    static_assert(std::is_same<BestContainer<int>, std::vector<int>>::value, "默认 vector");
    static_assert(std::is_same<BestContainer<bool>, std::deque<bool>>::value, "bool 走特化");

    std::cout << " [_t 简写] C++11 里手写 traits 的 _t 版本\n";
    show("AddConst<int>", name_of<AddConst<int>>(), "等价于 add_const<int>::type");
    show("RemoveRef<int&&>", name_of<RemoveRef<int&&>>(), "等价于 remove_reference<int&&>::type");
    static_assert(std::is_same<AddConst<int>, const int>::value, "AddConst 正确");
    static_assert(std::is_same<RemoveRef<int&&>, int>::value, "RemoveRef 正确");
}

}  // namespace demo6_alias

// ---------------------------------------------------------------------------
// 7. 原始字符串字面量与新字符类型
// ---------------------------------------------------------------------------
namespace demo7_literals
{

void run()
{
    std::cout << "\n--- 7. 原始字符串与新字符类型 ---\n";

    // 原始字符串：反斜杠不再是转义引导符
    const char* regex_old = "\\d+\\.\\d+";
    const char* regex_raw = R"(\d+\.\d+)";
    std::cout << " [原始字符串] 反斜杠不用再翻倍\n";
    std::cout << "  \"\\\\d+\\\\.\\\\d+\" -> " << regex_old << '\n';
    std::cout << "  R\"(\\d+\\.\\d+)\"   -> " << regex_raw << "  (两者内容相同)\n";
    std::cout << "  内容是否相同: " << (std::string(regex_old) == regex_raw) << '\n';

    const char* win_path = R"(C:\Users\zack\AppData\Local\Temp)";
    std::cout << "  Windows 路径: " << win_path << '\n';

    // 自定义分隔符：正文里出现 )" 时必须用
    const char* with_paren = R"sql(SELECT json_extract(doc, '$.a')" AS x)sql";
    std::cout << "  含 )\" 的正文用 R\"sql(...)sql\": " << with_paren << '\n';

    // 原始字符串可以跨行，换行符原样保留
    const char* multi = R"(第一行
第二行)";
    std::cout << "  跨行原始字符串（换行原样保留）:\n";
    std::cout << "    " << std::string(multi).substr(0, std::string(multi).find('\n')) << '\n';
    std::cout << "    " << std::string(multi).substr(std::string(multi).find('\n') + 1) << '\n';
    std::cout << "  strlen(跨行) = " << std::string(multi).size() << "  (含 1 个 \\n)\n";

    // 新字符类型
    std::cout << " [字符类型] char16_t / char32_t 宽度由标准固定\n";
    std::cout << "  sizeof(char)     = " << sizeof(char) << '\n';
    std::cout << "  sizeof(wchar_t)  = " << sizeof(wchar_t)
              << "  (平台相关：Linux 4，Windows 2)\n";
    std::cout << "  sizeof(char16_t) = " << sizeof(char16_t) << "  (标准保证 >= 16 位)\n";
    std::cout << "  sizeof(char32_t) = " << sizeof(char32_t) << "  (标准保证 >= 32 位)\n";

    const char* s8 = u8"中文abc";  // C++11：u8"" 的类型是 const char[N]
    const char16_t* s16 = u"中文abc";
    const char32_t* s32 = U"中文abc";
    const wchar_t* sw = L"中文abc";
    std::cout << " [同一文本的四种编码单元数]  文本 = " << s8 << '\n';
    std::cout << "  u8\"\" (UTF-8)  长度 = " << std::char_traits<char>::length(s8)
              << "  (每个汉字 3 字节)\n";
    std::cout << "  u\"\"  (UTF-16) 长度 = " << std::char_traits<char16_t>::length(s16) << '\n';
    std::cout << "  U\"\"  (UTF-32) 长度 = " << std::char_traits<char32_t>::length(s32)
              << "  (等于码点数)\n";
    std::cout << "  L\"\"  (wchar_t) 长度 = " << std::char_traits<wchar_t>::length(sw) << '\n';
    static_assert(std::is_same<decltype(u8"a"), const char (&)[2]>::value, "C++11 u8 是 char");
    static_assert(std::is_same<decltype(u"a"), const char16_t (&)[2]>::value, "u 是 char16_t");
    static_assert(std::is_same<decltype(U"a"), const char32_t (&)[2]>::value, "U 是 char32_t");

    std::cout << "  U\"中文abc\" 的码点: ";
    std::cout << std::hex << std::showbase;
    for (const char32_t* p = s32; *p != U'\0'; ++p)
    {
        std::cout << static_cast<unsigned long>(*p) << ' ';
    }
    std::cout << std::dec << std::noshowbase << '\n';

    // 原始字符串可以和编码前缀组合
    const char32_t* raw32 = UR"(\n 不是换行)";
    std::cout << "  UR\"(...)\" 组合可用，长度 = " << std::char_traits<char32_t>::length(raw32)
              << '\n';
}

}  // namespace demo7_literals

// ---------------------------------------------------------------------------
// 8. long long 与定宽整数类型
// ---------------------------------------------------------------------------
namespace demo8_integers
{

void run()
{
    std::cout << "\n--- 8. long long 与定宽整数 ---\n";

    std::cout << " [宽度] 各整数类型在本平台的实际字节数\n";
    std::cout << "  char " << sizeof(char) << " / short " << sizeof(short) << " / int "
              << sizeof(int) << " / long " << sizeof(long) << " / long long "
              << sizeof(long long) << '\n';
    static_assert(sizeof(long long) >= 8, "long long 至少 64 位");
    static_assert(sizeof(int) >= 2, "int 至少 16 位");

    // LL / ULL 后缀：不写后缀时字面量类型可能装不下
    long long big = 9223372036854775807LL;
    unsigned long long ubig = 18446744073709551615ULL;
    std::cout << " [后缀] LL / ULL 决定字面量本身的类型\n";
    std::cout << "  9223372036854775807LL  = " << big << '\n';
    std::cout << "  18446744073709551615ULL = " << ubig << '\n';
    std::cout << "  1 << 40 用 int 会溢出，1LL << 40 = " << (1LL << 40) << '\n';
    static_assert(std::is_same<decltype(1LL), long long>::value, "LL 后缀");
    static_assert(std::is_same<decltype(1ULL), unsigned long long>::value, "ULL 后缀");

    // <cstdint> 的定宽别名
    std::cout << " [cstdint] 需要「正好 N 位」时用定宽别名，不要猜 long 有多宽\n";
    std::int8_t i8 = -128;
    std::int32_t i32 = -2147483647;
    std::int64_t i64 = -9223372036854775807LL;
    std::uint64_t u64 = 18446744073709551615ULL;
    std::intptr_t ip = reinterpret_cast<std::intptr_t>(&i32);
    std::cout << "  int8_t   = " << static_cast<int>(i8) << "  (注意：直接 << 会当成字符打印)\n";
    std::cout << "  int32_t  = " << i32 << '\n';
    std::cout << "  int64_t  = " << i64 << '\n';
    std::cout << "  uint64_t = " << u64 << '\n';
    std::cout << "  sizeof(intptr_t) = " << sizeof(ip) << " == sizeof(void*) = " << sizeof(void*)
              << '\n';
    std::cout << "  int64_t 在本平台其实就是 " << name_of<std::int64_t>() << '\n';
    std::cout << "  int64_t 的取值范围 = " << INT64_MIN << " .. " << INT64_MAX << '\n';

    // <cinttypes> 的格式化宏：printf 家族没法用重载，必须靠宏拼格式串
    std::cout << " [PRId64] printf 系列格式化定宽整数\n";
    std::cout.flush();
    std::printf("  printf(\"%%\" PRId64, i64) -> %" PRId64 "\n", i64);
    std::printf("  printf(\"%%\" PRIu64, u64) -> %" PRIu64 "\n", u64);
    std::printf("  printf(\"%%\" PRIx64, u64) -> %" PRIx64 "\n", u64);
    std::fflush(stdout);
}

}  // namespace demo8_integers

// ---------------------------------------------------------------------------
// 9. 属性：[[noreturn]]
// ---------------------------------------------------------------------------
namespace demo9_attributes
{

// [[noreturn]] 是对编译器的承诺：这个函数不会正常返回到调用点
[[noreturn]] void fail(const std::string& msg)
{
    throw std::runtime_error(msg);
}

// 因为 fail 是 [[noreturn]]，函数末尾没有 return 也不会触发 -Wreturn-type。
// 把 fail 上的 [[noreturn]] 去掉再编译（任何 -O 等级都一样），
// 就会看到 warning: control reaches end of non-void function。
int must_be_positive(long value)
{
    if (value > 0)
    {
        return static_cast<int>(value);
    }
    fail("需要正数，实际收到 " + std::to_string(value));
    // 这里没有 return 语句：编译器知道控制流到不了这儿
}

void run()
{
    std::cout << "\n--- 9. 属性（attribute）---\n";

    std::cout << " [[[noreturn]]] 让编译器知道函数不会返回\n";
    std::cout << "  must_be_positive(7) = " << must_be_positive(7) << '\n';
    try
    {
        must_be_positive(-1);
        std::cout << "  不会走到这里\n";
    }
    catch (const std::runtime_error& e)
    {
        std::cout << "  must_be_positive(-1) 抛出: " << e.what() << '\n';
    }
    std::cout << "  收益：① 消除「控制流到达非 void 函数末尾」警告（该诊断需 -O1 以上）\n";
    std::cout << "        ② 调用点之后被视为不可达：少占 callee-saved 寄存器、尾部代码不必复制\n";
    std::cout << "        ③ 静态分析器不会误报「返回值未初始化」\n";
    std::cout << " [语法位置] 属性写在被修饰实体之前：[[noreturn]] void f();\n";
    std::cout << " [向前兼容] 编译器遇到不认识的属性必须忽略（GCC 会给 -Wattributes 提示）\n";
    std::cout << " [C++11 标准属性] 只有 [[noreturn]] 和 [[carries_dependency]] 两个\n";
}

}  // namespace demo9_attributes

// ---------------------------------------------------------------------------
// 10. 配套小改进：>> 闭合、static_assert
// ---------------------------------------------------------------------------
namespace demo10_misc
{

void run()
{
    std::cout << "\n--- 10. 配套小改进 ---\n";

    // C++98 必须写成 > > ，否则 >> 被词法分析当成右移运算符
    std::vector<std::vector<int>> grid(3, std::vector<int>(3, 0));
    std::map<std::string, std::vector<std::pair<int, int>>> deep;
    grid[1][1] = 5;
    deep["edges"].push_back(std::make_pair(1, 2));
    std::cout << " [>> 闭合] C++11 起模板尾部的 >> 不再需要空格\n";
    std::cout << "  std::vector<std::vector<int>>            合法，grid[1][1] = " << grid[1][1]
              << '\n';
    std::cout << "  map<string, vector<pair<int,int>>>       合法，边数 = "
              << deep["edges"].size() << '\n';
    std::cout << "  右移仍然照常工作：1024 >> 3 = " << (1024 >> 3) << '\n';

    // static_assert：编译期断言，详见 constexpr / 模板教程
    static_assert(sizeof(void*) == 8 || sizeof(void*) == 4, "只支持 32/64 位平台");
    std::cout << " [static_assert] 编译期断言，条件不成立就直接编译失败\n";
    std::cout << "  详见 cpp11_constexpr_template_tutorial.md\n";
}

}  // namespace demo10_misc

int main()
{
    std::cout << std::boolalpha;
    demo1_auto::run();
    demo2_auto_pitfalls::run();
    demo3_decltype::run();
    demo4_range_for::run();
    demo5_nullptr::run();
    demo6_alias::run();
    demo7_literals::run();
    demo8_integers::run();
    demo9_attributes::run();
    demo10_misc::run();
    std::cout << "\n全部示例执行完毕。\n";
    return 0;
}
