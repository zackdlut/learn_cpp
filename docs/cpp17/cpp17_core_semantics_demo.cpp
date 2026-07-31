// C++17 核心语义变化 配套示例
// 编译：g++ -std=c++17 -Wall -Wextra docs/cpp17/cpp17_core_semantics_demo.cpp -o /tmp/cpp17_core_semantics_demo
// 运行：/tmp/cpp17_core_semantics_demo

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <iomanip>
#include <iostream>
#include <memory>
#include <new>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

namespace
{

void title(const char* text)
{
    std::cout << "\n--- " << text << " ---\n";
}

}  // namespace

// ===========================================================================
// 1. 保证拷贝省略
// ===========================================================================
namespace demo1_copy_elision
{

// 一个既不能拷贝也不能移动的类型
class Immovable
{
public:
    explicit Immovable(int value) : value_(value) {}
    Immovable(const Immovable&)            = delete;
    Immovable(Immovable&&)                 = delete;
    Immovable& operator=(const Immovable&) = delete;
    Immovable& operator=(Immovable&&)      = delete;

    int value() const { return value_; }

private:
    int value_;
};

// C++17：可以直接返回一个不可移动的类型。
// C++14 下这里会编译失败：use of deleted function 'Immovable::Immovable(Immovable&&)'
Immovable make_immovable(int value)
{
    return Immovable{value};   // 返回的是 prvalue，不会有任何拷贝/移动
}

// 计数器，用来数真实发生的构造次数
struct Counters
{
    int ctor = 0;
    int copy = 0;
    int move = 0;
    void reset() { ctor = copy = move = 0; }
};
Counters g_counters;

struct Tracked
{
    int value;

    explicit Tracked(int v = 0) : value(v) { ++g_counters.ctor; }
    Tracked(const Tracked& other) : value(other.value) { ++g_counters.copy; }
    Tracked(Tracked&& other) noexcept : value(other.value) { ++g_counters.move; }
    Tracked& operator=(const Tracked&) = default;
    Tracked& operator=(Tracked&&)      = default;
    ~Tracked()                         = default;
};

Tracked make_prvalue()
{
    return Tracked{7};   // 返回纯右值：C++17 保证零拷贝零移动
}

Tracked make_named()
{
    Tracked local{8};
    return local;   // 具名返回值：NRVO 仍然只是「允许的优化」，不是保证
}

void take_by_value(Tracked t)
{
    (void)t;
}

void run()
{
    title("1. 保证拷贝省略");

    // 返回不可移动的类型
    const Immovable im = make_immovable(42);
    std::cout << "  从工厂函数返回不可拷贝、不可移动的类型: value = " << im.value() << '\n';
    std::cout << "    C++14 下同样代码报错: use of deleted function "
                 "'Immovable::Immovable(Immovable&&)'\n";

    // 层层包裹的 prvalue 也只构造一次
    g_counters.reset();
    const Tracked nested = Tracked(Tracked(Tracked{99}));
    std::cout << "  Tracked(Tracked(Tracked{99})) 构造 " << g_counters.ctor << " 次，拷贝 "
              << g_counters.copy << " 次，移动 " << g_counters.move
              << " 次   (层层包裹只物化一次)  value = " << nested.value << '\n';

    // 数一数构造次数
    g_counters.reset();
    const Tracked a = make_prvalue();
    std::cout << "  Tracked a = make_prvalue();  构造 " << g_counters.ctor << " 次，拷贝 "
              << g_counters.copy << " 次，移动 " << g_counters.move
              << " 次   (C++17 标准保证)  value = " << a.value << '\n';

    g_counters.reset();
    const Tracked b = make_named();
    std::cout << "  Tracked b = make_named();    构造 " << g_counters.ctor << " 次，拷贝 "
              << g_counters.copy << " 次，移动 " << g_counters.move
              << " 次   (NRVO，编译器优化而非保证)  value = " << b.value << '\n';

    // prvalue 直接传参也不产生临时对象
    g_counters.reset();
    take_by_value(Tracked{1});
    std::cout << "  take_by_value(Tracked{1});   构造 " << g_counters.ctor << " 次，拷贝 "
              << g_counters.copy << " 次，移动 " << g_counters.move << " 次\n";

    // 对比：从左值传参，一定会拷贝
    g_counters.reset();
    const Tracked src{2};
    take_by_value(src);
    std::cout << "  take_by_value(src);          构造 " << g_counters.ctor << " 次，拷贝 "
              << g_counters.copy << " 次，移动 " << g_counters.move
              << " 次   (左值传参，拷贝无法省略)\n";

    // 实际收益：容器里放不可移动的类型
    std::cout << "  实际收益：std::mutex、std::atomic 这类不可移动的类型现在能从工厂函数返回\n";
}

}  // namespace demo1_copy_elision

// ===========================================================================
// 2. 严格指定的求值顺序
// ===========================================================================
namespace demo2_evaluation_order
{

int         g_step = 0;
std::string g_trace;

int mark(const char* who)
{
    ++g_step;
    g_trace += who;
    g_trace += std::to_string(g_step);
    g_trace += ' ';
    return g_step;
}

void reset()
{
    g_step = 0;
    g_trace.clear();
}

void two_args(int, int) {}

struct Sink
{
    Sink& operator<<(int) { return *this; }
};

struct Widget
{
    Widget& append(const char* text)
    {
        log += text;
        log += '(';
        log += std::to_string(mark("call"));
        log += ") ";
        return *this;
    }
    std::string log;
};

void run()
{
    title("2. 严格指定的求值顺序");

    // 已被 C++17 规定：a << b 里 a 先于 b
    reset();
    {
        Sink s;
        s << mark("left") << mark("right");
    }
    std::cout << "  s << a << b       : " << g_trace << "  (C++17 保证左先于右)\n";

    // 已被 C++17 规定：a[b] 里 a 先于 b；a.b、a->b 同理
    reset();
    {
        std::vector<int> v(4, 0);
        v[static_cast<std::size_t>(mark("obj") - 1)] = mark("index");
    }
    std::cout << "  v[i] = expr       : " << g_trace
              << "  (赋值是右先于左，所以 index 反而先算)\n";

    // 赋值：右操作数先于左操作数——这是 C++17 里最反直觉的一条
    {
        int arr[4] = {-1, -1, -1, -1};
        int i      = 0;
// GCC 对这类写法仍然保守地报 -Wsequence-point（该警告的判据比 C++17 的规则旧），
// 这里压住警告以保持示例零警告；在 C++17 里这个表达式是有定义的。
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsequence-point"
        arr[i] = i++;
#pragma GCC diagnostic pop
        std::cout << "  arr[i] = i++      : i = " << i << " , arr = [" << arr[0] << ' ' << arr[1]
                  << ' ' << arr[2] << ' ' << arr[3] << "]\n";
        std::cout << "                      写入的是 arr[1]，证明右边的 i++ 先求值"
                     "（C++14 里这是未定义行为）\n";
    }

    // 链式成员调用：C++17 保证从左到右
    reset();
    {
        Widget w;
        w.append("a").append("b").append("c");
        std::cout << "  链式调用 a.f().f(): " << w.log << " (C++17 保证从左到右)\n";
    }

    // 仍然「不确定顺序」：函数实参之间
    reset();
    two_args(mark("arg1"), mark("arg2"));
    std::cout << "  two_args(a(), b()): " << g_trace
              << "  <- 顺序仍未指定！g++ 这里是从右往左\n";
    std::cout << "                      但 C++17 保证两个实参的求值「不交错」，"
                 "这一点很关键\n";

    // 「不交错」带来的实际好处：这个经典的资源泄漏被堵上了
    std::cout << "  经典泄漏场景 f(std::unique_ptr<T>(new T), may_throw()):\n";
    std::cout << "    C++14: 可能先 new T，再调 may_throw() 抛异常，"
                 "此时 unique_ptr 还没接管 -> 泄漏\n";
    std::cout << "    C++17: 实参求值不交错，new T 与 unique_ptr 构造之间"
                 "不会插进别的实参 -> 不泄漏\n";
    std::cout << "    （仍然推荐用 std::make_unique，它在 C++14 下也安全）\n";
}

}  // namespace demo2_evaluation_order

// ===========================================================================
// 3. 超对齐类型的动态分配
// ===========================================================================
namespace demo3_aligned_new
{

// 超对齐类型：对齐要求大于 __STDCPP_DEFAULT_NEW_ALIGNMENT__
struct alignas(64) CacheLine
{
    std::int64_t counter = 0;
    char         padding[56]{};
};

struct alignas(32) Vec8f
{
    float data[8]{};
};

// 也可以自己接管对齐版本的 operator new
struct Traced
{
    alignas(128) char storage[128];

    static void* operator new(std::size_t size, std::align_val_t align)
    {
        std::cout << "    自定义 operator new(size=" << size << ", align="
                  << static_cast<std::size_t>(align) << ") 被调用\n";
        return ::operator new(size, align);
    }
    static void operator delete(void* ptr, std::align_val_t align)
    {
        std::cout << "    自定义 operator delete(ptr, align="
                  << static_cast<std::size_t>(align) << ") 被调用\n";
        ::operator delete(ptr, align);
    }
};

std::size_t misalignment(const void* ptr, std::size_t alignment)
{
    return reinterpret_cast<std::uintptr_t>(ptr) % alignment;
}

void run()
{
    title("3. 超对齐类型的动态分配");

    std::cout << "  __STDCPP_DEFAULT_NEW_ALIGNMENT__ = " << __STDCPP_DEFAULT_NEW_ALIGNMENT__
              << " 字节   (超过这个值就叫「超对齐」)\n";
    std::cout << "  alignof(std::max_align_t) = " << alignof(std::max_align_t) << '\n';

    for (int i = 0; i < 3; ++i)
    {
        auto* p = new CacheLine;
        std::cout << "  new CacheLine (alignas 64) -> 地址 % 64 = " << misalignment(p, 64)
                  << (misalignment(p, 64) == 0 ? "  对齐" : "  未对齐!") << '\n';
        delete p;
    }

    auto* vec = new Vec8f;
    std::cout << "  new Vec8f (alignas 32)     -> 地址 % 32 = " << misalignment(vec, 32) << '\n';
    delete vec;

    auto* arr = new CacheLine[4];
    std::cout << "  new CacheLine[4]           -> 地址 % 64 = " << misalignment(arr, 64)
              << "   (数组形式同样受保护)\n";
    delete[] arr;

    std::cout << "  自定义对齐版 operator new / delete：\n";
    delete new Traced;

    std::cout << "  同样的代码用 -std=c++14 编译，g++ 13.3 会给出：\n";
    std::cout << "    warning: 'new' of type 'CacheLine' with extended alignment 64 "
                 "[-Waligned-new=]\n";
    std::cout << "    note: uses 'void* operator new(std::size_t)', "
                 "which does not have an alignment parameter\n";
    std::cout << "  实测 C++14 下 new CacheLine 返回的地址 % 64 = 48，是真的没对齐\n";
    std::cout << "  典型场景：SIMD 向量（16/32/64 字节）、避免伪共享的 cache line 对齐、"
                 "DMA 缓冲区\n";
}

}  // namespace demo3_aligned_new

// ===========================================================================
// 4. std::byte
// ===========================================================================
namespace demo4_byte
{

std::string to_hex(std::byte b)
{
    std::ostringstream oss;
    oss << "0x" << std::hex << std::uppercase << std::setw(2) << std::setfill('0')
        << std::to_integer<int>(b);
    return oss.str();
}

// 用 std::byte 描述一段二进制协议头，意图比 char* 清楚得多
struct PacketHeader
{
    std::byte version;
    std::byte flags;
    std::byte length_hi;
    std::byte length_lo;
};

std::uint16_t decode_length(const PacketHeader& h)
{
    return static_cast<std::uint16_t>((std::to_integer<std::uint16_t>(h.length_hi) << 8) |
                                      std::to_integer<std::uint16_t>(h.length_lo));
}

void run()
{
    title("4. std::byte");

    std::cout << "  sizeof(std::byte) = " << sizeof(std::byte) << " , 底层类型是 unsigned char\n";
    std::cout << "  它既不是整数也不是字符：+ - * / 全都不支持，只支持位运算\n";

    std::byte b{0b0011'1100};
    std::cout << "  std::byte b{0b0011'1100} = " << to_hex(b) << '\n';

    b <<= 1;
    std::cout << "  b <<= 1                  -> " << to_hex(b) << '\n';
    b |= std::byte{0x01};
    std::cout << "  b |= std::byte{0x01}     -> " << to_hex(b) << '\n';
    b &= std::byte{0xF0};
    std::cout << "  b &= std::byte{0xF0}     -> " << to_hex(b) << '\n';
    std::cout << "  ~b                       -> " << to_hex(~b) << '\n';

    std::cout << "  取出数值必须显式调用 std::to_integer<T>(b) = " << std::to_integer<int>(b)
              << '\n';
    std::cout << "  构造必须用 {} 直接初始化（std::byte b = 0x3F; 是编译错误）\n";

    const PacketHeader header{std::byte{0x01}, std::byte{0b1000'0000}, std::byte{0x01},
                              std::byte{0x2C}};
    std::cout << "  协议头示例: version=" << to_hex(header.version)
              << " flags=" << to_hex(header.flags) << " length=" << decode_length(header) << '\n';

    // 和 char / unsigned char 的对比
    std::cout << "  为什么不用 char？\n";
    std::cout << "    char 的符号性由实现决定，>> 右移可能做符号扩展，是经典 bug 来源\n";
    std::cout << "    char 会被 std::cout 当成字符打印，调试时看到的是乱码\n";
    std::cout << "    unsigned char 能用，但类型上和「字符」混在一起，看不出意图\n";

    const char signed_char_demo = static_cast<char>(0x80);
    std::cout << "    例: (char)0x80 提升为 int 后 = " << static_cast<int>(signed_char_demo)
              << "（本平台 char 有符号），而 std::to_integer<int>(std::byte{0x80}) = "
              << std::to_integer<int>(std::byte{0x80}) << '\n';

    std::cout << "  典型场景：二进制协议解析、序列化缓冲区、内存池、加密数据\n";
}

}  // namespace demo4_byte

// ===========================================================================
// 5. 用底层类型的值初始化 enum
// ===========================================================================
namespace demo5_enum_init
{

// 一个「不透明的强类型 ID」：没有任何枚举项，只借用 enum class 的类型隔离
enum class UserId : std::uint64_t
{
};
enum class OrderId : std::uint64_t
{
};

enum class Permission : std::uint8_t
{
    None  = 0,
    Read  = 1,
    Write = 2
};

void process_user(UserId id)
{
    std::cout << "    处理用户 " << static_cast<std::uint64_t>(id) << '\n';
}

void run()
{
    title("5. 用底层类型的值初始化 enum");

    // C++17：带固定底层类型的 enum 可以用「直接列表初始化」从底层类型的值构造
    const UserId  user{1001};
    const OrderId order{2002};
    std::cout << "  UserId user{1001} 直接初始化成功，值 = "
              << static_cast<std::uint64_t>(user) << '\n';
    std::cout << "  OrderId order{2002}，值 = " << static_cast<std::uint64_t>(order) << '\n';

    process_user(user);
    std::cout << "  process_user(order) 编译失败——两个 ID 类型互不兼容，这正是我们要的\n";

    // 仍然禁止的写法
    std::cout << "  仍然禁止：\n";
    std::cout << "    UserId u = 1001;    // error: 不能隐式转换（只允许 {} 直接初始化）\n";
    std::cout << "    UserId u = {1001};  // error: 拷贝列表初始化也不行\n";
    std::cout << "    UserId u{-1};       // error: narrowing，底层类型无符号\n";

    // 已有枚举项的 enum 同样适用，可以构造「不在枚举项列表里」的值
    const auto combined = static_cast<Permission>(
        static_cast<std::uint8_t>(Permission::Read) | static_cast<std::uint8_t>(Permission::Write));
    const Permission direct{3};
    std::cout << "  位标志枚举: Read|Write = " << static_cast<int>(combined)
              << " , 也可以直接写 Permission{3} = " << static_cast<int>(direct) << '\n';

    static_assert(std::is_same_v<std::underlying_type_t<UserId>, std::uint64_t>, "底层类型");
    std::cout << "  典型场景：不透明的强类型 ID、位标志集合、句柄封装\n";
}

}  // namespace demo5_enum_init

// ===========================================================================
// 6. 新的字面量与 noexcept 进入类型系统
// ===========================================================================
namespace demo6_literals
{

void plain_function() {}
void safe_function() noexcept {}

std::string kind(void (*)())
{
    return "普通函数指针";
}
std::string kind(void (*)() noexcept)
{
    return "noexcept 函数指针";
}

void run()
{
    title("6. 新的字面量与 noexcept 进入类型系统");

    // UTF-8 字符字面量（C++11 只有 u8"字符串"，C++17 补上了 u8'字符'）
    const auto u8_char = u8'A';
    static_assert(std::is_same_v<decltype(u8_char), const char>,
                  "C++17 里 u8'x' 的类型是 char（C++20 改成 char8_t）");
    std::cout << "  u8'A' 的类型在 C++17 里是 char，值 = " << static_cast<int>(u8_char) << '\n';
    std::cout << "  只能写基本字符集里的单个字符：u8'中' 是编译错误（编码超过一个 UTF-8 码元）\n";
    std::cout << "  C++11 就有的 u8\"...\" 字符串仍可用: " << reinterpret_cast<const char*>(u8"中文 UTF-8")
              << '\n';

    // 十六进制浮点字面量：尾数用十六进制，p 后面是「2 的指数」
    constexpr double h1 = 0x1.8p3;    // 1.5 × 2^3 = 12
    constexpr double h2 = 0x1p-4;     // 1 × 2^-4 = 0.0625
    constexpr double h3 = 0x1.921fb54442d18p+1;   // 圆周率的精确位模式
    static_assert(h1 == 12.0, "0x1.8p3 == 12");
    static_assert(h2 == 0.0625, "0x1p-4 == 0.0625");

    std::cout << "  0x1.8p3  = " << h1 << "        (尾数 1.8(hex)=1.5，乘以 2^3)\n";
    std::cout << "  0x1p-4   = " << h2 << "    (1 乘以 2^-4)\n";
    std::cout << "  0x1.921fb54442d18p+1 = " << std::setprecision(17) << h3
              << std::setprecision(6) << "  (double 能表示的最接近 π 的值)\n";

    std::cout << "  反向打印用 std::hexfloat: " << std::hexfloat << 12.0 << " 和 "
              << 0.0625 << std::defaultfloat << '\n';
    std::cout << "  好处：十进制写浮点会经历一次舍入，十六进制字面量是位模式的精确表示，\n";
    std::cout << "        写单元测试的边界值、复现浮点 bug 时非常有用\n";

    // noexcept 进入类型系统
    static_assert(!std::is_same_v<decltype(&plain_function), decltype(&safe_function)>,
                  "C++17 起两者是不同类型");
    std::cout << "  noexcept 进入类型系统：\n";
    std::cout << "    decltype(&plain_function) 与 decltype(&safe_function) 是不同类型\n";
    std::cout << "    kind(&plain_function) -> " << kind(&plain_function) << '\n';
    std::cout << "    kind(&safe_function)  -> " << kind(&safe_function) << '\n';

    void (*to_plain)() = &safe_function;   // noexcept -> 非 noexcept：允许
    to_plain();
    std::cout << "    noexcept 函数指针可以隐式转成普通函数指针（安全方向）\n";
    std::cout << "    反过来不行：void (*p)() noexcept = &plain_function; 是编译错误\n";
    std::cout << "    影响：模板里对函数指针类型做特化时，要多考虑一份 noexcept 版本\n";
}

}  // namespace demo6_literals

int main()
{
    std::cout << "===== C++17 核心语义变化 =====\n";
    demo1_copy_elision::run();
    demo2_evaluation_order::run();
    demo3_aligned_new::run();
    demo4_byte::run();
    demo5_enum_init::run();
    demo6_literals::run();
    std::cout << "\n全部示例结束。\n";
    return 0;
}
