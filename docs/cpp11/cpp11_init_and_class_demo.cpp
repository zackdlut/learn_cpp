// C++11 统一初始化与类特性 配套示例
// 编译：g++ -std=c++11 -Wall -Wextra cpp11_init_and_class_demo.cpp -o /tmp/cpp11_init_and_class_demo

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

// ---------------------------------------------------------------------------
// 0. 公共工具：编译期探测 + 构造/析构追踪
// ---------------------------------------------------------------------------
namespace util
{

// 探测「T{Args...} 是否合法」。窄化转换与「不是聚合类型」都会让它变成 false，
// 因为这两种失败都发生在 SFINAE 的立即上下文里，会被当作推导失败而不是硬错误。
template <typename T, typename... Args>
struct is_brace_init
{
    template <typename U>
    static auto test(int) -> decltype(U{std::declval<Args>()...}, std::true_type());

    template <typename>
    static std::false_type test(...);

    typedef decltype(test<T>(0)) type;
    static const bool value = type::value;
};

// 探测「T(Args...) 是否合法」，用来和上面的 {} 版本对比
template <typename T, typename... Args>
struct is_paren_init
{
    template <typename U>
    static auto test(int) -> decltype(U(std::declval<Args>()...), std::true_type());

    template <typename>
    static std::false_type test(...);

    typedef decltype(test<T>(0)) type;
    static const bool value = type::value;
};

const char* yn(bool b)
{
    return b ? "合法" : "非法";
}

// 打印构造 / 拷贝 / 析构，用来观察真实的调用顺序
class Tracer
{
public:
    explicit Tracer(const std::string& tag) : tag_(tag)
    {
        print("构造    ");
    }

    Tracer(const Tracer& other) : tag_(other.tag_ + "(副本)")
    {
        print("拷贝构造");
    }

    ~Tracer()
    {
        print("析构    ");
    }

    Tracer& operator=(const Tracer&) = delete;

private:
    void print(const char* what) const
    {
        std::cout << "    [Tracer] " << what << " " << tag_ << "\n";
    }

    std::string tag_;
};

}  // namespace util

// ---------------------------------------------------------------------------
// 1. 统一初始化：一套 {} 覆盖所有场景
// ---------------------------------------------------------------------------
namespace demo1_uniform_init
{

struct Point  // 聚合类型：没有构造函数、没有 private 成员、没有虚函数、没有基类
{
    int x;
    int y;
};

class Counter
{
public:
    Counter() : n_(0) {}
    explicit Counter(int n) : n_(n) {}
    int get() const { return n_; }

private:
    int n_;
};

// 「最令人烦恼的解析」：下面这行看着像「用默认构造函数创建对象」，实际是函数声明
Counter make_counter();

// 用 decltype 把上面那行的真实身份钉死在编译期
static_assert(std::is_function<decltype(make_counter)>::value,
              "Counter make_counter(); 声明的是函数，不是对象");

void run()
{
    std::cout << "--- 1. 统一初始化 ---\n";

    // (a) 同一套 {} 语法，覆盖内置类型 / 数组 / 聚合 / 类 / 容器
    int i{42};
    double d{3.5};
    int raw[3]{1, 2, 3};
    Point p{1, 2};                            // 聚合初始化
    Counter c{7};                             // 走 explicit Counter(int)
    std::vector<int> v{10, 20, 30};           // C++98 只能 push_back 三次
    std::map<std::string, int> m{{"a", 1}, {"b", 2}};

    std::cout << "int i{42}                  = " << i << "\n";
    std::cout << "double d{3.5}              = " << d << "\n";
    std::cout << "int raw[3]{1,2,3}          = " << raw[0] << "," << raw[1] << "," << raw[2]
              << "\n";
    std::cout << "Point p{1,2}               = (" << p.x << "," << p.y << ")  (聚合初始化)\n";
    std::cout << "Counter c{7}               = " << c.get() << "  (调用 explicit Counter(int))\n";
    std::cout << "vector<int> v{10,20,30}    = size " << v.size() << ", v[1]=" << v[1]
              << "  (C++98 只能逐个 push_back)\n";
    std::cout << "map{{\"a\",1},{\"b\",2}}       = size " << m.size() << ", m[\"b\"]=" << m["b"]
              << "  (嵌套 {} 逐个构造 pair)\n";

    // (b) C++11 新增能力：new 表达式里的数组也能带初值
    int* heap = new int[3]{7, 8, 9};
    std::cout << "new int[3]{7,8,9}          = " << heap[0] << "," << heap[1] << "," << heap[2]
              << "  (C++98 只能 new 完再逐个赋值)\n";
    delete[] heap;

    // (c) 空 {} 是值初始化：内置类型被零初始化，类走默认构造函数
    int zi{};
    double zd{};
    int* zp{};
    std::string zs{};
    Counter zc{};
    std::cout << "int zi{}                   = " << zi << "  (值初始化 -> 零初始化)\n";
    std::cout << "double zd{}                = " << zd << "  (值初始化 -> 零初始化)\n";
    std::cout << "int* zp{}                  = " << (zp == 0 ? "空指针" : "非空")
              << "  (等价于 nullptr)\n";
    std::cout << "std::string zs{}           = \"" << zs << "\"  (调用默认构造函数)\n";
    std::cout << "Counter zc{}               = " << zc.get() << "  (调用默认构造函数)\n";

    // (d) 直接列表初始化 vs 拷贝列表初始化：后者不接受 explicit 构造函数
    Counter direct{5};  // 直接列表初始化：可以选中 explicit 构造函数
    std::cout << "Counter direct{5}          = " << direct.get() << "  (直接列表初始化)\n";
    std::cout << "Counter copy = {5}         = " << util::yn(false)
              << "  (拷贝列表初始化不能选 explicit 构造函数)\n";

    // (e) 最令人烦恼的解析：{} 没有这个歧义
    std::cout << "Counter w();               = 函数声明  (最令人烦恼的解析)\n";
    std::cout << "Counter w{};               = 对象      ({} 无歧义)\n";

    // (f) 窄化转换：() 允许丢精度，{} 直接拒绝
    int truncated(3.99);   // 允许：静默截断
    char literal_ok{65};   // 允许：65 是常量表达式且 char 能精确表示
    std::cout << "int truncated(3.99)        = " << truncated << "  (() 允许静默丢精度)\n";
    std::cout << "int x(3.99)                = "
              << util::yn(util::is_paren_init<int, double>::value) << "  (() 不做窄化检查)\n";
    std::cout << "int x{3.99}                = "
              << util::yn(util::is_brace_init<int, double>::value)
              << "  (浮点 -> 整数永远算窄化，无视具体值)\n";
    std::cout << "char c{65}                 = " << literal_ok
              << "  (常量表达式且值能精确表示 -> 不算窄化)\n";
    std::cout << "char c{某个 int 变量}      = "
              << util::yn(util::is_brace_init<char, int>::value)
              << "  (同样的类型对，非常量就被拒绝)\n";
    std::cout << "short s{某个 int 变量}     = "
              << util::yn(util::is_brace_init<short, int>::value) << "  (int -> short 可能溢出)\n";

    // 编译期固化上面的结论
    static_assert(!util::is_brace_init<int, double>::value, "{} 必须拒绝 double -> int");
    static_assert(util::is_paren_init<int, double>::value, "() 允许 double -> int");
    static_assert(!util::is_brace_init<short, int>::value, "{} 必须拒绝 int -> short");
    static_assert(!util::is_brace_init<char, int>::value, "{} 必须拒绝非常量的 int -> char");
}

}  // namespace demo1_uniform_init

// ---------------------------------------------------------------------------
// 2. 重载决议：initializer_list 构造函数的「强优先」
// ---------------------------------------------------------------------------
namespace demo2_overload
{

class Widget
{
public:
    Widget(int a, int b) : which_("Widget(int, int)"), total_(a + b) {}

    // 注意元素类型是 double，而下面传的是 int：即使需要转换，{} 也优先选它
    Widget(std::initializer_list<double> il) : which_("Widget(initializer_list<double>)"), total_(0)
    {
        for (std::initializer_list<double>::const_iterator it = il.begin(); it != il.end(); ++it)
        {
            total_ += *it;
        }
    }

    const std::string& which() const { return which_; }
    double total() const { return total_; }

private:
    std::string which_;
    double total_;
};

// 空 {} 与「装着空列表的 {}」是两回事
class Probe
{
public:
    Probe() : which_("默认构造函数") {}
    Probe(std::initializer_list<int> il) : which_("initializer_list 构造函数，长度 ")
    {
        which_ += static_cast<char>('0' + static_cast<int>(il.size()));
    }
    const std::string& which() const { return which_; }

private:
    std::string which_;
};

void run()
{
    std::cout << "\n--- 2. 重载决议：initializer_list 强优先 ---\n";

    Widget paren(1, 2);
    Widget brace{1, 2};
    Widget brace_double{1.5, 2.5};

    std::cout << "Widget w(1, 2)             -> " << paren.which() << ", total=" << paren.total()
              << "\n";
    std::cout << "Widget w{1, 2}             -> " << brace.which() << ", total=" << brace.total()
              << "  (int->double 也让路给 initializer_list)\n";
    std::cout << "Widget w{1.5, 2.5}         -> " << brace_double.which()
              << ", total=" << brace_double.total() << "\n";

    // 标准库里最经典的一对
    std::vector<int> v_paren(3, 0);
    std::vector<int> v_brace{3, 0};
    std::cout << "vector<int> v(3, 0)        -> size=" << v_paren.size() << " 内容=[" << v_paren[0]
              << "," << v_paren[1] << "," << v_paren[2] << "]  (3 个 0)\n";
    std::cout << "vector<int> v{3, 0}        -> size=" << v_brace.size() << " 内容=[" << v_brace[0]
              << "," << v_brace[1] << "]  (元素就是 3 和 0)\n";

    // 空 {} 走默认构造函数，{{}} 才走 initializer_list
    Probe a{};
    Probe b{{}};
    Probe c{1, 2, 3};
    std::cout << "Probe a{}                  -> " << a.which() << "  (空 {} 优先默认构造)\n";
    std::cout << "Probe b{{}}                -> " << b.which() << "  (外层是列表，内层是元素)\n";
    std::cout << "Probe c{1,2,3}             -> " << c.which() << "\n";
}

}  // namespace demo2_overload

// ---------------------------------------------------------------------------
// 3. std::initializer_list 的内部结构与生命周期
// ---------------------------------------------------------------------------
namespace demo3_init_list
{

// 元素是 const 的：迭代器是 const T*，引用是 const T&
static_assert(std::is_same<std::initializer_list<int>::const_iterator, const int*>::value,
              "initializer_list 的迭代器是 const T*");
static_assert(std::is_same<std::initializer_list<int>::reference, const int&>::value,
              "initializer_list 的元素是 const T&，无法从中移动出来");
static_assert(std::is_same<std::initializer_list<int>::value_type, int>::value,
              "value_type 本身不带 const");

// 让自定义类型支持 {} 初始化：提供一个 initializer_list 构造函数
class IntBag
{
public:
    IntBag() : data_() {}

    // 有了这个构造函数，IntBag b{1, 2, 3} 就能工作
    IntBag(std::initializer_list<int> il) : data_(il.begin(), il.end()) {}

    // 与 vector 一样保留 (count, value) 形式，只能用 () 调用
    IntBag(std::size_t count, int value) : data_(count, value) {}

    std::size_t size() const { return data_.size(); }

    int sum() const
    {
        int s = 0;
        for (std::size_t k = 0; k < data_.size(); ++k)
        {
            s += data_[k];
        }
        return s;
    }

private:
    std::vector<int> data_;
};

void run()
{
    std::cout << "\n--- 3. initializer_list 的原理 ---\n";

    std::initializer_list<int> il = {10, 20, 30, 40};

    std::cout << "sizeof(initializer_list<int>) = " << sizeof(il) << " 字节  (只有指针 + 长度)\n";
    std::cout << "sizeof(const int*) + sizeof(size_t) = "
              << sizeof(const int*) + sizeof(std::size_t) << " 字节  (两者相等，说明它只是视图)\n";
    std::cout << "il.size()                  = " << il.size() << "\n";
    std::cout << "il.end() - il.begin()      = " << (il.end() - il.begin())
              << "  (begin/end 是同一个数组里的裸指针)\n";

    const char* p0 = reinterpret_cast<const char*>(il.begin());
    const char* p1 = reinterpret_cast<const char*>(il.begin() + 1);
    std::cout << "相邻元素地址差             = " << static_cast<long>(p1 - p0)
              << " 字节  (= sizeof(int)，底层数组连续)\n";

    // 自定义类型的 {} 支持
    IntBag by_list{1, 2, 3, 4};
    IntBag by_paren(4, 1);
    std::cout << "IntBag b{1,2,3,4}          -> size=" << by_list.size()
              << ", sum=" << by_list.sum() << "  (initializer_list 构造函数)\n";
    std::cout << "IntBag b(4, 1)             -> size=" << by_paren.size()
              << ", sum=" << by_paren.sum() << "  ((count, value) 构造函数)\n";

    // 元素类型必须一致：initializer_list 不做「找公共类型」的推导
    std::cout << "auto x = {1, 2, 3}         = 合法  (推导为 initializer_list<int>)\n";
    std::cout << "auto x = {1, 2.0}          = 非法  (元素类型不一致，不做公共类型推导)\n";
    std::cout << "vector<unique_ptr<T>> v{p} = 非法  (元素是 const，无法移动出来)\n";

    // 生命周期：底层数组和 initializer_list 对象同生共死
    std::cout << "  进入作用域，构造 initializer_list<Tracer>：\n";
    {
        std::initializer_list<util::Tracer> tl = {util::Tracer("元素A"), util::Tracer("元素B")};
        std::cout << "    列表长度 = " << tl.size() << "，此刻两个元素都活着\n";
    }
    std::cout << "  离开作用域，底层数组随 initializer_list 一起销毁（上面的析构就是证据）\n";
}

}  // namespace demo3_init_list

// ---------------------------------------------------------------------------
// 4. 默认成员初始化器（NSDMI）
// ---------------------------------------------------------------------------
namespace demo4_nsdmi
{

class Connection
{
public:
    // 一行都不写，全部靠 NSDMI
    Connection() {}

    // 只覆盖 port_，其余仍走 NSDMI
    explicit Connection(int port) : port_(port) {}

    // 覆盖两个成员
    Connection(int port, int timeout_ms) : port_(port), timeout_ms_(timeout_ms) {}

    void dump(const char* how) const
    {
        std::cout << "  " << how << " -> host=" << host_ << " port=" << port_
                  << " timeout=" << timeout_ms_ << " verbose=" << (verbose_ ? "true" : "false")
                  << "\n";
    }

private:
    std::string host_ = "localhost";  // NSDMI 用 = 形式
    int port_ = 8080;                 // NSDMI 用 = 形式
    int timeout_ms_{3000};            // NSDMI 用 {} 形式：额外禁止窄化
    bool verbose_ = false;
};

// NSDMI 里引用其他成员，依赖的是声明顺序（成员按声明顺序初始化）
class Window
{
public:
    Window() {}
    explicit Window(int w) : width_(w) {}

    void dump(const char* how) const
    {
        std::cout << "  " << how << " -> width=" << width_ << " height=" << height_
                  << " area=" << area_ << "\n";
    }

private:
    int width_ = 4;               // 先声明
    int height_ = 3;              //
    int area_ = width_ * height_;  // 后声明：此时前两个已初始化，安全
};

// C++11 里带 NSDMI 的类不是聚合类型（C++14 才放宽），所以聚合初始化不可用
struct WithNsdmi
{
    int a = 1;
    int b = 2;
};

struct PlainAggregate
{
    int a;
    int b;
};

static_assert(!util::is_brace_init<WithNsdmi, int, int>::value,
              "C++11：带 NSDMI 的类不是聚合类型，WithNsdmi{1,2} 非法");
static_assert(util::is_brace_init<PlainAggregate, int, int>::value,
              "没有 NSDMI 的类仍是聚合类型，可以聚合初始化");

void run()
{
    std::cout << "\n--- 4. 默认成员初始化器（NSDMI） ---\n";

    Connection c0;
    Connection c1(9000);
    Connection c2(9000, 500);
    c0.dump("Connection c0            ");
    c1.dump("Connection c1(9000)      ");
    c2.dump("Connection c2(9000, 500) ");
    std::cout << "  结论：成员初始化列表里写了的成员用构造函数的值，没写的才用 NSDMI\n";

    Window w0;
    Window w1(10);
    w0.dump("Window w0                ");
    w1.dump("Window w1(10)            ");
    std::cout << "  注意 w1：area_ 的 NSDMI 用的是已初始化的 width_=10 和 height_=3\n";

    std::cout << "WithNsdmi{1, 2}            = "
              << util::yn(util::is_brace_init<WithNsdmi, int, int>::value)
              << "  (C++11 里带 NSDMI 就不是聚合类型)\n";
    std::cout << "PlainAggregate{1, 2}       = "
              << util::yn(util::is_brace_init<PlainAggregate, int, int>::value)
              << "  (纯聚合类型可以)\n";
}

}  // namespace demo4_nsdmi

// ---------------------------------------------------------------------------
// 5. 委托构造函数
// ---------------------------------------------------------------------------
namespace demo5_delegating
{

class Buffer
{
public:
    // 委托给两参数版本，自己只做「委托完成之后」的收尾
    Buffer() : Buffer(kDefaultSize, 0) { std::cout << "    Buffer() 的函数体执行\n"; }

    explicit Buffer(std::size_t n) : Buffer(n, 0)
    {
        std::cout << "    Buffer(size_t) 的函数体执行\n";
    }

    // 目标构造函数：真正干活的地方
    Buffer(std::size_t n, int fill) : data_(n, fill), tag_("目标构造函数")
    {
        std::cout << "    Buffer(size_t,int) 的函数体执行，size=" << data_.size() << " fill="
                  << fill << "\n";
    }

    std::size_t size() const { return data_.size(); }
    const std::string& tag() const { return tag_; }

private:
    static const std::size_t kDefaultSize = 4;
    std::vector<int> data_;
    std::string tag_;
};

// 委托能初始化 const 成员和引用成员 —— 私有 init() 函数做不到
class Handle
{
public:
    Handle(int id, int& slot) : id_(id), slot_(slot) {}

    // 只有委托构造函数能把 const 成员和引用成员交给别人初始化
    explicit Handle(int& slot) : Handle(kAutoId, slot) {}

    void dump() const
    {
        std::cout << "  Handle id=" << id_ << "（const 成员） slot=" << slot_ << "（引用成员）\n";
    }

private:
    static const int kAutoId = -1;
    const int id_;
    int& slot_;
};

// 委托之后抛异常：对象已被视为「构造完成」，析构函数会被调用
class Delegating
{
public:
    Delegating() : Delegating(1)
    {
        std::cout << "    Delegating() 委托已完成，现在抛异常\n";
        throw std::runtime_error("boom");
    }

    explicit Delegating(int v) : v_(v) { std::cout << "    Delegating(int) 完成，v=" << v_ << "\n"; }

    ~Delegating() { std::cout << "    ~Delegating() 被调用（对象算已构造，所以要析构）\n"; }

private:
    int v_;
};

// 对照：没有委托，构造函数体里抛异常，析构函数不会被调用
class NoDelegating
{
public:
    NoDelegating() : v_(1)
    {
        std::cout << "    NoDelegating() 成员初始化完成，现在抛异常\n";
        throw std::runtime_error("boom");
    }

    ~NoDelegating() { std::cout << "    ~NoDelegating() 被调用（不会出现）\n"; }

private:
    int v_;
};

void run()
{
    std::cout << "\n--- 5. 委托构造函数 ---\n";

    std::cout << "  Buffer b0;  的调用链：\n";
    Buffer b0;
    std::cout << "  结果：size=" << b0.size() << " tag=" << b0.tag()
              << "  (目标构造函数先跑完，委托者的函数体后跑)\n";

    std::cout << "  Buffer b1(8);  的调用链：\n";
    Buffer b1(8);
    std::cout << "  结果：size=" << b1.size() << "\n";

    int slot = 77;
    Handle h(slot);
    h.dump();

    std::cout << "  委托构造 + 委托之后抛异常：\n";
    try
    {
        Delegating d;
        (void)d;
    }
    catch (const std::runtime_error&)
    {
        std::cout << "    catch 到异常\n";
    }

    std::cout << "  无委托 + 构造函数体抛异常（对照）：\n";
    try
    {
        NoDelegating d;
        (void)d;
    }
    catch (const std::runtime_error&)
    {
        std::cout << "    catch 到异常，上面没有析构打印\n";
    }
}

}  // namespace demo5_delegating

// ---------------------------------------------------------------------------
// 6. 继承构造函数
// ---------------------------------------------------------------------------
namespace demo6_inheriting
{

class Base
{
public:
    explicit Base(int a) : desc_("Base(int)"), value_(a) {}
    Base(int a, const std::string& s) : desc_("Base(int, string) s=" + s), value_(a) {}
    Base(std::initializer_list<int> il) : desc_("Base(initializer_list)"), value_(0)
    {
        for (std::initializer_list<int>::const_iterator it = il.begin(); it != il.end(); ++it)
        {
            value_ += *it;
        }
    }

    const std::string& desc() const { return desc_; }
    int value() const { return value_; }

private:
    std::string desc_;
    int value_;
};

class Derived : public Base
{
public:
    using Base::Base;  // 一行顶掉三个转发构造函数

    int extra() const { return extra_; }

private:
    // 继承来的构造函数不管派生类的新成员，必须靠 NSDMI 兜底，否则是未初始化值
    int extra_ = 99;
};

// 派生类自己声明的同签名构造函数会「压过」继承来的那个
class Override : public Base
{
public:
    using Base::Base;
    explicit Override(int a) : Base(a * 10) {}  // Override(int) 用这个，不用继承的
};

// Base 没有默认构造函数，且默认构造函数不会被继承
static_assert(!std::is_default_constructible<Derived>::value, "默认构造函数不会被继承");
static_assert(std::is_constructible<Derived, int>::value, "Base(int) 被继承过来了");
static_assert(std::is_constructible<Derived, int, std::string>::value,
              "Base(int, string) 也被继承过来了");
static_assert(std::is_copy_constructible<Derived>::value, "拷贝构造是隐式生成的，不是继承来的");

void run()
{
    std::cout << "\n--- 6. 继承构造函数 ---\n";

    Derived d1(5);
    Derived d2(5, "hello");
    Derived d3{1, 2, 3, 4};

    std::cout << "Derived d1(5)              -> " << d1.desc() << ", value=" << d1.value()
              << ", extra=" << d1.extra() << "\n";
    std::cout << "Derived d2(5, \"hello\")     -> " << d2.desc() << ", value=" << d2.value()
              << ", extra=" << d2.extra() << "\n";
    std::cout << "Derived d3{1,2,3,4}        -> " << d3.desc() << ", value=" << d3.value()
              << ", extra=" << d3.extra() << "  (initializer_list 构造函数也能继承)\n";
    std::cout << "  extra=99 来自 NSDMI：继承来的构造函数只负责基类部分\n";

    Override o(5);
    std::cout << "Override o(5)              -> " << o.desc() << ", value=" << o.value()
              << "  (派生类自己的 Override(int) 优先，5*10=50)\n";

    std::cout << "Derived d;                 = "
              << util::yn(std::is_default_constructible<Derived>::value)
              << "  (默认/拷贝/移动构造函数都不在继承范围内)\n";
}

}  // namespace demo6_inheriting

// ---------------------------------------------------------------------------
// 7. = default 与 = delete
// ---------------------------------------------------------------------------
namespace demo7_default_delete
{

struct Defaulted
{
    int x;
    Defaulted() = default;  // 请编译器生成 -> 仍然是 trivial
};

struct HandWritten
{
    int x;
    HandWritten() {}  // 手写空函数体 -> 不再 trivial
};

static_assert(std::is_trivially_default_constructible<Defaulted>::value,
              "= default 保留 trivial 属性");
static_assert(!std::is_trivially_default_constructible<HandWritten>::value,
              "手写 {} 会让类失去 trivial 属性");
static_assert(std::is_trivial<Defaulted>::value, "Defaulted 是 trivial 类型");
static_assert(!std::is_trivial<HandWritten>::value, "HandWritten 不是 trivial 类型");

// 用来观察到底走了拷贝还是移动
struct Probe
{
    Probe() {}
    Probe(const Probe&) { std::cout << "拷贝构造"; }
    Probe(Probe&&) { std::cout << "移动构造"; }
    Probe& operator=(const Probe&) { return *this; }
};

struct NoDtor
{
    Probe p;
};

struct UserDtor
{
    Probe p;
    ~UserDtor() {}
};

struct DefaultedDtor
{
    Probe p;
    ~DefaultedDtor() = default;  // 「= default」也算用户声明，同样抑制移动操作
};

struct MoveOnly
{
    MoveOnly() = default;
    MoveOnly(MoveOnly&&) = default;
    MoveOnly& operator=(MoveOnly&&) = default;
};

static_assert(!std::is_copy_constructible<MoveOnly>::value,
              "声明移动构造函数会把拷贝构造函数定义为 deleted");

class NonCopyable
{
public:
    NonCopyable() = default;
    NonCopyable(const NonCopyable&) = delete;
    NonCopyable& operator=(const NonCopyable&) = delete;
};

static_assert(!std::is_copy_constructible<NonCopyable>::value, "= delete 禁掉了拷贝构造");
static_assert(!std::is_copy_assignable<NonCopyable>::value, "= delete 禁掉了拷贝赋值");
static_assert(std::is_default_constructible<NonCopyable>::value, "默认构造仍然可用");

// 禁止特定重载，阻断隐式转换
int bits(int n)
{
    return n;
}
int bits(char) = delete;    // 不许把 char 悄悄转成 int
int bits(bool) = delete;    // 不许把 bool 悄悄转成 int
int bits(double) = delete;  // 不许把浮点悄悄截断

// 探测某个实参类型能不能调用 bits：命中 deleted 函数属于立即上下文错误，可被 SFINAE 捕获
template <typename T>
struct can_call_bits
{
    template <typename U>
    static auto test(int) -> decltype(bits(std::declval<U>()), std::true_type());

    template <typename>
    static std::false_type test(...);

    static const bool value = decltype(test<T>(0))::value;
};

static_assert(can_call_bits<int>::value, "bits(int) 可用");
static_assert(!can_call_bits<char>::value, "bits(char) 已被 delete");
static_assert(!can_call_bits<double>::value, "bits(double) 已被 delete");

// 禁止堆分配
class StackOnly
{
public:
    StackOnly() {}
    static void* operator new(std::size_t) = delete;
    static void* operator new[](std::size_t) = delete;
};

void run()
{
    std::cout << "\n--- 7. = default 与 = delete ---\n";

    std::cout << "is_trivially_default_constructible<Defaulted>   = "
              << std::is_trivially_default_constructible<Defaulted>::value
              << "  (= default 保留 trivial)\n";
    std::cout << "is_trivially_default_constructible<HandWritten> = "
              << std::is_trivially_default_constructible<HandWritten>::value
              << "  (手写 A(){} 不是 trivial)\n";

    NoDtor a;
    std::cout << "NoDtor b = std::move(a)         -> ";
    NoDtor b = std::move(a);
    (void)b;
    std::cout << "  (无用户析构函数，移动构造被隐式生成)\n";

    UserDtor c;
    std::cout << "UserDtor d = std::move(c)       -> ";
    UserDtor d = std::move(c);
    (void)d;
    std::cout << "  (声明了析构函数，移动被抑制，退化成拷贝)\n";

    DefaultedDtor e;
    std::cout << "DefaultedDtor f = std::move(e)  -> ";
    DefaultedDtor f = std::move(e);
    (void)f;
    std::cout << "  (~T() = default 也算用户声明，同样抑制移动)\n";

    std::cout << "is_copy_constructible<MoveOnly>    = "
              << std::is_copy_constructible<MoveOnly>::value
              << "  (声明移动操作 -> 拷贝被 delete)\n";
    std::cout << "is_copy_constructible<NonCopyable> = "
              << std::is_copy_constructible<NonCopyable>::value << "  (显式 = delete)\n";

    std::cout << "bits(65)                   = " << bits(65) << "  (int 重载)\n";
    std::cout << "bits('A')                  = " << util::yn(can_call_bits<char>::value)
              << "  (char 重载被 = delete 拦住)\n";
    std::cout << "bits(3.14)                 = " << util::yn(can_call_bits<double>::value)
              << "  (double 重载被 = delete 拦住)\n";

    StackOnly s;
    (void)s;
    std::cout << "new StackOnly              = 非法  (operator new 被 = delete)\n";
}

}  // namespace demo7_default_delete

// ---------------------------------------------------------------------------
// 8. enum class（强类型枚举）
// ---------------------------------------------------------------------------
namespace demo8_enum_class
{

// C++98 风格：Red/Green/Blue 直接泄漏到当前作用域
enum LegacyColor
{
    Red,
    Green,
    Blue
};

// C++11：名字被限定在 Fruit:: 里，所以可以和上面重名而不冲突
enum class Fruit
{
    Red,
    Green,
    Blue
};

// 显式指定底层类型 -> sizeof 确定 -> 可以前向声明
enum class Small : std::uint8_t
{
    A = 1,
    B = 2
};

// C++11 也允许给 unscoped enum 指定底层类型
enum LegacySized : std::uint16_t
{
    LegacyA = 1
};

static_assert(std::is_same<std::underlying_type<Small>::type, std::uint8_t>::value,
              "Small 的底层类型是 uint8_t");
static_assert(std::is_same<std::underlying_type<Fruit>::type, int>::value,
              "未指定时 scoped enum 的底层类型是 int");
static_assert(std::is_same<std::underlying_type<LegacySized>::type, std::uint16_t>::value,
              "unscoped enum 也能指定底层类型");
static_assert(sizeof(Small) == 1, "uint8_t 底层 -> 1 字节");
static_assert(sizeof(Fruit) == 4, "int 底层 -> 4 字节");

// 位标志：给 enum class 重载运算符，既保留类型安全又能做位运算
enum class Perm : std::uint8_t
{
    None = 0,
    Read = 1 << 0,
    Write = 1 << 1,
    Exec = 1 << 2
};

inline Perm operator|(Perm a, Perm b)
{
    return static_cast<Perm>(static_cast<std::uint8_t>(a) | static_cast<std::uint8_t>(b));
}

inline Perm operator&(Perm a, Perm b)
{
    return static_cast<Perm>(static_cast<std::uint8_t>(a) & static_cast<std::uint8_t>(b));
}

inline Perm operator~(Perm a)
{
    return static_cast<Perm>(static_cast<std::uint8_t>(~static_cast<std::uint8_t>(a)));
}

inline Perm& operator|=(Perm& a, Perm b)
{
    a = a | b;
    return a;
}

inline bool has(Perm set, Perm flag)
{
    return (set & flag) == flag;
}

std::string to_text(Perm p)
{
    std::string s;
    s += has(p, Perm::Read) ? 'r' : '-';
    s += has(p, Perm::Write) ? 'w' : '-';
    s += has(p, Perm::Exec) ? 'x' : '-';
    return s;
}

void run()
{
    std::cout << "\n--- 8. enum class ---\n";

    LegacyColor lc = Red;               // 名字直接可见
    LegacyColor lc2 = LegacyColor::Red;  // C++11 也允许带作用域访问 unscoped enum
    Fruit f = Fruit::Red;                // scoped enum 必须带作用域

    std::cout << "LegacyColor lc = Red       = " << lc << "  (unscoped enum 隐式转 int)\n";
    std::cout << "LegacyColor::Red           = " << lc2 << "  (C++11 允许给 unscoped enum 加限定)\n";
    std::cout << "Fruit::Red                 = " << static_cast<int>(f)
              << "  (scoped enum 必须显式 static_cast)\n";
    std::cout << "int n = Fruit::Red;        = 非法  (无隐式转换，这正是类型安全的来源)\n";
    std::cout << "Red 与 Fruit::Red 同时存在 = 合法  (作用域隔离，不再有名字冲突)\n";

    std::cout << "sizeof(Fruit)              = " << sizeof(Fruit) << "  (底层类型 int)\n";
    std::cout << "sizeof(Small)              = " << sizeof(Small) << "  (底层类型 uint8_t)\n";
    std::cout << "sizeof(LegacyColor)        = " << sizeof(LegacyColor)
              << "  (由实现决定，标准只要求能装下所有枚举值)\n";

    Perm p = Perm::Read | Perm::Write;
    std::cout << "Read | Write               = " << to_text(p) << "  (重载 operator| 之后)\n";
    p |= Perm::Exec;
    std::cout << "|= Exec                    = " << to_text(p) << "\n";
    p = p & ~Perm::Write;
    std::cout << "& ~Write                   = " << to_text(p) << "\n";
    std::cout << "has(p, Perm::Read)         = " << (has(p, Perm::Read) ? "true" : "false") << "\n";
    std::cout << "底层值                     = " << static_cast<int>(static_cast<std::uint8_t>(p))
              << "  (Read|Exec = 1|4 = 5)\n";
}

}  // namespace demo8_enum_class

// ---------------------------------------------------------------------------
// 9. override 与 final
// ---------------------------------------------------------------------------
namespace demo9_override_final
{

class Shape
{
public:
    virtual ~Shape() {}
    virtual double area() const { return 0.0; }
    virtual void scale(double factor) { (void)factor; }
    virtual std::string name() const { return "Shape"; }
};

class Circle : public Shape
{
public:
    explicit Circle(double r) : r_(r) {}

    double area() const override { return 3.14159265358979 * r_ * r_; }
    void scale(double factor) override { r_ *= factor; }

    // final 用在虚函数上：Circle 的子类不能再覆盖 name()
    std::string name() const final { return "Circle"; }

    // 下面四种写法都是 C++98 时代「以为覆盖了其实没有」的经典 bug，
    // 加上 override 后每一行都会变成编译错误：
    //   double area() override;                    // 少了 const  -> 签名不同
    //   double area(int) const override;           // 多了参数    -> 签名不同
    //   double area(float) const override;         // 参数类型不同 -> 签名不同
    //   int area() const override;                 // 返回类型不兼容
    //   double aera() const override;              // 拼写错误

private:
    double r_;
};

// final 用在类上：Square 不能再被继承，编译器可以对它做去虚拟化
class Square final : public Shape
{
public:
    explicit Square(double a) : a_(a) {}
    double area() const override { return a_ * a_; }
    void scale(double factor) override { a_ *= factor; }
    std::string name() const override { return "Square"; }

private:
    double a_;
};

// override / final 是上下文关键字，不是保留字：拿来当变量名依然合法
void context_sensitive_keywords()
{
    int override = 1;
    int final = 2;
    std::cout << "int override = 1, final = 2 = " << override + final
              << "  (它们是上下文关键字，老代码里的同名变量不受影响)\n";
}

void describe(const Shape& s)
{
    std::cout << "  " << s.name() << " 的面积 = " << s.area() << "  (虚调用，运行期分发)\n";
}

void run()
{
    std::cout << "\n--- 9. override 与 final ---\n";

    Circle c(2.0);
    Square q(3.0);
    describe(c);
    describe(q);

    // 对 final 类的对象直接调用，编译器已知确切类型，可以去虚拟化成直接调用
    std::cout << "  直接用 Square 对象调用 area() = " << q.area()
              << "  (类型是 final，编译器可去虚拟化)\n";

    c.scale(2.0);
    std::cout << "  Circle 放大 2 倍后面积 = " << c.area() << "\n";

    std::cout << "class X : public Square    = 非法  (Square 是 final 类)\n";
    std::cout << "覆盖 Circle::name()        = 非法  (name() 是 final 虚函数)\n";
    context_sensitive_keywords();
}

}  // namespace demo9_override_final

// ---------------------------------------------------------------------------
// 10. static_assert
// ---------------------------------------------------------------------------
namespace demo10_static_assert
{

// 命名空间作用域：检查平台假设
static_assert(sizeof(int) >= 4, "本示例假设 int 至少 4 字节");
static_assert(sizeof(char) == 1, "char 必须是 1 字节");

// 类作用域：把不变量写进类型定义里
template <typename T, std::size_t N>
class FixedArray
{
    static_assert(N > 0, "FixedArray 的长度必须大于 0");
    static_assert(std::is_default_constructible<T>::value, "元素类型必须可默认构造");

public:
    T& operator[](std::size_t i) { return data_[i]; }
    std::size_t size() const { return N; }

private:
    T data_[N];
};

// 函数模板：把「这个模板只接受什么」写成人能读懂的错误信息
template <typename T>
T byte_swap16(T v)
{
    static_assert(std::is_integral<T>::value, "byte_swap16 只支持整数类型");
    static_assert(sizeof(T) == 2, "byte_swap16 只支持 2 字节整数");
    return static_cast<T>(((static_cast<unsigned>(v) & 0x00FFu) << 8) |
                          ((static_cast<unsigned>(v) & 0xFF00u) >> 8));
}

void run()
{
    std::cout << "\n--- 10. static_assert ---\n";

    // 块作用域：检查局部的编译期假设
    static_assert(sizeof(void*) >= sizeof(int), "指针不小于 int");

    FixedArray<int, 3> fa;
    fa[0] = 11;
    fa[1] = 22;
    fa[2] = 33;
    std::cout << "FixedArray<int,3>.size()   = " << fa.size() << ", fa[1]=" << fa[1] << "\n";
    std::cout << "FixedArray<int,0>          = 非法  (static_assert: 长度必须大于 0)\n";

    std::uint16_t raw = 0x1234;
    std::cout << "byte_swap16(0x1234)        = 0x" << std::hex << byte_swap16(raw) << std::dec
              << "\n";
    std::cout << "byte_swap16(3.14)          = 非法  (static_assert: 只支持整数类型)\n";
    std::cout << "byte_swap16(int32)         = 非法  (static_assert: 只支持 2 字节整数)\n";
    std::cout << "static_assert(cond)        = 非法  (C++11 必须带消息串，C++17 起可省略)\n";
}

}  // namespace demo10_static_assert

int main()
{
    demo1_uniform_init::run();
    demo2_overload::run();
    demo3_init_list::run();
    demo4_nsdmi::run();
    demo5_delegating::run();
    demo6_inheriting::run();
    demo7_default_delete::run();
    demo8_enum_class::run();
    demo9_override_final::run();
    demo10_static_assert::run();
    return 0;
}
