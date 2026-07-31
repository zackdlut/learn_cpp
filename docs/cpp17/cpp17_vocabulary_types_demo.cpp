// C++17 词汇类型 配套示例：string_view / optional / variant / any
// 编译：g++ -std=c++17 -Wall -Wextra docs/cpp17/cpp17_vocabulary_types_demo.cpp -o /tmp/cpp17_vocabulary_types_demo
// 运行：/tmp/cpp17_vocabulary_types_demo

#include <any>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <map>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <typeinfo>
#include <utility>
#include <variant>
#include <vector>

// ---------------------------------------------------------------------------
// 全局分配计数器：用来实测「有没有真的少一次堆分配」
// ---------------------------------------------------------------------------
namespace alloc_tracker
{
std::size_t allocations = 0;
std::size_t bytes       = 0;

void reset()
{
    allocations = 0;
    bytes       = 0;
}
}  // namespace alloc_tracker

void* operator new(std::size_t size)
{
    ++alloc_tracker::allocations;
    alloc_tracker::bytes += size;
    if (void* ptr = std::malloc(size))
    {
        return ptr;
    }
    throw std::bad_alloc{};
}
void operator delete(void* ptr) noexcept { std::free(ptr); }
void operator delete(void* ptr, std::size_t) noexcept { std::free(ptr); }
void* operator new[](std::size_t size)
{
    ++alloc_tracker::allocations;
    alloc_tracker::bytes += size;
    if (void* ptr = std::malloc(size))
    {
        return ptr;
    }
    throw std::bad_alloc{};
}
void operator delete[](void* ptr) noexcept { std::free(ptr); }
void operator delete[](void* ptr, std::size_t) noexcept { std::free(ptr); }

namespace
{

void title(const char* text)
{
    std::cout << "\n--- " << text << " ---\n";
}

}  // namespace

// ===========================================================================
// 1. std::string_view
// ===========================================================================
namespace demo1_string_view
{

// 老写法：参数是 const std::string&
std::size_t count_vowels_old(const std::string& text)
{
    std::size_t n = 0;
    for (const char c : text)
    {
        if (c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u')
        {
            ++n;
        }
    }
    return n;
}

// 新写法：参数是 std::string_view
std::size_t count_vowels(std::string_view text)
{
    std::size_t n = 0;
    for (const char c : text)
    {
        if (c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u')
        {
            ++n;
        }
    }
    return n;
}

// 零拷贝的分词器：返回的都是原字符串上的视图
std::vector<std::string_view> split(std::string_view text, char delim)
{
    std::vector<std::string_view> parts;
    std::size_t                   start = 0;
    while (start <= text.size())
    {
        const std::size_t pos = text.find(delim, start);
        if (pos == std::string_view::npos)
        {
            parts.push_back(text.substr(start));
            break;
        }
        parts.push_back(text.substr(start, pos - start));
        start = pos + 1;
    }
    return parts;
}

// 去掉首尾空白：只动指针和长度，不碰内存
std::string_view trim(std::string_view text)
{
    while (!text.empty() && text.front() == ' ')
    {
        text.remove_prefix(1);
    }
    while (!text.empty() && text.back() == ' ')
    {
        text.remove_suffix(1);
    }
    return text;
}

void run()
{
    title("1. std::string_view");

    std::cout << "  sizeof(std::string_view) = " << sizeof(std::string_view)
              << " 字节（一个指针 + 一个长度），sizeof(std::string) = " << sizeof(std::string)
              << " 字节\n";

    // 用字符串字面量调用：老写法会构造一个临时 std::string
    const char* literal = "a very long literal that exceeds SSO buffer size";

    alloc_tracker::reset();
    const std::size_t v1 = count_vowels_old(literal);
    const std::size_t a1 = alloc_tracker::allocations;

    alloc_tracker::reset();
    const std::size_t v2 = count_vowels(literal);
    const std::size_t a2 = alloc_tracker::allocations;

    std::cout << "  用 const char* 调用：\n";
    std::cout << "    const std::string& 版本 -> 元音 " << v1 << " 个，堆分配 " << a1
              << " 次（构造了临时 string）\n";
    std::cout << "    string_view      版本 -> 元音 " << v2 << " 个，堆分配 " << a2 << " 次\n";

    // 取子串
    const std::string log = "2024-05-01T12:30:45 ERROR disk full on /dev/sda1";

    // 取一段超过 SSO 缓冲区（15 字节）的子串，否则 string 也不会分配，看不出差别
    alloc_tracker::reset();
    const std::string sub_copy = log.substr(20, 27);
    const std::size_t a3       = alloc_tracker::allocations;

    alloc_tracker::reset();
    const std::string_view sub_view = std::string_view{log}.substr(20, 27);
    const std::size_t      a4       = alloc_tracker::allocations;

    std::cout << "  取一段 27 字节的子串（超过 SSO 的 15 字节）：\n";
    std::cout << "    string::substr      -> \"" << sub_copy << "\"，堆分配 " << a3 << " 次\n";
    std::cout << "    string_view::substr -> \"" << sub_view << "\"，堆分配 " << a4
              << " 次（只是挪指针）\n";

    // 分词：整个过程零分配（除了装结果的 vector）
    alloc_tracker::reset();
    const auto        fields   = split("id,name,score,rank,city", ',');
    const std::size_t a5       = alloc_tracker::allocations;
    std::cout << "  分词 \"id,name,score,rank,city\" -> " << fields.size() << " 段，共 " << a5
              << " 次堆分配（只有装结果的 vector 分配了，每段子串都是零拷贝）：";
    for (const auto& f : fields)
    {
        std::cout << '[' << f << ']';
    }
    std::cout << '\n';

    std::cout << "  trim(\"   hello   \") = [" << trim("   hello   ")
              << "]   (remove_prefix / remove_suffix 只改指针和长度)\n";

    // 陷阱一：悬垂
    std::cout << "  陷阱一：悬垂视图\n";
    std::cout << "    std::string_view bad = std::string{\"temp\"};  // 临时 string 立刻销毁\n";
    std::cout << "    std::string_view bad = obj.name() + \"!\";     // 同理，右边是临时对象\n";
    std::cout << "    规则：string_view 只适合做「函数参数」和「短命的局部变量」，"
                 "不要做类成员或返回值\n";

    // 陷阱二：不保证以 '\0' 结尾
    const std::string_view prefix = std::string_view{log}.substr(0, 10);
    std::cout << "  陷阱二：不保证以 '\\0' 结尾\n";
    std::cout << "    prefix = [" << prefix << "] , prefix.data() 指向的是原串中间，"
                 "后面还有内容\n";
    std::cout << "    直接把 prefix.data() 传给 printf(\"%s\") 或 fopen 会读过头，"
                 "必须先 std::string{prefix}\n";
    std::cout << "    实测：std::string{prefix}.c_str() = " << std::string{prefix}.c_str() << '\n';

    std::cout << "  陷阱三：string_view 没有 c_str()，也不能修改所指内容\n";
    std::cout << "  典型场景：只读的字符串参数、解析器、分词、配置项查找\n";
}

}  // namespace demo1_string_view

// ===========================================================================
// 2. std::optional
// ===========================================================================
namespace demo2_optional
{

// 老写法一：返回特殊值——调用者可能忘了检查，而且 -1 也可能是合法结果
int find_index_old(const std::vector<int>& data, int target)
{
    for (std::size_t i = 0; i < data.size(); ++i)
    {
        if (data[i] == target)
        {
            return static_cast<int>(i);
        }
    }
    return -1;
}

// 老写法二：bool 返回 + 输出参数——调用者要先声明变量，无法用于 const
bool find_index_out(const std::vector<int>& data, int target, std::size_t& out)
{
    for (std::size_t i = 0; i < data.size(); ++i)
    {
        if (data[i] == target)
        {
            out = i;
            return true;
        }
    }
    return false;
}

// C++17：意图写在类型里
std::optional<std::size_t> find_index(const std::vector<int>& data, int target)
{
    for (std::size_t i = 0; i < data.size(); ++i)
    {
        if (data[i] == target)
        {
            return i;
        }
    }
    return std::nullopt;
}

std::optional<int> parse_port(std::string_view text)
{
    if (text.empty())
    {
        return std::nullopt;
    }
    int value = 0;
    for (const char c : text)
    {
        if (c < '0' || c > '9')
        {
            return std::nullopt;
        }
        value = value * 10 + (c - '0');
    }
    if (value < 1 || value > 65535)
    {
        return std::nullopt;
    }
    return value;
}

struct Connection
{
    std::string host;
    int         port;
    Connection(std::string h, int p) : host(std::move(h)), port(p)
    {
        std::cout << "    Connection 构造: " << host << ':' << port << '\n';
    }
};

void run()
{
    title("2. std::optional");

    const std::vector<int> data{10, 20, 30, 40};

    std::cout << "  sizeof(std::optional<int>) = " << sizeof(std::optional<int>)
              << " 字节 = sizeof(int) + 一个 bool 标志 + 对齐填充（无堆分配）\n";

    // 三种写法对比
    std::cout << "  老写法一（返回 -1）: find_index_old(data, 99) = " << find_index_old(data, 99)
              << "   <- 调用者可能忘了判断，而且 -1 有时是合法值\n";
    std::size_t out = 0;
    std::cout << "  老写法二（bool + 出参）: 返回 " << std::boolalpha
              << find_index_out(data, 99, out) << std::noboolalpha
              << "   <- 变量要提前声明，不能是 const\n";

    // C++17 写法，配合带初始值的 if
    if (const auto idx = find_index(data, 30); idx.has_value())
    {
        std::cout << "  find_index(data, 30) -> 找到，下标 " << *idx << '\n';
    }
    if (const auto idx = find_index(data, 99); !idx)
    {
        std::cout << "  find_index(data, 99) -> 没找到（optional 为空，转 bool 为 false）\n";
    }

    // 取值的四种方式
    const std::optional<int> port = parse_port("8080");
    const std::optional<int> bad  = parse_port("abc");

    std::cout << "  取值方式：\n";
    std::cout << "    *port                    = " << *port << "        （不检查，空则 UB）\n";
    std::cout << "    port.value()             = " << port.value()
              << "        （空则抛 std::bad_optional_access）\n";
    std::cout << "    bad.value_or(80)         = " << bad.value_or(80)
              << "          （空则用默认值，最常用）\n";
    std::cout << "    port.has_value()         = " << std::boolalpha << port.has_value()
              << std::noboolalpha << "      （或者直接 if (port)）\n";

    try
    {
        (void)bad.value();
    }
    catch (const std::bad_optional_access& e)
    {
        std::cout << "    bad.value() 抛出异常: " << e.what() << '\n';
    }

    // 就地构造：避免先构造再拷贝
    std::cout << "  emplace 就地构造（不产生临时对象）：\n";
    std::optional<Connection> conn;
    std::cout << "    构造前 conn.has_value() = " << std::boolalpha << conn.has_value() << '\n';
    conn.emplace("db.internal", 5432);
    std::cout << "    emplace 后 conn->host = " << conn->host << ':' << conn->port << '\n';
    conn.reset();
    std::cout << "    reset() 后 conn.has_value() = " << conn.has_value() << std::noboolalpha
              << '\n';

    // 延迟初始化：optional 是「不可默认构造的成员」的标准解法
    std::cout << "  延迟初始化: Connection 没有默认构造函数，"
                 "但 optional<Connection> 可以先空着，之后再 emplace\n";

    // 常见陷阱
    std::cout << "  陷阱：\n";
    std::cout << "    optional<bool> 有三态（空 / true / false），if (opt) 判的是「有没有值」"
                 "而不是值本身\n";
    std::cout << "    不支持 optional<T&>（引用），要存引用得用 optional<reference_wrapper<T>> "
                 "或指针\n";
    std::cout << "    optional 不做堆分配，所以 optional<大对象> 本身就很大\n";
    std::cout << "    C++17 没有 and_then / transform（那是 C++23），链式处理要自己写\n";

    std::cout << "  典型场景：可能失败的查找、可选的配置项、延迟初始化的成员、"
                 "解析函数的返回值\n";
}

}  // namespace demo2_optional

// ===========================================================================
// 3. std::variant
// ===========================================================================
namespace demo3_variant
{

// overloaded 惯用法：把若干 lambda 合成一个「多重载的函数对象」
// 这一行同时用到了 C++17 的两个特性：using 包展开 + 类模板参数推导
template <typename... Ts>
struct overloaded : Ts...
{
    using Ts::operator()...;
};
template <typename... Ts>
overloaded(Ts...) -> overloaded<Ts...>;

// 场景：一个 JSON 值就是「几种类型之一」
using JsonValue = std::variant<std::nullptr_t, bool, double, std::string>;

std::string describe(const JsonValue& value)
{
    return std::visit(overloaded{
                          [](std::nullptr_t) { return std::string{"null"}; },
                          [](bool b) { return std::string{b ? "bool:true" : "bool:false"}; },
                          [](double d) { return "number:" + std::to_string(d); },
                          [](const std::string& s) { return "string:" + s; },
                      },
                      value);
}

// 场景：用 variant 表达「成功或失败」，比异常轻，比错误码类型安全
struct ParseError
{
    std::string message;
    std::size_t position;
};
using ParseResult = std::variant<int, ParseError>;

ParseResult parse_int(std::string_view text)
{
    if (text.empty())
    {
        return ParseError{"输入为空", 0};
    }
    int value = 0;
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        if (text[i] < '0' || text[i] > '9')
        {
            return ParseError{"非法字符", i};
        }
        value = value * 10 + (text[i] - '0');
    }
    return value;
}

// 场景：状态机。每个状态可以带自己的数据，且不需要堆分配
struct Idle
{
};
struct Connecting
{
    int attempt;
};
struct Connected
{
    std::string session_id;
};
struct Failed
{
    std::string reason;
};
using State = std::variant<Idle, Connecting, Connected, Failed>;

std::string state_name(const State& s)
{
    return std::visit(overloaded{
                          [](const Idle&) { return std::string{"空闲"}; },
                          [](const Connecting& c) { return "连接中(第 " + std::to_string(c.attempt) + " 次)"; },
                          [](const Connected& c) { return "已连接(" + c.session_id + ")"; },
                          [](const Failed& f) { return "失败(" + f.reason + ")"; },
                      },
                      s);
}

void run()
{
    title("3. std::variant");

    std::cout << "  sizeof(variant<char,int,double>) = "
              << sizeof(std::variant<char, int, double>)
              << " 字节 = 最大成员 + 一个下标标签（无堆分配）\n";

    // 三种取值方式
    std::variant<int, std::string> v = 42;
    std::cout << "  v = 42 后 v.index() = " << v.index() << "（第 0 个候选类型）\n";
    std::cout << "    std::holds_alternative<int>(v) = " << std::boolalpha
              << std::holds_alternative<int>(v) << std::noboolalpha << '\n';
    std::cout << "    std::get<int>(v) = " << std::get<int>(v) << "（类型不符会抛异常）\n";
    if (const int* p = std::get_if<int>(&v))
    {
        std::cout << "    std::get_if<int>(&v) 返回非空指针，值 = " << *p << "（不抛异常）\n";
    }

    v = std::string{"现在装的是字符串"};
    std::cout << "  赋值切换类型后 v.index() = " << v.index() << " , 值 = "
              << std::get<std::string>(v) << '\n';

    try
    {
        (void)std::get<int>(v);
    }
    catch (const std::bad_variant_access& e)
    {
        std::cout << "    此时 std::get<int>(v) 抛出: " << e.what() << '\n';
    }

    // std::visit + overloaded 惯用法
    std::cout << "  std::visit + overloaded 惯用法（穷尽处理所有候选类型）：\n";
    const JsonValue values[] = {nullptr, true, 3.14, std::string{"hello"}};
    for (const auto& jv : values)
    {
        std::cout << "    " << describe(jv) << '\n';
    }
    std::cout << "    好处：漏写任何一个候选类型，编译期就报错（不像 switch 漏 case 那样静默）\n";

    // 错误处理
    std::cout << "  用 variant 表达「成功或失败」：\n";
    for (const std::string_view input : {"1234", "12a4", ""})
    {
        const ParseResult result = parse_int(input);
        std::visit(overloaded{
                       [input](int value) {
                           std::cout << "    parse_int(\"" << input << "\") -> 成功: " << value
                                     << '\n';
                       },
                       [input](const ParseError& err) {
                           std::cout << "    parse_int(\"" << input << "\") -> 失败: "
                                     << err.message << " @ " << err.position << '\n';
                       },
                   },
                   result);
    }

    // 状态机
    std::cout << "  状态机（每个状态带自己的数据，全部在栈上）：\n";
    State machine = Idle{};
    std::cout << "    " << state_name(machine) << '\n';
    machine = Connecting{2};
    std::cout << "    " << state_name(machine) << '\n';
    machine = Connected{"sess-8f3a"};
    std::cout << "    " << state_name(machine) << '\n';
    machine = Failed{"超时"};
    std::cout << "    " << state_name(machine) << '\n';

    // 与继承 + 虚函数的对比
    std::cout << "  与「基类指针 + 虚函数」的对比：\n";
    std::cout << "    variant  : 候选类型封闭（编译期已知），无堆分配，可值语义拷贝，"
                 "漏处理会编译报错\n";
    std::cout << "    虚函数   : 候选类型开放（可后续扩展），需要堆分配 + 指针，"
                 "加新操作要改所有类\n";
    std::cout << "    选择依据：类型集合固定就用 variant，需要第三方扩展就用虚函数\n";

    // 陷阱
    std::cout << "  陷阱：\n";
    std::cout << "    variant<int, bool> v = \"hi\";  // 曾经会诡异地选中 bool（指针转 bool），"
                 "C++17 后期的缺陷报告已修正\n";
    std::cout << "    重复的候选类型（variant<int,int>）只能用下标 std::get<0> 访问\n";
    std::cout << "    候选类型的构造函数抛异常时，variant 可能进入 valueless_by_exception 状态\n";
    std::cout << "    当前 machine.valueless_by_exception() = " << std::boolalpha
              << machine.valueless_by_exception() << std::noboolalpha << '\n';
}

}  // namespace demo3_variant

// ===========================================================================
// 4. std::any
// ===========================================================================
namespace demo4_any
{

struct Big
{
    double payload[16]{};
};

void run()
{
    title("4. std::any");

    std::cout << "  sizeof(std::any) = " << sizeof(std::any)
              << " 字节。小对象可能存在内部缓冲区（SBO），大对象走堆分配\n";

    // 小对象 vs 大对象的分配情况——实测
    alloc_tracker::reset();
    {
        const std::any small = 42;
        (void)small;
    }
    const std::size_t a_small = alloc_tracker::allocations;

    alloc_tracker::reset();
    {
        const std::any big = Big{};
        (void)big;
    }
    const std::size_t a_big = alloc_tracker::allocations;

    std::cout << "  std::any small = 42;      -> 堆分配 " << a_small << " 次（走了 SBO）\n";
    std::cout << "  std::any big = Big{};     -> 堆分配 " << a_big << " 次（"
              << sizeof(Big) << " 字节装不下，只能上堆）\n";
    std::cout << "  注意：SBO 是实现细节，标准只保证「足够小且可平凡拷贝的类型」尽量不分配\n";

    // 基本用法
    std::any value = 42;
    std::cout << "  value = 42 , type().name() = " << value.type().name() << '\n';
    std::cout << "    std::any_cast<int>(value) = " << std::any_cast<int>(value) << '\n';

    value = std::string{"改存字符串"};
    std::cout << "  重新赋值后 type() == typeid(std::string) 为 " << std::boolalpha
              << (value.type() == typeid(std::string)) << std::noboolalpha << " , 值 = "
              << std::any_cast<const std::string&>(value) << '\n';

    // 三种 any_cast
    std::cout << "  三种 any_cast：\n";
    std::cout << "    any_cast<T>(a)   -> 返回副本，类型不符抛 std::bad_any_cast\n";
    std::cout << "    any_cast<T&>(a)  -> 返回引用，避免拷贝\n";
    std::cout << "    any_cast<T*>(&a) -> 返回指针，类型不符返回 nullptr（不抛异常）\n";

    if (const std::string* p = std::any_cast<std::string>(&value))
    {
        std::cout << "    指针形式取值成功: " << *p << '\n';
    }
    if (std::any_cast<int>(&value) == nullptr)
    {
        std::cout << "    以错误类型取值返回 nullptr（不抛异常）\n";
    }
    try
    {
        (void)std::any_cast<int>(value);
    }
    catch (const std::bad_any_cast& e)
    {
        std::cout << "    值形式取错类型抛出: " << e.what() << '\n';
    }

    value.reset();
    std::cout << "  reset() 后 has_value() = " << std::boolalpha << value.has_value()
              << std::noboolalpha << '\n';

    // 场景：异构的配置表
    std::cout << "  典型场景——异构配置表：\n";
    std::map<std::string, std::any> config;
    config["host"]    = std::string{"127.0.0.1"};
    config["port"]    = 8080;
    config["debug"]   = true;
    config["timeout"] = 2.5;

    for (const auto& [key, raw] : config)
    {
        std::cout << "    " << key << " = ";
        if (const auto* s = std::any_cast<std::string>(&raw))
        {
            std::cout << *s << " (string)";
        }
        else if (const auto* i = std::any_cast<int>(&raw))
        {
            std::cout << *i << " (int)";
        }
        else if (const auto* b = std::any_cast<bool>(&raw))
        {
            std::cout << std::boolalpha << *b << std::noboolalpha << " (bool)";
        }
        else if (const auto* d = std::any_cast<double>(&raw))
        {
            std::cout << *d << " (double)";
        }
        std::cout << '\n';
    }

    // 与 void* 和 variant 的对比
    std::cout << "  三者的区别：\n";
    std::cout << "    void*   : 不记类型，取错类型是未定义行为，还要自己管生命周期\n";
    std::cout << "    variant : 候选类型「封闭」，编译期已知，无堆分配，visit 可穷尽检查\n";
    std::cout << "    any     : 候选类型「开放」，任意类型都能装，代价是每次取值都要猜类型\n";
    std::cout << "  建议：能用 variant 就别用 any。any 的取值端只能一个个 if 试，"
                 "既啰嗦又容易漏\n";
    std::cout << "  真正适合 any 的场合：插件系统、脚本绑定、"
                 "框架里传递「框架自己不理解」的用户数据\n";
}

}  // namespace demo4_any

int main()
{
    std::cout << "===== C++17 词汇类型 =====\n";
    demo1_string_view::run();
    demo2_optional::run();
    demo3_variant::run();
    demo4_any::run();
    std::cout << "\n全部示例结束。\n";
    return 0;
}
