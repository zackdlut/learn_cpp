# C++11 移动语义与右值引用

> 从「值类别到底是什么」讲起，把移动语义、完美转发、五法则一次讲透。
> 配套代码：[`cpp11_move_semantics_demo.cpp`](./cpp11_move_semantics_demo.cpp.html)（已用 `g++ 13.3 -std=c++11 -Wall -Wextra` 验证通过，零警告）

## 目录

- [1. 问题背景：C++98 的拷贝之痛](#1-问题背景c98-的拷贝之痛)
- [2. 值类别：一切的基础](#2-值类别一切的基础)
- [3. 右值引用](#3-右值引用)
- [4. 移动构造函数与移动赋值运算符](#4-移动构造函数与移动赋值运算符)
- [5. std::move](#5-stdmove)
- [6. 完美转发与 std::forward](#6-完美转发与-stdforward)
- [7. 返回值优化与移动的关系](#7-返回值优化与移动的关系)
- [8. 移动语义的工程实践](#8-移动语义的工程实践)
- [9. 速查表](#9-速查表)
- [参考](#参考)

---

## 1. 问题背景：C++98 的拷贝之痛

### 1.1 一个持有堆缓冲区的类

C++ 的对象模型里，「值」是第一等公民。一个持有堆资源的类必须遵守 C++98 的**三法则**（Rule of Three）：只要你写了析构函数，就得同时写拷贝构造和拷贝赋值，否则默认的逐成员拷贝会让两个对象持有同一个指针，析构时 double free。

```cpp
class LegacyBuffer            // 一字不差的 C++98 写法
{
public:
    LegacyBuffer(std::size_t n) : data_(new char[n]), size_(n) {}
    ~LegacyBuffer() { delete[] data_; }

    LegacyBuffer(const LegacyBuffer& o) : data_(new char[o.size_]), size_(o.size_)
    {
        std::memcpy(data_, o.data_, size_);      // 唯一可用的复制方式：深拷贝
    }

    LegacyBuffer& operator=(const LegacyBuffer& o) { /* 分配 + memcpy + 释放旧的 */ }

private:
    char* data_;
    std::size_t size_;
};
```

问题在于：**C++98 里「复制」是唯一的传值手段**。哪怕源对象下一行就要销毁，编译器也只能走深拷贝，因为语言无法表达「这个对象我不要了，你直接把它的资源拿走」。

### 1.2 实测：拷贝发生了多少次

配套示例 `demo1_copy_cost` 用一个 1024 字节的 `LegacyBuffer` 跑了六种典型场景，`bytes_copied` 是 `memcpy` 真正搬动的字节数：

```
  (a) 按值传参 1 个 1024 字节的对象
    >> 按值传参：构造=1 拷贝构造=1 ... 深拷贝字节=1024
  (c) 往 vector 里放 4 个元素（含扩容重定位）
    >> vector 4 次 push_back：构造=4 拷贝构造=7 ... 深拷贝字节=7168
  (d) C++98 的 swap 技巧：三次深拷贝
    >> 三步走 swap：构造=2 拷贝构造=1 拷贝赋值=2 ... 深拷贝字节=3072
  (e) 输出参数惯用法
    >> 输出参数：构造=2 拷贝赋值=1 ... 深拷贝字节=1024
```

第 (c) 项最刺眼：只放进 4 个元素，却发生了 **7 次深拷贝、7168 字节的复制**。因为 `vector` 的容量按 1→2→4→8 增长，每次扩容都要把已有元素**逐个深拷贝**到新缓冲区，然后把旧的全部析构。4 次 `push_back` = 4 次元素拷贝 + 3 次扩容重定位拷贝。

第 (b) 项「按值返回局部对象」在默认构建下是 0 次拷贝，那是编译器的 RVO 在帮忙（详见[第 7 节](#7-返回值优化与移动的关系)）；一旦用 `-fno-elide-constructors` 关掉这个优化，同一份代码就变成：

```
    >> 按值返回：构造=1 拷贝构造=2 ... 深拷贝字节=2048
```

这才是 C++98 标准**保证**的语义下限。RVO 在当年是「编译器可能帮你，也可能不帮」的运气问题，写库的人不敢依赖它。

### 1.3 C++98 的四种绕法，以及它们各自的代价

| 绕法 | 做法 | 代价 |
|------|------|------|
| **返回裸指针** | `LegacyBuffer* make();` | 所有权靠注释约定。谁 delete？漏了泄漏，重复了崩溃；异常路径上更是雷区 |
| **输出参数** | `void fill(LegacyBuffer& out);` | 调用方被迫先构造一个「空壳」再覆盖；接口无法返回 `const` 对象；无法用在表达式里；仍有一次赋值拷贝 |
| **swap 技巧** | `container.swap(tmp)` 代替赋值 | 只在「交换」这一个动作上省钱，且需要类型自己提供 O(1) 的 `swap`；语义扭曲（想表达「给我」，写出来是「换一下」） |
| **写时复制（COW）** | 引用计数 + 惰性深拷贝 | 见下文 |

**为什么 `std::string` 的 COW 被标准禁掉了**

COW 曾是 GCC `std::string` 的实现方式：拷贝只加引用计数，直到有人写才真正分裂。它在 C++11 里变得**不合规**，有两条硬理由：

1. **迭代器与引用的失效规则**。标准列举了哪些操作会让 `std::string` 的引用、指针、迭代器失效，而调用非 `const` 的 `operator[]`、`data()`、`begin()` 不在列表里。但 COW 实现遇到共享状态时，这些调用必须先「分裂」出一份私有副本，之前拿到的引用立刻悬垂 —— 直接违反标准。
2. **数据竞争规则**。C++11 首次有了内存模型，规定对不同对象调用 `const` 成员函数不得引入数据竞争。两个共享同一缓冲区的 `string` 分处两个线程，各自的读操作要维护同一个引用计数，只能上原子操作 —— 于是**单线程程序也要为多线程付原子递增的代价**，而这恰恰是 COW 想省的那点开销。

GCC 因此在 GCC 5 引入了新 ABI（`_GLIBCXX_USE_CXX11_ABI=1`），把 COW 换成了 SSO（短字符串优化）+ 移动语义。这段历史说明：**COW 是在语言缺乏「转移所有权」表达能力时的将就方案，移动语义才是正解**。

### 1.4 移动语义解决的到底是什么

一句话：**给语言加一种表达能力，让函数能知道「实参是个马上就要死的临时对象」，从而选择窃取资源而不是复制资源。**

```cpp
Buffer a(1024, "a");
Buffer b(1024, "b");
std::swap(a, b);     // C++11：3 次移动，深拷贝字节 = 0
```

配套示例 `demo9_practice` 实测：

```
    std::swap(Buffer, Buffer)     拷贝构造=0 移动构造=1 拷贝赋值=0 移动赋值=2
    深拷贝字节数 = 0
```

同一个 `std::swap`，同样的三步走结构，从 3072 字节的 `memcpy` 降到 0 字节 —— 只搬了 3 次指针。

---

## 2. 值类别：一切的基础

移动语义的所有规则都建立在「表达式的值类别」之上。不把这一节搞清楚，后面的 `std::move`、`std::forward`、重载决议全都只能靠背。

### 2.1 C++11 重新划分了值类别

C++98 只有 lvalue 和 rvalue 两类。C++11 引入右值引用后，需要区分「可以被窃取资源、但仍然有地址的对象」（比如 `std::move(x)` 的结果）和「压根没有地址的纯值」（比如 `42`），于是把分类细化成三个基本类别和两个复合类别：

```
                            expression（表达式）
                                    │
                ┌───────────────────┴───────────────────┐
             glvalue                                  rvalue
    generalized lvalue：有身份                 有资格被移动（movable）
      （identity：可取地址、可命名）
                │                                       │
        ┌───────┴───────┐                     ┌─────────┴─────────┐
     lvalue          xvalue ══════ 同一个类别 ══════ xvalue      prvalue
                                （xvalue 同时属于 glvalue 和 rvalue）

  lvalue   有身份、不可移动   变量名、返回 T& 的函数调用、*p、a[i]、字符串字面量
  xvalue   有身份、可移动     std::move(x)、返回 T&& 的函数调用、xvalue 的成员
  prvalue  无身份、可移动     42、a + b、返回 T 的函数调用、临时对象、this
```

三个基本类别（lvalue / xvalue / prvalue）互不重叠，覆盖全部表达式；glvalue 和 rvalue 是它们的并集。名字里的 x 是 e**x**piring 的意思，中文叫**将亡值**。

### 2.2 两条判定直觉

标准的分类可以完全还原成两个二元维度：

| | **可移动**（movable） | **不可移动** |
|---|---|---|
| **有身份**（identity，可取地址/可命名） | **xvalue** | **lvalue** |
| **无身份** | **prvalue** | 不存在这种表达式 |

- **有身份** = 这个表达式指代一个确定的、你能取地址的对象。`int x; &x` 合法，所以 `x` 有身份。`&42` 非法，所以 `42` 没有身份。
- **可移动** = 语言允许把它的资源偷走。判据是「编译器认为没人会再通过其他途径观察到它」。

`std::move(x)` 做的事正是**保留身份、加上「可移动」标记**：从 lvalue 变成 xvalue。它一个字节都没搬。

### 2.3 常见表达式的值类别速查

| 表达式 | 值类别 | 说明 |
|--------|--------|------|
| `x`（变量名、函数名） | lvalue | 有名字必然有身份 |
| `"hello"` | **lvalue** | 字符串字面量是个静态存储期的 `const char[6]` **对象**，可以取地址 |
| `42`、`3.14`、`true`、`nullptr` | prvalue | 除字符串外的字面量都没有地址 |
| `a + b`、`a * b`、`a == b` | prvalue | 内建运算符产生新值 |
| `a++`（后置） | prvalue | 返回递增前的**副本** |
| `++a`（前置） | lvalue | 返回对象**本身** |
| `f()` 声明为 `T f()` | prvalue | 返回值是临时对象 |
| `f()` 声明为 `T& f()` | lvalue | 引用回既存对象 |
| `f()` 声明为 `T&& f()` | **xvalue** | 有身份，且被标记为可移动 |
| `std::move(x)` | xvalue | 就是一个返回 `T&&` 的函数 |
| `static_cast<T&&>(x)` | xvalue | `std::move` 的本体 |
| `a[i]`（数组或重载返回 `T&`） | lvalue | 指代确定的元素 |
| `p->m`、`s.m`（`s` 是 lvalue） | lvalue | 成员随对象 |
| `std::move(s).m` | **xvalue** | 对 xvalue 做成员访问，结果也是 xvalue（非静态数据成员） |
| `cond ? a : b`（两边同类型 lvalue） | lvalue | 两边都是 prvalue 时结果是 prvalue |
| lambda 表达式 `[]{}` | prvalue | 现场构造一个闭包对象 |
| `this` | prvalue | 它是个指针**值**，不是变量，`&this` 非法 |
| `throw expr` | prvalue | 类型为 `void` |

配套示例 `demo2_value_category` 把这张表全部做成了 `static_assert`，编译能过就等于表是对的：

```cpp
// decltype((expr)) 的规则：lvalue -> T&，xvalue -> T&&，prvalue -> T
// 反过来看引用性，就能唯一还原出表达式的值类别
template <typename T>
constexpr Cat cat_of()
{
    return std::is_lvalue_reference<T>::value
               ? LVALUE
               : (std::is_rvalue_reference<T>::value ? XVALUE : PRVALUE);
}

static_assert(cat_of<decltype((x))>() == LVALUE, "变量名是 lvalue");
static_assert(cat_of<decltype(("hi"))>() == LVALUE, "字符串字面量是 lvalue（是数组对象）");
static_assert(cat_of<decltype((x++))>() == PRVALUE, "后置 ++ 返回旧值的副本");
static_assert(cat_of<decltype((++x))>() == LVALUE, "前置 ++ 返回对象本身");
static_assert(cat_of<decltype((std::move(r).name))>() == XVALUE, "xvalue 的成员是 xvalue");
```

注意**必须写双层括号** `decltype((expr))`。单层的 `decltype(x)` 对变量名有特殊规则，直接给出声明类型 `int`；加上括号才走「按表达式的值类别决定」那条通路。这个技巧只依赖 `<type_traits>`，不产生任何运行期代码。

C++11 里 lambda 表达式**不允许出现在不求值语境**（`decltype` 的操作数就是不求值语境），所以表里的 lambda 一行没法用 `static_assert` 验证 —— 这条限制到 C++20 才解除。

### 2.4 最重要的误解纠正：右值引用变量本身是 lvalue

```cpp
void f(Buffer&& x)          // x 的类型是「Buffer 的右值引用」
{
    // 但表达式 x 的值类别是 lvalue！
    Buffer copy(x);         // 调用拷贝构造，不是移动构造
    Buffer moved(std::move(x));   // 这才是移动
}
```

**类型和值类别是两个正交的概念。**「`x` 的类型是右值引用」说的是 `x` 这个名字绑定到了什么；「表达式 `x` 的值类别」说的是把 `x` 写在代码里当表达式用时，它算左值还是右值。

判据还是那两条直觉：`x` 有名字、`&x` 合法，所以它**有身份**；而且编译器不能假设「没人会再用 `x`」—— 函数体后面还可能有十行代码在读它 —— 所以它**不可移动**。有身份 + 不可移动 = lvalue。

实测输出：

```
    关键纠正：int&& rref = 10; 表达式 rref 的值类别是 lvalue   (glvalue, 有身份, 不可移动)
    ——它有名字、能取地址（&rref = 0x7fff50b7dd74），所以是 lvalue。
```

这条规则是 `std::move` 和 `std::forward` 存在的**全部理由**：右值引用参数进入函数体后就「降级」成了左值，想继续保持右值性质，必须在使用点重新标记一次。

一个方便的记法：**名字是左值的代名词。凡是有名字的东西，写出来都是左值**（唯一的例外是不带名字的临时对象和字面量）。

---

## 3. 右值引用

### 3.1 原理：`T&&` 是「可安全窃取」的凭证

```cpp
Buffer&& r = Buffer(1024, "temp");   // OK：绑定到临时对象
Buffer  b(1024, "b");
Buffer&& bad = b;                    // 错误：不能绑定到 lvalue
```

右值引用的价值不在于「引用」，而在于它的**绑定规则本身就是一次证明**：能绑到 `T&&` 上的表达式一定是 rvalue，而 rvalue 意味着「无身份（没人有别的途径访问它）」或「已被显式标记为可移动」。两种情况下，把它的资源掏空都不会被别人观察到。

于是重载决议成了一个天然的分派器：编译器在调用点就知道实参是不是右值，从而在编译期决定走「深拷贝」还是「偷指针」，**零运行期开销**。这和 COW 的运行期引用计数判断形成鲜明对比。

### 3.2 引用绑定规则矩阵

配套示例用 `std::is_convertible<From, Ref>` 在编译期把这张矩阵算了出来：

```
    引用类型    |  lvalue   |  const lv |  rvalue   |  const rv
    ------------+-----------+-----------+-----------+-----------
    T&          |  能       |  不能     |  不能     |  不能
    const T&    |  能       |  能       |  能       |  能
    T&&         |  不能     |  不能     |  能       |  不能
    const T&&   |  不能     |  不能     |  能       |  能
```

三条结论：

1. **`const T&` 是万能接收器**，四种实参全收 —— 这正是 C++98 唯一能写出通用接口的原因，代价是拿到的东西不能改，因此不能窃取。
2. **`T&&` 只收非 const 右值**，且它是四种引用里唯一「既能改、又能证明来源可弃」的类型。移动语义只能建立在它上面。
3. `T&`（非 const 左值引用）不能绑定右值，这是 C++98 就有的规则，避免 `f(x + 1)` 里对临时对象的修改被静默丢弃。

### 3.3 重载决议：`const T&` 与 `T&&` 并存时怎么选

这是移动语义最典型的配置。规则很简单：**`T&&` 对右值是精确匹配，比 `const T&` 需要额外加 const 更优；对左值 `T&&` 根本不可行，只剩 `const T&`**。

```cpp
void two_way(const std::string&);   // 拷贝路径
void two_way(std::string&&);        // 移动路径
```

实测输出（`demo3_rvalue_ref`）：

```
    two_way(a)                非 const 左值 -> 只能拷贝
      -> 选中 two_way(const std::string&)  [拷贝路径]
    two_way(b)                const 左值    -> 只能拷贝
      -> 选中 two_way(const std::string&)  [拷贝路径]
    two_way(std::string("c"))  纯右值        -> 可以移动
      -> 选中 two_way(std::string&&)       [移动路径]
    two_way(std::move(a))     将亡值        -> 可以移动
      -> 选中 two_way(std::string&&)       [移动路径]
```

如果再加上 `void probe(std::string&)`（非 const 左值引用），它会抢走非 const 左值那一格：

```
    probe(lv)                 非 const 左值
      -> 选中 probe(std::string&)
    probe(clv)                const 左值
      -> 选中 probe(const std::string&)
```

非 const 左值优先走精确匹配的 `T&`，const 左值只有 `const T&` 能接。

### 3.4 为什么 `const T&&` 几乎没用

`const T&&` 能绑定右值，但**拿到的是 const 引用，改不了内容，也就窃取不了资源**。它既没有 `const T&` 的通用性（接不了左值），又没有 `T&&` 的能力（改不了），落在了一个空的生态位上。

```
    is_assignable<const std::string&&, std::string>: 0 （0 = 不可赋值）
```

标准库里唯一系统性使用它的地方是**故意禁用某些重载**，例如 `std::ref` 有一个 `void ref(const T&&) = delete;` 来阻止你为临时对象创建引用包装器。除此之外，日常代码里写出 `const T&&` 基本都是打错了。

### 3.5 右值引用会延长临时对象的生命周期

和 `const T&` 一样，把临时对象绑定到右值引用会把它的生命周期延长到引用的作用域结束：

```cpp
{
    Buffer&& hold = Buffer(16, "temp");   // 临时对象不在语句末尾销毁
    use(hold);                            // 它还活着
}                                         // 到这里才析构
```

实测：

```
      构造 Buffer(temp, 16B) @data_=0x58b1e80daae0
      绑定之后临时对象仍然活着，size=16
      离开作用域时才析构：
      析构 Buffer(temp, 16B) @data_=0x58b1e80daae0
```

需要警惕的是这个延长**不会传递**：如果绑定的是「临时对象的某个引用型成员」或者「返回引用的函数结果」，生命周期不会被延长，拿到的就是悬垂引用。

```cpp
std::string&& bad = get_temp().name();   // get_temp() 的临时对象仍在语句末销毁
```

---

## 4. 移动构造函数与移动赋值运算符

### 4.1 完整实现：Buffer 的五法则

有了右值引用作为「凭证」，我们就能给类加上两个新的特殊成员函数。下面是配套示例里 `Buffer` 的核心（完整版含打印和计数，见 `cpp11_move_semantics_demo.cpp`）：

```cpp
class Buffer
{
public:
    Buffer() : data_(nullptr), size_(0) {}
    Buffer(std::size_t n) : data_(new char[n]), size_(n) {}
    ~Buffer() { delete[] data_; }

    // 拷贝构造：必须分配一块新缓冲区，逐字节复制内容 —— O(N)
    Buffer(const Buffer& o) : data_(o.size_ ? new char[o.size_] : nullptr), size_(o.size_)
    {
        std::memcpy(data_, o.data_, size_);
    }

    // 移动构造：直接接管指针，然后把源置为「空但可析构」的状态 —— O(1)
    Buffer(Buffer&& o) noexcept : data_(o.data_), size_(o.size_)
    {
        o.data_ = nullptr;      // 不置空就会 double free
        o.size_ = 0;
    }

    Buffer& operator=(const Buffer& o)
    {
        if (this != &o)                         // 自赋值保护
        {
            char* fresh = o.size_ ? new char[o.size_] : nullptr;  // 先分配成功再释放旧的
            std::memcpy(fresh, o.data_, o.size_);                 // 才有异常安全
            delete[] data_;
            data_ = fresh;
            size_ = o.size_;
        }
        return *this;
    }

    Buffer& operator=(Buffer&& o) noexcept
    {
        if (this != &o)             // 先 delete 再偷自己的指针 = 悬垂，必须挡掉
        {
            delete[] data_;
            data_ = o.data_;
            size_ = o.size_;
            o.data_ = nullptr;
            o.size_ = 0;
        }
        return *this;
    }

private:
    char* data_;
    std::size_t size_;
};
```

移动操作的实现模板固定为三步：**接管源的资源 → 把源置为可析构的空状态 → （赋值版还要先释放自己原有的资源）**。

### 4.2 内存布局：拷贝 vs 移动

这是整个特性的核心图。设 `Buffer src(8, "src")`，`data_` 指向一块 8 字节的堆缓冲区。

**拷贝构造 `Buffer dst(src);`** —— 新分配一块缓冲区，逐字节复制

```
            栈上的对象                        堆
  src  ┌──────────────────┐      ┌──────────────────────┐
       │ data_ ●──────────┼─────►│ 'x''x''x''x''x''x''x'│ 原缓冲区
       │ size_ = 8        │      └──────────────────────┘
       └──────────────────┘                  ▲
                              memcpy 8 字节  │ 内容相同，地址不同
  dst  ┌──────────────────┐      ┌───────────┴──────────┐
       │ data_ ●──────────┼─────►│ 'x''x''x''x''x''x''x'│ ★新分配★
       │ size_ = 8        │      └──────────────────────┘
       └──────────────────┘

  代价：1 次 operator new + N 字节 memcpy + 将来多 1 次 delete   →  O(N)
  src 完好无损，仍可正常使用
```

**移动构造 `Buffer dst(std::move(src));`** —— 偷指针，源置空

```
            栈上的对象                        堆
  src  ┌──────────────────┐      ┌──────────────────────┐
       │ data_ = nullptr  │  ┌──►│ 'x''x''x''x''x''x''x'│ 同一块，
       │ size_ = 0        │  │   └──────────────────────┘ 没有新分配
       └──────────────────┘  │
  dst  ┌──────────────────┐  │ 指针被「偷」过来
       │ data_ ●──────────┼──┘
       │ size_ = 8        │
       └──────────────────┘

  代价：偷 2 个标量 + 置空 2 个标量，与缓冲区大小无关         →  O(1)
  src 变成空壳：还能析构、还能被赋新值，但不该再读它的内容
```

实测输出把这两张图坐实了（**地址的具体数值每次运行都不同**，要看的是两个指针相不相同）：

```
  (a) 拷贝构造：分配新缓冲区 + memcpy
      源 data_=0x58b1e80daae0  目标 data_=0x58b1e80dbc20
      两者指针是否相同：不同（深拷贝），源对象是否被掏空：否
    >> 拷贝构造：构造=1 拷贝构造=1 移动构造=0 ... 深拷贝字节=8

  (b) 移动构造：偷指针 + 源对象置空
      源原本 data_=0x58b1e80daae0  目标 data_=0x58b1e80daae0
      两者指针是否相同：相同（指针被偷走），源对象是否被掏空：是
    >> 移动构造：构造=1 拷贝构造=0 移动构造=1 ... 深拷贝字节=0
```

关键点：**移动的成本与数据量无关**。1 字节的 `Buffer` 和 1 GB 的 `Buffer`，移动代价完全相同。这是 O(N) → O(1) 的量级改变，不是常数因子的优化。

反过来也要提醒：**对没有堆资源的类型，移动并不比拷贝快**。`std::array<int, 100>`、`std::complex<double>`、只有几个 `int` 成员的结构体，移动就是逐成员拷贝，一分钱也省不下来。

### 4.3 被移动之后的对象是什么状态

标准对被移动过的对象只有一个要求：**valid but unspecified**（有效但未指定）。

- **有效**：它的不变式（invariant）仍然成立，析构函数能正常跑，可以给它赋新值，可以调用没有前置条件的成员函数。
- **未指定**：具体值是什么，标准不做任何保证。

所以你的移动操作**必须**把源对象置成一个明确的、可析构的状态（对 `Buffer` 来说就是 `data_ = nullptr`），但**调用方绝不能假设**这个状态是什么。

标准库的具体保证：

| 类型 | 被移动后的源对象状态 | 保证级别 |
|------|---------------------|---------|
| `std::unique_ptr` | **一定是 `nullptr`** | 标准明确规定 |
| `std::shared_ptr` | **一定是空** | 标准明确规定 |
| `std::string` | 未指定（libstdc++ 实测清空） | 仅 valid but unspecified |
| `std::vector` / 各容器 | 未指定（实测清空） | 仅 valid but unspecified |
| 移动**赋值**后的容器 | 未指定 | 部分实现会复用被赋值方的缓冲区 |

实测输出：

```
      unique_ptr  移动后源指针： nullptr  <- 标准明确保证置空
      string(长)  移动后源长度： 0 内容=""  <- 未指定，libstdc++ 实测清空
      string(短)  移动后源长度： 0 内容=""  <- 同样未指定，SSO 下移动并不比拷贝快
      vector      移动后源大小： 0  <- 未指定，实测为空
```

第三行值得多说一句：15 字节以内的字符串在 libstdc++ 里走 SSO，数据直接躺在 `std::string` 对象内部，**没有堆指针可偷**，移动只能逐字节拷贝那个小数组。源对象要不要顺手清空，纯属实现自由。所以「短字符串移动更快」是个错觉。

**唯一安全的心智模型：`std::move(x)` 之后，就当 `x` 已经不存在了。**如果确实要继续用，先给它赋一个新值。

### 4.4 移动赋值必须处理自赋值

```cpp
Buffer& operator=(Buffer&& other) noexcept
{
    if (this != &other)     // ← 这一行不能省
    {
        delete[] data_;     // 如果 this == &other，这里就把 other.data_ 也释放了
        data_ = other.data_;  // 然后接管一个已经悬垂的指针
        ...
    }
    return *this;
}
```

直接写 `a = std::move(a)` 会被 GCC 13 的 `-Wself-move` 拦下来，但下面这些形式编译器看不出来：

```cpp
v[i] = std::move(v[j]);         // i == j 时就是自移动
*p = std::move(*q);             // p == q 时同上
node->next = std::move(node->next);
```

标准库算法（`std::remove`、`std::sort` 的某些实现路径）也会产生自移动赋值，所以这个保护是**必需的**，不是防御性编程。

另一种写法是 **swap 实现法**，天然自赋值安全，代价是自己原有的资源晚一点才释放：

```cpp
Buffer& operator=(Buffer&& other) noexcept
{
    Buffer tmp(std::move(other));   // 把 other 的资源挪到 tmp
    swap(tmp);                      // 交换，自己原来的资源转到 tmp，由 tmp 析构释放
    return *this;
}
```

### 4.5 `noexcept` 为什么对移动构造至关重要

这是本篇最有价值的一个实验。

**背景：`std::vector` 的强异常安全保证。** `push_back` 承诺：要么成功，要么容器保持调用前的状态。扩容时它要把旧缓冲区的 N 个元素搬到新缓冲区，如果搬到第 k 个时抛了异常：

- 如果搬迁用的是**拷贝**：旧缓冲区完好无损，只要销毁新缓冲区里已建好的 k 个元素、释放新内存，容器就回到了原状态。**能回滚**。
- 如果搬迁用的是**移动**：前 k 个源元素已经被掏空了，没有任何办法把它们变回来。**无法回滚**。

于是标准库的做法是：用 `std::move_if_noexcept` 搬迁 —— **只有当元素的移动构造声明为 `noexcept`（或该类型不可拷贝）时才移动，否则退化为拷贝。**

**实验设计。** 两个类唯一的差别就是移动构造上有没有 `noexcept`：

```cpp
class FastItem
{
    FastItem(FastItem&& o) noexcept : p_(o.p_) { o.p_ = nullptr; ++moves; }   // <== noexcept
};

class SlowItem
{
    SlowItem(SlowItem&& o) : p_(o.p_) { o.p_ = nullptr; ++moves; }            // <== 少了 noexcept
};
```

然后各自不 `reserve` 地 `push_back` 8 次，让容量自然按 1→2→4→8 增长。

**实测结果**（`g++ 13.3 -std=c++11 -Wall -Wextra`）：

```
--- 5. noexcept 移动 vs 非 noexcept 移动（vector 扩容实验）---
  is_nothrow_move_constructible<FastItem> = 1
  is_nothrow_move_constructible<SlowItem> = 0
  push_back 8 个 FastItem（noexcept 移动）：拷贝构造=0 移动构造=15
  push_back 8 个 SlowItem（普通移动）：  拷贝构造=7 移动构造=8
  同上但先 reserve(8)：            拷贝构造=0 移动构造=8
```

逐项对账：

| 构建 | 元素入位 | 扩容重定位（1+2+4=7 个） | 合计 |
|------|---------|------------------------|------|
| `FastItem`（noexcept） | 8 次移动 | **7 次移动** | 15 移动 / 0 拷贝 |
| `SlowItem`（无 noexcept） | 8 次移动 | **7 次拷贝** | 8 移动 / **7 拷贝** |
| `SlowItem` + `reserve(8)` | 8 次移动 | 无重定位 | 8 移动 / 0 拷贝 |

**结论：漏写一个 `noexcept`，`vector` 扩容时的 7 次搬迁就从 O(1) 的偷指针变成了 O(N) 的深拷贝。** 而且编译器不会给任何提示。

第三行还给出了另一条实用信息：`reserve` 能完全绕开这个问题，因为根本不发生重定位。

**实践规则：只要你的移动操作真的不会抛异常（把资源置空、交换指针都不会），就一定要标 `noexcept`。**验证方法是 `static_assert(std::is_nothrow_move_constructible<T>::value, "");`。

注意 `noexcept` 是有传染性的：如果类里有一个成员的移动构造不是 `noexcept`，编译器生成的移动构造也不会是 `noexcept`。所以自己手写时要确认所有成员都满足条件，否则 `noexcept` 会在运行期变成 `std::terminate`。

### 4.6 移动操作的隐式生成规则

编译器**只在你什么都没管的时候**才主动生成移动操作。任何一个「我要自己管资源」的信号都会关掉这个自动生成。

| 你显式声明了…… | 拷贝构造 | 拷贝赋值 | 移动构造 | 移动赋值 |
|---------------|---------|---------|---------|---------|
| 什么都没声明 | 生成 | 生成 | **生成** | **生成** |
| 析构函数 | 生成（已弃用） | 生成（已弃用） | **不生成** | **不生成** |
| 拷贝构造 | — | 生成（已弃用） | **不生成** | **不生成** |
| 拷贝赋值 | 生成（已弃用） | — | **不生成** | **不生成** |
| 移动构造 | **delete** | **delete** | — | **不生成** |
| 移动赋值 | **delete** | **delete** | **不生成** | — |

两条要点：

1. **声明了析构 / 拷贝构造 / 拷贝赋值中的任意一个，移动操作就全部消失。** 逻辑是：你既然要亲手管资源，编译器逐成员搬运的默认逻辑很可能是错的，宁可不生成让你退化到拷贝（正确但慢），也不要生成一个错的（快但崩）。这就是为什么第 1 节的 `LegacyBuffer` 在 C++11 下依然只会深拷贝。
2. **声明了任一移动操作，两个拷贝操作会被定义为 `= delete`。** 逻辑对称：能移动说明你有独占资源的语义，隐式的逐成员拷贝几乎肯定是错的。

「已弃用」指的是 C++11 起标准把这些隐式生成标为 deprecated（三法则的不完整实现是 bug 的温床）。GCC 用 `-Wdeprecated-copy`（含在 `-Wextra` 里）报告它。

想要「我写了析构，但还是要默认的移动」，就显式补齐：

```cpp
class Widget
{
public:
    ~Widget() { /* 只是打个日志 */ }

    Widget(const Widget&) = default;
    Widget& operator=(const Widget&) = default;
    Widget(Widget&&) = default;              // 显式要回来
    Widget& operator=(Widget&&) = default;
};
```

`= default` 生成的移动操作是**逐成员移动**（对每个成员做 `std::move`，标量成员就是拷贝），并且**自动推导 `noexcept`**：所有成员的对应操作都是 `noexcept` 时，它才是 `noexcept`。

一个反直觉的现象：`std::is_move_constructible<LegacyBuffer>::value` 是 `1`，但 `LegacyBuffer` 根本没有移动构造函数。

```
    LegacyBuffer  可移动构造=1 <- 为 1 是因为退化到了拷贝构造，并非真的有移动
```

因为这个 trait 问的是「能不能从一个右值构造出来」，而 `const LegacyBuffer&` 能绑定右值，答案自然是「能」。**要判断是否真的有高效移动，得看 `std::is_nothrow_move_constructible`**，或者干脆用计数器实测。

---

## 5. `std::move`

### 5.1 等价实现：它只是一次 `static_cast`

```cpp
template <typename T>
typename std::remove_reference<T>::type&& move(T&& t) noexcept
{
    return static_cast<typename std::remove_reference<T>::type&&>(t);
}
```

拆开看三件事：

1. 参数是 `T&&`（转发引用），所以左值右值都能接。传左值时 `T` 推导为 `U&`，传右值时 `T` 推导为 `U`。
2. `std::remove_reference<T>::type` 把可能推导出的引用剥掉，两种情况都得到裸类型 `U`。
3. 返回类型和 `static_cast` 目标都写成 `U&&`。函数调用返回右值引用 → **表达式的值类别是 xvalue**。

配套示例里手写的 `my_move` 和标准库的行为完全一致：

```cpp
static_assert(std::is_same<decltype(std::move(x)), int&&>::value, "std::move(x) 是 int&&");
static_assert(std::is_same<decltype(my_move(x)), int&&>::value, "my_move 等价");
static_assert(std::is_same<decltype(static_cast<int&&>(x)), int&&>::value, "本质就是 cast");
```

### 5.2 `std::move` 不移动任何东西

这个名字是 C++ 标准库最糟糕的命名之一。它更准确的名字应该是 `rvalue_cast` 或者 `mark_as_movable`。

**`std::move` 编译后不产生任何指令。** 它是纯粹的编译期类型转换，作用只是改变表达式的值类别，从而**影响接下来的重载决议**。真正的资源搬运，是被选中的那个移动构造函数 / 移动赋值运算符干的。

```cpp
Buffer b(1024, "b");
std::move(b);            // 这一行什么也没发生，b 完好无损（GCC 也不会警告，因为它返回引用）
Buffer c(std::move(b));  // 这一行才真正搬运：std::move 选中了移动构造，移动构造偷了指针
```

所以「`std::move` 之后对象就空了」这句话是错的。正确的说法是：**`std::move` 让接下来的操作有资格把对象掏空。**如果没有后续操作，或者后续操作选中的是拷贝，对象一点变化都没有。

### 5.3 陷阱：对不可移动的类型，`std::move` 静默退化为拷贝

```cpp
class CopyOnly
{
public:
    CopyOnly(const CopyOnly&) { /* 只有拷贝构造 */ }
};

CopyOnly a;
CopyOnly b(std::move(a));   // 编译通过，走的是拷贝构造
```

`std::move(a)` 的类型是 `CopyOnly&&`，重载决议里没有 `CopyOnly(CopyOnly&&)` 可选，于是 `const CopyOnly&` 接了这个右值 —— 完全合法，只是一分钱没省。实测：

```
  (b) 对不可移动类型：std::move 静默退化为拷贝
      CopyOnly 拷贝构造（std::move 没能救你）
```

**没有任何警告。** 这是性能问题最常见的藏身之处：你以为写了 `std::move` 就万事大吉，实际上类型（或它的某个成员）不支持移动，全程在深拷贝。第 1 节的 `LegacyBuffer` 就是活例子。

排查手段：`static_assert(std::is_nothrow_move_constructible<T>::value, "");`，或者像配套示例那样加计数器实测。

### 5.4 陷阱：`const` 对象移不动

```cpp
const Buffer c(8, "const");
static_assert(std::is_same<decltype(std::move(c)), const Buffer&&>::value, "仍带 const");
Buffer d(std::move(c));      // 走的是拷贝构造
```

`std::move` 不会去掉 `const`（`remove_reference` 只剥引用，不剥 cv 限定）。`const Buffer&&` 无法绑定到 `Buffer&&` 参数，只能落到 `const Buffer&` 上。实测：

```
  (c) const 对象：std::move 之后依然只能拷贝
    >> 移动一个 const 对象：构造=0 拷贝构造=1 移动构造=0 ... 深拷贝字节=8
```

推论：**类的成员如果声明为 `const`，整个类就失去了高效移动的能力**（那个成员只能拷贝）。想让对象可移动，成员别加 `const`，用私有 + getter 来表达不可变性。

### 5.5 陷阱：`return std::move(local)` 反而更慢

这是最容易好心办坏事的地方。

```cpp
Buffer make_bad()
{
    Buffer local(64, "x");
    return std::move(local);   // ❌ 慢
}

Buffer make_good()
{
    Buffer local(64, "x");
    return local;              // ✅ 快
}
```

**为什么？** NRVO（named return value optimization）的适用条件是：`return` 语句的操作数是一个**具名的局部自动对象**，且类型与返回类型相同。满足时编译器可以让 `local` 直接构造在调用方提供的返回值存储上，连移动都不需要 —— **零次构造开销**。

而 `return std::move(local)` 的操作数是一个**函数调用表达式**（`std::move(...)`），不是具名对象。NRVO 的前提被破坏了，编译器只能老老实实做一次移动构造。

实测（`demo8_rvo`，默认构建）：

```
    return Buffer(...)  [RVO]     构造=1 拷贝构造=0 移动构造=0
    return local;       [NRVO]    构造=1 拷贝构造=0 移动构造=0
    return std::move(local);      构造=1 拷贝构造=0 移动构造=1
```

多出来的那 1 次移动构造就是 `std::move` 的「功劳」。GCC 和 Clang 都会给出警告：

```
warning: moving a local object in a return statement prevents copy elision [-Wpessimizing-move]
note: remove 'std::move' call
```

**那什么时候 `return std::move(...)` 是对的？** 当操作数不是具名局部自动对象，因而既没有 NRVO 也没有 C++11 的隐式移动时：

| 场景 | 写法 | 原因 |
|------|------|------|
| 返回局部对象 | `return local;` | NRVO 或隐式移动，加 `std::move` 反而抑制优化 |
| 返回函数参数 | `return param;` | 参数是自动对象，享受不到 NRVO（存储位置由调用约定定死）但享受得到**隐式移动**；写 `std::move` 会被 `-Wredundant-move` 警告 |
| **返回成员** | `return std::move(obj.member);` | 成员不是「局部自动对象」，既无 NRVO 也无隐式移动，不写就是深拷贝 |
| **返回基类切片** | `return std::move(static_cast<Base&>(derived));` | 类型不匹配，两项优化都不适用 |
| **返回解引用结果** | `return std::move(*ptr);` | 同上 |
| **返回类型与局部对象类型不同** | `return std::move(local);` | 类型不同，NRVO 不适用；但要小心别返回悬垂引用 |

实测验证「返回成员」这一格确实需要 `std::move`：

```
    return std::move(h.member);   构造=1 拷贝构造=0 移动构造=1
```

1 次移动构造 —— 如果去掉 `std::move`，这里会变成 1 次深拷贝。

一句话总结：**`return local;` 永远不要加 `std::move`；`return 别的东西;` 时想一想加不加。** 编译器的 `-Wpessimizing-move` 和 `-Wredundant-move` 会帮你兜住绝大多数错误。

---

## 6. 完美转发与 `std::forward`

### 6.1 问题：C++98 写不出完美的转发函数

假设要写一个包装器：接收任意实参，原封不动地传给目标函数，同时保留**类型、cv 限定和值类别**。C++98 里做不到：

```cpp
template <typename T> void wrap(T& x)        { target(x); }   // 接不了右值：wrap(f()) 编译失败
template <typename T> void wrap(const T& x)  { target(x); }   // 能接，但 target 拿到的永远是 const
```

- `T&` 接不了右值（第 3.2 节的矩阵第一行）。
- `const T&` 什么都能接，但**丢掉了可写性和右值性**：目标函数只能看到 const 左值，永远无法移动。
- 「两个都写」在多参数时爆炸：N 个参数就要 2^N 个重载。3 个参数已经要写 8 个函数。

C++11 用两个机制一次性解决：**转发引用**提供推导能力，**引用折叠**保证类型可以还原。

### 6.2 转发引用与引用折叠

**转发引用**（forwarding reference，早期文献里叫「万能引用」universal reference）不是一种新的引用类型，而是一个**特定的语法形式**：

```cpp
template <typename T>
void f(T&& x);        // ← T 是本函数模板的参数，且形参写成裸的 T&&，这才是转发引用
```

必须同时满足两个条件：参数类型形如 `T&&`（不能有 const、不能是 `std::vector<T>&&`、不能是 `const T&&`），且 `T` 是**在这个函数上推导**的模板参数。

```cpp
template <typename T> void a(T&& x);              // ✅ 转发引用
template <typename T> void b(const T&& x);        // ❌ 普通右值引用
template <typename T> void c(std::vector<T>&& x); // ❌ 普通右值引用（T 不在顶层）
auto&& d = expr;                                  // ✅ auto&& 也是转发引用

template <typename T>
class Box
{
    void e(T&& x);    // ❌ 普通右值引用：T 是类的参数，调用 e 时不推导
};
```

**推导规则**：

| 实参 | `T` 被推导为 | 形参 `T&&` 折叠后的类型 |
|------|-------------|----------------------|
| `U` 类型的非 const 左值 | `U&` | `U&` |
| `U` 类型的 const 左值 | `const U&` | `const U&` |
| `U` 类型的右值（prvalue 或 xvalue） | `U` | `U&&` |
| `U` 类型的 const 右值 | `const U` | `const U&&` |

核心是：**传左值时 `T` 里带上引用，传右值时 `T` 是裸类型。**于是「实参原本是左值还是右值」这个信息被完整地编码进了 `T`。

实测（`demo7_forward`）：

```
    传 std::string 左值   T 推导为 U&          参数 T&& 折叠为 U&
    传 const 左值         T 推导为 const U&    参数 T&& 折叠为 const U&
    传纯右值              T 推导为 U           参数 T&& 折叠为 U&&
    传将亡值              T 推导为 U           参数 T&& 折叠为 U&&
```

**引用折叠**（reference collapsing）是让上面这套推导能自洽的另一半。C++ 不允许「引用的引用」，但模板替换和 `typedef` 能间接产生，标准规定这时按下表塌缩：

| 组合 | 结果 | 记法 |
|------|------|------|
| `U&  &` | `U&` | |
| `U&  &&` | `U&` | **只要出现一个 `&`，结果就是 `&`** |
| `U&& &` | `U&` | |
| `U&& &&` | `U&&` | 只有「双右值」才是 `&&` |

可以类比逻辑「与」：`&` 是 0、`&&` 是 1，结果是两者的 AND。所以左值性有「传染性」，这正是我们想要的 —— 一旦实参是左值，无论套几层转发都保持左值。

配套示例用 `add_lvalue_reference` / `add_rvalue_reference` 把这四条做成了编译期断言：

```cpp
typedef std::string U;
static_assert(std::is_same<typename std::add_lvalue_reference<U&>::type,  U&>::value,  "U& &   -> U&");
static_assert(std::is_same<typename std::add_rvalue_reference<U&>::type,  U&>::value,  "U& &&  -> U&");
static_assert(std::is_same<typename std::add_lvalue_reference<U&&>::type, U&>::value,  "U&& &  -> U&");
static_assert(std::is_same<typename std::add_rvalue_reference<U&&>::type, U&&>::value, "U&& && -> U&&");
```

### 6.3 `std::forward` 的等价实现

有了 `T`，剩下的工作就是「按 `T` 携带的信息，把已经降级成左值的形参重新还原成原来的值类别」。这就是 `std::forward`：

```cpp
template <typename T>
T&& forward(typename std::remove_reference<T>::type& t) noexcept
{
    return static_cast<T&&>(t);
}

template <typename T>
T&& forward(typename std::remove_reference<T>::type&& t) noexcept
{
    return static_cast<T&&>(t);
}
```

**返回类型 `T&&` 就是全部的魔法**，配合引用折叠自动分流：

- 实参是左值 → `T = U&` → 返回类型 `U& &&` 折叠为 **`U&`** → 表达式是 lvalue → 目标函数走拷贝路径。
- 实参是右值 → `T = U` → 返回类型 **`U&&`** → 表达式是 xvalue → 目标函数走移动路径。

**为什么必须显式写 `std::forward<T>(x)`，模板参数不能省？**

因为形参 `t` 的类型是 `typename std::remove_reference<T>::type&`，`T` 出现在 `::type` 的左边 —— 这是**非推导语境**（non-deduced context）。编译器没法从 `t` 反推出 `T`，所以 `std::forward(x)` 直接编译失败。

这个「不便」是**故意的设计**。`std::forward` 的整个语义都寄托在 `T` 上，如果能省略，编译器就只能看到「形参是左值」这一个事实，无从知晓原始值类别 —— 那就退化成 `std::move` 了。强制显式写出 `T` 保证了这份信息必须由你显式传递。

配套示例的 `my_forward` 演示了两种显式指定的效果：

```cpp
std::string tmp = "t";
sink(my_forward<std::string>(tmp));   // T = std::string  -> 转成右值 -> 走移动
sink(my_forward<std::string&>(tmp));  // T = std::string& -> 保持左值 -> 走拷贝
```

```
      -> sink(std::string&&)        [收到右值，走移动]
      -> sink(const std::string&)   [收到左值，走拷贝]
```

### 6.4 转发 vs 不转发的实测

```cpp
template <typename T>
void forwarding_wrapper(T&& x) { sink(std::forward<T>(x)); }   // ✅

template <typename T>
void broken_wrapper(T&& x)     { sink(x); }                    // ❌ x 是有名字的左值
```

```
    forwarding_wrapper(s1)                 左值进
      -> sink(const std::string&)   [收到左值，走拷贝]
    forwarding_wrapper(std::string("tmp"))  右值进
      -> sink(std::string&&)        [收到右值，走移动]
    broken_wrapper(std::string("tmp"))      右值进，但转发丢了
      -> sink(const std::string&)   [收到左值，走拷贝]
```

第三行就是[第 2.4 节](#24-最重要的误解纠正右值引用变量本身是-lvalue)那条规则的直接后果：右值引用形参在函数体内是左值，不加 `std::forward` 就丢了右值性。

### 6.5 `std::move` 还是 `std::forward`

**一句话规则：参数类型是 `T&&` 且 `T` 由本次调用推导（转发引用）时用 `std::forward<T>`；其他所有情况用 `std::move`。**

| 场景 | 用什么 | 理由 |
|------|--------|------|
| `template <typename T> void f(T&& x)` | `std::forward<T>(x)` | 值类别要视实参而定，不能一律当右值 |
| `void f(Widget&& x)`（具体类型的右值引用） | `std::move(x)` | 调用方已保证是右值，无条件转成右值 |
| `void f(Widget x)`（按值收参） | `std::move(x)` | 形参是自己的副本，随便处置 |
| 局部变量最后一次使用 | `std::move(local)` | 无条件转右值 |
| `auto&& x = expr;` 之后要转发 | `std::forward<decltype(x)>(x)` | `auto&&` 也是转发引用 |
| lambda 的 `auto&&` 参数（C++14） | `std::forward<decltype(x)>(x)` | 同上 |

两者的关系：`std::move` 是 `std::forward` 的一个特例（`std::forward<U>` 恰好等价于 `std::move`），但语义意图完全不同，不要混用。**在转发引用上误用 `std::move` 会偷走调用方的左值**，这是最危险的一类 bug：

```cpp
template <typename T>
void bad_wrapper(T&& x)
{
    sink(std::move(x));   // ❌ 调用方传左值时，它的对象被掏空了
}

std::string s = "important";
bad_wrapper(s);
// s 现在处于 valid but unspecified —— 调用方完全没有察觉
```

### 6.6 使用场景一：`emplace_back` 的实现原理

`push_back` 和 `emplace_back` 的差别是「先造好再搬进去」和「直接在容器的内存里造」。后者靠变参模板 + 完美转发实现：

```cpp
// 变参模板 + 完美转发：参数直达 T 的构造函数，中间不产生任何临时对象
template <typename... Args>
void emplace_back(Args&&... args)
{
    new (raw(size_)) T(std::forward<Args>(args)...);   // placement new：就地构造
    ++size_;
}

void push_back(const T& v) { emplace_back(v); }             // 走 T 的拷贝构造
void push_back(T&& v)      { emplace_back(std::move(v)); }  // 走 T 的移动构造
```

两个要点：

1. `Args&&... args` 是**参数包形式的转发引用**，`std::forward<Args>(args)...` 会对包里每个元素独立地还原值类别。
2. `placement new` 在已分配好的原始内存上构造对象。因为参数是直接转发给 `T` 的构造函数的，`T` 的对象**从来没有在别处存在过**，所以连一次移动都省掉了。

实测对比：

```
    >> emplace_back(16, "emplace")：构造=1 拷贝构造=0 移动构造=0
    >> push_back(std::move(tmp))：构造=1 拷贝构造=0 移动构造=1
```

`emplace_back(16, "emplace")` 只有 1 次构造；`push_back(std::move(tmp))` 要先构造 `tmp`（1 次构造）再搬进容器（1 次移动构造）。emplace 系列省下的就是这次移动。

### 6.7 使用场景二：工厂函数与 C++11 版 `make_unique`

`std::make_unique` 是 C++11 的著名遗漏 —— `std::make_shared` 有，`make_unique` 却漏掉了，直到 C++14 才补上（提案 N3656）。它的实现只有三行，正好是完美转发最纯粹的用例：

```cpp
template <typename T, typename... Args>
std::unique_ptr<T> make_unique11(Args&&... args)
{
    return std::unique_ptr<T>(new T(std::forward<Args>(args)...));
}
```

用起来和标准版一样：

```cpp
std::unique_ptr<std::string> p = make_unique11<std::string>(5, 'z');   // "zzzzz"
std::unique_ptr<Buffer> pb = make_unique11<Buffer>(32, "工厂");
```

实测证明参数是零成本直达构造函数的：

```
      make_unique11<std::string>(5, 'z') = "zzzzz"
    >> make_unique11<Buffer>(32, "工厂")：零拷贝零移动：构造=1 拷贝构造=0 移动构造=0
```

如果不用完美转发，改成 `make_unique11(Args... args)`（按值收参），`Buffer` 就会多一次拷贝或移动；改成 `const Args&... args`，就永远无法把 move-only 的参数（比如另一个 `unique_ptr`）传进去。

C++11 项目里自己补一个 `make_unique` 是标准做法，注意用 `namespace` 包起来避免和将来升级到 C++14 后的 `std::make_unique` 冲突。

### 6.8 使用场景三：包装器与装饰器

计时、日志、重试、加锁这类横切逻辑，都是「原样调用目标 + 加点料」：

```cpp
template <typename F, typename... Args>
void timed_call(F&& f, Args&&... args)
{
    Timer t;
    std::forward<F>(f)(std::forward<Args>(args)...);   // 可调用对象本身也要转发
}
```

注意连**可调用对象 `f` 自己也要转发** —— 如果 `f` 是一个持有 `unique_ptr` 的 move-only 仿函数，或者它的 `operator()` 有 `&&` 限定，不转发就编译不过。

### 6.9 陷阱一：转发引用重载的贪婪性

`template <typename T> void f(T&&)` 能匹配**任何**实参，而且总是精确匹配（不需要任何转换）。它会抢走你以为会走普通重载的调用：

```cpp
void greedy(const std::string&);              // 期望它处理字符串
template <typename T> void greedy(T&&);       // 通用版本
```

实测：

```
    greedy(g_lv)     非 const 左值：模板给出精确匹配 std::string&
      -> greedy(T&&)                 [模板劫持了调用]
    greedy(g_clv)    const 左值：模板与普通重载签名相同，非模板胜出
      -> greedy(const std::string&)  [普通重载]
    greedy("hello")  字符串字面量：模板匹配 const char(&)[6]，无需转换
      -> greedy(T&&)                 [模板劫持了调用]
```

三种实参，只有 const 左值走了普通重载（此时两者签名完全相同，「非模板优先于模板」的规则才生效）。传字符串**字面量**时最反直觉：非模板版本要做 `const char[6]` → `std::string` 的转换，而模板版本直接把 `T` 推成 `const char(&)[6]`，零转换 —— 模板赢。

### 6.10 陷阱二：完美转发构造函数吃掉拷贝构造

上一条的危害在构造函数上被放大到极致：

```cpp
class Person
{
public:
    template <typename T>
    explicit Person(T&& n) : name_(std::forward<T>(n)) {}   // 想「高效地接收各种字符串」

    Person(const Person& o) : name_(o.name_) {}             // 拷贝构造
};

Person p1("张三");
Person p2(p1);          // 你以为走拷贝构造 —— 实际走了模板！
```

`p1` 是**非 const 左值**，模板把 `T` 推成 `Person&`，形参就是 `Person&`，比拷贝构造的 `const Person&` 少一层 const，**精确匹配胜出**。接着 `name_(std::forward<T>(n))` 试图用一个 `Person` 初始化 `std::string`，编译报错 —— 而万一 `name_` 恰好能从 `Person` 构造，就变成默默产生错误结果。实测：

```
    Person p1("张三");   合理用法
      -> Person 的模板构造函数被选中
    Person p2(p1);      非 const 左值 -> 模板给出 Person&，比拷贝构造的
                        const Person& 更精确，拷贝语义被破坏
      -> Person 的模板构造函数被选中
    const Person p3(...); Person p4(p3);  const 左值 -> 两者签名相同，非模板胜出
      -> Person 的拷贝构造函数被选中
```

注意 `p4(p3)` 那格：`p3` 是 const 的，两者签名相同，非模板才终于赢回来。**同一个类，拷贝 const 对象和拷贝非 const 对象走的是完全不同的构造函数** —— 这种行为很难在代码评审中发现。继承时问题更严重：派生类的拷贝构造要先构造基类，传给基类的是 `Derived` 的非 const 左值，照样被基类的模板构造函数抢走。

**解决办法：**

| 方案 | 写法 | 备注 |
|------|------|------|
| **不用转发构造函数** | 写 `Person(std::string n) : name_(std::move(n))` | 最推荐。多一次移动，换来完全正常的重载语义 |
| SFINAE 排除自身类型 | `typename std::enable_if<!std::is_base_of<Person, typename std::decay<T>::type>::value>::type* = nullptr` | C++11 可用，写起来啰嗦 |
| 标签分派 | 加一个 `struct FromString{}` 之类的标签参数 | 显式，但污染接口 |
| C++20 concepts | `requires (!std::same_as<std::decay_t<T>, Person>)` | 最干净，但要 C++20 |

一般结论：**构造函数上尽量不要用转发引用。**普通函数上用转发引用时，也优先考虑「只写一个模板，用 tag dispatch 或 `if` 在内部分流」，而不是「模板 + 普通重载混着来」。

### 6.11 陷阱三：转发引用参数不能使用两次

```cpp
template <typename T>
void bad(T&& x)
{
    sink_a(std::forward<T>(x));
    sink_b(std::forward<T>(x));   // ❌ 实参是右值时，x 已经被 sink_a 掏空了
}
```

`std::forward` 每次都会把 `x` 还原成右值，第二次转发拿到的是一个已被移动过的空壳。实测：

```
  (i) 陷阱：转发引用参数不能用两次
      第一次移动得到 size=8，第二次只得到 size=0
```

规则：**一个转发引用参数只能被 `std::forward` 一次，而且必须是最后一次使用它。**需要多次使用时，前面几次直接用 `x`（当左值用，走拷贝），最后一次才 `std::forward`。

### 6.12 陷阱四：`std::forward` 的模板参数写错

| 写法 | 结果 |
|------|------|
| `std::forward<T>(x)` | ✅ 正确 |
| `std::forward<decltype(x)>(x)` | ✅ 也正确（`decltype(x)` 就是折叠后的 `T&&`，再折叠一次结果不变） |
| `std::forward(x)` | 编译错误 —— `T` 处于非推导语境。这是标准**故意**留的保险 |
| `std::forward<typename std::remove_reference<T>::type>(x)` | ❌ **危险**：永远当右值转发，会偷走调用方的左值 |
| `std::move(x)` | ❌ 同上，一样危险 |

只有中间两种会被编译器拦住，最后两种会静默地破坏调用方的对象。

---

## 7. 返回值优化与移动的关系

### 7.1 RVO 与 NRVO 是什么

**copy elision**（复制消除）是标准明确允许编译器**跳过**拷贝/移动构造函数的一类优化 —— 注意它允许省略**有可观察副作用**的函数调用，这在 C++ 里是极其罕见的特权。

两个具体形式：

- **RVO**（return value optimization）：`return Buffer(64, "x");` —— 返回一个未具名的临时对象（prvalue）。
- **NRVO**（named return value optimization）：`Buffer local(...); return local;` —— 返回一个具名的局部自动对象。

**实现机制**：调用方在自己的栈帧里为返回值预留空间，把地址作为**隐藏参数**传给被调函数，被调函数直接在这块内存上构造对象 —— 于是「局部对象」和「调用方的变量」物理上是同一个对象。

```
没有 elision（-fno-elide-constructors）：三个对象，两次搬运

   被调函数栈帧              返回值临时区              调用方栈帧
  ┌────────────┐ 移动构造  ┌────────────┐ 移动构造  ┌────────────┐
  │   local    │─────────► │ (临时返回值)│─────────► │    got     │
  └────────────┘           └────────────┘           └────────────┘
       ↓析构                    ↓析构
   2 次多余的移动构造 + 2 次多余的析构

有 elision（编译器默认）：一个对象，零次搬运

  ┌──────────────────────────────────────────────────────┐
  │ 调用方栈帧里 got 的存储空间                            │
  │   ← 被调函数拿到这块内存的地址（隐藏参数，x86-64 走     │
  │     rdi），直接在这里构造 local                        │
  │   ←「local」「返回值」「got」根本就是同一个对象         │
  └──────────────────────────────────────────────────────┘
   1 次构造，0 次移动，0 次多余析构
```

### 7.2 优先级：copy elision > 移动 > 拷贝

编译器按这个顺序尝试：

1. **能省略就省略**（0 次构造 —— 连 O(1) 的移动都不要）
2. 省不掉就看能不能移动（O(1)）
3. 移动不了才拷贝（O(N)）

这也解释了[第 5.5 节](#55-陷阱return-stdmovelocal-反而更慢)的结论：`std::move` 把第 1 档降级成了第 2 档。**移动语义不是 RVO 的替代品，而是 RVO 失效时的兜底方案。**

### 7.3 实测：`-fno-elide-constructors` 前后对比

C++11 里 copy elision 是**允许但非强制**的优化。GCC/Clang 默认开启，`-fno-elide-constructors` 可以关掉，正好用来观察标准保证的语义下限。

**两次编译的完整命令：**

```bash
# 构建 A：默认开启 copy elision
g++ -std=c++11 -Wall -Wextra docs/cpp11_move_semantics_demo.cpp -o /tmp/cpp11_move_demo

# 构建 B：关闭 copy elision
g++ -std=c++11 -Wall -Wextra -fno-elide-constructors \
    docs/cpp11_move_semantics_demo.cpp -o /tmp/cpp11_move_demo_noelide
```

**构建 A（elision 开启）的输出：**

```
--- 8. RVO / NRVO 与 copy elision ---
  本次构建的 copy elision 状态：开启（编译器默认）
    return Buffer(...)  [RVO]     构造=1 拷贝构造=0 移动构造=0
    return local;       [NRVO]    构造=1 拷贝构造=0 移动构造=0
    return std::move(local);      构造=1 拷贝构造=0 移动构造=1
    return std::move(h.member);   构造=1 拷贝构造=0 移动构造=1
    return 形参b;（隐式移动）     构造=1 拷贝构造=0 移动构造=2
```

**构建 B（`-fno-elide-constructors`）的输出：**

```
--- 8. RVO / NRVO 与 copy elision ---
  本次构建的 copy elision 状态：关闭（-fno-elide-constructors）
    return Buffer(...)  [RVO]     构造=1 拷贝构造=0 移动构造=2
    return local;       [NRVO]    构造=1 拷贝构造=0 移动构造=2
    return std::move(local);      构造=1 拷贝构造=0 移动构造=2
    return std::move(h.member);   构造=1 拷贝构造=0 移动构造=2
    return 形参b;（隐式移动）     构造=1 拷贝构造=0 移动构造=3
```

**对照表：**

| 写法 | 开启 elision | 关闭 elision | 说明 |
|------|-------------|-------------|------|
| `return Buffer(...)` | 0 移动 | **2 移动** | 临时对象 → 返回值 → 目标，两次搬运 |
| `return local;` | 0 移动 | **2 移动** | 同上 |
| `return std::move(local);` | **1 移动** | 2 移动 | 开启时也逃不掉一次，这就是 pessimizing move 的代价 |
| `return std::move(h.member);` | 1 移动 | 2 移动 | 这一次是必需的，不写就变深拷贝 |
| `return 形参b;` | 2 移动 | 3 移动 | 实参→形参 1 次 + 形参→返回值 1 次 |

前两行是最有说服力的数据：**`return local;` 在 elision 关闭时也只花 2 次 O(1) 的移动，而 C++98 那里是 2 次 O(N) 的深拷贝。**这一点在第 1 节的 `LegacyBuffer` 上得到了印证：

```
构建 A：  >> 按值返回：构造=1 拷贝构造=0 ... 深拷贝字节=0
构建 B：  >> 按值返回：构造=1 拷贝构造=2 ... 深拷贝字节=2048
```

同一份 C++98 风格的代码，关掉 RVO 就要复制 2048 字节。移动语义的意义正在于：**即使编译器不帮忙，语言层面也有 O(1) 的兜底路径。**

另一处差异在 sink 参数上：

```
构建 A：    sink（按值 + move）+ 右值     拷贝构造=0 移动构造=0 拷贝赋值=0 移动赋值=1
构建 B：    sink（按值 + move）+ 右值     拷贝构造=0 移动构造=1 拷贝赋值=0 移动赋值=1
```

开启 elision 时，实参临时对象直接在形参的存储上构造，连那一次移动都省了。

### 7.4 标准演进与实践建议

| 版本 | copy elision 的地位 |
|------|-------------------|
| C++98/03 | 允许（非强制）。这是当年不敢按值返回大对象的原因 |
| C++11/14 | 允许（非强制），但**加上了隐式移动兜底**：返回局部自动对象时，重载决议先按右值试一遍 |
| **C++17** | **prvalue 场景强制**：`return Buffer(...)` 和 `Buffer b = make();` 保证零次构造（原理是 prvalue 不再是「对象」而是「初始化对象的配方」）。NRVO 仍是非强制 |

**实践建议：**

1. **按值返回局部对象就写 `return local;`**，不要画蛇添足加 `std::move`。
2. 一个函数里**只用一个具名返回对象、只走一条 `return` 路径**，能显著提高 NRVO 的命中率。多个不同的具名对象在不同分支返回时，编译器往往就放弃 NRVO 了（此时依然有隐式移动兜底）。
3. **不要为了性能改用输出参数。**按值返回 + RVO/移动在语义和性能上都更好。
4. 不要把 `-fno-elide-constructors` 用在生产构建上，它只是个教学/诊断开关。

---

## 8. 移动语义的工程实践

### 8.1 五法则与零法则

**五法则**（Rule of Five）：一旦你手写了下面五个中的任意一个，就应该考虑全部五个。

```cpp
~T();                        // 析构
T(const T&);                 // 拷贝构造
T& operator=(const T&);      // 拷贝赋值
T(T&&) noexcept;             // 移动构造
T& operator=(T&&) noexcept;  // 移动赋值
```

**零法则**（Rule of Zero）才是首选：**让成员自己管资源，五个一个都别写。**

```cpp
class Config          // 什么特殊成员函数都没写
{
private:
    std::shared_ptr<Payload> payload_;   // 三个成员各自都可拷贝可移动，
    std::vector<int> values_;            // 编译器逐成员委派即可，
    std::string name_;                   // 连 noexcept 都自动推导
};
```

**这份代码不可能有资源管理 bug，因为它一行资源管理代码都没有。**实测：

```
    RuleOfZero 移动后取值："零法则"，可移动=1 可拷贝=1
```

| 类的角色 | 该用哪条法则 |
|---------|------------|
| 普通业务类（成员都是容器、智能指针、标量） | **零法则**：什么都不写 |
| 只可移动的资源持有者（句柄、连接、锁） | 写移动 + `= delete` 掉拷贝 |
| 直接封装 C API 的裸资源（`FILE*`、`fd`、`HANDLE`） | 五法则（或用 `unique_ptr` + 自定义 deleter 退回零法则） |
| 有虚函数的多态基类 | 声明虚析构，然后显式 `= default` 补回四个（虚析构会抑制移动生成） |

日常代码里真正需要五法则的类应该**非常少**。裸 `new`/`delete` 出现在业务代码里通常就是设计问题。

### 8.2 sink 参数惯用法：按值传参 + `std::move`

写一个 setter，怎么同时对左值和右值实参都高效？

```cpp
// 方案 A：sink 参数（按值收参 + 移动进成员）
void set(std::string s) { s_ = std::move(s); }

// 方案 B：两个重载
void set(const std::string& s) { s_ = s; }
void set(std::string&& s)      { s_ = std::move(s); }

// 方案 C：只有 const&（C++98 写法）
void set(const std::string& s) { s_ = s; }
```

实测（`demo9_practice`，`Buffer` 成员，默认构建）：

```
    sink（按值 + move）+ 左值     拷贝构造=1 移动构造=0 拷贝赋值=0 移动赋值=1
    sink（按值 + move）+ 右值     拷贝构造=0 移动构造=0 拷贝赋值=0 移动赋值=1
    两个重载 + 左值               拷贝构造=0 移动构造=0 拷贝赋值=1 移动赋值=0
    两个重载 + 右值               拷贝构造=0 移动构造=0 拷贝赋值=0 移动赋值=1
    只有 const& + 左值            拷贝构造=0 移动构造=0 拷贝赋值=1 移动赋值=0
    只有 const& + 右值            拷贝构造=0 移动构造=0 拷贝赋值=1 移动赋值=0
```

整理成对照表：

| 方案 | 左值实参 | 右值实参 | 函数个数 | N 个参数时 |
|------|---------|---------|---------|-----------|
| **A. sink 参数** | 1 拷贝 + 1 移动 | 1 移动（+1 常被 elide） | **1** | **1** |
| **B. 两个重载** | 1 拷贝 | 1 移动 | 2 | **2^N** |
| **C. 只有 `const&`** | 1 拷贝 | **1 拷贝** | 1 | 1 |

**方案 A 相比 B 只多一次 O(1) 的移动，却把函数个数从 2^N 压到 1。**这就是它成为主流惯用法的原因。

什么时候不该用 sink 参数：

- **成员可以复用已有容量时。** `s_ = s;`（拷贝赋值）在 `s_` 已有足够容量时可以不分配内存，而 sink 版本一定会新分配一次。对 `std::string`/`std::vector` 成员这一点很实在，`operator=` 的重载对（方案 B）在这个场景里确实更优。
- **实参类型不完全匹配时。** `set(std::string)` 遇到 `const char*` 实参会构造一个 `std::string`，而 `set(const std::string&)` 也一样 —— 但如果有 `operator=(const char*)` 可用，方案 C 反而能完全避开临时对象。
- **移动成本不是 O(1) 的类型。** `std::array<int, 1000>` 的「移动」是 4000 字节的拷贝，sink 参数会白白多搬一次。

### 8.3 只可移动类型（move-only type）

移动语义让「独占所有权」第一次成为可以用值语义表达的概念。标准库里的 move-only 类型：

| 类型 | 独占的东西 | 备注 |
|------|-----------|------|
| `std::unique_ptr<T>` | 堆对象的所有权 | 移动后源保证为 `nullptr`；`std::auto_ptr` 的正确替代品 |
| `std::thread` | 一个操作系统线程 | 详见[并发教程](./cpp11_concurrency_tutorial.md) |
| `std::fstream` / `ifstream` / `ofstream` | 一个文件句柄 | C++11 才加上移动，之前流对象完全不可传值 |
| `std::future<T>` | 一次异步结果的接收权 | `shared_future` 才可拷贝 |
| `std::unique_lock` / `lock_guard`（后者不可移动） | 一个已获取的锁 | `unique_lock` 可移动，能从函数返回 |
| `std::promise<T>` | 一次异步结果的设置权 | |

实测：

```
    unique_ptr<int>  可拷贝=0 可移动=1
    std::thread      可拷贝=0 可移动=1
    std::ifstream    可拷贝=0 可移动=1
```

自己写 move-only 类型的标准姿势 —— 显式 `= delete` 掉拷贝，写出 `noexcept` 的移动：

```cpp
class FileHandle
{
public:
    explicit FileHandle(const char* path) : f_(std::fopen(path, "r")) {}
    ~FileHandle() { if (f_) std::fclose(f_); }

    FileHandle(const FileHandle&) = delete;
    FileHandle& operator=(const FileHandle&) = delete;

    FileHandle(FileHandle&& o) noexcept : f_(o.f_) { o.f_ = nullptr; }
    FileHandle& operator=(FileHandle&& o) noexcept
    {
        if (this != &o) { if (f_) std::fclose(f_); f_ = o.f_; o.f_ = nullptr; }
        return *this;
    }

private:
    std::FILE* f_;
};
```

move-only 类型放进容器时注意：**只能用 `emplace_back` 或 `push_back(std::move(x))`**，`resize`、`assign(n, v)` 这些需要拷贝的操作都用不了。

### 8.4 `std::swap` 因移动而变快

C++11 起 `std::swap` 的实现是：

```cpp
template <typename T>
void swap(T& a, T& b) noexcept(/* ... */)
{
    T tmp(std::move(a));
    a = std::move(b);
    b = std::move(tmp);
}
```

和第 1 节那个 C++98 的三步走结构完全相同，只是三次操作全换成了移动。实测：

```
    std::swap(Buffer, Buffer)     拷贝构造=0 移动构造=1 拷贝赋值=0 移动赋值=2
    深拷贝字节数 = 0
```

对比第 1 节 `LegacyBuffer` 的 `深拷贝字节=3072`：**同样的算法，零字节复制。**

这带来一个重要的工程结论：**C++11 起，绝大多数类型不再需要自定义 `swap`。**只要移动是 O(1) 的，默认的 `std::swap` 就已经是 O(1)。C++98 时代那套「为每个类写 `member swap` + `friend swap` + ADL 找到它」的样板代码可以退休了 —— 除非你的类型能提供比「三次移动」更快的交换（这很罕见）。

### 8.5 容器的移动成本：`vector` 是 O(1)，`array` 是 O(n)

```
    vector<Buffer>(3 个元素) 移动构造整个容器，元素移动次数 = 0（只搬了 3 个指针）
    array<Buffer, 3>          移动构造整个容器，元素移动次数 = 3（数据在对象内部，只能逐个移动）
```

原因在数据的存放位置：

```
  std::vector<Buffer>：元素在堆上，vector 对象里只有三个指针
  ┌───────────────────┐          ┌──────────┬──────────┬──────────┐
  │ begin  ●──────────┼─────────►│ Buffer[0]│ Buffer[1]│ Buffer[2]│  堆
  │ end    ●          │          └──────────┴──────────┴──────────┘
  │ cap    ●          │
  └───────────────────┘
  移动 = 搬 3 个指针 + 把源的 3 个指针置空。与元素个数无关 → O(1)

  std::array<Buffer, 3>：元素就在对象内部（成员是 Buffer[3]）
  ┌──────────────────────────────────────────┐
  │  Buffer[0]  │  Buffer[1]  │  Buffer[2]   │  栈/对象内部
  └──────────────────────────────────────────┘
  移动 = 没有指针可偷，只能逐个调用 Buffer 的移动构造 → O(N)
```

推论：

| 容器 | 移动整个容器的成本 |
|------|------------------|
| `vector`、`deque`、`string`、`map`、`set`、`unordered_*`、`list` | **O(1)**：只搬内部指针 |
| `array<T, N>` | **O(N)**：逐元素移动 |
| 内嵌固定大小数组的自定义类 | **O(N)**：同 `array` |

所以「大对象按值返回」这个建议对 `std::array` 不成立。需要在函数间传递大块固定尺寸数据时，考虑改用 `vector`，或者用 `unique_ptr<std::array<T, N>>` 把它挪到堆上换取 O(1) 移动。

### 8.6 「什么时候能省下拷贝」检查清单

按重要性排序，逐条自查：

- [ ] **类型真的有移动操作吗？** 用 `static_assert(std::is_nothrow_move_constructible<T>::value, "")` 验证，别靠猜。声明了析构/拷贝就没有隐式移动（[第 4.6 节](#46-移动操作的隐式生成规则)）。
- [ ] **移动操作标了 `noexcept` 吗？** 漏了会让 `vector` 扩容退化成深拷贝（[第 4.5 节](#45-noexcept-为什么对移动构造至关重要)）。
- [ ] **移动真的是 O(1) 吗？** 只有「有堆指针可偷」才省钱。`array`、纯标量结构体、短字符串（SSO）都省不下来。
- [ ] **有成员是 `const` 的吗？** 有的话该成员只能拷贝，整个类的移动就打折了（[第 5.4 节](#54-陷阱const-对象移不动)）。
- [ ] **`return local;` 有没有被画蛇添足的 `std::move` 破坏？** 开 `-Wpessimizing-move`（在 `-Wall` 里）。
- [ ] **能不能用 `emplace_back` 代替 `push_back(T(...))`？** 省一次移动构造。
- [ ] **`vector` 能不能提前 `reserve`？** 直接消灭所有重定位，比优化移动更彻底。
- [ ] **setter / 构造函数的参数用了 sink 惯用法吗？** `void set(std::string s) { s_ = std::move(s); }`。
- [ ] **转发函数里用的是 `std::forward<T>` 而不是 `std::move`？** 后者会偷走调用方的左值（[第 6.5 节](#65-stdmove-还是-stdforward)）。
- [ ] **同一个转发引用参数有没有被转发两次？**（[第 6.11 节](#611-陷阱三转发引用参数不能使用两次)）
- [ ] **`std::move` 之后还在读原对象吗？** 那是 valid but unspecified，别依赖它。
- [ ] **实测过吗？** 加计数器或者用 perf。移动语义的坑几乎全是「静默退化成拷贝」，只有数据能证明。

---

## 9. 速查表

**值类别**（glvalue = lvalue ∪ xvalue，rvalue = xvalue ∪ prvalue）

| 类别 | 有身份 | 可移动 | 典型表达式 |
|------|:---:|:---:|-----------|
| **lvalue** | ✅ | ❌ | 变量名、`T&` 返回值、`*p`、`a[i]`、`"字面量"`、前置 `++` |
| **xvalue** | ✅ | ✅ | `std::move(x)`、`T&&` 返回值、xvalue 的成员、`static_cast<T&&>(x)` |
| **prvalue** | ❌ | ✅ | `42`、`a+b`、后置 `++`、`T` 返回值、临时对象、lambda、`this` |

**引用绑定**

| 引用类型 | lvalue | const lvalue | rvalue | const rvalue |
|---------|--------|--------------|--------|--------------|
| `T&` | ✅ | ❌ | ❌ | ❌ |
| `const T&` | ✅ | ✅ | ✅ | ✅ |
| `T&&` | ❌ | ❌ | ✅ | ❌ |
| `const T&&` | ❌ | ❌ | ✅ | ✅ |

**引用折叠与转发引用推导**

```
U& &  -> U&      U& &&  -> U&        只要出现一个 &，结果就是 &
U&& & -> U&      U&& && -> U&&       只有「双右值」才是 &&
```

| `f(T&& x)` 收到的实参 | `T` 被推导为 | 形参 `T&&` 折叠为 |
|---------------------|-------------|-----------------|
| 非 const 左值 | `U&` | `U&` |
| const 左值 | `const U&` | `const U&` |
| 右值 | `U` | `U&&` |

**两个工具函数的等价实现**

```cpp
// std::move：无条件转成 xvalue
template <typename T>
typename std::remove_reference<T>::type&& move(T&& t) noexcept
{
    return static_cast<typename std::remove_reference<T>::type&&>(t);
}

// std::forward：按 T 携带的信息还原原始值类别（依靠 T&& 的引用折叠）
template <typename T>
T&& forward(typename std::remove_reference<T>::type& t) noexcept
{
    return static_cast<T&&>(t);
}
template <typename T>
T&& forward(typename std::remove_reference<T>::type&& t) noexcept
{
    return static_cast<T&&>(t);
}
```

**`move` 还是 `forward`**

| 参数声明 | 用什么 |
|---------|--------|
| `template <typename T> void f(T&& x)` | `std::forward<T>(x)` |
| `void f(Widget&& x)` | `std::move(x)` |
| `void f(Widget x)` | `std::move(x)` |
| 局部变量最后一次用 | `std::move(local)` |
| `auto&& x = ...` | `std::forward<decltype(x)>(x)` |

**特殊成员函数的隐式生成**

| 显式声明了 | 拷贝构造 | 拷贝赋值 | 移动构造 | 移动赋值 |
|-----------|---------|---------|---------|---------|
| 都没声明 | 生成 | 生成 | 生成 | 生成 |
| 析构 | 生成（弃用） | 生成（弃用） | **不生成** | **不生成** |
| 拷贝构造 | — | 生成（弃用） | **不生成** | **不生成** |
| 拷贝赋值 | 生成（弃用） | — | **不生成** | **不生成** |
| 移动构造 | **delete** | **delete** | — | **不生成** |
| 移动赋值 | **delete** | **delete** | **不生成** | — |

**核心规则**

| 规则 | 说明 |
|------|------|
| 类型 ≠ 值类别 | `Buffer&& x` 里，表达式 `x` 是 **lvalue** |
| 有名字就是左值 | 这是必须写 `std::move` / `std::forward` 的根本原因 |
| `std::move` 不移动 | 它是编译期 `static_cast`，零指令；搬运由被选中的构造函数完成 |
| 移动操作必须 `noexcept` | 否则 `vector` 扩容退化为深拷贝 |
| 移动后源对象 valid but unspecified | 除 `unique_ptr`/`shared_ptr` 保证为空，其他别依赖 |
| 移动赋值必须挡自赋值 | `if (this != &other)` |
| 声明析构/拷贝 → 无隐式移动 | 静默退化为深拷贝，编译器不提示 |
| 声明移动 → 拷贝被 delete | 变成 move-only 类型 |
| `const` 对象移不动 | `std::move` 不去 const；`const` 成员会拖累整个类 |
| `return local;` 不要加 `std::move` | 抑制 NRVO，反而多一次移动 |
| 转发引用只能 `forward` 一次 | 且必须是最后一次使用 |
| 转发引用很贪心 | 会抢走普通重载；构造函数上尤其危险 |
| 移动 ≠ 更快 | 没有堆指针可偷时（`array`、SSO 字符串）一分钱不省 |

**编译诊断**

```bash
g++ -std=c++11 -Wall -Wextra ...   # -Wpessimizing-move / -Wredundant-move / -Wself-move
                                   # / -Wdeprecated-copy 全都在这里面
g++ -fno-elide-constructors ...    # 关闭 RVO/NRVO，观察标准语义的下限（仅用于诊断）
g++ -fsanitize=address ...          # 抓移动后误用导致的悬垂访问
clang-tidy --checks='bugprone-use-after-move,performance-move-const-arg,performance-unnecessary-value-param'
```

`clang-tidy` 的 `bugprone-use-after-move` 是目前唯一能系统性静态检查「移动后误用」的工具，值得接入 CI。

**配套示例的命名空间索引**

| 命名空间 | 演示内容 |
|----------|---------|
| `demo1_copy_cost` | C++98 深拷贝的六种场景计数，四种绕法的代价 |
| `demo2_value_category` | 14 条值类别的 `static_assert` + 运行期打印，右值引用变量是左值 |
| `demo3_rvalue_ref` | 绑定矩阵、三重载/双重载的决议、`const T&&` 无用性、生命周期延长 |
| `demo4_move_ops` | 完整五法则的 `Buffer`、指针指向对比、自移动赋值、标准库移动后状态 |
| `demo5_noexcept` | **noexcept vs 非 noexcept 的 `vector` 扩容实验** |
| `demo6_std_move` | 手写 `my_move`、不可移动类型的静默退化、`const` 对象 |
| `demo7_forward` | 推导演示、引用折叠断言、手写 `my_forward`、`make_unique11`、`SmallVector::emplace_back`、四类陷阱 |
| `demo8_rvo` | **RVO / NRVO / pessimizing move 的构造次数对比** |
| `demo9_practice` | 三种 setter 对比、`std::swap`、move-only 类型、`vector` vs `array`、零法则 |

---

## 参考

- 本仓库示例：[`cpp11_move_semantics_demo.cpp`](./cpp11_move_semantics_demo.cpp.html)
- cppreference：[Value categories](https://en.cppreference.com/w/cpp/language/value_category) · [Move constructors](https://en.cppreference.com/w/cpp/language/move_constructor) · [std::move](https://en.cppreference.com/w/cpp/utility/move) · [std::forward](https://en.cppreference.com/w/cpp/utility/forward) · [Copy elision](https://en.cppreference.com/w/cpp/language/copy_elision)
- 提案：[N1377 Move Semantics（Hinnant/Kozicki/Dimov）](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2002/n1377.htm) · [N2027 A Brief Introduction to Rvalue References](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2006/n2027.html) · [N3656 make_unique](https://www.open-std.org/jtc1/sc22/wg21/docs/papers/2013/n3656.htm)
- 书目：《Effective Modern C++》Item 23–30（移动语义与完美转发）；《C++ Templates 2nd》Ch. 6, 15.6
- 相关教程：[C++11 总览](./cpp11_overview.md) · [auto / decltype / 范围 for](./cpp11_type_deduction_tutorial.md) · [统一初始化与特殊成员函数](./cpp11_init_and_class_tutorial.md) · [变参模板与类型特征](./cpp11_constexpr_template_tutorial.md) · [并发](./cpp11_concurrency_tutorial.md) · [标准库：智能指针与容器](./cpp11_stdlib_tutorial.md) · [Lambda 表达式](../misc/lambda_tutorial.md)
