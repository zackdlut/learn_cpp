# C++14 标准库新特性：make_unique、_t 别名、异构查找、shared_timed_mutex

> C++14 的标准库改动几乎全是「C++11 忘了的东西」。其中三条有实测得出的硬收益：异构查找省掉临时对象、`make_shared` 省一次堆分配、读写锁让并发读真正并行。
> 配套代码：[`cpp14_stdlib_demo.cpp`](./cpp14_stdlib_demo.cpp.html)（已用 `g++ 13.3 -std=c++14 -Wall -Wextra -pthread` 验证通过，零警告）

## 目录

- [1. 概述](#1-概述)
- [2. std::make_unique](#2-stdmake_unique)
- [3. 元函数别名 _t](#3-元函数别名-_t)
- [4. 关联容器的异构查找](#4-关联容器的异构查找)
- [5. 通过类型寻址元组](#5-通过类型寻址元组)
- [6. std::shared_timed_mutex 与 shared_lock](#6-stdshared_timed_mutex-与-shared_lock)
- [7. std::integer_sequence](#7-stdinteger_sequence)
- [8. 其他较小的改进与弃用清单](#8-其他较小的改进与弃用清单)
- [9. 代码示例](#9-代码示例)
- [10. 速查表](#10-速查表)

---

## 1. 概述

| 特性 | C++11 的缺口 | 收益类型 |
|------|-------------|---------|
| `std::make_unique` | 有 `make_shared` 却没有 `make_unique`，纯属漏了 | 异常安全 |
| `_t` 元函数别名 | 每次都要写 `typename ...::type` | 可读性 |
| 关联容器异构查找 | 用 `const char*` 查 `map<string, V>` 会构造临时 `string` | **性能（实测省掉堆分配）** |
| `std::get<T>` | 元组只能用数字索引 | 可读性 + 抗重构 |
| `std::shared_timed_mutex` | 只有独占锁，读多写少的场景被迫串行 | **性能（实测并行读）** |
| `std::integer_sequence` | 展开参数包/元组要手写索引序列模板 | 可读性（并催生了 C++17 `std::apply`） |
| 标准库 UDL（`"s"`、`250ms`） | 有 UDL 机制但标准库自己不用 | 见[字面量篇](./cpp14_literals_and_init_tutorial.md) |
| 一批小设施 | `exchange`、`quoted`、`cbegin`、`is_final`… | 补齐 |

「补 C++11 的漏」这个定性很准确，但不要因此小看：本篇里 `make_unique` 和异构查找是日常代码里出现频率最高的两个 C++14 特性。

---

## 2. std::make_unique

### 2.1 C++11 为什么漏了它

C++11 有 `std::make_shared` 没有 `std::make_unique`，原因很简单——**忘了**。委员会后来在 N3656 里承认这是个疏漏（"this is an oversight"），C++14 补上。

在只能用 C++11 的项目里，自己写一个是标准做法，实现只有三行：

```cpp
template <typename T, typename... Args>
std::unique_ptr<T> make_unique(Args&&... args)
{
    return std::unique_ptr<T>(new T(std::forward<Args>(args)...));
}
```

### 2.2 真正的价值：异常安全

`make_unique` **不省堆分配**（实测 `unique_ptr<W>(new W)` 和 `make_unique<W>()` 都是 1 次分配）。它赢的是异常安全。

考虑这个调用：

```cpp
void consume(std::unique_ptr<Widget> a, std::unique_ptr<Widget> b);

// C++11 写法
consume(std::unique_ptr<Widget>(new Widget(1)), std::unique_ptr<Widget>(new Widget(2)));
```

C++14 及之前，**函数实参的求值顺序是未指定的**，编译器可以合法地生成这样的序列：

```
new Widget(1)                  ← 裸指针，还没人管
new Widget(2)                  ← 如果这里抛 bad_alloc 或构造函数抛异常…
unique_ptr 构造（接管第 1 个）    ← 永远执行不到
unique_ptr 构造（接管第 2 个）
```

第一个 `Widget` 就泄漏了：它的地址只存在于一个临时寄存器里，没有任何对象负责释放。

```cpp
// C++14 写法：没有泄漏窗口
consume(std::make_unique<Widget>(1), std::make_unique<Widget>(2));
```

因为 `make_unique` 内部「`new` 之后立刻构造 `unique_ptr`」是同一个函数调用里的事，中间不可能插入另一个 `new`。

（补充：C++17 收紧了求值顺序规则，要求单个函数调用的实参求值不能交错，这个特定的泄漏在 C++17 下不再发生。但 `make_unique` 依然是推荐写法——它更短，且「不写裸 `new`」本身就是好规则。）

### 2.3 顺带的好处

**① 不写 `new`。** 一条简单可执行的规则：代码里不出现裸 `new`/`delete`。有了 `make_unique` 和 `make_shared`，这条规则才真正可行。

**② 不必写两遍类型。**

```cpp
std::unique_ptr<Widget> a(new Widget);   // Widget 写了两遍
auto b = std::make_unique<Widget>();     // 一遍
```

**③ 数组形式会值初始化。**

```cpp
auto arr = std::make_unique<int[]>(5);   // 元素全是 0
// 对比：new int[5] 的元素是未初始化的垃圾值
```

### 2.4 make_unique vs make_shared：分配次数的差别

实测（配套示例用全局 `operator new` 计数器测的）：

| 写法 | 堆分配次数 | 说明 |
|------|-----------|------|
| `std::unique_ptr<W>(new W)` | 1 | 只有对象 |
| `std::make_unique<W>(...)` | 1 | 同上，**次数没变** |
| `std::shared_ptr<W>(new W)` | 2 | 对象一次 + 控制块一次 |
| `std::make_shared<W>(...)` | 1 | 对象与控制块合并在一块内存里 |

所以「`make_shared` 比 `shared_ptr(new)` 快」是真的（少一次分配、缓存局部性更好），而「`make_unique` 比 `unique_ptr(new)` 快」是**假的**——`unique_ptr` 没有控制块。

`make_shared` 的合并分配有一个反面：**只要还有 `weak_ptr` 存活，那块内存（包括对象占的部分）就不能归还**。对象很大且 `weak_ptr` 生命期很长时，用 `shared_ptr(new T)` 反而更省内存。

### 2.5 make_unique 做不到的事

| 情形 | 只能用 `unique_ptr(new ...)` |
|------|---------------------------|
| 自定义删除器 | `std::unique_ptr<FILE, int(*)(FILE*)> f(fopen(...), &fclose);` |
| 接管别人给的裸指针 | `std::unique_ptr<T> p(legacy_api_create());` |
| 用花括号初始化列表 | `make_unique<vector<int>>({1,2,3})` 无法推导 |
| 需要 `new (nothrow)` | `make_unique` 分配失败会抛 |

第三条的变通写法：

```cpp
auto v = std::make_unique<std::vector<int>>(std::initializer_list<int>{1, 2, 3});
```

原因是 `make_unique` 的参数是 `Args&&...`，而花括号初始化列表在模板实参推导里是**非推导语境**，必须显式写出 `std::initializer_list<int>`。

---

## 3. 元函数别名 _t

### 3.1 原理

C++11 的 `<type_traits>` 里每个「返回类型」的元函数都要写 `typename X<T>::type`。`typename` 是必需的——`X<T>::type` 是依赖名，编译器默认按「非类型」解析，必须显式告诉它这是个类型。

C++14 用**别名模板**（C++11 的特性）给每一个都加了 `_t` 简写：

```cpp
// 标准库里的实现就是一行
template <typename T>
using remove_reference_t = typename remove_reference<T>::type;
```

效果：

```cpp
// C++11
template <typename T>
typename std::remove_reference<typename std::remove_cv<T>::type>::type copy_of(T&& v);

// C++14
template <typename T>
std::remove_reference_t<std::remove_cv_t<T>> copy_of(T&& v);
```

SFINAE 约束的差别更明显：

```cpp
// C++11
template <typename T>
typename std::enable_if<std::is_integral<T>::value, T>::type twice(T v);

// C++14
template <typename T>
std::enable_if_t<std::is_integral<T>::value, T> twice(T v);
```

### 3.2 常用的 `_t` 别名

| C++11 写法 | C++14 简写 |
|-----------|-----------|
| `typename std::remove_reference<T>::type` | `std::remove_reference_t<T>` |
| `typename std::remove_cv<T>::type` | `std::remove_cv_t<T>` |
| `typename std::remove_pointer<T>::type` | `std::remove_pointer_t<T>` |
| `typename std::add_lvalue_reference<T>::type` | `std::add_lvalue_reference_t<T>` |
| `typename std::decay<T>::type` | `std::decay_t<T>` |
| `typename std::enable_if<C, T>::type` | `std::enable_if_t<C, T>` |
| `typename std::conditional<C, A, B>::type` | `std::conditional_t<C, A, B>` |
| `typename std::common_type<A, B>::type` | `std::common_type_t<A, B>` |
| `typename std::underlying_type<E>::type` | `std::underlying_type_t<E>` |
| `typename std::make_signed<T>::type` | `std::make_signed_t<T>` / `make_unsigned_t<T>` |
| `typename std::result_of<F(Args...)>::type` | `std::result_of_t<F(Args...)>` |
| `typename std::tuple_element<N, T>::type` | `std::tuple_element_t<N, T>` |
| `typename std::aligned_storage<N, A>::type` | `std::aligned_storage_t<N, A>` |

规律：**凡是有 `::type` 的都有 `_t`。**

### 3.3 `_v` 呢

C++14 **没有** `_v`（那是 C++17 的，靠变量模板实现）。所以在 C++14 里判断类还是要写 `::value`：

```cpp
static_assert(std::is_integral<T>::value, "");     // C++14
static_assert(std::is_integral_v<T>, "");          // C++17
```

用[变量模板](./cpp14_constexpr_and_variable_template_tutorial.md)自己补一行即可，语义与标准完全一致，将来升级 C++17 只需删掉自己的定义：

```cpp
template <typename T> constexpr bool is_integral_v = std::is_integral<T>::value;
```

### 3.4 一个容易忘的细节

`_t` 别名是**别名模板**，因此：

- **可以推导**：作为函数参数类型时，实参能反推模板参数（`typename X<T>::type` 属于非推导语境，做不到）。
- **不能特化**：想定制行为要去特化底层的类模板，不能特化 `_t` 别名。

C++11 项目里手写这些别名是常见做法，注意名字别和标准库撞（放自己的命名空间里）。

---

## 4. 关联容器的异构查找

这是 C++14 标准库里**性能收益最实在**的一条。

### 4.1 问题：一次查找，一次堆分配

`std::map<std::string, V>::find` 的参数类型是 `const key_type&`，也就是 `const std::string&`。用 `const char*` 去查，会**构造一个临时 `std::string`**：

```cpp
std::map<std::string, int> m = ...;
m.find("a-very-long-lookup-key");   // 构造临时 string → 超过 SSO 长度就是一次 malloc
```

对短字符串，小字符串优化（SSO，libstdc++ 是 15 字节）能避开分配；超过就是实打实的一次 `malloc` + 一次 `memcpy` + 一次 `free`，**而这次分配纯粹是为了满足参数类型**。在热路径上（比如每个请求查一次路由表）这是白扔的开销。

### 4.2 解法：透明比较器

C++14 给有序容器的查找函数加了**模板重载**，接受任意类型的键。但为了不破坏现有代码，这些重载只在比较器「声明自己是透明的」时才启用——即比较器有一个名为 `is_transparent` 的成员类型：

```cpp
// 标准库提供的透明比较器：std::less<void>，可以写成 std::less<>
namespace std {
template <> struct less<void> {
    using is_transparent = void;                       // 这个标签就是开关
    template <class T, class U>
    constexpr auto operator()(T&& t, U&& u) const -> decltype(...) { return t < u; }
};
}
```

用法只需改容器的第三个模板参数：

```cpp
std::map<std::string, int, std::less<>> m = ...;    // 注意 std::less<> 而不是 std::less<std::string>
m.find("a-very-long-lookup-key");                   // 零临时对象
```

`is_transparent` 只是一个**标签类型**，内容无关紧要，`void` 是惯例。SFINAE 检测它是否存在来决定要不要启用模板重载。这个设计的巧妙之处：**默认行为完全不变**，只有你主动写 `std::less<>` 才切换。

### 4.3 实测

配套示例用全局 `operator new` 计数器测量（键长 22 字节，超过 SSO）：

| 容器 | `find(const char*)` 的堆分配次数 |
|------|-------------------------------|
| `std::map<std::string, int>` | **1** |
| `std::map<std::string, int, std::less<>>` | **0** |

还有一个更强的证明。定义一个能和 `std::string` 比较、但**无法转换成** `std::string` 的类型：

```cpp
struct KeyView { const char* data; std::size_t size; };
bool operator<(const KeyView&, const std::string&);
bool operator<(const std::string&, const KeyView&);

std::set<std::string, std::less<>> names{"alpha", "beta", "gamma"};
names.find(KeyView{"beta", 4});      // 找到了
```

它能编译通过，就说明查找路径上根本没有构造 `std::string`。换成非透明比较器，实测报错：

```
error: no matching function for call to ‘std::set<std::string>::find(KeyView&)’
```

### 4.4 覆盖范围（C++14 的限制很具体）

| 成员函数 | C++14 支持异构查找？ |
|---------|-------------------|
| `find` | ✔ |
| `count` | ✔ |
| `lower_bound` / `upper_bound` | ✔ |
| `equal_range` | ✔ |
| `erase` | ✘（C++23 的 `P2077R3` 才加） |
| `extract` | ✘（C++23） |
| `operator[]` / `at` | ✘（至今没有） |
| `insert` | ✘（语义上也不合理，插入必须构造真键） |

| 容器 | 支持版本 |
|------|---------|
| `map` / `set` / `multimap` / `multiset` | **C++14** |
| `unordered_map` / `unordered_set` 等 | **C++20**（还需要透明的 `Hash`，即 `is_transparent` 的哈希器） |

### 4.5 使用场景

| 场景 | 做法 |
|------|------|
| 用 `const char*` 查 `map<string, V>` | 容器声明加 `std::less<>` |
| 用 `string_view` 查（C++17） | 同上，`string_view` 也能直接当键 |
| 键是重量级对象，查找只需其中一个字段 | 自定义透明比较器 |
| 复合键的部分匹配 | 透明比较器 + `lower_bound` |

**建议**：新写的 `std::map<std::string, V>` / `std::set<std::string>` 一律加 `std::less<>`。它没有任何代价（比较逻辑相同），却顺手关掉了一类隐藏分配。可以在代码规范里写一条：**以 `std::string` 为键的有序容器必须用 `std::less<>`。**

自定义透明比较器的写法：

```cpp
struct ByName
{
    using is_transparent = void;                                  // 别忘了这行
    bool operator()(const Person& a, const Person& b) const { return a.name < b.name; }
    bool operator()(const Person& a, const std::string& b) const { return a.name < b; }
    bool operator()(const std::string& a, const Person& b) const { return a < b.name; }
};
```

三个重载都要有，因为查找过程中两个方向的比较都会用到。

---

## 5. 通过类型寻址元组

### 5.1 原理

C++11 的 `std::get<N>(tuple)` 只能用编译期整数索引。C++14 加了按类型的重载：

```cpp
std::tuple<UserId, UserName, LoginCount> rec{UserId{1001}, UserName{"zack"}, LoginCount{42}};

std::get<0>(rec).value;             // C++11：数字索引
std::get<UserId>(rec).value;        // C++14：类型索引
std::get<LoginCount>(rec).value;
```

**硬性限制：该类型在元组里必须恰好出现一次。** 出现两次或零次都是编译错误：

```cpp
std::tuple<int, int> t;
std::get<int>(t);      // error: ambiguous
```

这个限制决定了它的适用范围：**只有「每个字段一个独立类型」的元组才用得上**，`tuple<int, int, double>` 这种用不了。

C++14 同时给 `std::pair` 加了按类型的 `get`：

```cpp
std::pair<int, std::string> p{7, "seven"};
std::get<std::string>(p);   // "seven"
std::get<int>(p);           // 7
```

### 5.2 使用场景

真正的价值是**抗重构**。数字索引把「字段位置」硬编码进了每个调用点，一旦调整元组里字段的顺序，所有 `std::get<N>` 都得跟着改，而且改错了很可能类型仍然兼容、编译通过、运行时出错。

配合「强类型包装」这个模式效果最好：

```cpp
struct UserId    { long value; };
struct UserName  { std::string value; };
struct LoginCount{ int value; };
using Record = std::tuple<UserId, UserName, LoginCount>;

// 顺序怎么调都不影响调用点
std::get<UserName>(rec).value;
```

| 场景 | 说明 |
|------|------|
| 元组当轻量结构体 | 字段用强类型包装，按类型访问 |
| 类型索引的配置容器 | `tuple<TimeoutCfg, RetryCfg, LogCfg>` |
| 编译期依赖注入 | 一个 `tuple` 存所有服务，按类型取 |
| 泛型代码里取特定类型的元素 | 不必知道它在第几位 |

**什么时候直接用 `struct`**：如果字段是固定的、有名字的、要传给别人的，`struct` 永远更清楚。元组适合泛型代码里「元素个数和类型由模板参数决定」的场合。C++17 的结构化绑定（`auto [id, name, count] = rec;`）在很多场景里比 `get` 更好读。

---

## 6. std::shared_timed_mutex 与 shared_lock

### 6.1 原理

C++11 只有独占互斥（`mutex`、`timed_mutex`、`recursive_mutex`），意味着「十个线程只是读同一份数据」也必须一个一个排队。C++14 加入读写锁（reader-writer lock）：

```cpp
std::shared_timed_mutex m;

// 读者：共享所有权，多个线程可同时持有
{
    std::shared_lock<std::shared_timed_mutex> lock(m);
    read_only_work();
}

// 写者：独占所有权
{
    std::unique_lock<std::shared_timed_mutex> lock(m);
    mutate();
}
```

两套接口：

| 操作 | 独占 | 共享 |
|------|------|------|
| 加锁 | `lock()` | `lock_shared()` |
| 尝试 | `try_lock()` | `try_lock_shared()` |
| 带超时 | `try_lock_for/until()` | `try_lock_shared_for/until()` |
| 解锁 | `unlock()` | `unlock_shared()` |
| RAII 封装 | `std::unique_lock` / `std::lock_guard` | **`std::shared_lock`** |

语义：可以有任意多个共享持有者，或者恰好一个独占持有者，两者不能同时存在。

**C++14 只有 `shared_timed_mutex`**，名字里的 `timed` 表示它必须支持带超时的接口。不带超时的、可能更轻量的 `std::shared_mutex` 是 C++17 加的。所以在 C++14 里即使不需要超时，也只能用这个。

### 6.2 实测：并行读是真的

配套示例里每个读操作内部 `sleep 40ms`，同时启 4 个读线程：

| 实现 | 4 个读线程的总耗时 |
|------|------------------|
| `shared_timed_mutex` + `shared_lock` | **40 ms**（并行，约等于一次读） |
| `std::mutex` + `lock_guard` | **161 ms**（串行，约等于四次读） |

一个典型的封装：

```cpp
class Registry
{
public:
    std::string get(const std::string& key) const
    {
        std::shared_lock<std::shared_timed_mutex> lock(mutex_);   // 共享
        auto it = data_.find(key);
        return it == data_.end() ? std::string{"<缺失>"} : it->second;
    }

    void set(const std::string& key, std::string value)
    {
        std::unique_lock<std::shared_timed_mutex> lock(mutex_);   // 独占
        data_[key] = std::move(value);
    }

private:
    mutable std::shared_timed_mutex     mutex_;   // const 成员函数里要加锁 → mutable
    std::map<std::string, std::string>  data_;
};
```

注意 `mutable`：`get()` 是 `const` 成员函数，但它需要修改互斥量的状态。这是 `mutable` 最正当的用途。

### 6.3 什么时候不要用它

**读写锁不是「比 mutex 更好的 mutex」。** 它内部要维护读者计数，加解锁的开销明显高于普通 `mutex`；而且共享锁的实现通常涉及原子变量的争用，读者之间也会互相干扰缓存行。

经验规则：

| 条件 | 建议 |
|------|------|
| 临界区很短（几十纳秒，比如读一个 `int`） | **用 `std::mutex`**，甚至 `std::atomic` |
| 读操作耗时明显（查树、遍历、拷贝大对象） | 用读写锁 |
| 读写比例接近 | 用 `std::mutex`，读写锁没好处 |
| 读远多于写（99:1）且读耗时不短 | 读写锁收益最大 |
| 数据几乎不变 | 考虑写时复制 + `shared_ptr` 原子替换，比任何锁都快 |
| 需要在读锁里升级成写锁 | **不支持**，`shared_lock` 无法原子升级（会死锁），必须先解锁再重新加独占锁并重新验证 |

最后一条是读写锁最常见的误用。正确写法：

```cpp
// 错误思路：持有共享锁时想升级 —— 标准不提供，手工实现必死锁
// 正确写法：解锁 → 加独占锁 → 重新检查（因为中间状态可能已被别人改了）
{
    std::shared_lock<std::shared_timed_mutex> r(m);
    if (cache_valid_) { return cache_; }
}   // 释放读锁
{
    std::unique_lock<std::shared_timed_mutex> w(m);
    if (!cache_valid_) { rebuild(); }   // 必须重新检查
    return cache_;
}
```

另外，标准**不保证公平性**，也不规定读者和写者谁优先。持续不断的读者理论上可以让写者饿死（libstdc++ 基于 pthread rwlock，行为随平台配置而定）。写延迟敏感的场景要自己测。

编译记得加 `-pthread`。

---

## 7. std::integer_sequence

### 7.1 原理

`std::integer_sequence<T, Vals...>` 是一个「只携带一串编译期整数」的空类型，配套的 `std::index_sequence<Is...>` 是 `integer_sequence<std::size_t, Is...>` 的别名，`std::make_index_sequence<N>` 生成 `0, 1, ..., N-1`。

```cpp
std::make_index_sequence<4>{}   // 就是 std::index_sequence<0, 1, 2, 3>{}
```

它解决的问题是：**参数包只能整体展开，无法「取第 i 个」**。要把一个 `tuple` 的元素铺开成函数实参，必须先有一串索引，才能写出 `std::get<Is>(t)...`。C++11 里这串索引要自己用模板递归生成（几乎每个库都有一份自己的 `index_sequence`），C++14 把它标准化了，而且主流实现用编译器内建（`__integer_pack`）直接生成，比模板递归快得多。

### 7.2 典型用法：手写 std::apply

`std::apply` 是 C++17 的，但用 `index_sequence` 在 C++14 里就能写出来：

```cpp
template <typename F, typename Tuple, std::size_t... I>
auto apply_impl(F&& f, Tuple&& t, std::index_sequence<I...>)
    -> decltype(std::forward<F>(f)(std::get<I>(std::forward<Tuple>(t))...))
{
    return std::forward<F>(f)(std::get<I>(std::forward<Tuple>(t))...);
}

template <typename F, typename Tuple>
decltype(auto) apply14(F&& f, Tuple&& t)
{
    constexpr std::size_t n = std::tuple_size<std::decay_t<Tuple>>::value;
    return apply_impl(std::forward<F>(f), std::forward<Tuple>(t), std::make_index_sequence<n>{});
}

apply14(sum3, std::make_tuple(1, 2, 3));   // 6
```

套路是固定的：**外层函数算出 N 并造一个 `index_sequence`，内层函数把索引包解出来用。**

### 7.3 其他用法

**遍历/打印 tuple**（C++14 没有折叠表达式，得用初始化列表技巧保证从左到右求值）：

```cpp
template <typename Tuple, std::size_t... I>
void print_impl(const Tuple& t, std::index_sequence<I...>)
{
    const int dummy[] = {0, ((std::cout << (I == 0 ? "" : ", ") << std::get<I>(t)), 0)...};
    (void)dummy;
}
```

C++17 的折叠表达式让它变成一行：`((std::cout << std::get<I>(t)), ...);`

**编译期生成数组**（配合[放松的 constexpr](./cpp14_constexpr_and_variable_template_tutorial.md)）：

```cpp
template <std::size_t... I>
constexpr std::array<std::size_t, sizeof...(I)> squares_impl(std::index_sequence<I...>)
{
    return {{(I * I)...}};
}
template <std::size_t N>
constexpr std::array<std::size_t, N> squares() { return squares_impl(std::make_index_sequence<N>{}); }

constexpr auto sq = squares<8>();   // 0 1 4 9 16 25 36 49
```

| 场景 | 说明 |
|------|------|
| 展开 tuple 到函数实参 | `apply` 模式 |
| 遍历 tuple 的每个元素 | 打印、序列化、比较 |
| 编译期生成数组/表 | 索引即输入 |
| 把 `array` 转成 `tuple`（或反之） | 逐元素取 |
| 给参数包编号 | 打印「第 i 个参数」 |

---

## 8. 其他较小的改进与弃用清单

### 8.1 新增

| 设施 | 头文件 | 作用 |
|------|--------|------|
| `std::exchange(obj, new_val)` | `<utility>` | 写入新值并返回旧值，一步完成 |
| `std::quoted` | `<iomanip>` | 带引号的字符串 I/O，能正确往返（含空格、引号、反斜杠） |
| `std::cbegin` / `cend` / `crbegin` / `crend` | `<iterator>` | 自由函数形式，**可用于裸数组** |
| `std::rbegin` / `rend` | `<iterator>` | 同上 |
| `std::make_reverse_iterator` | `<iterator>` | 免写 `std::reverse_iterator<decltype(it)>(it)` |
| `std::is_final<T>` | `<type_traits>` | 类是否标了 `final` |
| `std::is_null_pointer<T>` | `<type_traits>` | 是否 `std::nullptr_t` |
| `std::equal` / `mismatch` / `is_permutation` 的四迭代器版 | `<algorithm>` | 显式给出两个区间，长度不同不会读越界 |
| `std::less<>` 等透明比较器 | `<functional>` | 异构查找的钥匙（见第 4 节） |
| `std::owner_less<void>` | `<memory>` | `shared_ptr` 的透明所有者比较 |
| `std::tuple_element_t` 等 `_t` 别名 | 各处 | 见第 3 节 |
| 大量 `constexpr` 化 | `<array>`、`<complex>`、`<utility>`、迭代器 | 更多东西能在编译期用 |
| `std::result_of` 变得 SFINAE 友好 | `<type_traits>` | 推导失败不再是硬错误 |

`std::exchange` 最常见的用途是移动构造/赋值里重置源对象：

```cpp
Buffer(Buffer&& other) noexcept
    : data_(std::move(other.data_))
    , generation_(std::exchange(other.generation_, 0))   // 取旧值给自己，源置 0
{}
```

四迭代器版 `std::equal` 修的是一个真实的安全问题：

```cpp
std::vector<int> lhs{1, 2, 3}, rhs{1, 2, 3, 4};
std::equal(lhs.begin(), lhs.end(), rhs.begin());                 // true（只比前 3 个）
std::equal(lhs.begin(), lhs.end(), rhs.begin(), rhs.end());      // false（长度不同）
// 反过来 lhs 更长时，三参数版会读越界 —— 这是 UB
```

**新代码一律用四迭代器版。**

`std::cbegin` 的价值在于裸数组：

```cpp
int raw[5] = {1, 2, 3, 4, 5};
std::accumulate(std::cbegin(raw), std::cend(raw), 0);   // 15；成员函数写法对裸数组无能为力
```

### 8.2 C++14 的语言层小改动（常被漏掉）

| 改动 | 说明 |
|------|------|
| **带大小的释放函数**（N3778） | 新增 `operator delete(void*, std::size_t)` 重载。分配器可以少存一份「块多大」的元数据。GCC 用 `-fsized-deallocation` 控制（C++14 起默认开） |
| **允许合并/省略内存分配**（N3664） | 明确允许编译器合并、移动甚至完全删掉 `new` 表达式的分配。这让「循环里反复 `new`/`delete`」有被优化掉的可能 |
| 上下文转换的措辞澄清（N3323） | `if (x)` 之类语境里「转成 `bool`」的规则表述更精确 |

第一条是本篇配套示例里必须定义 `operator delete(void*, std::size_t)` 的原因——只重载无大小版本会导致释放走不到你的实现。

### 8.3 C++14 的弃用与移除

| 设施 | 状态 | 替代 |
|------|------|------|
| `std::random_shuffle` | C++14 弃用，C++17 移除 | `std::shuffle` + `<random>` 引擎 |
| `std::auto_ptr` | C++11 弃用，C++17 移除 | `std::unique_ptr` |
| `std::bind1st` / `bind2nd` | C++11 弃用，C++17 移除 | lambda（优先）或 `std::bind` |
| `std::ptr_fun` / `mem_fun` / `mem_fun_ref` | C++11 弃用，C++17 移除 | lambda 或 `std::mem_fn` |
| `std::unary_function` / `binary_function` | C++11 弃用，C++17 移除 | 直接写 `operator()` |
| `std::gets` | C++11 弃用，**C++14 移除** | `std::fgets` / `std::getline` |

`std::random_shuffle` 被弃用的原因值得知道：它的随机源是实现定义的（通常是 `rand()`），既没有质量保证、也不可复现、还不线程安全。`std::shuffle(first, last, engine)` 强制你显式给出引擎。

### 8.4 差点进 C++14 又被撤下的

| 设施 | 结局 |
|------|------|
| `std::optional` | 撤到 Library Fundamentals TS，C++17 进标准 |
| `std::dynarray`（运行期定长数组） | 被撤销，至今没进标准 |
| 运行期定长数组 VLA（语言特性） | 被撤销 |
| `std::string_view`（当时叫 `string_ref`） | C++17 |

这解释了 C++14 为什么显得单薄：原本计划的几个大件都推迟了。

---

## 9. 代码示例

配套文件 [`cpp14_stdlib_demo.cpp`](./cpp14_stdlib_demo.cpp.html)：

```bash
g++ -std=c++14 -Wall -Wextra -pthread docs/cpp14/cpp14_stdlib_demo.cpp -o /tmp/cpp14_std_demo
/tmp/cpp14_std_demo
```

| 命名空间 | 演示内容 |
|----------|---------|
| `alloc_stats`（工具） | 替换全局 `operator new` / `operator delete`（含 C++14 的带大小版本）来统计堆分配次数 |
| `demo1_make_unique` | 基本用法、异常安全窗口、数组形式的值初始化、四种写法的**实测分配次数**、`make_unique` 做不到的三种情形 |
| `demo2_alias_t` | `_t` 与 `::type` 的等价性（8 条 `static_assert`）、SFINAE 写法对比、自己补 `_v` |
| `demo3_heterogeneous` | `std::less<>` 前后的**实测分配次数**（1 → 0）、用不可转换的 `KeyView` 证明零临时对象、支持异构查找的成员函数清单 |
| `demo4_get_by_type` | 强类型字段的 `std::get<T>`、可写性、`pair` 版本、重复类型的编译错误说明 |
| `demo5_shared_mutex` | 读写锁封装、4 个读线程的**实测耗时对比**（40ms vs 161ms）、`try_lock_shared_for`、`mutable` 互斥量 |
| `demo6_integer_sequence` | 手写 `apply14`、打印任意 tuple、编译期平方表 |
| `demo7_small` | `exchange`（含移动构造用法）、`quoted` 往返、裸数组上的 `cbegin`/`crbegin`、`make_reverse_iterator`、`is_final`、`is_null_pointer`、三参数与四参数 `equal` 的差异 |

### 9.1 实测输出

```
--- 1. std::make_unique ---
  make_unique<int[]>(5) 的元素（值初始化）= 0 0 0 0 0   (new int[5] 不会置零)
  堆分配次数实测:
    unique_ptr<W>(new W)  = 1
    make_unique<W>(...)   = 1   (次数相同，赢的是异常安全，不是性能)
    shared_ptr<W>(new W)  = 2   (对象 + 控制块，两次)
    make_shared<W>(...)   = 1   (对象与控制块合并，一次)

--- 3. 关联容器的异构查找 ---
  map<string,int>              .find(const char*) 堆分配 1 次   (构造了临时 std::string)
  map<string,int,std::less<>>  .find(const char*) 堆分配 0 次   (直接比较，零临时对象)
  set<string, std::less<>>.find(KeyView{"beta"}) -> beta   (KeyView 不能转成 string)

--- 4. 通过类型寻址元组 std::get<T> ---
  std::get<UserId>(rec).value     = 1001
  std::get<UserName>(rec).value   = zack
  std::get<std::string>(pair) = seven , std::get<int>(pair) = 7

--- 5. std::shared_timed_mutex 与 std::shared_lock ---
  每个读操作内部 sleep 40ms，同时起 4 个读线程：
    shared_timed_mutex + shared_lock 总耗时 = 40 ms   (4 个读并行，约等于一次读)
    普通 mutex + lock_guard       总耗时 = 161 ms   (4 个读串行，约等于四次读)

--- 6. std::integer_sequence / index_sequence ---
  apply14(sum3, make_tuple(1,2,3)) = 6   (自己实现的 std::apply，C++17 才进标准)
  print_tuple(make_tuple(42, "text", 3.5)) = (42, text, 3.5)
  编译期生成的平方表 squares<8>() = 0 1 4 9 16 25 36 49

--- 7. 其他较小的标准库改进 ---
  std::exchange(a=5, 9) 返回旧值 5 , a 现在是 9
  移动构造里用 std::exchange 重置源对象：源 generation 3 -> 0 , 目标 = 3
  std::quoted 写出 = "路径 \"C:\\tmp\\a b\" 含引号与反斜杠"
  读回来是否与原串相同 = true   (普通 >> 会在空格处断开)
  std::cbegin/cend 作用于裸数组，累加 = 15
  is_final<Sealed> = true , is_final<Open> = false
  C++11 三参数 equal(...) = true   (只比前 3 个，长度不同也返回 true)
  C++14 四参数 equal(...) = false  (长度不同直接 false，且不会读越界)
```

---

## 10. 速查表

**必须记住的三条**

```cpp
auto p = std::make_unique<Widget>(args...);              // 不写裸 new
std::map<std::string, V, std::less<>> m;                 // 以 string 为键就加 std::less<>
std::shared_lock<std::shared_timed_mutex> lk(mutex_);    // 读多写少 + 读耗时长
```

**make_unique**

| 记住这一句 |
|-----------|
| 它不省分配，省的是异常安全窗口 |
| `make_shared` 省一次分配（1 vs 2），但 `weak_ptr` 会拖住整块内存 |
| `make_unique<T[]>(n)` 会值初始化，`new T[n]` 不会 |
| 自定义删除器、接管裸指针、花括号列表 → 仍用 `unique_ptr(new ...)` |

**`_t` 别名**

```cpp
typename std::X<T>::type   ->   std::X_t<T>       // 凡有 ::type 皆有 _t（C++14）
std::X<T>::value           ->   std::X_v<T>       // _v 是 C++17；C++14 自己写变量模板
```

**异构查找**

```cpp
std::map<std::string, V, std::less<>> m;   // 注意是 std::less<> 不是 std::less<std::string>
m.find("key"); m.count("key"); m.lower_bound("key"); m.equal_range("key");   // 都免临时对象
// erase / extract 要 C++23；unordered_* 要 C++20；operator[] / at 至今不支持

struct MyCmp { using is_transparent = void; /* 三个方向的 operator() */ };
```

**tuple 按类型取**

```cpp
std::get<UserName>(rec);   // 类型在元组里必须恰好出现一次，否则编译错误
std::get<int>(pair);       // pair 也支持（C++14）
```

**读写锁**

| 角色 | 写法 |
|------|------|
| 读 | `std::shared_lock<std::shared_timed_mutex> lk(m);` |
| 写 | `std::unique_lock<std::shared_timed_mutex> lk(m);` |
| 带超时的读 | `std::shared_lock<...> lk(m, 100ms); if (lk.owns_lock()) {...}` |
| `const` 成员函数里加锁 | 互斥量声明为 `mutable` |
| 不支持 | 读锁**升级**为写锁（必须先解锁再重新加，并重新检查） |
| C++17 | `std::shared_mutex`（不带超时，更轻量）、`std::scoped_lock` |

**index_sequence 套路**

```cpp
template <typename Tuple, std::size_t... I>
void impl(const Tuple& t, std::index_sequence<I...>) { /* 用 std::get<I>(t)... */ }

template <typename... Ts>
void front(const std::tuple<Ts...>& t) { impl(t, std::make_index_sequence<sizeof...(Ts)>{}); }
```

**小设施**

| 设施 | 一行说明 |
|------|---------|
| `std::exchange(a, b)` | 写入 `b`，返回旧的 `a`；移动构造里重置源对象的标准写法 |
| `std::quoted` | 带引号 I/O，能往返（空格、引号、反斜杠都保住） |
| `std::cbegin` / `crbegin` | 自由函数，裸数组也能用 |
| `std::make_reverse_iterator` | 免写一长串 `reverse_iterator<...>` |
| `std::is_final` / `is_null_pointer` | 补齐的 traits |
| 四迭代器 `equal` / `mismatch` / `is_permutation` | **新代码一律用这个**，三参数版会读越界 |
| 带大小的 `operator delete` | C++14 语言特性，重载 `operator delete` 时别漏 |

**弃用清单**

```
std::random_shuffle -> std::shuffle + <random> 引擎
std::auto_ptr       -> std::unique_ptr
bind1st / bind2nd   -> lambda
ptr_fun / mem_fun   -> lambda / std::mem_fn
std::gets           -> 已在 C++14 移除，用 std::getline
```

**编译选项**

```bash
g++ -std=c++14 -Wall -Wextra -pthread ...        # 用到 <thread>/<shared_mutex> 必须 -pthread
-Wdeprecated-declarations                        # 抓弃用设施（默认开）
-fsized-deallocation                             # 带大小的释放函数（C++14 默认开）
-fsanitize=thread                                # 抓读写锁用错造成的数据竞争
-D_GLIBCXX_ASSERTIONS                            # libstdc++ 边界检查
```

**版本演进**

| 能力 | C++11 | C++14 | C++17 | C++20 / 23 |
|------|-------|-------|-------|-----------|
| 智能指针工厂 | `make_shared` | **`make_unique`** | —— | `make_unique_for_overwrite` |
| traits 写法 | `::value` / `::type` | **`_t`** | `_v` | concepts |
| 异构查找 | 无 | **有序容器** | —— | 无序容器（C++20）、`erase`/`extract`（C++23） |
| tuple 访问 | `get<N>` | **`get<T>`** | 结构化绑定、`std::apply` | —— |
| 读写锁 | 无 | **`shared_timed_mutex`** | `shared_mutex`、`scoped_lock` | `jthread`、`latch`、`barrier`、`semaphore` |
| 参数包展开 | 手写递归 | **`index_sequence`** | 折叠表达式、`std::apply` | —— |
| 可选值 / 视图 | 无 | 无（被撤下） | `optional`、`variant`、`string_view` | —— |
| 并行算法 | 无 | 无 | 执行策略 | `ranges` |

---

## 参考

- 本仓库示例：[`cpp14_stdlib_demo.cpp`](./cpp14_stdlib_demo.cpp.html)
- 本仓库 C++14 系列：[总览](./cpp14_overview.md) · [泛型 lambda 与类型推导](./cpp14_lambda_and_deduction_tutorial.md) · [放松的 constexpr 与变量模板](./cpp14_constexpr_and_variable_template_tutorial.md) · [字面量与聚合初始化](./cpp14_literals_and_init_tutorial.md)
- 前置知识：[C++11 标准库新设施](../cpp11/cpp11_stdlib_tutorial.md) · [C++11 内存模型与并发](../cpp11/cpp11_concurrency_tutorial.md) · [C++11 编译期计算与变参模板](../cpp11/cpp11_constexpr_template_tutorial.md)
- cppreference：[`make_unique`](https://en.cppreference.com/w/cpp/memory/unique_ptr/make_unique) · [`shared_timed_mutex`](https://en.cppreference.com/w/cpp/thread/shared_timed_mutex) · [`shared_lock`](https://en.cppreference.com/w/cpp/thread/shared_lock) · [`integer_sequence`](https://en.cppreference.com/w/cpp/utility/integer_sequence) · [`std::less<void>`](https://en.cppreference.com/w/cpp/utility/functional/less_void) · [`exchange`](https://en.cppreference.com/w/cpp/utility/exchange) · [`quoted`](https://en.cppreference.com/w/cpp/io/manip/quoted)
- 标准提案：N3656（`make_unique`）· N3655（`_t` 别名）· N3657（异构查找）· N3670（`get<T>`）· N3659（`shared_timed_mutex`）· N3658（`integer_sequence`）· N3668（`exchange`）· N3654（`quoted`）· N3671（四迭代器算法）· N3778（带大小的释放函数）· N3664（允许合并分配）
