// C++11 标准库新设施 配套示例
// 编译：g++ -std=c++11 -Wall -Wextra cpp11_stdlib_demo.cpp -o /tmp/cpp11_stdlib_demo
// 运行：/tmp/cpp11_stdlib_demo
//
// 说明：
//   1. 全文只用 C++11 特性，不使用 make_unique / string_view / optional /
//      chrono 字面量 / 结构化绑定 / 泛型 lambda 等 C++14 及以后的语法。
//   2. 随机数部分全部使用固定种子，保证每次运行输出一致，便于与文档核对。

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <forward_list>
#include <functional>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <list>
#include <map>
#include <memory>
#include <new>
#include <numeric>
#include <random>
#include <regex>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

// ===========================================================================
// 全局分配计数器：替换 operator new / delete，用来实测「分配了几次」
// ---------------------------------------------------------------------------
// 只有把 g_enabled 打开时才统计，避免把 iostream 自己的分配算进来。
// 替换全局 operator new 必须同时替换对应的 operator delete，否则行为未定义。
// ===========================================================================
namespace alloc_probe
{

bool g_enabled = false;
int g_new_count = 0;
int g_delete_count = 0;
std::size_t g_new_bytes = 0;

void reset()
{
    g_new_count = 0;
    g_delete_count = 0;
    g_new_bytes = 0;
}

}  // namespace alloc_probe

void* operator new(std::size_t bytes)
{
    if (alloc_probe::g_enabled)
    {
        ++alloc_probe::g_new_count;
        alloc_probe::g_new_bytes += bytes;
    }
    void* p = std::malloc(bytes == 0 ? 1 : bytes);
    if (p == 0)
    {
        throw std::bad_alloc();
    }
    return p;
}

void* operator new[](std::size_t bytes)
{
    return operator new(bytes);
}

void operator delete(void* p) throw()
{
    if (p != 0 && alloc_probe::g_enabled)
    {
        ++alloc_probe::g_delete_count;
    }
    std::free(p);
}

void operator delete[](void* p) throw()
{
    operator delete(p);
}

// ===========================================================================
// 1. RAII 与 unique_ptr
// ===========================================================================
namespace demo1_unique_ptr
{

// 带打印的资源类，用来观察析构时机
class Res
{
public:
    explicit Res(const char* tag) : tag_(tag)
    {
        std::cout << "    [Res " << tag_ << "] 构造\n";
    }

    ~Res()
    {
        std::cout << "    [Res " << tag_ << "] 析构\n";
    }

    void use() const
    {
        std::cout << "    [Res " << tag_ << "] 使用\n";
    }

private:
    std::string tag_;
};

// C++11 没有 std::make_unique（C++14 才有），这是标准里著名的遗漏。
// 手写版本只有三行，注意 Args&&... 加 std::forward 才能保持值类别。
template <typename T, typename... Args>
std::unique_ptr<T> make_unique_11(Args&&... args)
{
    return std::unique_ptr<T>(new T(std::forward<Args>(args)...));
}

// 数组版本要单独写一个：元素只做默认初始化，不转发参数
template <typename T>
std::unique_ptr<T[]> make_unique_array_11(std::size_t n)
{
    return std::unique_ptr<T[]>(new T[n]());
}

// --- 各种 deleter：观察它们对 sizeof(unique_ptr) 的影响 ---

// ① 无状态的函数对象 deleter：靠空基类优化（EBO）不占空间
struct FreeDeleter
{
    void operator()(void* p) const
    {
        std::free(p);
    }
};

// ② 无状态但把 FILE* 关掉
struct FileCloser
{
    void operator()(std::FILE* f) const
    {
        if (f != 0)
        {
            std::fclose(f);
        }
    }
};

// ③ 有状态的 deleter：多出来的成员会实打实增大 unique_ptr
struct CountingDeleter
{
    int* counter;  // 有状态，无法被 EBO 掉

    void operator()(Res* p) const
    {
        ++(*counter);
        delete p;
    }
};

void free_function_deleter(Res* p)
{
    delete p;
}

void show_sizeof_table()
{
    std::cout << "  sizeof 对比（本机指针 " << sizeof(void*) << " 字节）：\n";
    std::cout << "    sizeof(Res*)                                     = " << sizeof(Res*) << '\n';
    std::cout << "    sizeof(unique_ptr<Res>)                          = "
              << sizeof(std::unique_ptr<Res>) << "   <- 零开销\n";
    std::cout << "    sizeof(unique_ptr<Res[]>)                        = "
              << sizeof(std::unique_ptr<Res[]>) << '\n';
    std::cout << "    sizeof(unique_ptr<void, FreeDeleter>)            = "
              << sizeof(std::unique_ptr<void, FreeDeleter>) << "   <- 空 deleter 被 EBO 掉\n";
    std::cout << "    sizeof(unique_ptr<Res, void(*)(Res*)>)           = "
              << sizeof(std::unique_ptr<Res, void (*)(Res*)>) << "  <- 函数指针要存\n";
    std::cout << "    sizeof(unique_ptr<Res, CountingDeleter>)         = "
              << sizeof(std::unique_ptr<Res, CountingDeleter>) << "  <- deleter 有 1 个指针成员\n";
    std::cout << "    sizeof(unique_ptr<Res, std::function<void(Res*)>>) = "
              << sizeof(std::unique_ptr<Res, std::function<void(Res*)> >)
              << "  <- 最坏情况，别这么写\n";

    // 无自定义 deleter 时 unique_ptr 与裸指针同宽，这是可以静态断言的
    // 注意：sizeof 相等只是「零空间开销」的必要条件，实际 libstdc++ 用
    //       tuple<pointer, deleter> 存储，空 deleter 走 EBO
    static_assert(sizeof(std::unique_ptr<Res>) == sizeof(Res*),
                  "unique_ptr 必须与裸指针同宽");
}

// 一个异常导致泄漏的反面例子（只是示意，不真的调用它）
void leaky_on_exception(bool fail)
{
    Res* r = new Res("裸指针");
    if (fail)
    {
        throw std::runtime_error("中途抛异常");  // delete 永远执行不到 -> 泄漏
    }
    r->use();
    delete r;
}

void safe_on_exception(bool fail)
{
    std::unique_ptr<Res> r(new Res("unique_ptr"));
    if (fail)
    {
        throw std::runtime_error("中途抛异常");  // 栈展开时 r 的析构一定被调用
    }
    r->use();
}

// pimpl：头文件里只放前向声明，实现细节全在这里
class Widget
{
public:
    Widget();
    ~Widget();  // 关键：必须在「Impl 已完整定义」的地方定义，不能靠隐式生成

    Widget(Widget&& other);
    Widget& operator=(Widget&& other);

    void render() const;

private:
    struct Impl;                  // 只声明，这里是不完整类型
    std::unique_ptr<Impl> impl_;  // 所以析构函数不能在此处隐式生成
};

struct Widget::Impl
{
    std::string title;
    int width;
    int height;

    Impl() : title("默认标题"), width(800), height(600)
    {
    }
};

Widget::Widget() : impl_(new Impl())
{
}

// 到这里 Impl 已经是完整类型，default 出来的析构才能实例化 unique_ptr 的删除器
Widget::~Widget()
{
}

Widget::Widget(Widget&& other) : impl_(std::move(other.impl_))
{
}

Widget& Widget::operator=(Widget&& other)
{
    impl_ = std::move(other.impl_);
    return *this;
}

void Widget::render() const
{
    std::cout << "    Widget: " << impl_->title << " " << impl_->width << "x" << impl_->height
              << '\n';
}

void run()
{
    std::cout << "\n--- 1. unique_ptr：RAII 与零开销 ---\n";

    show_sizeof_table();

    std::cout << "\n  异常安全对比（都会抛异常）：\n";
    std::cout << "  ① 裸指针版本：\n";
    try
    {
        leaky_on_exception(true);
    }
    catch (const std::exception& e)
    {
        std::cout << "    捕获: " << e.what() << " —— 注意上面没有 Res 析构，内存泄漏了\n";
    }

    std::cout << "  ② unique_ptr 版本：\n";
    try
    {
        safe_on_exception(true);
    }
    catch (const std::exception& e)
    {
        std::cout << "    捕获: " << e.what() << " —— 析构照常发生\n";
    }

    std::cout << "\n  所有权转移（move-only）：\n";
    std::unique_ptr<Res> a = make_unique_11<Res>("A");
    std::unique_ptr<Res> b = std::move(a);  // 拷贝被 delete 掉，只能移动
    std::cout << "    移动后 a 是否为空: " << (a ? "否" : "是") << '\n';
    b->use();

    std::cout << "\n  release / reset / get：\n";
    Res* raw = b.release();  // 交出所有权，unique_ptr 变空，不会析构
    std::cout << "    release 后 b 是否为空: " << (b ? "否" : "是") << "（对象仍活着）\n";
    b.reset(raw);  // 重新接管
    std::cout << "    reset 重新接管，b.get() != nullptr: " << (b.get() != 0 ? "真" : "假") << '\n';
    b.reset();  // 显式销毁

    std::cout << "\n  数组特化 unique_ptr<T[]>：\n";
    std::unique_ptr<int[]> arr = make_unique_array_11<int>(5);
    for (int i = 0; i < 5; ++i)
    {
        arr[i] = i * i;  // 数组特化提供 operator[]，不提供 operator* / operator->
    }
    std::cout << "    arr = ";
    for (int i = 0; i < 5; ++i)
    {
        std::cout << arr[i] << ' ';
    }
    std::cout << "（析构时调用 delete[]）\n";

    std::cout << "\n  自定义 deleter 管理非 new 资源：\n";
    // ① malloc 得来的内存
    std::unique_ptr<void, FreeDeleter> buf(std::malloc(64));
    std::cout << "    malloc 内存: " << (buf ? "已托管，离开作用域自动 free" : "分配失败") << '\n';

    // ② FILE*：C 风格句柄的标准套路
    std::unique_ptr<std::FILE, FileCloser> fp(std::fopen("/proc/self/comm", "r"));
    if (fp)
    {
        char line[64] = {0};
        if (std::fgets(line, sizeof(line), fp.get()) != 0)
        {
            std::size_t n = std::strlen(line);
            if (n > 0 && line[n - 1] == '\n')
            {
                line[n - 1] = '\0';
            }
            std::cout << "    FILE* 读到进程名: " << line << "（离开作用域自动 fclose）\n";
        }
    }

    // ③ 有状态 deleter：统计销毁次数
    int destroyed = 0;
    {
        CountingDeleter d;
        d.counter = &destroyed;
        std::unique_ptr<Res, CountingDeleter> counted(new Res("被统计"), d);
    }
    std::cout << "    有状态 deleter 统计到的销毁次数: " << destroyed << '\n';

    // ④ 函数指针 deleter
    {
        std::unique_ptr<Res, void (*)(Res*)> byfn(new Res("函数指针"), &free_function_deleter);
    }

    std::cout << "\n  pimpl 惯用法：\n";
    Widget w;
    w.render();
    Widget w2 = std::move(w);  // pimpl + unique_ptr 天然可移动
    w2.render();
}

}  // namespace demo1_unique_ptr

// ===========================================================================
// 2. shared_ptr：控制块、make_shared、别名构造、shared_from_this
// ===========================================================================
namespace demo2_shared_ptr
{

// 故意做大一点，好在分配字节数里看出来
struct Payload
{
    char data[512];
    int id;

    explicit Payload(int i) : id(i)
    {
        std::memset(data, 0, sizeof(data));
    }
};

struct Node
{
    int value;
    std::string name;

    Node(int v, const std::string& n) : value(v), name(n)
    {
    }
};

// enable_shared_from_this：内部藏了一个 weak_ptr，由 shared_ptr 的构造过程回填
class Session : public std::enable_shared_from_this<Session>
{
public:
    explicit Session(int id) : id_(id)
    {
    }

    std::shared_ptr<Session> self()
    {
        return shared_from_this();  // 从内部的 weak_ptr 提升出来
    }

    int id() const
    {
        return id_;
    }

private:
    int id_;
};

void measure_allocations()
{
    std::cout << "  make_shared vs shared_ptr(new T) 的实测分配次数：\n";

    // 先做一次输出，让 iostream 的内部缓冲提前分配好，不干扰计数
    std::cout.flush();

    alloc_probe::reset();
    alloc_probe::g_enabled = true;
    {
        std::shared_ptr<Payload> p(new Payload(1));
        (void)p;
    }
    alloc_probe::g_enabled = false;
    int two_step_new = alloc_probe::g_new_count;
    std::size_t two_step_bytes = alloc_probe::g_new_bytes;

    alloc_probe::reset();
    alloc_probe::g_enabled = true;
    {
        std::shared_ptr<Payload> p = std::make_shared<Payload>(2);
        (void)p;
    }
    alloc_probe::g_enabled = false;
    int one_step_new = alloc_probe::g_new_count;
    std::size_t one_step_bytes = alloc_probe::g_new_bytes;

    std::cout << "    shared_ptr<Payload>(new Payload) : " << two_step_new << " 次分配，共 "
              << two_step_bytes << " 字节\n";
    std::cout << "    make_shared<Payload>()           : " << one_step_new << " 次分配，共 "
              << one_step_bytes << " 字节\n";
    std::cout << "    sizeof(Payload) = " << sizeof(Payload)
              << "，make_shared 的那一块 = 对象 + 控制块\n";

    // weak_ptr 存活会延迟「内存」释放（对象析构照常发生）
    std::cout << "\n  make_shared 的代价：weak_ptr 会钉住整块内存\n";
    alloc_probe::reset();
    alloc_probe::g_enabled = true;
    {
        std::shared_ptr<Payload> sp = std::make_shared<Payload>(3);
        std::weak_ptr<Payload> wp = sp;
        sp.reset();  // 强计数归零：对象已析构
        int freed_after_reset = alloc_probe::g_delete_count;
        wp.reset();  // 弱计数归零：这一刻整块内存才被 free
        int freed_after_weak = alloc_probe::g_delete_count;
        alloc_probe::g_enabled = false;
        std::cout << "    强计数归零后已释放的块数: " << freed_after_reset
                  << "（512 字节还占着）\n";
        std::cout << "    弱计数归零后已释放的块数: " << freed_after_weak << '\n';
    }
    alloc_probe::g_enabled = false;
}

void run()
{
    std::cout << "\n--- 2. shared_ptr：控制块与共享所有权 ---\n";

    std::cout << "  sizeof(shared_ptr<Node>) = " << sizeof(std::shared_ptr<Node>)
              << " = 2 * sizeof(void*)（对象指针 + 控制块指针）\n";
    std::cout << "  sizeof(weak_ptr<Node>)   = " << sizeof(std::weak_ptr<Node>)
              << "（同样两个指针）\n";
    static_assert(sizeof(std::shared_ptr<Node>) == 2 * sizeof(void*),
                  "shared_ptr 是双指针宽度");

    std::cout << "\n  引用计数变化：\n";
    std::shared_ptr<Node> p1 = std::make_shared<Node>(42, "root");
    std::cout << "    p1 独占                use_count = " << p1.use_count() << '\n';
    {
        std::shared_ptr<Node> p2 = p1;
        std::shared_ptr<Node> p3 = p1;
        std::cout << "    p2 p3 加入            use_count = " << p1.use_count() << '\n';
        std::weak_ptr<Node> w = p1;
        std::cout << "    weak_ptr 不影响强计数  use_count = " << p1.use_count()
                  << "，w.expired() = " << (w.expired() ? "真" : "假") << '\n';
    }
    std::cout << "    离开作用域后          use_count = " << p1.use_count() << '\n';

    std::cout << "\n  别名构造（aliasing constructor）：\n";
    // 指向成员 name，但共享的是整个 Node 的所有权：Node 不会被提前销毁
    std::shared_ptr<std::string> name_ptr(p1, &p1->name);
    std::cout << "    name_ptr 指向成员: \"" << *name_ptr << "\"\n";
    std::cout << "    但 use_count 是整个 Node 的: " << name_ptr.use_count() << '\n';
    p1.reset();
    std::cout << "    p1.reset() 后 name_ptr 仍然有效: \"" << *name_ptr
              << "\"（Node 靠它继续存活）\n";

    std::cout << "\n  enable_shared_from_this：\n";
    std::shared_ptr<Session> s = std::make_shared<Session>(7);
    std::shared_ptr<Session> s2 = s->self();
    std::cout << "    shared_from_this 拿到同一对象: " << (s.get() == s2.get() ? "是" : "否")
              << "，use_count = " << s.use_count() << '\n';
    std::cout << "    注意：构造函数里调用 shared_from_this 会抛 bad_weak_ptr，\n";
    std::cout << "          对栈上对象调用同样会抛（内部 weak_ptr 从未被 shared_ptr 回填）\n";
    {
        Session stack_obj(99);
        try
        {
            stack_obj.self();
        }
        catch (const std::bad_weak_ptr&)
        {
            std::cout << "    实测：对栈对象调用 shared_from_this 抛出 std::bad_weak_ptr\n";
        }
    }

    std::cout << "\n  自定义 deleter 不进类型（与 unique_ptr 相反）：\n";
    std::shared_ptr<Node> with_deleter(new Node(1, "x"),
                                       [](Node* n) { delete n; });
    std::cout << "    sizeof 仍然是 " << sizeof(with_deleter) << "，deleter 存在控制块里\n";

    std::cout << '\n';
    measure_allocations();
}

}  // namespace demo2_shared_ptr

// ===========================================================================
// 3. 循环引用：泄漏与 weak_ptr 修复
// ===========================================================================
namespace demo3_cycle
{

// 版本 A：父子互相 shared_ptr —— 谁都放不掉谁
struct BadChild;

struct BadParent
{
    std::shared_ptr<BadChild> child;

    ~BadParent()
    {
        std::cout << "    [BadParent] 析构\n";
    }
};

struct BadChild
{
    std::shared_ptr<BadParent> parent;  // 罪魁祸首：强引用回指

    ~BadChild()
    {
        std::cout << "    [BadChild] 析构\n";
    }
};

// 版本 B：子对父用 weak_ptr —— 环被打破
struct GoodChild;

struct GoodParent
{
    std::shared_ptr<GoodChild> child;

    ~GoodParent()
    {
        std::cout << "    [GoodParent] 析构\n";
    }
};

struct GoodChild
{
    std::weak_ptr<GoodParent> parent;  // 只增弱计数，不参与生命周期决策

    ~GoodChild()
    {
        std::cout << "    [GoodChild] 析构\n";
    }

    void touch_parent() const
    {
        std::shared_ptr<GoodParent> p = parent.lock();  // 原子地「检查 + 提升」
        std::cout << "    lock() 结果: " << (p ? "父对象还活着" : "父对象已销毁") << '\n';
    }
};

void run()
{
    std::cout << "\n--- 3. 循环引用与 weak_ptr ---\n";

    std::cout << "  ① 双向 shared_ptr（错误）：\n";
    std::weak_ptr<BadParent> watch;
    {
        std::shared_ptr<BadParent> p = std::make_shared<BadParent>();
        std::shared_ptr<BadChild> c = std::make_shared<BadChild>();
        p->child = c;
        c->parent = p;
        watch = p;
        std::cout << "    作用域内 parent.use_count() = " << p.use_count()
                  << "（自己 + child 持有）\n";
    }
    std::cout << "    离开作用域：上面没有任何析构打印\n";
    std::cout << "    watch.expired() = " << (watch.expired() ? "真" : "假")
              << " -> 对象还活着，两块内存永久泄漏\n";

    std::cout << "\n  ② child 改用 weak_ptr（正确）：\n";
    std::weak_ptr<GoodParent> watch2;
    {
        std::shared_ptr<GoodParent> p = std::make_shared<GoodParent>();
        std::shared_ptr<GoodChild> c = std::make_shared<GoodChild>();
        p->child = c;
        c->parent = p;
        watch2 = p;
        std::cout << "    作用域内 parent.use_count() = " << p.use_count() << "（只有自己持有）\n";
        c->touch_parent();
    }
    std::cout << "    watch2.expired() = " << (watch2.expired() ? "真" : "假")
              << " -> 已全部回收\n";

    std::cout << "\n  ③ weak_ptr 检测对象存活：\n";
    std::weak_ptr<GoodParent> dangling;
    {
        std::shared_ptr<GoodParent> tmp = std::make_shared<GoodParent>();
        dangling = tmp;
        std::cout << "    对象在时  use_count = " << dangling.use_count()
                  << "，lock() 非空 = " << (dangling.lock() ? "真" : "假") << '\n';
    }
    std::cout << "    对象走后  use_count = " << dangling.use_count()
              << "，lock() 非空 = " << (dangling.lock() ? "真" : "假") << '\n';
}

}  // namespace demo3_cycle

// ===========================================================================
// 4. std::array
// ===========================================================================
namespace demo4_array
{

// 裸数组作参数会退化成指针，长度信息彻底丢失
void take_raw(int a[5])
{
    // 形参 a 的真实类型是 int*，方括号里的 5 被编译器完全忽略
    int* p = a;
    std::cout << "    裸数组形参的真实大小 = " << sizeof(p) << "（退化成指针了，5 是骗人的）\n";
}

// std::array 按值/按引用传递都保留长度
void take_array(const std::array<int, 5>& a)
{
    std::cout << "    array 形参 a.size() = " << a.size() << "（长度是类型的一部分）\n";
}

// 裸数组不能作返回值，array 可以
std::array<int, 3> make_triple(int x)
{
    std::array<int, 3> r;
    r[0] = x;
    r[1] = x * 2;
    r[2] = x * 3;
    return r;
}

void run()
{
    std::cout << "\n--- 4. std::array ---\n";

    std::cout << "  零开销证明：\n";
    std::cout << "    sizeof(int[4])           = " << sizeof(int[4]) << '\n';
    std::cout << "    sizeof(std::array<int,4>) = " << sizeof(std::array<int, 4>)
              << "  <- 一模一样，没有任何额外成员\n";
    static_assert(sizeof(std::array<int, 4>) == sizeof(int[4]), "array 是零开销包装");

    // 聚合初始化：array 内部就是一个裸数组成员，严格说要两层大括号
    std::array<int, 5> a = {{5, 3, 9, 1, 7}};
    std::cout << "\n  基本操作：\n";
    std::cout << "    size = " << a.size() << ", front = " << a.front() << ", back = " << a.back()
              << ", empty = " << (a.empty() ? "真" : "假") << '\n';

    std::sort(a.begin(), a.end());  // 支持全部标准算法
    std::cout << "    排序后: ";
    for (std::array<int, 5>::const_iterator it = a.begin(); it != a.end(); ++it)
    {
        std::cout << *it << ' ';
    }
    std::cout << '\n';

    std::cout << "    at(2) = " << a.at(2) << "（越界会抛 out_of_range，[] 不检查）\n";
    try
    {
        a.at(99);
    }
    catch (const std::out_of_range& e)
    {
        std::cout << "    at(99) 抛出 out_of_range\n";
    }

    std::array<int, 5> b;
    b.fill(-1);  // 裸数组没有 fill
    std::cout << "    fill(-1) 后 b[0] = " << b[0] << '\n';

    b = a;  // 裸数组不能整体赋值，array 可以
    std::cout << "    整体赋值 b = a 之后 b[4] = " << b[4] << "，b == a: " << (b == a ? "真" : "假")
              << '\n';

    std::cout << "\n  传参与返回：\n";
    int raw[5] = {1, 2, 3, 4, 5};
    take_raw(raw);
    take_array(a);
    std::array<int, 3> t = make_triple(4);
    std::cout << "    函数返回 array: " << t[0] << ' ' << t[1] << ' ' << t[2] << '\n';

    std::cout << "\n  data() 对接 C API：\n";
    std::array<char, 32> buf;
    std::snprintf(buf.data(), buf.size(), "id=%d", 1234);
    std::cout << "    snprintf 写入后: " << buf.data() << '\n';

    std::cout << "\n  嵌套 array 的双层大括号问题：\n";
    // 外层大括号给 array，内层给它的裸数组成员，再往里才是每个元素
    std::array<std::array<int, 2>, 2> m = {{{{1, 2}}, {{3, 4}}}};
    std::cout << "    m[1][0] = " << m[1][0] << "（写成 {{{1,2},{3,4}}} 也能过，但会有 "
              << "-Wmissing-braces 风险）\n";

    std::cout << "\n  零长度 array 是合法的：\n";
    std::array<int, 0> z;
    std::cout << "    size = " << z.size() << ", empty = " << (z.empty() ? "真" : "假")
              << ", begin == end: " << (z.begin() == z.end() ? "真" : "假") << '\n';
}

}  // namespace demo4_array

// ===========================================================================
// 5. 无序容器：哈希表
// ===========================================================================
namespace demo5_unordered
{

// --- 自定义类型作 key ---
struct Point
{
    int x;
    int y;

    Point(int a, int b) : x(a), y(b)
    {
    }

    // 无序容器必须要 operator==（用来在桶内比较）
    bool operator==(const Point& o) const
    {
        return x == o.x && y == o.y;
    }
};

// 组合多个字段的哈希：直接 XOR 有严重缺陷（对称、易碰撞），
// 用 boost 的 hash_combine 混入黄金比例常数和移位打散
inline void hash_combine(std::size_t& seed, std::size_t value)
{
    seed ^= value + 0x9e3779b9U + (seed << 6) + (seed >> 2);
}

struct PointHash
{
    std::size_t operator()(const Point& p) const
    {
        std::size_t seed = 0;
        hash_combine(seed, std::hash<int>()(p.x));
        hash_combine(seed, std::hash<int>()(p.y));
        return seed;
    }
};

// 另一种做法：特化 std::hash，这样就不用在每处都写第三个模板参数
struct Version
{
    int major;
    int minor;

    Version(int a, int b) : major(a), minor(b)
    {
    }

    bool operator==(const Version& o) const
    {
        return major == o.major && minor == o.minor;
    }
};

}  // namespace demo5_unordered

namespace std
{
template <>
struct hash<demo5_unordered::Version>
{
    std::size_t operator()(const demo5_unordered::Version& v) const
    {
        std::size_t seed = std::hash<int>()(v.major);
        demo5_unordered::hash_combine(seed, std::hash<int>()(v.minor));
        return seed;
    }
};
}  // namespace std

namespace demo5_unordered
{

void show_rehash_growth()
{
    std::cout << "  桶数量随插入的增长（libstdc++ 用素数序列）：\n";
    std::cout << "    " << std::setw(6) << "size" << std::setw(14) << "bucket_count"
              << std::setw(14) << "load_factor" << "  说明\n";

    std::unordered_map<int, int> m;
    std::size_t last_buckets = m.bucket_count();
    std::cout << "    " << std::setw(6) << m.size() << std::setw(14) << last_buckets
              << std::setw(14) << std::fixed << std::setprecision(3) << m.load_factor()
              << "  初始状态\n";

    for (int i = 0; i < 200; ++i)
    {
        m[i] = i;
        if (m.bucket_count() != last_buckets)
        {
            last_buckets = m.bucket_count();
            std::cout << "    " << std::setw(6) << m.size() << std::setw(14) << last_buckets
                      << std::setw(14) << m.load_factor() << "  <- 发生 rehash\n";
        }
    }
    std::cout << "    " << std::setw(6) << m.size() << std::setw(14) << m.bucket_count()
              << std::setw(14) << m.load_factor() << "  最终，max_load_factor = "
              << m.max_load_factor() << '\n';
    std::cout << std::defaultfloat;

    // reserve 一步到位，避免中途反复 rehash
    std::unordered_map<int, int> pre;
    pre.reserve(200);
    std::cout << "    reserve(200) 后 bucket_count = " << pre.bucket_count() << "（一次到位）\n";
}

void show_iterator_vs_reference_stability()
{
    std::cout << "\n  rehash 使迭代器失效，但引用/指针不失效（与 vector 相反）：\n";
    std::unordered_map<int, std::string> m;
    m.reserve(4);
    m[1] = "one";
    std::string* p = &m[1];  // 记住节点里那个 value 的地址
    std::size_t before = m.bucket_count();

    for (int i = 2; i < 300; ++i)
    {
        m[i] = "v";
    }

    std::cout << "    bucket_count: " << before << " -> " << m.bucket_count() << "（rehash 过）\n";
    std::cout << "    原来的 std::string* 是否还指向 m[1]: " << (p == &m[1] ? "是" : "否")
              << "，内容 = \"" << *p << "\"\n";
    std::cout << "    原因：rehash 只重挂节点指针，节点本身不搬家\n";
}

void run()
{
    std::cout << "\n--- 5. unordered_map / unordered_set ---\n";

    std::unordered_map<std::string, int> stock;
    stock["apple"] = 10;
    stock["banana"] = 5;
    stock.insert(std::make_pair(std::string("cherry"), 20));
    stock.emplace("durian", 3);

    std::cout << "  遍历顺序与插入顺序无关（这就是 unordered 的含义）：\n    ";
    for (std::unordered_map<std::string, int>::const_iterator it = stock.begin();
         it != stock.end(); ++it)
    {
        std::cout << it->first << '=' << it->second << ' ';
    }
    std::cout << '\n';

    std::cout << "\n  桶结构探查：\n";
    std::cout << "    bucket_count = " << stock.bucket_count() << '\n';
    for (std::size_t i = 0; i < stock.bucket_count(); ++i)
    {
        if (stock.bucket_size(i) > 0)
        {
            std::cout << "    桶[" << std::setw(2) << i << "] 有 " << stock.bucket_size(i)
                      << " 个元素:";
            for (std::unordered_map<std::string, int>::const_local_iterator it =
                     stock.begin(i);
                 it != stock.end(i); ++it)
            {
                std::cout << ' ' << it->first;
            }
            std::cout << '\n';
        }
    }
    std::cout << "    \"apple\" 落在桶 " << stock.bucket("apple") << "，哈希值低位决定桶号\n";

    std::cout << "\n  查找：count / find / at\n";
    std::cout << "    count(\"apple\") = " << stock.count("apple") << ", count(\"pear\") = "
              << stock.count("pear") << '\n';
    std::unordered_map<std::string, int>::iterator it = stock.find("banana");
    std::cout << "    find(\"banana\") -> " << (it != stock.end() ? it->second : -1) << '\n';

    std::cout << '\n';
    show_rehash_growth();
    show_iterator_vs_reference_stability();

    std::cout << "\n  自定义类型作 key（函数对象版）：\n";
    std::unordered_map<Point, std::string, PointHash> grid;
    grid[Point(0, 0)] = "原点";
    grid[Point(3, 4)] = "斜边 5";
    grid[Point(4, 3)] = "不同的点";
    std::cout << "    grid.size() = " << grid.size() << "（(3,4) 与 (4,3) 未碰撞合并）\n";
    std::cout << "    grid[Point(3,4)] = " << grid[Point(3, 4)] << '\n';
    std::cout << "    hash_combine 版哈希: " << PointHash()(Point(3, 4)) << " vs "
              << PointHash()(Point(4, 3)) << '\n';
    std::cout << "    若用朴素 XOR: " << (std::hash<int>()(3) ^ std::hash<int>()(4)) << " vs "
              << (std::hash<int>()(4) ^ std::hash<int>()(3)) << "  <- 必然相等，对称即碰撞\n";

    std::cout << "\n  自定义类型作 key（特化 std::hash 版，不用写第三个模板参数）：\n";
    std::unordered_set<Version> versions;
    versions.insert(Version(11, 0));
    versions.insert(Version(17, 0));
    versions.insert(Version(11, 0));  // 重复，不会插入
    std::cout << "    unordered_set<Version>.size() = " << versions.size() << '\n';

    std::cout << "\n  multimap：同一个 key 多个值\n";
    std::unordered_multimap<std::string, int> logs;
    logs.insert(std::make_pair(std::string("err"), 500));
    logs.insert(std::make_pair(std::string("err"), 502));
    logs.insert(std::make_pair(std::string("ok"), 200));
    std::cout << "    count(\"err\") = " << logs.count("err") << "，equal_range 取出:";
    std::pair<std::unordered_multimap<std::string, int>::iterator,
              std::unordered_multimap<std::string, int>::iterator>
        range = logs.equal_range("err");
    for (std::unordered_multimap<std::string, int>::iterator i = range.first; i != range.second;
         ++i)
    {
        std::cout << ' ' << i->second;
    }
    std::cout << '\n';

    std::cout << "\n  map 与 unordered_map 的关键差异：有序遍历\n";
    std::map<std::string, int> ordered(stock.begin(), stock.end());
    std::cout << "    map 遍历（自动按 key 升序）: ";
    for (std::map<std::string, int>::const_iterator i = ordered.begin(); i != ordered.end(); ++i)
    {
        std::cout << i->first << ' ';
    }
    std::cout << '\n';
    std::cout << "    map 还能做范围查询：lower_bound(\"b\") -> "
              << ordered.lower_bound("b")->first << '\n';
}

}  // namespace demo5_unordered

// ===========================================================================
// 6. forward_list
// ===========================================================================
namespace demo6_forward_list
{

void run()
{
    std::cout << "\n--- 6. forward_list ---\n";

    std::cout << "  每节点内存开销（元素 + 指针）：\n";
    // 节点的净载荷；实际大小还要按指针对齐向上取整（12 -> 16，20 -> 24）
    std::cout << "    forward_list<int> 节点 = int + 1 个 next = "
              << (sizeof(int) + sizeof(void*)) << " 字节，对齐后 16\n";
    std::cout << "    list<int> 节点         = int + prev + next   = "
              << (sizeof(int) + 2 * sizeof(void*)) << " 字节，对齐后 24\n";
    std::cout << "    sizeof(forward_list<int>) = " << sizeof(std::forward_list<int>)
              << "（只有一个头指针，连 size 都不存）\n";
    std::cout << "    sizeof(list<int>)         = " << sizeof(std::list<int>) << '\n';

    std::forward_list<int> fl;
    fl.push_front(3);
    fl.push_front(2);
    fl.push_front(1);  // 只有 push_front，没有 push_back（那样要 O(n)）

    std::cout << "\n  「前向操作」API：insert_after / erase_after / before_begin\n";
    std::cout << "    初始: ";
    for (std::forward_list<int>::const_iterator i = fl.begin(); i != fl.end(); ++i)
    {
        std::cout << *i << ' ';
    }
    std::cout << '\n';

    // 单链表拿到某个节点后只能改它「后面」的连接，所以 API 全是 *_after。
    // 要在头部插入就需要一个「头之前」的虚拟位置：before_begin()
    fl.insert_after(fl.before_begin(), 0);
    std::forward_list<int>::iterator pos = fl.begin();
    std::advance(pos, 2);
    fl.insert_after(pos, 99);  // 在第 3 个元素之后插入

    std::cout << "    插入后: ";
    for (std::forward_list<int>::const_iterator i = fl.begin(); i != fl.end(); ++i)
    {
        std::cout << *i << ' ';
    }
    std::cout << '\n';

    fl.erase_after(fl.begin());  // 删掉第 2 个元素
    std::cout << "    erase_after(begin()) 后: ";
    for (std::forward_list<int>::const_iterator i = fl.begin(); i != fl.end(); ++i)
    {
        std::cout << *i << ' ';
    }
    std::cout << '\n';

    std::cout << "\n  没有 size()：想知道长度只能 O(n) 数\n";
    std::cout << "    std::distance(begin, end) = " << std::distance(fl.begin(), fl.end()) << '\n';

    std::cout << "\n  splice_after：O(1) 搬移整段，不拷贝元素\n";
    std::forward_list<int> other;
    other.push_front(300);
    other.push_front(200);
    other.push_front(100);
    fl.splice_after(fl.before_begin(), other);
    std::cout << "    合并后: ";
    for (std::forward_list<int>::const_iterator i = fl.begin(); i != fl.end(); ++i)
    {
        std::cout << *i << ' ';
    }
    std::cout << "\n    源容器是否为空: " << (other.empty() ? "是" : "否") << '\n';

    fl.sort();
    fl.unique();
    fl.remove_if([](int v) { return v > 100; });
    std::cout << "    sort + unique + remove_if(>100) 后: ";
    for (std::forward_list<int>::const_iterator i = fl.begin(); i != fl.end(); ++i)
    {
        std::cout << *i << ' ';
    }
    std::cout << '\n';
}

}  // namespace demo6_forward_list

// ===========================================================================
// 7. emplace：原地构造
// ===========================================================================
namespace demo7_emplace
{

// 把五大操作全部打印出来，用来数「多做了几次动作」
class Tracer
{
public:
    Tracer(int a, const char* b) : id_(a), tag_(b)
    {
        std::cout << "      构造(int,const char*)  id=" << id_ << '\n';
    }

    Tracer(const Tracer& o) : id_(o.id_), tag_(o.tag_)
    {
        std::cout << "      拷贝构造              id=" << id_ << '\n';
    }

    Tracer(Tracer&& o) : id_(o.id_), tag_(std::move(o.tag_))
    {
        std::cout << "      移动构造              id=" << id_ << '\n';
    }

    Tracer& operator=(const Tracer& o)
    {
        id_ = o.id_;
        tag_ = o.tag_;
        std::cout << "      拷贝赋值              id=" << id_ << '\n';
        return *this;
    }

    ~Tracer()
    {
        std::cout << "      析构                  id=" << id_ << '\n';
    }

private:
    int id_;
    std::string tag_;
};

void run()
{
    std::cout << "\n--- 7. push_back vs emplace_back ---\n";

    std::vector<Tracer> v;
    v.reserve(4);  // 先预留，排除扩容搬迁的干扰

    std::cout << "  ① v.push_back(Tracer(1, \"a\"))：\n";
    v.push_back(Tracer(1, "a"));
    std::cout << "     -> 1 次构造 + 1 次移动构造 + 1 次析构（临时对象）\n";

    std::cout << "\n  ② v.emplace_back(2, \"b\")：\n";
    v.emplace_back(2, "b");
    std::cout << "     -> 只有 1 次构造，参数被完美转发到容器内存上原地构造\n";

    std::cout << "\n  ③ 已经有对象时 push_back(t) 与 emplace_back(t) 完全一样：\n";
    Tracer t(3, "c");
    std::cout << "     push_back(t):\n";
    v.push_back(t);
    std::cout << "     emplace_back(t):\n";
    v.emplace_back(t);
    std::cout << "     -> 都是 1 次拷贝构造，emplace 没有任何优势\n";

    std::cout << "\n  ④ map::emplace 与「插入失败但已经构造」问题：\n";
    std::map<int, Tracer> m;
    m.emplace(1, Tracer(10, "first"));
    std::cout << "     再对同一个 key emplace：\n";
    std::pair<std::map<int, Tracer>::iterator, bool> r = m.emplace(1, Tracer(11, "second"));
    std::cout << "     插入是否成功: " << (r.second ? "是" : "否")
              << " —— 但上面的构造/析构说明对象白造了一遍\n";
    std::cout << "     C++17 的 try_emplace 才彻底解决这个浪费\n";

    std::cout << "\n  ⑤ emplace_back 在 C++11 返回 void（C++17 起返回引用）：\n";
    std::vector<int> nums;
    nums.emplace_back(1);
    std::cout << "     所以 C++11 里想拿到新元素只能 nums.back()，值 = " << nums.back() << '\n';

    std::cout << "\n  作用域结束，容器析构：\n";
}

}  // namespace demo7_emplace

// ===========================================================================
// 8. tuple
// ===========================================================================
namespace demo8_tuple
{

// C++11 没有 std::apply / index_sequence，遍历 tuple 只能手写编译期递归
template <std::size_t I, typename Tuple>
struct Printer
{
    static void print(const Tuple& t)
    {
        Printer<I - 1, Tuple>::print(t);
        std::cout << ", " << std::get<I>(t);
    }
};

template <typename Tuple>
struct Printer<0, Tuple>
{
    static void print(const Tuple& t)
    {
        std::cout << std::get<0>(t);
    }
};

template <typename Tuple>
void print_tuple(const Tuple& t)
{
    std::cout << '(';
    Printer<std::tuple_size<Tuple>::value - 1, Tuple>::print(t);
    std::cout << ')';
}

// tie 的经典用途之一：一行写出多字段比较
struct Record
{
    int year;
    int month;
    std::string title;

    Record(int y, int m, const std::string& t) : year(y), month(m), title(t)
    {
    }

    bool operator<(const Record& o) const
    {
        // 等价于「先比 year，相等再比 month，再比 title」的十几行 if
        return std::tie(year, month, title) < std::tie(o.year, o.month, o.title);
    }
};

// tie 的另一个用途：C++17 结构化绑定之前的多返回值解包
std::tuple<int, double, std::string> analyze(const std::vector<int>& v)
{
    int sum = std::accumulate(v.begin(), v.end(), 0);
    double avg = v.empty() ? 0.0 : static_cast<double>(sum) / static_cast<double>(v.size());
    return std::make_tuple(sum, avg, v.empty() ? std::string("空") : std::string("有效"));
}

void run()
{
    std::cout << "\n--- 8. tuple ---\n";

    std::tuple<int, double, char> t(42, 3.14, 'x');
    std::cout << "  get<N>(t)：";
    std::cout << "get<0> = " << std::get<0>(t) << ", get<1> = " << std::get<1>(t)
              << ", get<2> = " << std::get<2>(t) << '\n';
    std::cout << "  索引必须是编译期常量，get<i>(t) 里的 i 不能是运行期变量\n";

    std::cout << "\n  编译期反射：tuple_size / tuple_element\n";
    std::cout << "    tuple_size = " << std::tuple_size<std::tuple<int, double, char> >::value
              << '\n';
    std::cout << "    第 1 个元素是否为 double: "
              << (std::is_same<std::tuple_element<1, std::tuple<int, double, char> >::type,
                              double>::value
                      ? "是"
                      : "否")
              << '\n';

    std::cout << "\n  内存布局实测（libstdc++ 递归继承 + 逆序存储）：\n";
    const char* base = reinterpret_cast<const char*>(&t);
    std::cout << "    tuple 整体大小 = " << sizeof(t) << " 字节\n";
    std::cout << "    get<0>(int)    偏移 = "
              << (reinterpret_cast<const char*>(&std::get<0>(t)) - base) << '\n';
    std::cout << "    get<1>(double) 偏移 = "
              << (reinterpret_cast<const char*>(&std::get<1>(t)) - base) << '\n';
    std::cout << "    get<2>(char)   偏移 = "
              << (reinterpret_cast<const char*>(&std::get<2>(t)) - base) << '\n';
    std::cout << "    -> 声明顺序与内存顺序不一致，标准不做任何保证\n";

    std::cout << "\n  遍历（手写编译期递归）：";
    print_tuple(t);
    std::cout << '\n';

    std::cout << "\n  tie 解包多返回值：\n";
    std::vector<int> data;
    for (int i = 1; i <= 5; ++i)
    {
        data.push_back(i * 10);
    }
    int sum = 0;
    double avg = 0.0;
    std::string status;
    std::tie(sum, avg, status) = analyze(data);
    std::cout << "    sum = " << sum << ", avg = " << avg << ", status = " << status << '\n';

    int only_sum = 0;
    std::tie(only_sum, std::ignore, std::ignore) = analyze(data);  // 不关心的位置用 ignore
    std::cout << "    只要 sum，其余用 std::ignore 丢弃: " << only_sum << '\n';

    std::cout << "\n  tie 实现多字段比较：\n";
    std::vector<Record> recs;
    recs.push_back(Record(2020, 5, "b"));
    recs.push_back(Record(2019, 12, "a"));
    recs.push_back(Record(2020, 5, "a"));
    std::sort(recs.begin(), recs.end());
    for (std::size_t i = 0; i < recs.size(); ++i)
    {
        std::cout << "    " << recs[i].year << '-' << std::setw(2) << std::setfill('0')
                  << recs[i].month << std::setfill(' ') << ' ' << recs[i].title << '\n';
    }

    std::cout << "\n  tuple_cat 拼接：\n";
    std::tuple<int, char> a(1, 'a');
    std::tuple<double, std::string> b(2.5, "hi");
    std::tuple<int, char, double, std::string> c = std::tuple_cat(a, b);
    std::cout << "    ";
    print_tuple(c);
    std::cout << "，size = " << std::tuple_size<decltype(c)>::value << '\n';

    std::cout << "\n  make_tuple 会退化类型，要引用得用 std::ref / tie：\n";
    int x = 1;
    std::tuple<int> copy_t = std::make_tuple(x);
    std::tuple<int&> ref_t = std::tie(x);
    x = 100;
    std::cout << "    make_tuple 存的是拷贝: " << std::get<0>(copy_t) << '\n';
    std::cout << "    tie 存的是引用:        " << std::get<0>(ref_t) << '\n';

    std::cout << "\n  pair 的 C++11 改进：piecewise_construct\n";
    // 让 pair 的两个成员各自用一组参数「原地构造」，而不是先造好再拷贝
    std::pair<std::string, std::vector<int> > pr(std::piecewise_construct,
                                                 std::forward_as_tuple(3, 'z'),
                                                 std::forward_as_tuple(4, 7));
    std::cout << "    first = \"" << pr.first << "\", second.size() = " << pr.second.size()
              << "，second[0] = " << pr.second[0] << '\n';
}

}  // namespace demo8_tuple

// ===========================================================================
// 9. function / bind / ref
// ===========================================================================
namespace demo9_function
{

int triple(int x)
{
    return x * 3;
}

struct Multiplier
{
    int factor;

    explicit Multiplier(int f) : factor(f)
    {
    }

    int operator()(int x) const
    {
        return x * factor;
    }

    int scaled(int x) const
    {
        return x * factor + 1;
    }
};

void add_into(int& sink, int value)
{
    sink += value;
}

void measure_sbo()
{
    std::cout << "\n  小对象优化（SBO）实测：什么时候 std::function 会堆分配\n";
    std::cout << "    sizeof(std::function<int(int)>) = " << sizeof(std::function<int(int)>)
              << " 字节（libstdc++：16 字节存储 + vtable 指针 + 调用指针）\n";

    std::cout.flush();

    int small = 2;
    alloc_probe::reset();
    alloc_probe::g_enabled = true;
    {
        std::function<int(int)> f = [small](int v) { return v * small; };
        (void)f;
    }
    alloc_probe::g_enabled = false;
    int small_alloc = alloc_probe::g_new_count;

    std::string big = "一个足以撑破小对象缓冲区的字符串负载";
    alloc_probe::reset();
    alloc_probe::g_enabled = true;
    {
        std::function<int(int)> f = [big](int v) { return v + static_cast<int>(big.size()); };
        (void)f;
    }
    alloc_probe::g_enabled = false;
    int big_alloc = alloc_probe::g_new_count;

    std::cout << "    捕获 1 个 int 的 lambda    -> " << small_alloc << " 次堆分配（塞进 SBO）\n";
    std::cout << "    捕获 std::string 的 lambda -> " << big_alloc
              << " 次堆分配（1 次给闭包本体，1 次是 string 自己拷贝字符）\n";
    std::cout << "    判定条件：可平凡拷贝 且 sizeof <= 16；string 两条都不满足\n";
}

void run()
{
    std::cout << "\n--- 9. function / bind / ref ---\n";

    std::cout << "  std::function 用类型擦除统一了所有可调用物：\n";
    std::vector<std::function<int(int)> > fs;
    fs.push_back(&triple);                       // 函数指针
    fs.push_back(Multiplier(5));                 // 函数对象
    fs.push_back([](int x) { return x + 100; }); // lambda
    fs.push_back(std::bind(&Multiplier::scaled, Multiplier(2), std::placeholders::_1));

    for (std::size_t i = 0; i < fs.size(); ++i)
    {
        std::cout << "    fs[" << i << "](10) = " << fs[i](10) << '\n';
    }

    std::cout << "\n  空的 function 调用会抛 bad_function_call：\n";
    std::function<int(int)> empty;
    std::cout << "    empty 转 bool = " << (empty ? "真" : "假") << '\n';
    try
    {
        empty(1);
    }
    catch (const std::bad_function_call&)
    {
        std::cout << "    捕获 std::bad_function_call\n";
    }

    measure_sbo();

    std::cout << "\n  std::bind 与占位符：\n";
    using std::placeholders::_1;
    using std::placeholders::_2;

    // 固定第一个参数，占位符表示「留给调用者的第 N 个实参」
    std::function<int(int)> times7 = std::bind(std::multiplies<int>(), 7, _1);
    std::cout << "    bind(multiplies, 7, _1)(6)      = " << times7(6) << '\n';

    // 占位符还能重排参数顺序，这是 lambda 不需要的技巧
    std::function<int(int, int)> reversed = std::bind(std::minus<int>(), _2, _1);
    std::cout << "    bind(minus, _2, _1)(3, 10)      = " << reversed(3, 10) << "（10 - 3）\n";

    std::cout << "\n  bind 默认拷贝参数，要共享得显式 std::ref：\n";
    int sink = 0;
    std::function<void(int)> accumulate_copy = std::bind(&add_into, sink, _1);
    accumulate_copy(5);
    std::cout << "    bind(&add_into, sink, _1) 之后 sink = " << sink
              << "（改的是 bind 内部的副本）\n";

    std::function<void(int)> accumulate_ref = std::bind(&add_into, std::ref(sink), _1);
    accumulate_ref(5);
    accumulate_ref(7);
    std::cout << "    bind(&add_into, std::ref(sink), _1) 之后 sink = " << sink << '\n';

    std::cout << "\n  reference_wrapper 本身：\n";
    int value = 1;
    std::reference_wrapper<int> rw = std::ref(value);
    rw.get() = 42;
    std::cout << "    sizeof(reference_wrapper<int>) = " << sizeof(rw)
              << "（就是个指针），透过它改 value = " << value << '\n';
    std::cout << "    它可拷贝可赋值，所以能放进容器 —— 裸引用做不到\n";
    std::vector<std::reference_wrapper<int> > refs;
    int p = 1;
    int q = 2;
    refs.push_back(std::ref(p));
    refs.push_back(std::ref(q));
    refs[0].get() = 10;
    refs[1].get() = 20;
    std::cout << "    vector<reference_wrapper<int>> 修改后 p = " << p << ", q = " << q << '\n';

    std::cout << "\n  std::mem_fn：把成员函数变成可调用物\n";
    std::vector<std::string> words;
    words.push_back("a");
    words.push_back("bbb");
    words.push_back("cc");
    std::vector<std::size_t> lens(words.size());
    std::transform(words.begin(), words.end(), lens.begin(), std::mem_fn(&std::string::size));
    std::cout << "    各字符串长度: ";
    for (std::size_t i = 0; i < lens.size(); ++i)
    {
        std::cout << lens[i] << ' ';
    }
    std::cout << '\n';

    std::cout << "\n  同一件事：bind 版 vs lambda 版\n";
    std::function<bool(int)> gt_via_bind = std::bind(std::greater<int>(), _1, 3);
    std::function<bool(int)> gt_via_lambda = [](int v) { return v > 3; };
    std::cout << "    bind:   " << (gt_via_bind(5) ? "真" : "假")
              << "，写法 bind(greater<int>(), _1, 3)\n";
    std::cout << "    lambda: " << (gt_via_lambda(5) ? "真" : "假")
              << "，写法 [](int v){ return v > 3; }\n";
    std::cout << "    -> 后者可读、可内联、不会因为参数顺序绕晕，日常首选 lambda\n";
}

}  // namespace demo9_function

// ===========================================================================
// 10. chrono
// ===========================================================================
namespace demo10_chrono
{

// 一个通用的秒表：模板参数决定用哪个时钟，默认 steady_clock
template <typename Clock = std::chrono::steady_clock>
class Stopwatch
{
public:
    Stopwatch() : start_(Clock::now())
    {
    }

    void reset()
    {
        start_ = Clock::now();
    }

    // 返回 double 秒：duration<double> 的 Rep 是 double，转换不会截断
    double elapsed_seconds() const
    {
        return std::chrono::duration<double>(Clock::now() - start_).count();
    }

    long long elapsed_us() const
    {
        return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start_).count();
    }

private:
    typename Clock::time_point start_;
};

// C++11 没有 chrono 字面量（100ms 是 C++14），只能写全
std::chrono::milliseconds default_timeout()
{
    return std::chrono::milliseconds(100);
}

long long busy_work(int rounds)
{
    long long acc = 0;
    for (int i = 0; i < rounds; ++i)
    {
        acc += static_cast<long long>(i) * (i % 7) - (i >> 3);
    }
    return acc;
}

void run()
{
    std::cout << "\n--- 10. chrono ---\n";

    std::cout << "  duration = 数值 + 编译期有理数单位（std::ratio）\n";
    std::cout << "    milliseconds 的单位: " << std::chrono::milliseconds::period::num << '/'
              << std::chrono::milliseconds::period::den << " 秒\n";
    std::cout << "    nanoseconds  的单位: " << std::chrono::nanoseconds::period::num << '/'
              << std::chrono::nanoseconds::period::den << " 秒\n";

    std::cout << "\n  不丢精度的转换是隐式的，会丢精度的必须 duration_cast：\n";
    std::chrono::seconds sec(2);
    std::chrono::milliseconds ms = sec;  // 秒 -> 毫秒，放大，隐式 OK
    std::cout << "    seconds(2) 隐式转 milliseconds = " << ms.count() << " ms\n";

    std::chrono::milliseconds odd(2999);
    std::chrono::seconds truncated = std::chrono::duration_cast<std::chrono::seconds>(odd);
    std::cout << "    duration_cast<seconds>(2999ms) = " << truncated.count()
              << " s  <- 是截断，不是四舍五入\n";

    // 想要不丢精度就用浮点 Rep：Rep 是 double 时任何单位转换都是隐式合法的
    std::chrono::duration<double> exact = odd;
    std::cout << "    duration<double>(2999ms)       = " << std::fixed << std::setprecision(3)
              << exact.count() << " s  <- 换成浮点 Rep 就不丢精度\n";
    std::cout << std::defaultfloat << std::setprecision(6);

    std::cout << "\n  不同单位相加自动取 common_type（两个 ratio 的更细单位）：\n";
    std::chrono::milliseconds a(1);
    std::chrono::microseconds b(500);
    // 结果类型是 microseconds：编译期就决定好了，运行期没有任何单位判断
    std::chrono::microseconds mixed = a + b;
    std::cout << "    1ms + 500us = " << mixed.count() << " us\n";

    std::cout << "\n  三个时钟：\n";
    std::cout << "    steady_clock::is_steady        = "
              << (std::chrono::steady_clock::is_steady ? "真" : "假") << "（测耗时必须用它）\n";
    std::cout << "    system_clock::is_steady        = "
              << (std::chrono::system_clock::is_steady ? "真" : "假")
              << "（会被 NTP / 用户改动）\n";
    // high_resolution_clock 允许是别名，标准不保证它单调，所以测耗时不该用它
    std::cout << "    high_resolution_clock == steady_clock : "
              << (std::is_same<std::chrono::high_resolution_clock,
                               std::chrono::steady_clock>::value
                      ? "是"
                      : "否")
              << '\n';
    std::cout << "    high_resolution_clock == system_clock : "
              << (std::is_same<std::chrono::high_resolution_clock,
                               std::chrono::system_clock>::value
                      ? "是"
                      : "否")
              << "  <- libstdc++ 上它就是 system_clock 的别名，因此不单调\n";

    std::cout << "\n  时钟精度（period）：\n";
    std::cout << "    steady_clock 一个 tick = " << std::chrono::steady_clock::period::num << '/'
              << std::chrono::steady_clock::period::den << " 秒\n";

    std::cout << "\n  system_clock 与 time_t 互转（只有它有这个能力）：\n";
    std::chrono::system_clock::time_point now = std::chrono::system_clock::now();
    std::time_t tt = std::chrono::system_clock::to_time_t(now);
    char stamp[64] = {0};
    std::tm tm_buf;
    if (localtime_r(&tt, &tm_buf) != 0)
    {
        std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &tm_buf);
        std::cout << "    当前时间: " << stamp << '\n';
    }

    std::cout << "\n  time_point 的算术：\n";
    std::chrono::system_clock::time_point later = now + std::chrono::hours(24);
    std::cout << "    (now + 24h) - now = "
              << std::chrono::duration_cast<std::chrono::minutes>(later - now).count() << " 分钟\n";
    std::cout << "    自纪元起的小时数 = "
              << std::chrono::duration_cast<std::chrono::hours>(now.time_since_epoch()).count()
              << '\n';

    std::cout << "\n  Stopwatch 实测：\n";
    Stopwatch<> sw;
    long long r1 = busy_work(2000000);
    long long us1 = sw.elapsed_us();
    sw.reset();
    long long r2 = busy_work(4000000);
    long long us2 = sw.elapsed_us();
    std::cout << "    busy_work(2,000,000) 耗时 ≈ " << us1 << " us\n";
    std::cout << "    busy_work(4,000,000) 耗时 ≈ " << us2 << " us（大致翻倍）\n";
    std::cout << "    （校验和 " << r1 << " / " << r2 << "，防止循环被优化掉）\n";

    std::cout << "\n  类型安全 vs C++98 的「int timeout」：\n";
    std::chrono::milliseconds to = default_timeout();
    std::cout << "    default_timeout() = " << to.count()
              << " ms —— 单位写在类型里，传错单位是编译错误\n";
    std::cout << "    C++98 的 void wait(int timeout) 无法阻止调用者把秒当毫秒传\n";
}

}  // namespace demo10_chrono

// ===========================================================================
// 11. random
// ===========================================================================
namespace demo11_random
{

// 全篇使用固定种子：随机算法的可复现性对测试与文档核对都是必需的
const unsigned int kSeed = 20250729u;

void show_modulo_bias()
{
    std::cout << "  rand() % n 的模偏（modulo bias）数学解释：\n";
    // 假设引擎输出 [0, RAND_MAX]，共 M 个等概率值；取 % n
    const long long M = 32768;  // 典型的 RAND_MAX + 1（Windows / 某些实现）
    const long long n = 10000;
    long long full = M / n;              // 每个余数至少能拿到的次数
    long long extra = M % n;             // 前 extra 个余数多拿一次
    std::cout << "    设原始值域 M = " << M << "，要映射到 [0, " << n << ")\n";
    std::cout << "    M / n = " << full << "，M mod n = " << extra << '\n';
    std::cout << "    余数 0.." << (extra - 1) << " 各有 " << (full + 1) << " 个原像，概率 "
              << std::fixed << std::setprecision(6)
              << static_cast<double>(full + 1) / static_cast<double>(M) << '\n';
    std::cout << "    余数 " << extra << ".." << (n - 1) << " 各有 " << full << " 个原像，概率 "
              << static_cast<double>(full) / static_cast<double>(M) << '\n';
    std::cout << "    前者比后者高 " << std::setprecision(2)
              << (100.0 * (1.0 / static_cast<double>(full) )) << "%，n 越接近 M 越离谱\n";
    std::cout << std::defaultfloat << std::setprecision(6);
    std::cout << "    uniform_int_distribution 内部会「拒绝采样」，从根上消除这个偏差\n";
}

void show_engines()
{
    std::cout << "\n  同一个种子，不同引擎产生完全不同的序列：\n";
    std::mt19937 mt(kSeed);
    std::minstd_rand lcg(kSeed);
    std::mt19937_64 mt64(kSeed);

    std::cout << "    mt19937      前 3 个: " << mt() << ' ' << mt() << ' ' << mt() << '\n';
    std::cout << "    minstd_rand  前 3 个: " << lcg() << ' ' << lcg() << ' ' << lcg() << '\n';
    std::cout << "    mt19937_64   前 3 个: " << mt64() << ' ' << mt64() << ' ' << mt64() << '\n';
    // libstdc++ 用 uint_fast32_t 存状态字，在 x86-64 上它是 8 字节，所以是 624*8 而非 624*4
    std::cout << "    mt19937 状态大小 = " << sizeof(std::mt19937)
              << " 字节（624 个状态字 + 索引）\n";
    std::cout << "    minstd_rand 状态大小 = " << sizeof(std::minstd_rand)
              << " 字节（快，但质量差）\n";
    std::cout << "    mt19937::min() = " << std::mt19937::min()
              << ", max() = " << std::mt19937::max() << '\n';

    // 固定种子 -> 可复现；重新播同样的种子会得到同样的序列
    std::mt19937 again(kSeed);
    std::cout << "    重新用同种子构造，第 1 个数 = " << again()
              << "（与上面第一行首个数相同，可复现）\n";

    // seed_seq：把若干个数搅拌成高质量的初始状态（mt19937 需要 624 个字的种子）
    unsigned int entropy[3] = {1u, 2u, 3u};
    std::seed_seq seq(entropy, entropy + 3);
    std::mt19937 seeded(seq);
    std::cout << "    seed_seq{1,2,3} 播种后第 1 个数 = " << seeded() << '\n';
}

void show_distributions()
{
    std::cout << "\n  常用分布（引擎负责产生均匀位，分布负责塑形）：\n";
    std::mt19937 eng(kSeed);

    std::uniform_int_distribution<int> dice(1, 6);  // 闭区间 [1, 6]
    std::cout << "    uniform_int [1,6]   : ";
    for (int i = 0; i < 10; ++i)
    {
        std::cout << dice(eng) << ' ';
    }
    std::cout << '\n';

    std::uniform_real_distribution<double> unit(0.0, 1.0);  // 半开区间 [0, 1)
    std::cout << "    uniform_real [0,1)  : " << std::fixed << std::setprecision(4);
    for (int i = 0; i < 5; ++i)
    {
        std::cout << unit(eng) << ' ';
    }
    std::cout << std::defaultfloat << '\n';

    std::bernoulli_distribution coin(0.3);  // 30% 概率为 true
    int heads = 0;
    for (int i = 0; i < 10000; ++i)
    {
        if (coin(eng))
        {
            ++heads;
        }
    }
    std::cout << "    bernoulli(0.3) 10000 次得到 " << heads << " 次 true（期望 3000）\n";

    std::poisson_distribution<int> arrivals(4.0);
    std::cout << "    poisson(4.0)        : ";
    for (int i = 0; i < 10; ++i)
    {
        std::cout << arrivals(eng) << ' ';
    }
    std::cout << '\n';

    // discrete_distribution：按给定权重挑索引
    double weights[4] = {1.0, 1.0, 3.0, 5.0};
    std::discrete_distribution<int> weighted(weights, weights + 4);
    int counts[4] = {0, 0, 0, 0};
    for (int i = 0; i < 10000; ++i)
    {
        ++counts[weighted(eng)];
    }
    std::cout << "    discrete{1,1,3,5} 10000 次: " << counts[0] << ' ' << counts[1] << ' '
              << counts[2] << ' ' << counts[3] << "（期望 1000/1000/3000/5000）\n";
}

void show_normal_histogram()
{
    std::cout << "\n  normal_distribution(0, 1) 的 ASCII 直方图（200000 次采样，固定种子）：\n";

    std::mt19937 eng(kSeed);
    std::normal_distribution<double> gauss(0.0, 1.0);

    const int kBins = 25;
    const double kLo = -3.0;
    const double kHi = 3.0;
    const int kSamples = 200000;
    int bins[kBins];
    for (int i = 0; i < kBins; ++i)
    {
        bins[i] = 0;
    }

    int out_of_range = 0;
    for (int i = 0; i < kSamples; ++i)
    {
        double v = gauss(eng);
        // 必须先判断值域再算下标：static_cast<int> 是朝零取整，
        // 负的 -0.4 会变成 0 而不是 -1，直接算下标会把界外样本混进第 0 个桶
        if (v < kLo || v >= kHi)
        {
            ++out_of_range;
            continue;
        }
        int idx = static_cast<int>((v - kLo) / (kHi - kLo) * kBins);
        ++bins[idx];
    }

    int peak = *std::max_element(bins, bins + kBins);
    for (int i = 0; i < kBins; ++i)
    {
        double center = kLo + (kHi - kLo) * (static_cast<double>(i) + 0.5) / kBins;
        int width = peak > 0 ? bins[i] * 50 / peak : 0;
        std::cout << "    " << std::fixed << std::setprecision(2) << std::setw(6) << center << " |"
                  << std::string(static_cast<std::size_t>(width), '#') << ' ' << bins[i] << '\n';
    }
    std::cout << std::defaultfloat << std::setprecision(6);
    std::cout << "    |v| >= 3 的样本数 = " << out_of_range << " / " << kSamples << " = "
              << std::fixed << std::setprecision(3)
              << (100.0 * out_of_range / kSamples) << "%（正态分布理论值 0.270%）\n";
}

void show_pitfalls()
{
    std::cout << "\n  陷阱：每次循环都重建引擎\n";
    std::cout << "    错误写法（引擎在循环体内，每轮都用同样的种子）: ";
    for (int i = 0; i < 5; ++i)
    {
        std::mt19937 local(kSeed);  // 反面教材
        std::uniform_int_distribution<int> d(1, 100);
        std::cout << d(local) << ' ';
    }
    std::cout << " <- 全一样\n";

    std::cout << "    正确写法（引擎在循环外，只播种一次）    : ";
    std::mt19937 eng(kSeed);
    std::uniform_int_distribution<int> d(1, 100);
    for (int i = 0; i < 5; ++i)
    {
        std::cout << d(eng) << ' ';
    }
    std::cout << '\n';

    std::cout << "\n  std::shuffle 取代已被弃用/移除的 random_shuffle：\n";
    std::vector<int> deck;
    for (int i = 1; i <= 10; ++i)
    {
        deck.push_back(i);
    }
    std::mt19937 shuffler(kSeed);
    std::shuffle(deck.begin(), deck.end(), shuffler);  // 必须显式给引擎
    std::cout << "    洗牌后: ";
    for (std::size_t i = 0; i < deck.size(); ++i)
    {
        std::cout << deck[i] << ' ';
    }
    std::cout << '\n';

    std::cout << "\n  random_device：只用来播种，不要用来出大量随机数\n";
    std::random_device rd;
    std::cout << "    entropy() = " << rd.entropy() << "，min/max = " << rd.min() << '/' << rd.max()
              << '\n';
    std::cout << "    （本 demo 为了可复现没有用它的值播种；\n";
    std::cout << "      历史上 MinGW 的实现每次返回同一常量，是个著名的坑）\n";
}

void run()
{
    std::cout << "\n--- 11. random ---\n";
    show_modulo_bias();
    show_engines();
    show_distributions();
    show_normal_histogram();
    show_pitfalls();
}

}  // namespace demo11_random

// ===========================================================================
// 12. regex
// ===========================================================================
namespace demo12_regex
{

void run()
{
    std::cout << "\n--- 12. regex ---\n";

    // 原始字符串字面量让正则里的反斜杠不用二次转义
    std::cout << "  原始字符串字面量是写正则的必备搭档：\n";
    std::cout << "    传统写法: \"\\\\d{4}-\\\\d{2}-\\\\d{2}\"\n";
    std::cout << "    R 字面量: R\"(\\d{4}-\\d{2}-\\d{2})\"\n";

    // 编译正则有实打实的开销，所以 regex 对象要复用（这里放在函数内的 const 就够了）
    const std::regex date_re(R"((\d{4})-(\d{2})-(\d{2}))");

    std::cout << "\n  ① regex_match：要求整个字符串完全匹配\n";
    const char* dates[3] = {"2026-07-29", "日期 2026-07-29", "2026-7-29"};
    for (int i = 0; i < 3; ++i)
    {
        std::string s(dates[i]);
        std::cout << "    match(\"" << s << "\") = " << (std::regex_match(s, date_re) ? "真" : "假")
                  << '\n';
    }

    std::cout << "\n  ② regex_search：只要能找到子串就成功，并给出捕获组\n";
    std::string text = "发布于 2026-07-29，上一版是 2025-12-01。";
    std::smatch m;
    if (std::regex_search(text, m, date_re))
    {
        std::cout << "    m[0] 整体匹配 = \"" << m[0] << "\"，位置 " << m.position(0) << "，长度 "
                  << m.length(0) << '\n';
        std::cout << "    m[1] 年 = " << m[1] << ", m[2] 月 = " << m[2] << ", m[3] 日 = " << m[3]
                  << '\n';
        std::cout << "    m.size() = " << m.size() << "（整体 + 3 个分组）\n";
        std::cout << "    prefix = \"" << m.prefix() << "\"，suffix 开头 = \""
                  << m.suffix().str().substr(0, 12) << "...\"\n";
    }

    std::cout << "\n  ③ regex_replace：$1/$2 是反向引用\n";
    std::cout << "    默认           : " << std::regex_replace(text, date_re, "$3/$2/$1") << '\n';
    std::cout << "    format_no_copy : "
              << std::regex_replace(text, date_re, "[$1]", std::regex_constants::format_no_copy)
              << "  <- 未匹配部分被丢弃\n";
    std::cout << "    format_first_only: "
              << std::regex_replace(text, date_re, "<日期>",
                                    std::regex_constants::format_first_only)
              << '\n';

    std::cout << "\n  sregex_iterator：遍历所有匹配\n";
    std::sregex_iterator it(text.begin(), text.end(), date_re);
    std::sregex_iterator end;
    int idx = 0;
    for (; it != end; ++it)
    {
        std::cout << "    第 " << ++idx << " 处: " << it->str() << "（偏移 " << it->position()
                  << "）\n";
    }

    std::cout << "\n  sregex_token_iterator + 负 submatch 做 split：\n";
    std::string csv = "alice, 30 ,  beijing,,tester";
    const std::regex sep(R"(\s*,\s*)");
    std::sregex_token_iterator tok(csv.begin(), csv.end(), sep, -1);  // -1 = 取分隔符之间的部分
    std::sregex_token_iterator tok_end;
    int field = 0;
    for (; tok != tok_end; ++tok)
    {
        std::cout << "    字段[" << field++ << "] = \"" << *tok << "\"\n";
    }

    std::cout << "\n  只取某个分组的 token 迭代器：\n";
    std::string kv = "a=1;bb=22;ccc=333";
    const std::regex kv_re(R"((\w+)=(\d+))");
    std::vector<int> groups(1, 2);  // 只要第 2 组（值）
    std::sregex_token_iterator vals(kv.begin(), kv.end(), kv_re, groups);
    std::cout << "    所有值: ";
    for (; vals != tok_end; ++vals)
    {
        std::cout << *vals << ' ';
    }
    std::cout << '\n';

    std::cout << "\n  实用校验：\n";
    // 注意：真正符合 RFC 5322 的邮箱正则长达几千字符，实务上只做粗筛
    const std::regex email_re(R"([\w.%+-]+@[\w.-]+\.[A-Za-z]{2,})");
    const char* emails[3] = {"dev@example.com", "bad@@example.com", "no-at-sign.com"};
    for (int i = 0; i < 3; ++i)
    {
        std::string s(emails[i]);
        std::cout << "    邮箱 " << std::setw(18) << std::left << s << std::right << " -> "
                  << (std::regex_match(s, email_re) ? "通过" : "拒绝") << '\n';
    }

    // IPv4：分组里限定每段 0-255，纯正则就能做，但可读性已经在临界点了
    const std::regex ipv4_re(
        R"((25[0-5]|2[0-4]\d|1\d\d|[1-9]?\d)(\.(25[0-5]|2[0-4]\d|1\d\d|[1-9]?\d)){3})");
    const char* ips[3] = {"192.168.1.1", "255.255.255.255", "256.1.1.1"};
    for (int i = 0; i < 3; ++i)
    {
        std::string s(ips[i]);
        std::cout << "    IPv4 " << std::setw(18) << std::left << s << std::right << " -> "
                  << (std::regex_match(s, ipv4_re) ? "通过" : "拒绝") << '\n';
    }

    std::cout << "\n  提取日志字段：\n";
    const std::regex log_re(
        R"(^\[(\w+)\]\s+(\d{2}:\d{2}:\d{2})\s+(\w+):\s*(.*)$)");
    const char* lines[2] = {"[ERROR] 12:30:59 db: connection refused",
                            "[INFO] 12:31:00 http: 200 OK"};
    for (int i = 0; i < 2; ++i)
    {
        std::string s(lines[i]);
        std::smatch lm;
        if (std::regex_match(s, lm, log_re))
        {
            std::cout << "    级别=" << std::setw(5) << std::left << lm[1].str() << std::right
                      << " 时间=" << lm[2] << " 模块=" << std::setw(5) << std::left << lm[3].str()
                      << std::right << " 正文=\"" << lm[4] << "\"\n";
        }
    }

    std::cout << "\n  不同语法风格（默认 ECMAScript）：\n";
    std::string s = "abc123";
    std::regex ecma(R"(\d+)");
    std::regex basic("[0-9][0-9]*", std::regex_constants::basic);  // POSIX BRE 没有 \d
    std::cout << "    ECMAScript \\d+ 搜索到: " << (std::regex_search(s, ecma) ? "有" : "无")
              << '\n';
    std::cout << "    basic  [0-9][0-9]* 搜到: " << (std::regex_search(s, basic) ? "有" : "无")
              << '\n';
    std::regex icase(R"(ABC)", std::regex_constants::icase);
    std::cout << "    icase 忽略大小写匹配 abc: " << (std::regex_search(s, icase) ? "有" : "无")
              << '\n';

    std::cout << "\n  性能提示：编译 regex 有开销，务必复用对象\n";
    const int kRounds = 2000;
    std::string sample = "2026-07-29";
    demo10_chrono::Stopwatch<> sw;
    int hit1 = 0;
    for (int i = 0; i < kRounds; ++i)
    {
        std::regex fresh(R"((\d{4})-(\d{2})-(\d{2}))");  // 反面教材：循环里构造
        if (std::regex_match(sample, fresh))
        {
            ++hit1;
        }
    }
    long long us_rebuild = sw.elapsed_us();

    sw.reset();
    int hit2 = 0;
    for (int i = 0; i < kRounds; ++i)
    {
        if (std::regex_match(sample, date_re))  // 复用已编译的对象
        {
            ++hit2;
        }
    }
    long long us_reuse = sw.elapsed_us();

    std::cout << "    每轮重新构造 regex: " << us_rebuild << " us / " << kRounds << " 轮\n";
    std::cout << "    复用同一个 regex  : " << us_reuse << " us / " << kRounds << " 轮\n";
    if (us_reuse > 0)
    {
        std::cout << "    差距 ≈ " << (us_rebuild / us_reuse) << " 倍（命中数 " << hit1 << '/'
                  << hit2 << "，确认逻辑一致）\n";
    }
}

}  // namespace demo12_regex

// ===========================================================================
// 13. 其他标准库改进
// ===========================================================================
namespace demo13_misc
{

void print_nested(const std::exception& e, int depth)
{
    std::cout << "    " << std::string(static_cast<std::size_t>(depth) * 2, ' ') << "-> "
              << e.what() << '\n';
    try
    {
        std::rethrow_if_nested(e);
    }
    catch (const std::exception& inner)
    {
        print_nested(inner, depth + 1);
    }
}

void run()
{
    std::cout << "\n--- 13. 其他标准库改进 ---\n";

    std::cout << "  数值 <-> 字符串：\n";
    std::cout << "    to_string(3.14159) = " << std::to_string(3.14159) << '\n';
    std::cout << "    to_string(-42)     = " << std::to_string(-42) << '\n';
    std::cout << "    stoi(\"  123abc\")   = " << std::stoi("  123abc")
              << "（前导空白跳过，尾部忽略）\n";
    std::size_t consumed = 0;
    std::cout << "    stod(\"2.5e3xyz\")   = " << std::stod("2.5e3xyz", &consumed) << "，消耗了 "
              << consumed << " 个字符\n";
    std::cout << "    stol(\"ff\", 0, 16)  = " << std::stol("ff", 0, 16) << '\n';
    try
    {
        std::stoi("abc");
    }
    catch (const std::invalid_argument&)
    {
        std::cout << "    stoi(\"abc\") 抛 invalid_argument —— 而 atoi(\"abc\") 静默返回 0\n";
    }
    try
    {
        std::stoi("99999999999999999999");
    }
    catch (const std::out_of_range&)
    {
        std::cout << "    stoi(\"99999999999999999999\") 抛 out_of_range\n";
    }

    std::cout << "\n  新算法：\n";
    std::vector<int> v(10);
    std::iota(v.begin(), v.end(), 1);  // 填 1..10
    std::cout << "    iota 填充: ";
    for (std::size_t i = 0; i < v.size(); ++i)
    {
        std::cout << v[i] << ' ';
    }
    std::cout << '\n';
    bool positive = std::all_of(v.begin(), v.end(), [](int x) { return x > 0; });
    bool has_big = std::any_of(v.begin(), v.end(), [](int x) { return x > 9; });
    bool no_negative = std::none_of(v.begin(), v.end(), [](int x) { return x < 0; });
    std::cout << "    all_of(>0)  = " << (positive ? "真" : "假") << '\n';
    std::cout << "    any_of(>9)  = " << (has_big ? "真" : "假") << '\n';
    std::cout << "    none_of(<0) = " << (no_negative ? "真" : "假") << '\n';
    std::cout << "    is_sorted   = " << (std::is_sorted(v.begin(), v.end()) ? "真" : "假") << '\n';

    std::pair<std::vector<int>::iterator, std::vector<int>::iterator> mm =
        std::minmax_element(v.begin(), v.end());
    std::cout << "    minmax_element -> " << *mm.first << " / " << *mm.second
              << "（一次遍历同时拿到，比调两次 min/max 少一半比较）\n";

    std::vector<int> head(3);
    std::copy_n(v.begin(), 3, head.begin());
    std::cout << "    copy_n(3): " << head[0] << ' ' << head[1] << ' ' << head[2] << '\n';

    std::cout << "    next/prev: *next(begin,2) = " << *std::next(v.begin(), 2)
              << ", *prev(end) = " << *std::prev(v.end()) << '\n';

    std::cout << "\n  std::begin / std::end 自由函数：裸数组也能用\n";
    int raw[4] = {9, 8, 7, 6};
    std::sort(std::begin(raw), std::end(raw));
    std::cout << "    排序裸数组: " << raw[0] << ' ' << raw[1] << ' ' << raw[2] << ' ' << raw[3]
              << "（无需手写 raw + 4）\n";

    std::cout << "\n  算法版 std::move：搬走而不是拷贝\n";
    std::vector<std::string> src;
    src.push_back("alpha");
    src.push_back("beta");
    std::vector<std::string> dst(2);
    std::move(src.begin(), src.end(), dst.begin());
    std::cout << "    dst = " << dst[0] << ", " << dst[1] << "；src[0] 现在长度 = "
              << src[0].size() << "（被搬空，处于有效但未指定状态）\n";

    std::cout << "\n  vector 的 C++11 改进：\n";
    std::vector<int> big;
    big.reserve(1000);
    big.resize(10);
    std::cout << "    shrink_to_fit 前 capacity = " << big.capacity();
    big.shrink_to_fit();
    std::cout << "，之后 = " << big.capacity() << "（C++98 只能 swap 一个临时 vector）\n";
    std::cout << "    data() 直接拿连续缓冲区首址，非空: " << (big.data() != 0 ? "真" : "假")
              << '\n';
    std::vector<int>::const_iterator ci = big.cbegin();
    std::cout << "    cbegin/cend 无需容器本身是 const 就能拿常量迭代器，*cbegin = " << *ci
              << '\n';
    std::vector<int>::iterator after = big.erase(big.begin());
    std::cout << "    erase 现在返回下一个位置的迭代器，剩余 " << big.size() << " 个元素，"
              << "返回迭代器是否等于 begin: " << (after == big.begin() ? "真" : "假") << '\n';

    std::cout << "\n  string 的新保证：连续存储 + front/back/data\n";
    std::string s = "hello";
    std::cout << "    front = " << s.front() << ", back = " << s.back() << ", data 与 &s[0] 同址: "
              << (s.data() == &s[0] ? "真" : "假") << '\n';
    std::cout << "    C++11 禁止了 COW（写时拷贝），\n";
    std::cout << "    GCC 5 因此引入了 _GLIBCXX_USE_CXX11_ABI 双 ABI\n";

    std::cout << "\n  std::ratio：编译期有理数运算\n";
    typedef std::ratio_add<std::ratio<1, 3>, std::ratio<1, 6> > half;
    std::cout << "    1/3 + 1/6 = " << half::num << '/' << half::den << "（编译期已约分）\n";
    const bool less = std::ratio_less<std::ratio<1, 3>, std::ratio<1, 2> >::value;
    std::cout << "    ratio_less<ratio<1,3>, ratio<1,2>> = " << (less ? "真" : "假") << '\n';

    std::cout << "\n  std::addressof：绕过被重载的 operator&\n";
    int value = 7;
    std::cout << "    addressof(value) == &value: "
              << (std::addressof(value) == &value ? "真" : "假") << '\n';

    std::cout << "\n  <system_error>：可移植的错误码\n";
    std::error_code ec = std::make_error_code(std::errc::no_such_file_or_directory);
    std::cout << "    value = " << ec.value() << ", category = " << ec.category().name()
              << ", message = \"" << ec.message() << "\"\n";
    std::cout << "    转 bool 表示「是否出错」: " << (ec ? "真" : "假") << '\n';
    try
    {
        throw std::system_error(ec, "打开配置文件失败");
    }
    catch (const std::system_error& e)
    {
        std::cout << "    system_error::what() = \"" << e.what() << "\"\n";
    }

    std::cout << "\n  nested_exception：保留异常链而不丢底层原因\n";
    try
    {
        try
        {
            try
            {
                throw std::runtime_error("socket read 返回 -1");
            }
            catch (...)
            {
                std::throw_with_nested(std::runtime_error("解析响应失败"));
            }
        }
        catch (...)
        {
            std::throw_with_nested(std::runtime_error("请求 /api/v1/user 失败"));
        }
    }
    catch (const std::exception& e)
    {
        print_nested(e, 0);
    }

    std::cout << "\n  没赶上 C++11 的常用设施（方便定位版本）：\n";
    std::cout << "    make_unique -> C++14；string_view / optional / variant / any / filesystem\n";
    std::cout << "    / shared_mutex / try_emplace -> C++17；format / span / jthread -> C++20\n";
}

}  // namespace demo13_misc

// ===========================================================================
int main()
{
    std::cout << "===== C++11 标准库新设施 演示 =====\n";
    std::cout << "编译标准: " << __cplusplus << "（201103 即 C++11）\n";

    demo1_unique_ptr::run();
    demo2_shared_ptr::run();
    demo3_cycle::run();
    demo4_array::run();
    demo5_unordered::run();
    demo6_forward_list::run();
    demo7_emplace::run();
    demo8_tuple::run();
    demo9_function::run();
    demo10_chrono::run();
    demo11_random::run();
    demo12_regex::run();
    demo13_misc::run();

    std::cout << "\n===== 演示结束 =====\n";
    return 0;
}
