// C++11 移动语义与右值引用 —— 配套示例
//
// 标准构建（开启返回值优化，编译器默认行为）：
//   g++ -std=c++11 -Wall -Wextra docs/cpp11_move_semantics_demo.cpp -o /tmp/cpp11_move_demo
//   /tmp/cpp11_move_demo
//
// 对比构建（强行关闭 copy elision，用于第 8 节的 RVO 实验）：
//   g++ -std=c++11 -Wall -Wextra -fno-elide-constructors
//       docs/cpp11_move_semantics_demo.cpp -o /tmp/cpp11_move_demo_noelide
//   /tmp/cpp11_move_demo_noelide
//
// 本文件只使用 C++11 特性，不含 C++14/17/20 语法。

#include <array>
#include <cstddef>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <new>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

// ===========================================================================
// 公共设施：静态计数器 + 带全套打印的资源类
// ===========================================================================
namespace tracked
{

// 全局打印开关：统计类实验里把它关掉，避免几十行噪音
bool g_verbose = true;

// UTF-8 下一个中文字符占 3 字节但终端显示宽度是 2，std::setw 只认字节数，
// 所以表格对齐要自己按显示宽度补空格
std::string pad(const std::string& s, std::size_t width)
{
    std::size_t shown = 0;
    for (std::size_t i = 0; i < s.size();)
    {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80)
        {
            shown += 1;
            i += 1;
        }
        else if ((c >> 5) == 0x06)
        {
            shown += 1;
            i += 2;
        }
        else if ((c >> 4) == 0x0E)
        {
            shown += 2;
            i += 3;
        }
        else
        {
            shown += 2;
            i += 4;
        }
    }

    std::string out = s;
    while (shown < width)
    {
        out += ' ';
        ++shown;
    }
    return out;
}

// RAII 形式的「安静区间」，离开作用域自动恢复原状态
class Quiet
{
public:
    Quiet() : saved_(g_verbose)
    {
        g_verbose = false;
    }

    ~Quiet()
    {
        g_verbose = saved_;
    }

    Quiet(const Quiet&) = delete;
    Quiet& operator=(const Quiet&) = delete;

private:
    bool saved_;
};

// 各类特殊成员函数的调用次数，以及深拷贝真正搬动的字节数
struct Counters
{
    static long ctor;
    static long copy_ctor;
    static long move_ctor;
    static long copy_assign;
    static long move_assign;
    static long dtor;
    static long bytes_copied;

    static void reset()
    {
        ctor = 0;
        copy_ctor = 0;
        move_ctor = 0;
        copy_assign = 0;
        move_assign = 0;
        dtor = 0;
        bytes_copied = 0;
    }

    static void dump(const char* title)
    {
        std::cout << "    >> " << title << "：构造=" << ctor << " 拷贝构造=" << copy_ctor
                  << " 移动构造=" << move_ctor << " 拷贝赋值=" << copy_assign
                  << " 移动赋值=" << move_assign << " 析构=" << dtor
                  << " 深拷贝字节=" << bytes_copied << '\n';
    }
};

long Counters::ctor = 0;
long Counters::copy_ctor = 0;
long Counters::move_ctor = 0;
long Counters::copy_assign = 0;
long Counters::move_assign = 0;
long Counters::dtor = 0;
long Counters::bytes_copied = 0;

// ---------------------------------------------------------------------------
// Buffer：持有裸堆缓冲区的资源类，实现完整的「五法则」
// ---------------------------------------------------------------------------
class Buffer
{
public:
    Buffer() : data_(nullptr), size_(0), tag_("空")
    {
        ++Counters::ctor;
        say("默认构造");
    }

    Buffer(std::size_t n, const char* tag) : data_(new char[n]), size_(n), tag_(tag)
    {
        std::memset(data_, 'x', n);
        ++Counters::ctor;
        say("构造");
    }

    ~Buffer()
    {
        ++Counters::dtor;
        say("析构");
        delete[] data_;
    }

    // 拷贝构造：必须分配一块新缓冲区，逐字节复制内容
    Buffer(const Buffer& other) : data_(nullptr), size_(other.size_), tag_(other.tag_)
    {
        if (size_ != 0)
        {
            data_ = new char[size_];
            std::memcpy(data_, other.data_, size_);
            Counters::bytes_copied += static_cast<long>(size_);
        }
        ++Counters::copy_ctor;
        say("拷贝构造");
    }

    // 移动构造：直接接管指针，然后把源对象置为「空但可析构」的状态
    Buffer(Buffer&& other) noexcept : data_(other.data_), size_(other.size_), tag_(other.tag_)
    {
        other.data_ = nullptr;  // 不置空就会 double free
        other.size_ = 0;
        other.tag_ = "已被移走";
        ++Counters::move_ctor;
        say("移动构造");
    }

    Buffer& operator=(const Buffer& other)
    {
        if (this != &other)  // 自赋值保护：否则 delete 之后再读就是悬垂
        {
            char* fresh = nullptr;
            if (other.size_ != 0)
            {
                fresh = new char[other.size_];  // 先分配成功再释放旧的，异常安全
                std::memcpy(fresh, other.data_, other.size_);
                Counters::bytes_copied += static_cast<long>(other.size_);
            }
            delete[] data_;
            data_ = fresh;
            size_ = other.size_;
            tag_ = other.tag_;
        }
        ++Counters::copy_assign;
        say("拷贝赋值");
        return *this;
    }

    Buffer& operator=(Buffer&& other) noexcept
    {
        if (this != &other)  // 自移动赋值必须挡掉：先 delete 再偷自己的指针 = 悬垂
        {
            delete[] data_;
            data_ = other.data_;
            size_ = other.size_;
            tag_ = other.tag_;
            other.data_ = nullptr;
            other.size_ = 0;
            other.tag_ = "已被移走";
        }
        ++Counters::move_assign;
        say("移动赋值");
        return *this;
    }

    std::size_t size() const
    {
        return size_;
    }

    const char* tag() const
    {
        return tag_;
    }

    const void* raw() const
    {
        return data_;
    }

    bool hollow() const
    {
        return data_ == nullptr;
    }

private:
    void say(const char* what) const
    {
        if (g_verbose)
        {
            std::cout << "      " << what << " Buffer(" << tag_ << ", " << size_ << "B) @data_="
                      << static_cast<const void*>(data_) << '\n';
        }
    }

    char* data_;
    std::size_t size_;
    const char* tag_;
};

// ---------------------------------------------------------------------------
// LegacyBuffer：一字不差的 C++98 写法。声明了析构 + 拷贝，
// 按 C++11 规则编译器**不会**为它生成移动操作，因此永远只能深拷贝。
// ---------------------------------------------------------------------------
class LegacyBuffer
{
public:
    LegacyBuffer(std::size_t n, const char* tag) : data_(new char[n]), size_(n), tag_(tag)
    {
        std::memset(data_, 'y', n);
        ++Counters::ctor;
    }

    ~LegacyBuffer()
    {
        ++Counters::dtor;
        delete[] data_;
    }

    LegacyBuffer(const LegacyBuffer& other)
        : data_(new char[other.size_]), size_(other.size_), tag_(other.tag_)
    {
        std::memcpy(data_, other.data_, size_);
        Counters::bytes_copied += static_cast<long>(size_);
        ++Counters::copy_ctor;
    }

    LegacyBuffer& operator=(const LegacyBuffer& other)
    {
        if (this != &other)
        {
            char* fresh = new char[other.size_];
            std::memcpy(fresh, other.data_, other.size_);
            Counters::bytes_copied += static_cast<long>(other.size_);
            delete[] data_;
            data_ = fresh;
            size_ = other.size_;
            tag_ = other.tag_;
        }
        ++Counters::copy_assign;
        return *this;
    }

    std::size_t size() const
    {
        return size_;
    }

private:
    char* data_;
    std::size_t size_;
    const char* tag_;
};

}  // namespace tracked

using tracked::Buffer;
using tracked::Counters;
using tracked::LegacyBuffer;
using tracked::pad;
using tracked::Quiet;

// ===========================================================================
// 1. C++98 的拷贝之痛
// ===========================================================================
namespace demo1_copy_cost
{

// 按值传参：无论调用方给的是什么，函数内部都要一份自己的副本
void consume_by_value(LegacyBuffer b)
{
    if (b.size() == 0)
    {
        std::cout << "不会发生\n";
    }
}

// 按值返回：C++98 里只能指望编译器的 RVO，标准并不保证
LegacyBuffer make_legacy()
{
    LegacyBuffer local(1024, "local");
    return local;
}

// C++98 的绕法之一：返回裸指针。谁负责 delete？忘了就泄漏，重复了就崩溃
LegacyBuffer* make_by_pointer()
{
    return new LegacyBuffer(1024, "heap");
}

// C++98 的绕法之二：输出参数。调用方必须先构造一个「空壳」，接口也变丑了
void fill_out_param(LegacyBuffer& out)
{
    LegacyBuffer tmp(1024, "tmp");
    out = tmp;  // 依然是一次深拷贝
}

// C++98 的绕法之三：三步走 swap，三次深拷贝换两个对象的位置
void legacy_swap(LegacyBuffer& a, LegacyBuffer& b)
{
    LegacyBuffer tmp = a;  // 拷贝构造
    a = b;                 // 拷贝赋值
    b = tmp;               // 拷贝赋值
}

void run()
{
    std::cout << "\n--- 1. C++98 的拷贝开销 ---\n";
    Quiet quiet;

    std::cout << "  (a) 按值传参 1 个 1024 字节的对象\n";
    {
        Counters::reset();
        LegacyBuffer b(1024, "arg");
        consume_by_value(b);
        Counters::dump("按值传参");
    }

    std::cout << "  (b) 按值返回局部对象（本次构建是否开启 copy elision 决定结果）\n";
    {
        Counters::reset();
        LegacyBuffer got = make_legacy();
        (void)got.size();
        Counters::dump("按值返回");
    }

    std::cout << "  (c) 往 vector 里放 4 个元素（含扩容重定位）\n";
    {
        Counters::reset();
        std::vector<LegacyBuffer> v;
        for (int i = 0; i < 4; ++i)
        {
            LegacyBuffer item(1024, "item");
            v.push_back(item);
        }
        Counters::dump("vector 4 次 push_back");
    }

    std::cout << "  (d) C++98 的 swap 技巧：三次深拷贝\n";
    {
        Counters::reset();
        LegacyBuffer a(1024, "a");
        LegacyBuffer b(1024, "b");
        legacy_swap(a, b);
        Counters::dump("三步走 swap");
    }

    std::cout << "  (e) 输出参数惯用法\n";
    {
        Counters::reset();
        LegacyBuffer out(1, "shell");  // 调用方被迫先造一个空壳
        fill_out_param(out);
        Counters::dump("输出参数");
    }

    std::cout << "  (f) 返回裸指针：零拷贝，但所有权靠注释约定\n";
    {
        Counters::reset();
        LegacyBuffer* p = make_by_pointer();
        delete p;  // 忘了这一行就是内存泄漏
        Counters::dump("返回裸指针");
    }
}

}  // namespace demo1_copy_cost

// ===========================================================================
// 2. 值类别的编译期判定
// ===========================================================================
namespace demo2_value_category
{

enum Cat
{
    LVALUE,
    XVALUE,
    PRVALUE
};

// decltype((expr)) 的规则：lvalue -> T&，xvalue -> T&&，prvalue -> T
// 反过来看引用性就能唯一还原出表达式的值类别
template <typename T>
constexpr Cat cat_of()
{
    return std::is_lvalue_reference<T>::value
               ? LVALUE
               : (std::is_rvalue_reference<T>::value ? XVALUE : PRVALUE);
}

const char* cat_name(Cat c)
{
    switch (c)
    {
    case LVALUE:
        return "lvalue   (glvalue, 有身份, 不可移动)";
    case XVALUE:
        return "xvalue   (glvalue+rvalue, 有身份, 可移动)";
    default:
        return "prvalue  (rvalue, 无身份, 可移动)";
    }
}

#define SHOW_CAT(expr)                                                                             \
    std::cout << "    " << std::left << std::setw(30) << #expr << " -> "                           \
              << cat_name(cat_of<decltype((expr))>()) << '\n'

// 只声明不定义：decltype 是不求值语境，不会产生链接错误
int by_value();
int& by_lref();
int&& by_rref();

struct Rec
{
    std::string name;
    int id;

    void check_this() const
    {
        // this 是 prvalue：它不是变量，没有地址（&this 是非法的）
        static_assert(cat_of<decltype((this))>() == PRVALUE, "this 是 prvalue");
    }
};

void run()
{
    std::cout << "\n--- 2. 值类别（value category） ---\n";

    int x = 1;
    int arr[3] = {1, 2, 3};
    Rec r;
    r.id = 7;
    r.check_this();
    std::cout << "    （示例变量：x=" << x << " arr[0]=" << arr[0] << " r.id=" << r.id << "）\n";

    // ---- 编译期断言：全部在编译阶段验证，运行期不产生任何代码 ----
    static_assert(cat_of<decltype((x))>() == LVALUE, "变量名是 lvalue");
    static_assert(cat_of<decltype(("hi"))>() == LVALUE, "字符串字面量是 lvalue（是数组对象）");
    static_assert(cat_of<decltype((42))>() == PRVALUE, "其他字面量是 prvalue");
    static_assert(cat_of<decltype((x + 1))>() == PRVALUE, "算术表达式结果是 prvalue");
    static_assert(cat_of<decltype((x++))>() == PRVALUE, "后置 ++ 返回旧值的副本");
    static_assert(cat_of<decltype((++x))>() == LVALUE, "前置 ++ 返回对象本身");
    static_assert(cat_of<decltype((by_value()))>() == PRVALUE, "返回 T 是 prvalue");
    static_assert(cat_of<decltype((by_lref()))>() == LVALUE, "返回 T& 是 lvalue");
    static_assert(cat_of<decltype((by_rref()))>() == XVALUE, "返回 T&& 是 xvalue");
    static_assert(cat_of<decltype((std::move(x)))>() == XVALUE, "std::move 产生 xvalue");
    static_assert(cat_of<decltype((arr[0]))>() == LVALUE, "数组下标是 lvalue");
    static_assert(cat_of<decltype((r.name))>() == LVALUE, "lvalue 的成员是 lvalue");
    static_assert(cat_of<decltype((std::move(r).name))>() == XVALUE, "xvalue 的成员是 xvalue");
    static_assert(cat_of<decltype((x > 0 ? x : arr[0]))>() == LVALUE, "两边都是同类型 lvalue");

    // ---- 运行期打印同一批结论，便于对照 ----
    SHOW_CAT(x);
    SHOW_CAT("hi");
    SHOW_CAT(42);
    SHOW_CAT(x + 1);
    SHOW_CAT(x++);
    SHOW_CAT(++x);
    SHOW_CAT(by_value());
    SHOW_CAT(by_lref());
    SHOW_CAT(by_rref());
    SHOW_CAT(std::move(x));
    SHOW_CAT(arr[0]);
    SHOW_CAT(r.name);
    SHOW_CAT(std::move(r).name);

    // ---- 最重要的一条纠正：右值引用变量本身是 lvalue ----
    int&& rref = 10;
    static_assert(cat_of<decltype((rref))>() == LVALUE, "右值引用『变量』是 lvalue！");
    std::cout << "    关键纠正：int&& rref = 10; 表达式 rref 的值类别是 "
              << cat_name(cat_of<decltype((rref))>()) << '\n';
    std::cout << "    ——它有名字、能取地址（&rref = " << static_cast<const void*>(&rref)
              << "），所以是 lvalue。\n";
    std::cout << "    这正是函数体里必须写 std::move(x) / std::forward<T>(x) 的根本原因。\n";
}

#undef SHOW_CAT

}  // namespace demo2_value_category

// ===========================================================================
// 3. 右值引用：绑定规则与重载决议
// ===========================================================================
namespace demo3_rvalue_ref
{

std::string yn(bool b)
{
    return pad(b ? "  能" : "  不能", 11);
}

// std::is_convertible<From, To>：能否把一个 From 类别的表达式绑定到引用 To
template <typename Ref>
void binding_row(const char* name)
{
    std::cout << "    " << pad(name, 12) << "|" << yn(std::is_convertible<std::string&, Ref>::value)
              << "|" << yn(std::is_convertible<const std::string&, Ref>::value) << "|"
              << yn(std::is_convertible<std::string, Ref>::value) << "|"
              << yn(std::is_convertible<const std::string, Ref>::value) << '\n';
}

void probe(std::string&)
{
    std::cout << "      -> 选中 probe(std::string&)\n";
}

void probe(const std::string&)
{
    std::cout << "      -> 选中 probe(const std::string&)\n";
}

void probe(std::string&&)
{
    std::cout << "      -> 选中 probe(std::string&&)\n";
}

// 只有两个重载时的决议：右值优先走 && 版本
void two_way(const std::string&)
{
    std::cout << "      -> 选中 two_way(const std::string&)  [拷贝路径]\n";
}

void two_way(std::string&&)
{
    std::cout << "      -> 选中 two_way(std::string&&)       [移动路径]\n";
}

void run()
{
    std::cout << "\n--- 3. 右值引用与绑定规则 ---\n";

    std::cout << "  引用绑定矩阵（行 = 引用类型，列 = 实参的值类别）\n";
    std::cout << "    " << pad("引用类型", 12) << "|" << pad("  lvalue", 11) << "|"
              << pad("  const lv", 11) << "|" << pad("  rvalue", 11) << "|" << pad("  const rv", 11)
              << '\n';
    std::cout << "    ------------+-----------+-----------+-----------+-----------\n";
    binding_row<std::string&>("T&");
    binding_row<const std::string&>("const T&");
    binding_row<std::string&&>("T&&");
    binding_row<const std::string&&>("const T&&");

    std::string lv = "lvalue";
    const std::string clv = "const lvalue";

    std::cout << "  三个重载同时存在时：\n";
    std::cout << "    probe(lv)                 非 const 左值\n";
    probe(lv);
    std::cout << "    probe(clv)                const 左值\n";
    probe(clv);
    std::cout << "    probe(std::string(\"tmp\"))  纯右值\n";
    probe(std::string("tmp"));
    std::cout << "    probe(std::move(lv))      将亡值\n";
    probe(std::move(lv));

    std::cout << "  只有 const T& 与 T&& 两个重载时（这是移动语义的典型配置）：\n";
    std::string a = "a";
    const std::string b = "b";
    std::cout << "    two_way(a)                非 const 左值 -> 只能拷贝\n";
    two_way(a);
    std::cout << "    two_way(b)                const 左值    -> 只能拷贝\n";
    two_way(b);
    std::cout << "    two_way(std::string(\"c\"))  纯右值        -> 可以移动\n";
    two_way(std::string("c"));
    std::cout << "    two_way(std::move(a))     将亡值        -> 可以移动\n";
    two_way(std::move(a));

    // const T&& 几乎无用：它能绑定右值，却不允许你改动内容，也就无法窃取资源
    std::cout << "  const T&& 能绑定右值却不能改动内容，因此无法窃取资源：\n";
    std::cout << "    is_assignable<const std::string&&, std::string>: "
              << std::is_assignable<const std::string&&, std::string>::value << " （0 = 不可赋值）\n";

    // 右值引用同样会延长临时对象的生命周期（与 const T& 相同）
    std::cout << "  右值引用延长临时对象生命周期：\n";
    {
        tracked::g_verbose = true;
        Buffer&& hold = Buffer(16, "temp");
        std::cout << "      绑定之后临时对象仍然活着，size=" << hold.size() << '\n';
        std::cout << "      离开作用域时才析构：\n";
    }
}

}  // namespace demo3_rvalue_ref

// ===========================================================================
// 4. 移动构造 / 移动赋值：拷贝 vs 移动的内存行为对比
// ===========================================================================
namespace demo4_move_ops
{

void run()
{
    std::cout << "\n--- 4. 移动构造与移动赋值 ---\n";

    std::cout << "  (a) 拷贝构造：分配新缓冲区 + memcpy\n";
    {
        Counters::reset();
        Buffer src(8, "src");
        const void* before = src.raw();
        Buffer dst(src);
        std::cout << "      源 data_=" << before << "  目标 data_=" << dst.raw() << '\n';
        std::cout << "      两者指针是否相同：" << (before == dst.raw() ? "相同" : "不同（深拷贝）")
                  << "，源对象是否被掏空：" << (src.hollow() ? "是" : "否") << '\n';
        Quiet quiet;
        Counters::dump("拷贝构造");
    }

    std::cout << "  (b) 移动构造：偷指针 + 源对象置空\n";
    {
        Counters::reset();
        Buffer src(8, "src");
        const void* before = src.raw();
        Buffer dst(std::move(src));
        std::cout << "      源原本 data_=" << before << "  目标 data_=" << dst.raw() << '\n';
        std::cout << "      两者指针是否相同：" << (before == dst.raw() ? "相同（指针被偷走）" : "不同")
                  << "，源对象是否被掏空：" << (src.hollow() ? "是" : "否") << '\n';
        Quiet quiet;
        Counters::dump("移动构造");
    }

    std::cout << "  (c) 拷贝赋值 vs 移动赋值\n";
    {
        Counters::reset();
        Buffer a(8, "a");
        Buffer b(8, "b");
        Buffer c(8, "c");
        a = b;             // 拷贝赋值
        a = std::move(c);  // 移动赋值
        Quiet quiet;
        Counters::dump("赋值对比");
    }

    std::cout << "  (d) 自移动赋值：不做保护会先 delete 再偷自己的指针\n";
    {
        Buffer a(8, "self");
        Buffer* p = &a;             // 借指针绕开编译器的 -Wself-move 检查
        a = std::move(*p);          // 有 this != &other 保护，安全
        std::cout << "      自移动赋值之后 size=" << a.size()
                  << "，data_ 是否仍有效：" << (a.hollow() ? "否（出错了）" : "是") << '\n';
    }

    std::cout << "  (e) 标准库容器被移动之后的状态（valid but unspecified）\n";
    {
        std::unique_ptr<int> up(new int(42));
        std::unique_ptr<int> up2(std::move(up));
        std::cout << "      unique_ptr  移动后源指针： " << (up ? "非空" : "nullptr")
                  << "  <- 标准明确保证置空\n";

        // 长字符串走的是「偷堆指针」，短字符串在 SSO 下只能逐字节拷贝内部小数组，
        // 源对象要不要顺手清空完全由实现决定：libstdc++ 会清空，其他实现未必
        std::string long_s = "这是一个足够长的字符串以避开短字符串优化 SSO 的阈值";
        std::string long_moved(std::move(long_s));
        std::cout << "      string(长)  移动后源长度： " << long_s.size() << " 内容=\"" << long_s
                  << "\"  <- 未指定，libstdc++ 实测清空\n";
        (void)long_moved;

        std::string short_s = "abc";  // 15 字节以内，libstdc++ 走 SSO，不涉及堆
        std::string short_moved(std::move(short_s));
        std::cout << "      string(短)  移动后源长度： " << short_s.size() << " 内容=\"" << short_s
                  << "\"  <- 同样未指定，SSO 下移动并不比拷贝快\n";
        (void)short_moved;

        std::vector<int> v;
        v.push_back(1);
        v.push_back(2);
        std::vector<int> v2(std::move(v));
        std::cout << "      vector      移动后源大小： " << v.size() << "  <- 未指定，实测为空\n";
        std::cout << "      结论：不要依赖上面任何一个具体数值。被移动过的对象只能做「无前置条件」\n";
        std::cout << "            的操作：析构、赋新值、clear()、size() 这类查询。\n";
    }
}

}  // namespace demo4_move_ops

// ===========================================================================
// 5. noexcept 移动构造对 vector 扩容的决定性影响
// ===========================================================================
namespace demo5_noexcept
{

// 两个类唯一的差别就是移动构造上有没有 noexcept
class FastItem
{
public:
    static long copies;
    static long moves;

    FastItem() : p_(new char[64])
    {
    }

    ~FastItem()
    {
        delete[] p_;
    }

    FastItem(const FastItem&) : p_(new char[64])
    {
        ++copies;
    }

    FastItem(FastItem&& o) noexcept : p_(o.p_)  // <== noexcept
    {
        o.p_ = nullptr;
        ++moves;
    }

    FastItem& operator=(const FastItem&) = delete;
    FastItem& operator=(FastItem&&) = delete;

private:
    char* p_;
};

long FastItem::copies = 0;
long FastItem::moves = 0;

class SlowItem
{
public:
    static long copies;
    static long moves;

    SlowItem() : p_(new char[64])
    {
    }

    ~SlowItem()
    {
        delete[] p_;
    }

    SlowItem(const SlowItem&) : p_(new char[64])
    {
        ++copies;
    }

    SlowItem(SlowItem&& o) : p_(o.p_)  // <== 少了 noexcept
    {
        o.p_ = nullptr;
        ++moves;
    }

    SlowItem& operator=(const SlowItem&) = delete;
    SlowItem& operator=(SlowItem&&) = delete;

private:
    char* p_;
};

long SlowItem::copies = 0;
long SlowItem::moves = 0;

void run()
{
    std::cout << "\n--- 5. noexcept 移动 vs 非 noexcept 移动（vector 扩容实验）---\n";

    static_assert(std::is_nothrow_move_constructible<FastItem>::value, "FastItem 应为 nothrow");
    static_assert(!std::is_nothrow_move_constructible<SlowItem>::value, "SlowItem 不应为 nothrow");

    std::cout << "  is_nothrow_move_constructible<FastItem> = "
              << std::is_nothrow_move_constructible<FastItem>::value << '\n';
    std::cout << "  is_nothrow_move_constructible<SlowItem> = "
              << std::is_nothrow_move_constructible<SlowItem>::value << '\n';

    const int kCount = 8;

    {
        FastItem::copies = 0;
        FastItem::moves = 0;
        std::vector<FastItem> v;  // 故意不 reserve，让它自然扩容 1->2->4->8
        for (int i = 0; i < kCount; ++i)
        {
            v.push_back(FastItem());
        }
        std::cout << "  push_back " << kCount << " 个 FastItem（noexcept 移动）："
                  << "拷贝构造=" << FastItem::copies << " 移动构造=" << FastItem::moves << '\n';
    }

    {
        SlowItem::copies = 0;
        SlowItem::moves = 0;
        std::vector<SlowItem> v;
        for (int i = 0; i < kCount; ++i)
        {
            v.push_back(SlowItem());
        }
        std::cout << "  push_back " << kCount << " 个 SlowItem（普通移动）：  "
                  << "拷贝构造=" << SlowItem::copies << " 移动构造=" << SlowItem::moves << '\n';
    }

    {
        SlowItem::copies = 0;
        SlowItem::moves = 0;
        std::vector<SlowItem> v;
        v.reserve(kCount);  // 一次分配到位，就不会触发重定位
        for (int i = 0; i < kCount; ++i)
        {
            v.push_back(SlowItem());
        }
        std::cout << "  同上但先 reserve(" << kCount << ")：            "
                  << "拷贝构造=" << SlowItem::copies << " 移动构造=" << SlowItem::moves << '\n';
    }

    std::cout << "  解释：vector 重新分配时用 std::move_if_noexcept 搬迁旧元素。移动构造若可能抛异常，\n";
    std::cout << "        搬到一半失败就无法把已搬走的元素还原，强异常安全保证会被打破，\n";
    std::cout << "        因此实现退化为拷贝（拷贝失败时旧缓冲区完好无损，可以直接回滚）。\n";
}

}  // namespace demo5_noexcept

// ===========================================================================
// 6. std::move 的真面目
// ===========================================================================
namespace demo6_std_move
{

// std::move 的等价实现：一次 static_cast，没有任何运行期动作
template <typename T>
typename std::remove_reference<T>::type&& my_move(T&& t) noexcept
{
    return static_cast<typename std::remove_reference<T>::type&&>(t);
}

// 一个只能拷贝、不能移动的类型：对它用 std::move 会静默退化为拷贝
class CopyOnly
{
public:
    CopyOnly()
    {
    }

    CopyOnly(const CopyOnly&)
    {
        std::cout << "      CopyOnly 拷贝构造（std::move 没能救你）\n";
    }

    CopyOnly& operator=(const CopyOnly&)
    {
        return *this;
    }

    ~CopyOnly()
    {
    }
};

void run()
{
    std::cout << "\n--- 6. std::move 只是一次类型转换 ---\n";

    int x = 0;
    // 三者产生完全相同的类型与值类别
    static_assert(std::is_same<decltype(std::move(x)), int&&>::value, "std::move(x) 是 int&&");
    static_assert(std::is_same<decltype(my_move(x)), int&&>::value, "my_move 等价");
    static_assert(std::is_same<decltype(static_cast<int&&>(x)), int&&>::value, "本质就是 cast");
    std::cout << "  std::move(x) / my_move(x) / static_cast<int&&>(x) 三者类型完全相同\n";

    std::cout << "  (a) 手写 my_move 与 std::move 行为一致\n";
    {
        tracked::g_verbose = true;
        Buffer src(8, "手写move");
        Buffer dst(my_move(src));
        std::cout << "      源是否被掏空：" << (src.hollow() ? "是" : "否") << '\n';
    }

    std::cout << "  (b) 对不可移动类型：std::move 静默退化为拷贝\n";
    {
        CopyOnly a;
        CopyOnly b(std::move(a));  // 编译通过，但走的是拷贝构造
        (void)b;
    }

    std::cout << "  (c) const 对象：std::move 之后依然只能拷贝\n";
    {
        const Buffer c(8, "const");
        // std::move(c) 的类型是 const Buffer&&，无法绑定到 Buffer&&，只能落到 const Buffer&
        static_assert(std::is_same<decltype(std::move(c)), const Buffer&&>::value, "仍带 const");
        Counters::reset();
        Quiet quiet;
        Buffer d(std::move(c));
        (void)d.size();
        Counters::dump("移动一个 const 对象");
    }

    std::cout << "  (d) std::move 本身不产生任何指令，真正的搬运由被选中的构造函数完成\n";
    std::cout << "      等价实现：\n";
    std::cout << "        template <typename T>\n";
    std::cout << "        typename std::remove_reference<T>::type&& move(T&& t) noexcept\n";
    std::cout << "        { return static_cast<typename std::remove_reference<T>::type&&>(t); }\n";
}

}  // namespace demo6_std_move

// ===========================================================================
// 7. 完美转发：转发引用、引用折叠、std::forward
// ===========================================================================
namespace demo7_forward
{

// std::forward 的等价实现：两个重载 + 显式模板参数携带原始值类别
template <typename T>
T&& my_forward(typename std::remove_reference<T>::type& t) noexcept
{
    return static_cast<T&&>(t);
}

template <typename T>
T&& my_forward(typename std::remove_reference<T>::type&& t) noexcept
{
    return static_cast<T&&>(t);
}

// C++11 的著名遗漏：标准忘了给 make_unique，自己补一个
template <typename T, typename... Args>
std::unique_ptr<T> make_unique11(Args&&... args)
{
    return std::unique_ptr<T>(new T(std::forward<Args>(args)...));
}

const char* kind_name(bool is_lref, bool is_rref, bool is_const)
{
    if (is_lref)
    {
        return is_const ? "const U&" : "U&";
    }
    if (is_rref)
    {
        return is_const ? "const U&&" : "U&&";
    }
    return is_const ? "const U" : "U";
}

template <typename T>
const char* kind()
{
    typedef typename std::remove_reference<T>::type Bare;
    return kind_name(std::is_lvalue_reference<T>::value, std::is_rvalue_reference<T>::value,
                     std::is_const<Bare>::value);
}

// 转发引用：T&& 里的 T 参与推导，因此 T 可能被推成引用类型
template <typename T>
void trace(T&& x, const char* what)
{
    (void)x;
    std::cout << "    " << pad(what, 22) << "T 推导为 " << std::left << std::setw(11) << kind<T>()
              << " 参数 T&& 折叠为 " << kind<T&&>() << '\n';
}

// 终端函数：用来观察转发是否保住了值类别
void sink(const std::string&)
{
    std::cout << "      -> sink(const std::string&)   [收到左值，走拷贝]\n";
}

void sink(std::string&&)
{
    std::cout << "      -> sink(std::string&&)        [收到右值，走移动]\n";
}

// 完美转发包装器
template <typename T>
void forwarding_wrapper(T&& x)
{
    sink(std::forward<T>(x));
}

// 反面教材：直接传参，右值信息在函数体内丢失
template <typename T>
void broken_wrapper(T&& x)
{
    sink(x);  // x 是有名字的左值！
}

// emplace_back 的原理：把参数原样转发给「就地构造」
template <typename T, std::size_t N>
class SmallVector
{
public:
    SmallVector() : size_(0)
    {
    }

    ~SmallVector()
    {
        for (std::size_t i = 0; i < size_; ++i)
        {
            slot(i)->~T();
        }
    }

    SmallVector(const SmallVector&) = delete;
    SmallVector& operator=(const SmallVector&) = delete;

    // 变参模板 + 完美转发：参数直达 T 的构造函数，中间不产生任何临时对象
    template <typename... Args>
    void emplace_back(Args&&... args)
    {
        new (raw(size_)) T(std::forward<Args>(args)...);
        ++size_;
    }

    void push_back(const T& v)
    {
        emplace_back(v);  // 走 T 的拷贝构造
    }

    void push_back(T&& v)
    {
        emplace_back(std::move(v));  // 走 T 的移动构造
    }

    std::size_t size() const
    {
        return size_;
    }

    T& operator[](std::size_t i)
    {
        return *slot(i);
    }

private:
    void* raw(std::size_t i)
    {
        return static_cast<void*>(&storage_[i]);
    }

    T* slot(std::size_t i)
    {
        return reinterpret_cast<T*>(&storage_[i]);
    }

    typename std::aligned_storage<sizeof(T), alignof(T)>::type storage_[N];
    std::size_t size_;
};

// 陷阱：转发引用重载的贪婪性
void greedy(const std::string&)
{
    std::cout << "      -> greedy(const std::string&)  [普通重载]\n";
}

template <typename T>
void greedy(T&&)
{
    std::cout << "      -> greedy(T&&)                 [模板劫持了调用]\n";
}

// 陷阱：完美转发构造函数抢走拷贝构造
class Person
{
public:
    template <typename T>
    explicit Person(T&& n) : name_("<由模板构造函数创建>")
    {
        (void)n;
        std::cout << "      -> Person 的模板构造函数被选中\n";
    }

    Person(const Person& o) : name_(o.name_)
    {
        std::cout << "      -> Person 的拷贝构造函数被选中\n";
    }

    Person& operator=(const Person&) = delete;

    const std::string& name() const
    {
        return name_;
    }

private:
    std::string name_;
};

void run()
{
    std::cout << "\n--- 7. 完美转发与 std::forward ---\n";

    std::cout << "  (a) 转发引用的推导：传左值时 T 被推成引用\n";
    std::string lv = "lv";
    const std::string clv = "clv";
    trace(lv, "传 std::string 左值");
    trace(clv, "传 const 左值");
    trace(std::string("rv"), "传纯右值");
    trace(std::move(lv), "传将亡值");

    std::cout << "  (b) 引用折叠规则（编译期验证）\n";
    typedef std::string U;
    // 源码里不能直接写 U& &（语法就不允许「引用的引用」），
    // 只能通过模板参数替换或 typedef 间接产生，再由折叠规则收敛成单层引用
    static_assert(std::is_same<typename std::add_lvalue_reference<U&>::type, U&>::value,
                  "U& &   -> U&");
    static_assert(std::is_same<typename std::add_rvalue_reference<U&>::type, U&>::value,
                  "U& &&  -> U&");
    static_assert(std::is_same<typename std::add_lvalue_reference<U&&>::type, U&>::value,
                  "U&& &  -> U&");
    static_assert(std::is_same<typename std::add_rvalue_reference<U&&>::type, U&&>::value,
                  "U&& && -> U&&");
    std::cout << "    U& & -> U&    U& && -> U&    U&& & -> U&    U&& && -> U&&"
              << "  （只要有一个 & 结果就是 &）\n";

    std::cout << "  (c) 转发 vs 不转发\n";
    std::string s1 = "s1";
    std::cout << "    forwarding_wrapper(s1)                 左值进\n";
    forwarding_wrapper(s1);
    std::cout << "    forwarding_wrapper(std::string(\"tmp\"))  右值进\n";
    forwarding_wrapper(std::string("tmp"));
    std::cout << "    broken_wrapper(std::string(\"tmp\"))      右值进，但转发丢了\n";
    broken_wrapper(std::string("tmp"));

    std::cout << "  (d) 手写 my_forward 与 std::forward 等价\n";
    std::cout << "    my_forward<std::string>(临时值)\n";
    {
        std::string tmp = "t";
        sink(my_forward<std::string>(tmp));   // T = std::string  -> 转成右值
        sink(my_forward<std::string&>(tmp));  // T = std::string& -> 保持左值
    }

    std::cout << "  (e) 自己实现的 C++11 版 make_unique + 完美转发工厂\n";
    {
        std::unique_ptr<std::string> p = make_unique11<std::string>(5, 'z');
        std::cout << "      make_unique11<std::string>(5, 'z') = \"" << *p << "\"\n";
        Counters::reset();
        Quiet quiet;
        std::unique_ptr<Buffer> pb = make_unique11<Buffer>(32, "工厂");
        (void)pb->size();
        Counters::dump("make_unique11<Buffer>(32, \"工厂\")：零拷贝零移动");
    }

    std::cout << "  (f) emplace_back 的原理：参数直达构造函数，不产生中间临时对象\n";
    {
        Counters::reset();
        {
            Quiet quiet;
            SmallVector<Buffer, 4> sv;
            sv.emplace_back(16, "emplace");  // 就地构造：只有 1 次构造
            Counters::dump("emplace_back(16, \"emplace\")");

            Counters::reset();
            Buffer tmp(16, "push");
            sv.push_back(std::move(tmp));  // 先构造再移动：1 次构造 + 1 次移动
            Counters::dump("push_back(std::move(tmp))");
        }
    }

    std::cout << "  (g) 陷阱：转发引用重载太贪心\n";
    std::string g_lv = "hello";
    const std::string g_clv = "hello";
    std::cout << "    greedy(g_lv)     非 const 左值：模板给出精确匹配 std::string&\n";
    greedy(g_lv);
    std::cout << "    greedy(g_clv)    const 左值：模板与普通重载签名相同，非模板胜出\n";
    greedy(g_clv);
    std::cout << "    greedy(\"hello\")  字符串字面量：模板匹配 const char(&)[6]，无需转换\n";
    greedy("hello");

    std::cout << "  (h) 陷阱：完美转发构造函数抢走拷贝构造\n";
    {
        std::cout << "    Person p1(\"张三\");   合理用法\n";
        Person p1("张三");
        std::cout << "    Person p2(p1);      非 const 左值 -> 模板给出 Person&，比拷贝构造的\n"
                  << "                        const Person& 更精确，拷贝语义被破坏\n";
        Person p2(p1);
        std::cout << "    const Person p3(...); Person p4(p3);  const 左值 -> 两者签名相同，"
                  << "非模板胜出\n";
        const Person p3("李四");
        Person p4(p3);
        (void)p2;
        (void)p4;
    }

    std::cout << "  (i) 陷阱：转发引用参数不能用两次\n";
    {
        Quiet quiet;
        Buffer src(8, "twice");
        Buffer first(std::move(src));
        Buffer second(std::move(src));  // src 已被掏空，second 拿到的是空壳
        tracked::g_verbose = true;
        std::cout << "      第一次移动得到 size=" << first.size() << "，第二次只得到 size="
                  << second.size() << '\n';
    }
}

}  // namespace demo7_forward

// ===========================================================================
// 8. RVO / NRVO 与移动的关系
// ===========================================================================
namespace demo8_rvo
{

// 返回纯右值：RVO（unnamed return value optimization）
Buffer make_prvalue()
{
    return Buffer(64, "rvo");
}

// 返回具名局部对象：NRVO（named return value optimization）
Buffer make_named()
{
    Buffer local(64, "nrvo");
    return local;
}

// 画蛇添足：std::move 把 return 表达式变成 xvalue，NRVO 的前提被破坏。
// GCC/Clang 会给出 -Wpessimizing-move 警告，这里为了做实验显式关掉它。
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpessimizing-move"
Buffer make_moved()
{
    Buffer local(64, "moved");
    return std::move(local);
}
#pragma GCC diagnostic pop

struct Holder
{
    Buffer member;

    Holder() : member(64, "member")
    {
    }
};

// 返回成员：member 不是「局部自动对象」，既没有 NRVO 也没有隐式移动，
// 不写 std::move 就会变成深拷贝 —— 这是 std::move 该出现的地方
Buffer take_member(Holder& h)
{
    return std::move(h.member);
}

// 返回函数参数：参数是自动对象，享受不到 NRVO（存储位置由调用约定决定），
// 但享受得到 C++11 的隐式移动，所以写 return b; 就够了（写 std::move 反被 -Wredundant-move 警告）
Buffer pass_through(Buffer b)
{
    return b;
}

void report(const char* what, long ctor, long copy, long move)
{
    std::cout << "    " << pad(what, 30) << "构造=" << ctor << " 拷贝构造=" << copy
              << " 移动构造=" << move << '\n';
}

void measure(const char* what, Buffer (*fn)())
{
    Counters::reset();
    Quiet quiet;
    Buffer got = fn();
    (void)got.size();
    report(what, Counters::ctor, Counters::copy_ctor, Counters::move_ctor);
}

void run()
{
    std::cout << "\n--- 8. RVO / NRVO 与 copy elision ---\n";
    bool elision_on = true;
    {
        Counters::reset();
        Quiet quiet;
        Buffer probe = Buffer(1, "probe");  // 开启 elision 时这里一次构造都不多
        (void)probe.size();
        elision_on = (Counters::move_ctor == 0);
    }
    std::cout << "  本次构建的 copy elision 状态："
              << (elision_on ? "开启（编译器默认）" : "关闭（-fno-elide-constructors）") << '\n';

    measure("return Buffer(...)  [RVO]", &make_prvalue);
    measure("return local;       [NRVO]", &make_named);
    measure("return std::move(local);", &make_moved);

    {
        Counters::reset();
        Quiet quiet;
        Holder h;
        Buffer got = take_member(h);
        (void)got.size();
        report("return std::move(h.member);", Counters::ctor, Counters::copy_ctor,
               Counters::move_ctor);
    }

    {
        Counters::reset();
        Quiet quiet;
        Buffer arg(64, "arg");
        Buffer got = pass_through(std::move(arg));
        (void)got.size();
        // 这里的 2 次移动 = 1 次「实参搬进形参」+ 1 次「形参隐式移动到返回值」
        report("return 形参b;（隐式移动）", Counters::ctor, Counters::copy_ctor,
               Counters::move_ctor);
    }

    std::cout << "  优先级：copy elision（0 次构造）> 移动（O(1)）> 拷贝（O(n)）\n";
    std::cout << "  建议：按值返回局部对象就老老实实写 return local;\n";
}

}  // namespace demo8_rvo

// ===========================================================================
// 9. 工程实践
// ===========================================================================
namespace demo9_practice
{

// sink 参数惯用法：按值收参 + 移动进成员，一个函数吃下左值和右值两种调用
class SinkStyle
{
public:
    void set(Buffer b)
    {
        b_ = std::move(b);
    }

private:
    Buffer b_;
};

// 传统写法：两个重载，代码翻倍但左值路径少一次移动
class TwoOverloads
{
public:
    void set(const Buffer& b)
    {
        b_ = b;
    }

    void set(Buffer&& b)
    {
        b_ = std::move(b);
    }

private:
    Buffer b_;
};

// 只有 const& 一个重载：右值调用也只能拷贝
class ConstRefOnly
{
public:
    void set(const Buffer& b)
    {
        b_ = b;
    }

private:
    Buffer b_;
};

// 零法则：成员自己会管资源，五个特殊成员函数一个都不用写
class RuleOfZero
{
public:
    RuleOfZero() : payload_(new std::string("零法则"))
    {
    }

    const std::string& text() const
    {
        return *payload_;
    }

private:
    std::shared_ptr<std::string> payload_;  // 可拷贝可移动，编译器全帮你生成
};

void row(const char* what, long copy_ctor, long move_ctor, long copy_assign, long move_assign)
{
    std::cout << "    " << pad(what, 30) << "拷贝构造=" << copy_ctor << " 移动构造=" << move_ctor
              << " 拷贝赋值=" << copy_assign << " 移动赋值=" << move_assign << '\n';
}

void run()
{
    std::cout << "\n--- 9. 工程实践 ---\n";
    Quiet quiet;

    std::cout << "  (a) 三种 setter 写法 × 两种实参的拷贝/移动次数\n";
    {
        Counters::reset();
        SinkStyle s;
        Buffer lv(32, "lv");
        s.set(lv);
        row("sink（按值 + move）+ 左值", Counters::copy_ctor, Counters::move_ctor,
            Counters::copy_assign, Counters::move_assign);

        Counters::reset();
        s.set(Buffer(32, "rv"));
        row("sink（按值 + move）+ 右值", Counters::copy_ctor, Counters::move_ctor,
            Counters::copy_assign, Counters::move_assign);
    }
    {
        Counters::reset();
        TwoOverloads t;
        Buffer lv(32, "lv");
        t.set(lv);
        row("两个重载 + 左值", Counters::copy_ctor, Counters::move_ctor, Counters::copy_assign,
            Counters::move_assign);

        Counters::reset();
        t.set(Buffer(32, "rv"));
        row("两个重载 + 右值", Counters::copy_ctor, Counters::move_ctor, Counters::copy_assign,
            Counters::move_assign);
    }
    {
        Counters::reset();
        ConstRefOnly c;
        Buffer lv(32, "lv");
        c.set(lv);
        row("只有 const& + 左值", Counters::copy_ctor, Counters::move_ctor, Counters::copy_assign,
            Counters::move_assign);

        Counters::reset();
        c.set(Buffer(32, "rv"));
        row("只有 const& + 右值", Counters::copy_ctor, Counters::move_ctor, Counters::copy_assign,
            Counters::move_assign);
    }

    std::cout << "  (b) std::swap 借助移动变快：三次移动，零次深拷贝\n";
    {
        Counters::reset();
        Buffer a(1024, "a");
        Buffer b(1024, "b");
        std::swap(a, b);
        row("std::swap(Buffer, Buffer)", Counters::copy_ctor, Counters::move_ctor,
            Counters::copy_assign, Counters::move_assign);
        std::cout << "    深拷贝字节数 = " << Counters::bytes_copied << '\n';
    }

    std::cout << "  (c) 只可移动类型（move-only type）\n";
    static_assert(!std::is_copy_constructible<std::unique_ptr<int> >::value, "unique_ptr 不可拷贝");
    static_assert(std::is_move_constructible<std::unique_ptr<int> >::value, "unique_ptr 可移动");
    static_assert(!std::is_copy_constructible<std::thread>::value, "thread 不可拷贝");
    static_assert(!std::is_copy_constructible<std::ifstream>::value, "ifstream 不可拷贝");
    std::cout << "    unique_ptr<int>  可拷贝=" << std::is_copy_constructible<std::unique_ptr<int> >::value
              << " 可移动=" << std::is_move_constructible<std::unique_ptr<int> >::value << '\n';
    std::cout << "    std::thread      可拷贝=" << std::is_copy_constructible<std::thread>::value
              << " 可移动=" << std::is_move_constructible<std::thread>::value << '\n';
    std::cout << "    std::ifstream    可拷贝=" << std::is_copy_constructible<std::ifstream>::value
              << " 可移动=" << std::is_move_constructible<std::ifstream>::value << '\n';

    std::cout << "  (d) 容器的移动成本：vector 是 O(1)，array 是 O(n)\n";
    {
        Counters::reset();
        std::vector<Buffer> v;
        v.reserve(3);
        for (int i = 0; i < 3; ++i)
        {
            v.push_back(Buffer(64, "v"));
        }
        long before = Counters::move_ctor;
        std::vector<Buffer> v2(std::move(v));
        std::cout << "    vector<Buffer>(3 个元素) 移动构造整个容器，元素移动次数 = "
                  << (Counters::move_ctor - before) << "（只搬了 3 个指针）\n";
    }
    {
        Counters::reset();
        std::array<Buffer, 3> a;
        long before = Counters::move_ctor;
        std::array<Buffer, 3> a2(std::move(a));
        (void)a2.size();
        std::cout << "    array<Buffer, 3>          移动构造整个容器，元素移动次数 = "
                  << (Counters::move_ctor - before) << "（数据在对象内部，只能逐个移动）\n";
    }

    std::cout << "  (e) 零法则：成员自己管资源，五个特殊成员函数一个都不用写\n";
    {
        RuleOfZero z;
        RuleOfZero moved(std::move(z));  // 编译器生成的移动构造，逐成员移动
        std::cout << "    RuleOfZero 移动后取值：\"" << moved.text() << "\"，"
                  << "可移动=" << std::is_move_constructible<RuleOfZero>::value
                  << " 可拷贝=" << std::is_copy_constructible<RuleOfZero>::value << '\n';
    }

    std::cout << "  (f) 特殊成员函数的隐式生成（编译期查询 Buffer / LegacyBuffer）\n";
    std::cout << "    Buffer        可移动构造=" << std::is_move_constructible<Buffer>::value
              << " nothrow=" << std::is_nothrow_move_constructible<Buffer>::value << '\n';
    std::cout << "    LegacyBuffer  可移动构造=" << std::is_move_constructible<LegacyBuffer>::value
              << " <- 为 1 是因为退化到了拷贝构造，并非真的有移动\n";
    static_assert(!std::is_nothrow_move_constructible<LegacyBuffer>::value,
                  "LegacyBuffer 没有真正的移动构造");
}

}  // namespace demo9_practice

// ===========================================================================
int main()
{
    std::cout << "===== C++11 移动语义与右值引用 =====\n";
    std::cout << "编译标准：C++" << (__cplusplus == 201103L ? "11" : "其他") << "  (__cplusplus = "
              << __cplusplus << ")\n";

    demo1_copy_cost::run();
    demo2_value_category::run();
    demo3_rvalue_ref::run();
    demo4_move_ops::run();
    demo5_noexcept::run();
    demo6_std_move::run();
    demo7_forward::run();
    demo8_rvo::run();
    demo9_practice::run();

    std::cout << "\n===== 全部示例执行完毕 =====\n";
    return 0;
}
