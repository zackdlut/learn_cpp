// alignof / alignas 配套示例
// 编译：g++ -std=c++20 -O2 -Wall -Wextra -pthread alignment_demo.cpp -o alignment_demo

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <memory>
#include <new>
#include <thread>
#include <type_traits>
#include <vector>

namespace {

void row(const char* name, std::size_t size, std::size_t align) {
    std::cout << "  " << std::left << std::setw(34) << name << " sizeof=" << std::right
              << std::setw(3) << size << "  alignof=" << std::setw(3) << align << '\n';
}

bool is_aligned(const void* p, std::size_t a) {
    return reinterpret_cast<std::uintptr_t>(p) % a == 0;
}

}  // namespace

// ---------------------------------------------------------------------------
// 1. 基本类型与常见类型的对齐要求
// ---------------------------------------------------------------------------
namespace demo_basic {

struct Empty {};
struct WithVptr {
    virtual ~WithVptr() = default;
};

void run() {
    std::cout << "--- 1. 基本类型的对齐 ---\n";
    row("char", sizeof(char), alignof(char));
    row("short", sizeof(short), alignof(short));
    row("int", sizeof(int), alignof(int));
    row("long", sizeof(long), alignof(long));
    row("long long", sizeof(long long), alignof(long long));
    row("float", sizeof(float), alignof(float));
    row("double", sizeof(double), alignof(double));
    row("long double", sizeof(long double), alignof(long double));
    row("void*", sizeof(void*), alignof(void*));
    row("std::max_align_t", sizeof(std::max_align_t), alignof(std::max_align_t));
    row("Empty (空类)", sizeof(Empty), alignof(Empty));
    row("WithVptr (含虚函数)", sizeof(WithVptr), alignof(WithVptr));

    // 数组的对齐 == 元素的对齐，与元素个数无关
    row("int[100]", sizeof(int[100]), alignof(int[100]));
    // 引用的对齐 == 被引用类型的对齐
    static_assert(alignof(int&) == alignof(int));
    // sizeof 一定是 alignof 的整数倍
    static_assert(sizeof(double) % alignof(double) == 0);
}

}  // namespace demo_basic

// ---------------------------------------------------------------------------
// 2. 对齐如何决定结构体布局：填充（padding）与成员重排
// ---------------------------------------------------------------------------
namespace demo_padding {

struct Bad {   // char a; [7 padding] double b; int c; [4 尾部 padding]
    char a;
    double b;
    int c;
};

struct Good {  // double b; int c; char a; [3 尾部 padding]
    double b;
    int c;
    char a;
};

void run() {
    std::cout << "\n--- 2. 结构体填充与成员重排 ---\n";
    row("Bad  {char, double, int}", sizeof(Bad), alignof(Bad));
    row("Good {double, int, char}", sizeof(Good), alignof(Good));

    std::cout << "  Bad  各成员偏移: a=" << offsetof(Bad, a) << " b=" << offsetof(Bad, b)
              << " c=" << offsetof(Bad, c) << '\n';
    std::cout << "  Good 各成员偏移: b=" << offsetof(Good, b) << " c=" << offsetof(Good, c)
              << " a=" << offsetof(Good, a) << '\n';
    std::cout << "  仅调整声明顺序即可省下 " << sizeof(Bad) - sizeof(Good) << " 字节/对象\n";

    // 结构体的对齐 = 所有成员中最大的那个对齐
    static_assert(alignof(Bad) == alignof(double));
}

}  // namespace demo_padding

// ---------------------------------------------------------------------------
// 3. alignas 的三个使用位置
// ---------------------------------------------------------------------------
namespace demo_alignas {

// (a) 作用在类型上：所有该类型的对象都被强制对齐
struct alignas(64) CacheLineAligned {
    int value;
};

// (b) 作用在非静态数据成员上
struct Mixed {
    char head;
    alignas(16) int body;  // body 被推到 16 字节边界
    char tail;
};

// (c) alignas(类型)：等价于 alignas(alignof(类型))
struct alignas(double) AsDouble {
    char c;
};

// 多个 alignas 并存时取最严格（最大）的那个
struct alignas(8) alignas(32) MaxWins {
    char c;
};

void run() {
    std::cout << "\n--- 3. alignas 的用法 ---\n";
    row("alignas(64) CacheLineAligned", sizeof(CacheLineAligned), alignof(CacheLineAligned));
    row("Mixed {char, a(16)int, char}", sizeof(Mixed), alignof(Mixed));
    row("alignas(double) AsDouble", sizeof(AsDouble), alignof(AsDouble));
    row("alignas(8) alignas(32) MaxWins", sizeof(MaxWins), alignof(MaxWins));
    std::cout << "  Mixed 成员偏移: head=" << offsetof(Mixed, head)
              << " body=" << offsetof(Mixed, body) << " tail=" << offsetof(Mixed, tail) << '\n';

    // (d) 作用在局部变量上
    alignas(32) int buf[8];
    std::cout << "  局部变量 alignas(32) int buf[8] 地址 32 字节对齐? " << std::boolalpha
              << is_aligned(buf, 32) << '\n';

    // 注意：sizeof 会被撑大到对齐的整数倍
    static_assert(sizeof(CacheLineAligned) == 64);
}

}  // namespace demo_alignas

// ---------------------------------------------------------------------------
// 4. 超对齐类型的动态分配（C++17 起 new/delete 自动处理）
// ---------------------------------------------------------------------------
namespace demo_alloc {

struct alignas(64) Over {
    double data[4];
};

void run() {
    std::cout << "\n--- 4. 超对齐类型的分配 ---\n";
    std::cout << "  Over 是扩展对齐类型? " << std::boolalpha
              << (alignof(Over) > alignof(std::max_align_t)) << '\n';

    // C++17 起 new 会自动调用 operator new(size, align_val_t)
    Over* p = new Over;
    std::cout << "  new Over        对齐到 64? " << is_aligned(p, 64) << '\n';
    delete p;

    // 标准容器（C++17 起）也正确支持超对齐元素
    std::vector<Over> v(3);
    std::cout << "  vector<Over>[0] 对齐到 64? " << is_aligned(&v[0], 64) << '\n';

    // C 风格：std::aligned_alloc(对齐, 大小)，大小必须是对齐的整数倍
    void* raw = std::aligned_alloc(64, 128);
    std::cout << "  aligned_alloc   对齐到 64? " << is_aligned(raw, 64) << '\n';
    std::free(raw);

    // malloc 只保证 max_align_t 的对齐，不能用于超对齐类型
    void* m = std::malloc(128);
    std::cout << "  malloc          对齐到 64? " << is_aligned(m, 64) << "（不保证，仅供观察）\n";
    std::free(m);
}

}  // namespace demo_alloc

// ---------------------------------------------------------------------------
// 5. 在原始缓冲区上手工放置对象：alignas + placement new + std::align
// ---------------------------------------------------------------------------
namespace demo_storage {

struct Widget {
    int id;
    double weight;
    Widget(int i, double w) : id(i), weight(w) {}
};

void run() {
    std::cout << "\n--- 5. 手工对齐存储 ---\n";

    // 用 alignas + std::byte 数组代替已被 C++23 弃用的 std::aligned_storage
    alignas(Widget) std::byte storage[sizeof(Widget)];
    Widget* w = new (storage) Widget{7, 1.5};
    std::cout << "  placement new 构造: id=" << w->id << " weight=" << w->weight << '\n';
    std::cout << "  storage 满足 Widget 对齐? " << std::boolalpha
              << is_aligned(storage, alignof(Widget)) << '\n';
    w->~Widget();

    // std::align：在一段未对齐的内存里切出满足对齐要求的子区间
    alignas(1) char pool[128];
    void* ptr = pool + 1;           // 故意从一个奇数地址开始
    std::size_t space = sizeof(pool) - 1;
    void* aligned = std::align(64, sizeof(Widget), ptr, space);
    std::cout << "  std::align 找到 64 字节对齐位置? " << (aligned != nullptr) << '\n';
    std::cout << "  向后推进了 " << static_cast<char*>(aligned) - (pool + 1)
              << " 字节，剩余可用 " << space << " 字节\n";
}

}  // namespace demo_storage

// ---------------------------------------------------------------------------
// 6. 最实用的场景：用 alignas 消除伪共享（false sharing）
// ---------------------------------------------------------------------------
namespace demo_false_sharing {

constexpr int kThreads = 4;
constexpr long kIters = 20'000'000;

struct Packed {                       // 4 个计数器挤在同一条缓存行里
    std::atomic<long> counter{0};
};

// 用标准提供的缓存行宽度，比硬编码 64 更可移植
struct alignas(std::hardware_destructive_interference_size) Padded {
    std::atomic<long> counter{0};     // 每个计数器独占一条缓存行
};

template <typename T>
long benchmark() {
    std::vector<T> counters(kThreads);
    auto start = std::chrono::steady_clock::now();
    std::vector<std::thread> threads;
    threads.reserve(kThreads);
    for (int i = 0; i < kThreads; ++i) {
        threads.emplace_back([&counters, i] {
            for (long n = 0; n < kIters; ++n)
                counters[i].counter.fetch_add(1, std::memory_order_relaxed);
        });
    }
    for (auto& t : threads) t.join();
    auto end = std::chrono::steady_clock::now();
    return std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count();
}

void run() {
    std::cout << "\n--- 6. 伪共享实测（" << kThreads << " 线程 x " << kIters << " 次原子自增）---\n";
    std::cout << "  hardware_destructive_interference_size = "
              << std::hardware_destructive_interference_size << '\n';
    std::cout << "  sizeof(Packed)=" << sizeof(Packed) << "  sizeof(Padded)=" << sizeof(Padded)
              << '\n';
    long t_packed = benchmark<Packed>();
    long t_padded = benchmark<Padded>();
    std::cout << "  未对齐（伪共享）: " << t_packed << " ms\n";
    std::cout << "  alignas(64) 后 : " << t_padded << " ms\n";
    if (t_padded > 0)
        std::cout << "  加速比: " << std::fixed << std::setprecision(2)
                  << static_cast<double>(t_packed) / static_cast<double>(t_padded) << "x\n";
}

}  // namespace demo_false_sharing

// ---------------------------------------------------------------------------
// 7. 编译期查询：type_traits 与模板中的对齐
// ---------------------------------------------------------------------------
namespace demo_traits {

// 判断一个类型是否是「扩展对齐（over-aligned）」类型
template <typename T>
inline constexpr bool is_over_aligned_v = alignof(T) > alignof(std::max_align_t);

struct alignas(128) Huge {
    char c;
};

void run() {
    std::cout << "\n--- 7. 编译期查询 ---\n";
    static_assert(std::alignment_of<double>::value == alignof(double));
    static_assert(std::alignment_of_v<int> == alignof(int));
    static_assert(!is_over_aligned_v<double>);
    static_assert(is_over_aligned_v<Huge>);
    std::cout << "  alignment_of_v<int> = " << std::alignment_of_v<int> << '\n';
    std::cout << "  is_over_aligned_v<Huge> = " << std::boolalpha << is_over_aligned_v<Huge>
              << "  (alignof=" << alignof(Huge) << ")\n";
}

}  // namespace demo_traits

int main() {
    demo_basic::run();
    demo_padding::run();
    demo_alignas::run();
    demo_alloc::run();
    demo_storage::run();
    demo_false_sharing::run();
    demo_traits::run();
    return 0;
}
