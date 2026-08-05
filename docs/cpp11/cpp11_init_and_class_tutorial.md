# C++11 统一初始化与类特性

> 从「一个 `{}` 到底触发了什么」讲起，覆盖初始化列表、类特性增强的原理、示例与踩坑清单。
> 配套代码：[`cpp11_init_and_class_demo.cpp`](./cpp11_init_and_class_demo.cpp.html)（已用 `g++ 13.3 -std=c++11 -Wall -Wextra` 验证通过，零警告）

## 目录

- [1. 统一初始化](#1-统一初始化)
- [2. std::initializer_list 的原理](#2-stdinitializer_list-的原理)
- [3. 默认成员初始化器（NSDMI）](#3-默认成员初始化器nsdmi)
- [4. 委托构造函数](#4-委托构造函数)
- [5. 继承构造函数](#5-继承构造函数)
- [6. = default 与 = delete](#6--default-与--delete)
- [7. enum class：强类型枚举](#7-enum-class强类型枚举)
- [8. override 与 final](#8-override-与-final)
- [9. static_assert](#9-static_assert)
- [10. 代码示例](#10-代码示例)
- [11. 速查表](#11-速查表)

---

## 1. 统一初始化

### 1.1 C++98 的初始化到底乱在哪

C++98 有六套互不通用的初始化语法，每一套都有自己的适用范围和禁区：

| 写法 | 名称 | 能用于 | 用不了的场合 |
|------|------|--------|-------------|
| `T x;` | 默认初始化 | 类类型 | 内置类型：值是**未定义的垃圾** |
| `T x(a);` | 直接初始化 | 类类型、内置类型 | 数组、聚合类型；类内成员声明处（会被当函数声明） |
| `T x = a;` | 拷贝初始化 | 单参数构造 | `explicit` 构造函数、多参数构造 |
| `T x[] = {a, b};` | 聚合初始化 | 栈上/静态数组、POD 结构体 | 有构造函数、`private` 成员、虚函数、基类的类 |
| `new T[n]` | 堆上数组 | — | **完全无法给初值**，只能 new 完再逐个赋值 |
| `: m(a), n(b)` | 成员初始化列表 | 成员、基类 | 数组成员无法给一串值；容器成员无法一次给多个元素 |

这套割裂带来的具体痛点：

```cpp
// C++98

int  a;                          // 垃圾值，忘了初始化编译器不会提醒
int  arr1[3] = {1, 2, 3};        // 栈数组可以
int* arr2 = new int[3];          // 堆数组不行，只能：
arr2[0] = 1; arr2[1] = 2; arr2[2] = 3;

std::vector<int> v;              // 容器不能一次给一串值
v.push_back(1); v.push_back(2); v.push_back(3);
// 或者绕一大圈：
static const int tmp[] = {1, 2, 3};
std::vector<int> v2(tmp, tmp + sizeof(tmp) / sizeof(tmp[0]));

std::map<std::string, int> m;    // map 更惨
m["a"] = 1; m["b"] = 2;

class Table
{
    int cells_[4];
public:
    Table()                      // 成员数组没法在初始化列表里给值
    {
        cells_[0] = 0; cells_[1] = 0; cells_[2] = 0; cells_[3] = 0;
    }
};

Widget w();                      // 想创建对象，实际声明了一个函数
```

再加上模板里的困境：写泛型代码时你不知道 `T` 是内置类型还是类类型，`T x;`、`T x(0);`、`T x = T();` 三种写法没有一种是通用的。

### 1.2 C++11：一套 `{}` 打通所有场景

```cpp
int i{42};
double d{3.5};
int raw[3]{1, 2, 3};
int* heap = new int[3]{7, 8, 9};                  // C++11 新能力
Point p{1, 2};                                    // 聚合初始化
Counter c{7};                                     // 调用 explicit Counter(int)
std::vector<int> v{10, 20, 30};                   // 一次给一串值
std::map<std::string, int> m{{"a", 1}, {"b", 2}}; // 嵌套 {} 逐个构造 pair

class Table
{
    int cells_[4]{};                              // 成员数组可以直接初始化了
};
```

**关键区分：直接列表初始化 vs 拷贝列表初始化**

| 形式 | 名称 | 能否选中 `explicit` 构造函数 |
|------|------|---------------------------|
| `T x{...}` | 直接列表初始化（direct-list-initialization） | **能** |
| `T x = {...}` | 拷贝列表初始化（copy-list-initialization） | **不能**，编译错误 |

```cpp
class Counter
{
public:
    explicit Counter(int n);
};

Counter a{5};        // OK：直接列表初始化
Counter b = {5};     // 错误：拷贝列表初始化不考虑 explicit 构造函数
```

函数实参传 `{...}`、`return {...}`、`push_back({...})` 走的都是**拷贝**列表初始化，所以 `explicit` 构造函数在这些位置也用不上。

### 1.3 编译器看到 `{}` 时的决议流程（核心原理）

`T x{ a, b, c }` 不是一条规则，而是一套按顺序尝试的流程：

```
T x{ a, b, c };

① 列表为空（T x{}）？
      T 有默认构造函数 -> 调用它
      T 是聚合类型     -> 每个成员各自值初始化
      T 是内置类型     -> 零初始化
② T 是聚合类型（无构造函数、无 private 非静态成员、无虚函数、无基类）？
      -> 聚合初始化：列表元素按声明顺序逐个初始化成员，多余成员值初始化
③ T 有接受 std::initializer_list 的构造函数？
      -> 第一轮：候选集**只有**这些构造函数，元素被打包成一个 initializer_list
④ 第一轮无可行函数？
      -> 第二轮：全部构造函数参与重载决议，列表元素当作各个实参
⑤ 全过程中任何一个元素需要窄化转换？
      -> 程序 ill-formed，直接编译失败
```

第 ③ 步是整套设计里最容易咬人的地方：**`initializer_list` 构造函数是「强优先」的**——只要它存在且列表元素能转换成它的元素类型，其他构造函数**连参与比较的机会都没有**，哪怕它们是精确匹配。

```cpp
class Widget
{
public:
    Widget(int a, int b);                          // 精确匹配 {1, 2}
    Widget(std::initializer_list<double> il);      // 需要 int -> double 转换
};

Widget w1(1, 2);    // -> Widget(int, int)
Widget w2{1, 2};    // -> Widget(initializer_list<double>)！转换也照样让路
```

配套 demo 的实测输出：

```
Widget w(1, 2)             -> Widget(int, int), total=3
Widget w{1, 2}             -> Widget(initializer_list<double>), total=3  (int->double 也让路给 initializer_list)
```

标准库里最经典的受害者就是 `std::vector`：

```cpp
std::vector<int> v1(3, 0);   // size=3，内容 [0, 0, 0]     -> (count, value) 构造函数
std::vector<int> v2{3, 0};   // size=2，内容 [3, 0]        -> initializer_list 构造函数
```

```
vector<int> v(3, 0)        -> size=3 内容=[0,0,0]  (3 个 0)
vector<int> v{3, 0}        -> size=2 内容=[3,0]  (元素就是 3 和 0)
```

**实用结论：给容器指定「个数 + 值」时永远用 `()`；给容器指定「具体元素」时用 `{}`。** 这不是风格问题，是语义完全不同的两件事。

第 ①/③ 步的交界处还有一个细节：

```cpp
class Probe
{
public:
    Probe();                              // 默认构造
    Probe(std::initializer_list<int>);    // 列表构造
};

Probe a{};      // -> 默认构造函数（空 {} 优先走默认构造，不会构造一个长度 0 的列表）
Probe b{{}};    // -> initializer_list 构造函数，长度 1（外层是列表，内层的 {} 是一个元素）
```

### 1.4 禁止窄化转换

`{}` 内部禁止任何**窄化转换（narrowing conversion）**，这是它相比 `()` 最实用的安全增益。

| 转换方向 | `T x(v)` | `T x{v}` | `{}` 的例外条件 |
|---------|---------|---------|----------------|
| 浮点 → 整数（`double`→`int`） | 允许，静默截断 | **拒绝** | **无例外**，无视具体值 |
| `long double` → `double`/`float` | 允许 | 拒绝 | 常量表达式且转换后**精确相等** |
| 整数/枚举 → 浮点（`int`→`float`） | 允许 | 拒绝 | 常量表达式且能精确表示 |
| 整数 → 更窄整数（`int`→`short`/`char`） | 允许，静默溢出 | 拒绝 | 常量表达式且值在目标范围内 |
| `int` → `bool` | 允许 | 拒绝 | 常量表达式且值是 0 或 1 |
| 提升类转换（`char`→`int`、`float`→`double`） | 允许 | **允许** | 不是窄化 |

```cpp
int  n = 300;

int    a(3.99);     // OK，a == 3，静默丢精度
int    b{3.99};     // 错误：narrowing conversion of '3.99' from 'double' to 'int'
short  c{300000};   // 错误：常量表达式，但 short 装不下
char   d{65};       // OK：65 是常量表达式，且 char 能精确表示
double e{3};        // OK：3 能被 double 精确表示
char   f{n};        // 窄化：n 不是常量表达式，编译器无法证明它装得下
short  g{n};        // 窄化：同上
```

注意「常量表达式例外」的含义：`char d{65}` 合法但 `char f{n}` 不合法，**同一对类型、只因为一边是常量另一边是变量**，结论就相反。

**GCC 的诊断严厉程度分两档**（实测 g++ 13.3，`-std=c++11 -Wall -Wextra`）：

| 源操作数 | 例子 | GCC 默认行为 |
|---------|------|------------|
| 常量表达式，值无法精确表示 | `int b{3.99}` / `short c{300000}` | **硬错误** |
| 非常量表达式 | `int a{some_long}` / `char f{some_int}` | 只是 `-Wnarrowing` **警告** |

后一档是 GCC 为兼容既有代码留的余地（标准说这两种都是 ill-formed）。想让它们统一变成错误，加 `-Werror=narrowing` 或 `-pedantic-errors`：

```bash
g++ -std=c++11 -Wall -Wextra -Werror=narrowing ...   # 推荐：让窄化一律编译失败
```

不过在 **SFINAE 上下文**里两档都算失败，所以 demo 用探测器把结论固化成了编译期断言，与编译选项无关：

```cpp
static_assert(!util::is_brace_init<int, double>::value, "{} 必须拒绝 double -> int");
static_assert(util::is_paren_init<int, double>::value,  "() 允许 double -> int");
static_assert(!util::is_brace_init<char, int>::value,   "{} 必须拒绝非常量的 int -> char");
```

### 1.5 解决「最令人烦恼的解析」

C++ 有一条歧义消解规则：**任何能被解析为声明的东西就是声明**。于是：

```cpp
Widget w();          // 声明了一个函数：无参数、返回 Widget
Widget w(Thing());   // 声明了一个函数：参数是「返回 Thing 的函数指针」，返回 Widget
```

`{}` 不能出现在函数声明的参数位置，所以它没有这个歧义：

```cpp
Widget w{};          // 一定是对象，用默认构造函数初始化
Widget w{Thing{}};   // 一定是对象
```

demo 里用 `decltype` 把这件事钉在编译期：

```cpp
Counter make_counter();   // 这就是 Counter make_counter(); 的解析结果

static_assert(std::is_function<decltype(make_counter)>::value,
              "Counter make_counter(); 声明的是函数，不是对象");
```

C++98 时代的解法是加一层括号（`Widget w((Thing()));`），可读性差且要靠人记住。C++11 之后直接用 `{}` 就行。

### 1.6 空 `{}` 的语义：值初始化

`T x{}` 是**值初始化（value-initialization）**，效果按 `T` 分类：

| `T` 的类别 | `T x;`（默认初始化） | `T x{};`（值初始化） |
|-----------|-------------------|-------------------|
| `int` / `double` / 指针 | **未定义的垃圾值** | 零初始化：`0` / `0.0` / `nullptr` |
| 有用户提供的默认构造函数 | 调用它 | 调用它 |
| 聚合类型（无构造函数） | 成员各自默认初始化（内置成员是垃圾） | 成员各自**值初始化**（内置成员归零） |
| 有 `= default` 默认构造函数的类 | 成员默认初始化 | 先零初始化整块内存，再调用那个 trivial 构造函数 |

```cpp
int    a;      // 垃圾
int    b{};    // 0
int*   p{};    // nullptr
Point  q{};    // {0, 0}
int    arr[5]{};   // 全 0（等价于 C++98 的 = {0}，但更明确）
```

工程上这条规则的价值：**只要养成「声明就写 `{}`」的习惯，未初始化变量这一大类 bug 就消失了**，而且不需要记住哪些类型会自动归零。

### 1.7 什么时候不该用 `{}`

| 场景 | 用 `()` | 原因 |
|------|--------|------|
| `std::vector<T> v(n, value)` | 必须 | `{n, value}` 会被解析成两个元素 |
| `std::vector<T> v(n)` | 必须 | `{n}` 是一个值为 `n` 的元素 |
| `std::string s(n, 'x')` | 必须 | 同上 |
| 需要允许有意的窄化转换 | 必须 | `{}` 会硬报错 |
| 模板里对未知 `T` 转发构造实参 | 建议 | `T{args...}` 可能被 `initializer_list` 构造函数抢走 |

模板里的这个坑很隐蔽：`std::make_shared<std::vector<int>>(3, 0)` 用 `()` 转发，得到 3 个 0；如果标准库内部改用 `{}`，同一行代码的语义就变了。这也是标准库内部一律用 `()` 转发的原因。

---

## 2. std::initializer_list 的原理

### 2.1 它只是一个「视图」

`std::initializer_list<T>` 不是容器，它**不拥有任何数据**。GCC 的实现只有两个成员：

```cpp
// libstdc++ 的实现（简化）
template <class T>
class initializer_list
{
public:
    typedef T        value_type;
    typedef const T& reference;        // 注意 const
    typedef const T* iterator;         // 注意 const
    typedef size_t   size_type;

    constexpr initializer_list() noexcept : _M_array(0), _M_len(0) {}

    constexpr size_type size()  const noexcept { return _M_len; }
    constexpr iterator  begin() const noexcept { return _M_array; }
    constexpr iterator  end()   const noexcept { return _M_array + _M_len; }

private:
    iterator  _M_array;   // 指向编译器合成的底层数组
    size_type _M_len;     // 元素个数

    // 私有构造函数：只有编译器能调用，用户代码无法自己拼一个 initializer_list
    constexpr initializer_list(iterator a, size_type l) : _M_array(a), _M_len(l) {}
};
```

所以 `sizeof(std::initializer_list<T>)` 恒等于「一个指针 + 一个 `size_t`」，与 `T` 和元素个数**完全无关**。demo 实测：

```
sizeof(initializer_list<int>) = 16 字节  (只有指针 + 长度)
sizeof(const int*) + sizeof(size_t) = 16 字节  (两者相等，说明它只是视图)
相邻元素地址差             = 4 字节  (= sizeof(int)，底层数组连续)
```

### 2.2 编译器等价展开与内存布局

```cpp
std::initializer_list<int> il = {10, 20, 30, 40};
```

编译器实际生成的代码大致是：

```cpp
const int __backing[4] = {10, 20, 30, 40};       // 编译器合成的底层数组
std::initializer_list<int> il(__backing, 4);     // 调用私有构造函数：指针 + 长度
```

```
il 对象（16 字节）                     __backing（连续的 const 数组）
┌──────────────────┬──────────────┐    ┌────┬────┬────┬────┐
│ _M_array ────────┼──────────────┼───>│ 10 │ 20 │ 30 │ 40 │
│    (8 字节指针)   │ _M_len = 4   │    └────┴────┴────┴────┘
└──────────────────┴──────────────┘   偏移 0    4    8   12

il.begin() == &__backing[0]        il.end() == &__backing[4]
拷贝 il 只拷这 16 字节，底层数组一份都不动 —— 所以 initializer_list 按值传递是廉价的
```

作为函数实参时，底层数组是一个**临时对象**，只活到完整表达式结束：

```cpp
f({1, 2, 3});

// 等价于
{
    const int __tmp[3] = {1, 2, 3};
    f(std::initializer_list<int>(__tmp, 3));
}   // <- __tmp 在这里销毁
```

底层数组本身可以放在栈上，也可以（当元素都是常量时）被编译器放进只读静态存储区；标准只保证它的**生命周期**，不规定存储位置。

### 2.3 生命周期陷阱：把它存起来一定悬垂

**底层数组的生命周期与 `initializer_list` 对象完全绑定**。这意味着任何「让 `initializer_list` 活得比它的初始化表达式更久」的做法都会悬垂：

```cpp
// 错误 1：存成成员
class Bad
{
public:
    Bad(std::initializer_list<int> il) : il_(il) {}   // 拷贝了指针 + 长度
    int first() const { return *il_.begin(); }        // 悬垂读取
private:
    std::initializer_list<int> il_;
};
Bad b{1, 2, 3};   // 底层数组在这行结束时就销毁了
b.first();        // 未定义行为

// 错误 2：返回它
std::initializer_list<int> make()
{
    return {1, 2, 3};   // 底层数组是局部临时对象，返回时已销毁
}

// 错误 3：存成引用/指针
const int* p = std::initializer_list<int>{1, 2, 3}.begin();   // 立刻悬垂
```

正确做法是**在拿到 `initializer_list` 的那一刻就把内容拷进真正拥有数据的容器**：

```cpp
class Good
{
public:
    Good(std::initializer_list<int> il) : data_(il.begin(), il.end()) {}   // 立即拷贝
private:
    std::vector<int> data_;
};
```

demo 用 `Tracer` 把这个生命周期演示了出来：

```
  进入作用域，构造 initializer_list<Tracer>：
    [Tracer] 构造     元素A
    [Tracer] 构造     元素B
    列表长度 = 2，此刻两个元素都活着
    [Tracer] 析构     元素B
    [Tracer] 析构     元素A
  离开作用域，底层数组随 initializer_list 一起销毁（上面的析构就是证据）
```

注意析构顺序是 B、A——底层数组按数组规则**逆序**销毁。

### 2.4 元素是 `const`：由此产生的两条硬限制

```cpp
static_assert(std::is_same<std::initializer_list<int>::const_iterator, const int*>::value, "");
static_assert(std::is_same<std::initializer_list<int>::reference, const int&>::value, "");
```

**限制一：无法从 `initializer_list` 里移动出元素。** 这正是下面这行代码编译不过的原因：

```cpp
std::vector<std::unique_ptr<int>> v{std::unique_ptr<int>(new int(1))};   // 编译错误
```

推导链条是这样的：

1. `{}` 让 `vector` 的 `initializer_list<unique_ptr<int>>` 构造函数强优先胜出；
2. 底层数组的元素可以从右值 `unique_ptr` **移动**构造出来，这一步没问题；
3. 但 `vector` 只能通过 `*it`（类型是 `const unique_ptr<int>&`）访问元素，只能**拷贝**构造自己的元素；
4. `unique_ptr` 的拷贝构造函数是 `= delete` 的 → 错误。

解法是绕开 `{}`：

```cpp
std::vector<std::unique_ptr<int>> v;
v.push_back(std::unique_ptr<int>(new int(1)));   // 移动进去
v.emplace_back(new int(2));                      // 原地构造
```

**限制二：元素类型必须完全一致**，`initializer_list` 的类型推导不做「找公共类型」：

```cpp
auto a = {1, 2, 3};      // initializer_list<int>
auto b = {1.0, 2.0};     // initializer_list<double>
auto c = {1, 2.0};       // 错误：deducing from initializer list requires all elements same type
auto d = {1, 2u};        // 错误：int 和 unsigned int 也算不同
```

顺带一提：`auto x = {1, 2, 3}` 推导成 `initializer_list<int>` 是 `auto` 的一条**特例**规则（详见 [`cpp11_type_deduction_tutorial.md`](./cpp11_type_deduction_tutorial.md)），而模板参数推导**不会**这么做——`template <class T> void f(T);` 传 `f({1,2,3})` 是推导失败。

### 2.5 让自定义类型支持 `{}`

只要提供一个 `initializer_list` 构造函数：

```cpp
class IntBag
{
public:
    IntBag() : data_() {}

    // 有了这个构造函数，IntBag b{1, 2, 3} 就能工作
    IntBag(std::initializer_list<int> il) : data_(il.begin(), il.end()) {}

    // 与 vector 一样保留 (count, value) 形式，只能用 () 调用
    IntBag(std::size_t count, int value) : data_(count, value) {}

private:
    std::vector<int> data_;
};

IntBag a{1, 2, 3, 4};   // size=4，元素就是 1,2,3,4
IntBag b(4, 1);         // size=4，四个 1
```

同一个类可以有多个 `initializer_list` 构造函数（元素类型不同），此时它们之间正常做重载决议。也可以让 `initializer_list` 参数和普通参数混用：`Matrix(std::initializer_list<double> il, bool row_major)`。

### 2.6 什么时候**不该**提供 `initializer_list` 构造函数

| 情形 | 原因 |
|------|------|
| 类已有「若干个同类型参数」的构造函数 | 会被强优先规则抢走，`Point{1, 2}` 不再走 `Point(int, int)` |
| 元素类型只能移动（`unique_ptr`、`thread`） | 元素是 `const`，根本取不出来 |
| 参数个数有固定语义 | `Rect{10, 20}` 到底是「宽高」还是「两个元素的列表」，读者无法判断 |
| 类是聚合类型且你想保留聚合初始化 | 加了构造函数就不再是聚合类型 |

反过来，**该提供**的典型场景是：类语义上就是「一串同类元素的集合」（容器、矩阵、多项式、集合、路径点列）。判断标准是「元素个数天然可变」。

---

## 3. 默认成员初始化器（NSDMI）

### 3.1 原理：编译器把它插进每个构造函数

C++11 允许在类内声明成员时直接写初值，这叫 **default member initializer**，也常被称作 NSDMI（non-static data member initializer）。

```cpp
class Connection
{
public:
    Connection() {}
    explicit Connection(int port) : port_(port) {}
    Connection(int port, int timeout_ms) : port_(port), timeout_ms_(timeout_ms) {}

private:
    std::string host_ = "localhost";  // NSDMI，= 形式
    int port_ = 8080;                 // NSDMI，= 形式
    int timeout_ms_{3000};            // NSDMI，{} 形式：额外禁止窄化
    bool verbose_ = false;
};
```

编译器的处理方式是：**对每个构造函数，把成员初始化列表里没提到的成员，用它的 NSDMI 补上**。等价展开：

```cpp
class Connection
{
public:
    Connection()
        : host_("localhost"), port_(8080), timeout_ms_{3000}, verbose_(false) {}

    explicit Connection(int port)
        : host_("localhost"), port_(port), timeout_ms_{3000}, verbose_(false) {}
    //                       ^^^^^^^^^^^ 显式初始化取代了 NSDMI 的 8080

    Connection(int port, int timeout_ms)
        : host_("localhost"), port_(port), timeout_ms_(timeout_ms), verbose_(false) {}
    //                       ^^^^^^^^^^^  ^^^^^^^^^^^^^^^^^^^^^^^^ 两个都被取代
};
```

demo 的实测输出正好验证了这个「取代」关系：

```
  Connection c0             -> host=localhost port=8080 timeout=3000 verbose=false
  Connection c1(9000)       -> host=localhost port=9000 timeout=3000 verbose=false
  Connection c2(9000, 500)  -> host=localhost port=9000 timeout=500 verbose=false
  结论：成员初始化列表里写了的成员用构造函数的值，没写的才用 NSDMI
```

**重要：NSDMI 不是「先赋 8080 再赋 9000」**，被取代的那份根本不会执行。对 `std::string`、`std::vector` 这类成员来说这不是优化细节而是语义保证——不会有多余的构造和析构。

### 3.2 语法规则

| 规则 | 说明 |
|------|------|
| 只能用 `=` 或 `{}` | `int x(0);` 在类内会被解析成函数声明，直接语法错误 |
| 可用于任何非静态数据成员 | 包括数组、引用（引用成员 NSDMI 绑定到什么必须在类内就确定）、类类型成员 |
| 表达式可以引用其他成员和 `this` | 但依赖**声明顺序**，见 3.4 |
| 静态成员用别的机制 | `static const int` 可类内初始化；其他静态成员在类外定义 |
| 位域 | C++20 才允许位域带 NSDMI |

`=` 与 `{}` 的差别就是 [1.4](#14-禁止窄化转换) 那套规则在类内的应用：

```cpp
class Config
{
    long big_ = 1;
    int  a_ = big_;      // OK：= 形式是拷贝初始化，允许 long -> int 窄化（静默截断）
    int  b_{big_};       // 窄化：GCC 给 -Wnarrowing 警告，加 -Werror=narrowing 才是错误
    std::vector<int> v1_ = {1, 2, 3};   // 三个元素
    std::vector<int> v2_{3};            // 一个元素，值为 3 —— 不是「三个默认元素」
    std::vector<int> v3_ = std::vector<int>(3);   // 想要「三个 0」得这么写
};
```

`v2_` 这一行是 `initializer_list` 强优先规则在 NSDMI 里的复现，很容易看漏。

### 3.3 C++11 的版本差异：带 NSDMI 的类不是聚合类型

这是 C++11 独有的限制，**C++14 已经放宽**：

```cpp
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

WithNsdmi      w{1, 2};   // C++11：编译错误！C++14 起：OK
PlainAggregate p{1, 2};   // 所有版本都 OK
```

demo 用 SFINAE 探测器把这条差异变成了可验证的断言：

```cpp
static_assert(!util::is_brace_init<WithNsdmi, int, int>::value,
              "C++11：带 NSDMI 的类不是聚合类型，WithNsdmi{1,2} 非法");
static_assert(util::is_brace_init<PlainAggregate, int, int>::value,
              "没有 NSDMI 的类仍是聚合类型，可以聚合初始化");
```

```
WithNsdmi{1, 2}            = 非法  (C++11 里带 NSDMI 就不是聚合类型)
PlainAggregate{1, 2}       = 合法  (纯聚合类型可以)
```

工程含义：如果一个 POD 风格的结构体在代码里被大量以 `Cfg{1, 2, 3}` 的形式使用，**在 C++11 项目里给它加一个 NSDMI 会打断所有调用点**。此时的选择是要么全部改成构造函数，要么放弃 NSDMI 改用一个显式默认构造函数。

聚合类型的完整判定条件（C++11）：没有用户提供的构造函数、没有 NSDMI、没有 `private`/`protected` 非静态成员、没有基类、没有虚函数。

### 3.4 陷阱

**① NSDMI 引用其他成员，依赖声明顺序**

成员严格按**声明顺序**初始化，与初始化列表里的书写顺序无关：

```cpp
class Window
{
public:
    Window() {}
    explicit Window(int w) : width_(w) {}

private:
    int width_ = 4;
    int height_ = 3;
    int area_ = width_ * height_;   // 声明在后：读的是已初始化的值，安全
};
```

```
  Window w0                 -> width=4 height=3 area=12
  Window w1(10)             -> width=10 height=3 area=30
  注意 w1：area_ 的 NSDMI 用的是已初始化的 width_=10 和 height_=3
```

把 `area_` 挪到 `width_` 之前，它读到的就是未初始化的值——**未定义行为，编译器通常不会警告**。规则很简单：NSDMI 里只引用**声明在自己之前**的成员。

**② NSDMI 里的 lambda 捕获 `this`**

`std::function<int()> get_ = [this] { return id_; };` 是合法的，但一旦对象被拷贝，副本里的 `get_` 仍指向**原对象**。相关分析见 [`lambda_tutorial.md`](../misc/lambda_tutorial.md) 的捕获 `this` 章节。

**③ NSDMI 让类不再是 trivial / 不再 POD**

带 NSDMI 的类不能出现在需要 trivial 默认构造的地方（比如 `union` 成员在 C++11 里的某些限制、`memcpy` 风格的序列化假设）。用 `static_assert(std::is_trivially_default_constructible<T>::value, "...")` 可以把这个假设写进代码。

### 3.5 使用场景

| 场景 | 收益 |
|------|------|
| 多个构造函数共享同一批默认值 | 默认值只写一处，不会漏改某个构造函数 |
| 「一定要有初值」的成员 | 不写构造函数也不会出现垃圾值 |
| 后续新增成员 | 加成员时给上 NSDMI，所有已有构造函数自动覆盖到 |
| 配合[继承构造函数](#5-继承构造函数) | 派生类新成员**只能**靠 NSDMI 初始化 |

最后一条尤其关键，见第 5 节。

---

## 4. 委托构造函数

### 4.1 原理与执行顺序

一个构造函数可以在**成员初始化列表**里调用同类的另一个构造函数：

```cpp
class Buffer
{
public:
    Buffer() : Buffer(kDefaultSize, 0) { /* 委托者的函数体 */ }
    explicit Buffer(std::size_t n) : Buffer(n, 0) { /* 委托者的函数体 */ }

    // 目标构造函数（target constructor）：真正干活的地方
    Buffer(std::size_t n, int fill) : data_(n, fill), tag_("目标构造函数") {}

private:
    static const std::size_t kDefaultSize = 4;
    std::vector<int> data_;
    std::string tag_;
};
```

执行顺序：**目标构造函数完整执行完（含它的函数体），才回到委托者的函数体**。

```
  Buffer b0;  的调用链：
    Buffer(size_t,int) 的函数体执行，size=4 fill=0
    Buffer() 的函数体执行
  结果：size=4 tag=目标构造函数  (目标构造函数先跑完，委托者的函数体后跑)
```

委托可以形成链：`Buffer()` → `Buffer(size_t, int)`，也可以是 `A()` → `A(int)` → `A(int, int)`，只要不成环。

### 4.2 硬性语法规则

**委托调用必须是成员初始化列表里的唯一一项。**

```cpp
struct B
{
    B() : B(1), s_("x") {}   // 错误
    explicit B(int v) : v_(v) {}
    int v_;
    std::string s_;
};
```

GCC 的报错很直白：

```
error: mem-initializer for 'B::s_' follows constructor delegation
```

道理也很清楚：目标构造函数已经把**所有**成员初始化完了，委托者再去「初始化」某个成员就是重复初始化。要在委托后调整成员，只能在函数体里**赋值**。

### 4.3 异常语义：这一点最容易忽略

**目标构造函数一旦返回，对象就被认为「已构造完成」。** 此后委托者的函数体里抛异常，会触发这个对象的**析构函数**。

```cpp
class Delegating
{
public:
    Delegating() : Delegating(1)
    {
        throw std::runtime_error("boom");   // 委托已完成，此时抛异常
    }
    explicit Delegating(int v) : v_(v) {}
    ~Delegating() { /* 会被调用 */ }
private:
    int v_;
};
```

对照组：没有委托时，构造函数体里抛异常，**析构函数不会被调用**（只有已完成初始化的成员和基类会被逐个析构）。

demo 输出把这个差别摆得很清楚：

```
  委托构造 + 委托之后抛异常：
    Delegating(int) 完成，v=1
    Delegating() 委托已完成，现在抛异常
    ~Delegating() 被调用（对象算已构造，所以要析构）
    catch 到异常
  无委托 + 构造函数体抛异常（对照）：
    NoDelegating() 成员初始化完成，现在抛异常
    catch 到异常，上面没有析构打印
```

**工程影响：** 如果目标构造函数申请了资源、由析构函数释放，那么在委托者函数体里抛异常是**安全**的（资源会被回收）；而在非委托构造函数的函数体里抛异常，则必须自己手动清理。这让「委托 + RAII」成为写异常安全构造函数的一个实用套路。

### 4.4 C++98 的替代方案为什么更差

C++98 只能用一个私有 `init()` 函数来共享逻辑：

```cpp
// C++98
class Buffer
{
public:
    Buffer()                          { init(kDefault, 0); }
    explicit Buffer(std::size_t n)    { init(n, 0); }
    Buffer(std::size_t n, int fill)   { init(n, fill); }
private:
    void init(std::size_t n, int fill) { data_.assign(n, fill); }
    std::vector<int> data_;
};
```

| 缺陷 | 说明 |
|------|------|
| **无法初始化 `const` 成员** | `const int id_;` 只能在成员初始化列表里给值，`init()` 里赋值是非法的 |
| **无法初始化引用成员** | `int& slot_;` 同理，必须在初始化列表绑定 |
| **无法初始化没有默认构造函数的成员** | `init()` 运行时成员早已构造完，编译期就通不过 |
| **无法初始化基类** | 基类的构造在进入函数体之前就结束了 |
| **两次工作** | 成员先默认构造、再在 `init()` 里赋值，多一次构造 + 一次赋值的开销 |
| **不能保证被调用** | 新加的构造函数忘了调 `init()`，编译器不会提醒 |

委托构造函数一次解决全部：

```cpp
class Handle
{
public:
    Handle(int id, int& slot) : id_(id), slot_(slot) {}

    // 委托能初始化 const 成员和引用成员 —— 私有 init() 做不到
    explicit Handle(int& slot) : Handle(kAutoId, slot) {}

private:
    static const int kAutoId = -1;
    const int id_;    // const 成员
    int& slot_;       // 引用成员
};
```

```
  Handle id=-1（const 成员） slot=77（引用成员）
```

### 4.5 陷阱

**① 委托环：编译器不一定拦得住**

直接自委托 GCC 会报错：

```cpp
struct S { S() : S() {} };
// error: constructor delegates to itself
```

但**绕一圈的环 GCC 13.3 编译得干干净净、零警告**，运行时无限递归直接段错误：

```cpp
struct Cycle
{
    Cycle() : Cycle(1) {}
    Cycle(int) : Cycle() {}      // 编译通过，运行即栈溢出
};
Cycle c;   // Segmentation fault (core dumped)
```

标准把委托环定义为**未定义行为**，并未要求编译器诊断。多构造函数的类重构时要人工确认委托关系是一棵树。

**② 委托与 NSDMI 的执行顺序**

NSDMI 在**目标构造函数**里生效，委托者无法再干预：

```cpp
class T
{
public:
    T() : T(1) { /* 此时 tag_ 已经是 "default" 了，只能赋值修改 */ }
    explicit T(int v) : v_(v) {}   // tag_ 用 NSDMI
private:
    int v_;
    std::string tag_ = "default";
};
```

**③ 委托不能跨类，也不影响 `explicit`**

`: Base(x)` 是初始化基类，`: MyClass(x)` 才是委托；派生类构造函数里两者不能同时出现（同 4.2 的规则）。另外委托只影响初始化流程，不影响重载决议——每个构造函数的 `explicit` 属性独立生效，不会被「委托继承」。

---

## 5. 继承构造函数

### 5.1 原理

`using Base::Base;` 让基类的构造函数在派生类里可用。C++11 的措辞是：编译器为基类的每个（非默认、非拷贝、非移动）构造函数**隐式声明**一个对应的派生类构造函数，形式相当于：

```cpp
Derived(Args... args) : Base(std::forward<Args>(args)...) { /* 空函数体 */ }
```

（C++17 把措辞改成了「直接使用基类构造函数」，行为上的差别只在一些边缘情形，日常等价。）

```cpp
class Base
{
public:
    explicit Base(int a);
    Base(int a, const std::string& s);
    Base(std::initializer_list<int> il);
};

class Derived : public Base
{
public:
    using Base::Base;   // 一行顶掉三个转发构造函数

private:
    int extra_ = 99;    // 派生类新成员：只能靠 NSDMI
};

Derived d1(5);
Derived d2(5, "hello");
Derived d3{1, 2, 3, 4};   // initializer_list 构造函数也被继承过来了
```

```
Derived d1(5)              -> Base(int), value=5, extra=99
Derived d2(5, "hello")     -> Base(int, string) s=hello, value=5, extra=99
Derived d3{1,2,3,4}        -> Base(initializer_list), value=10, extra=99  (initializer_list 构造函数也能继承)
  extra=99 来自 NSDMI：继承来的构造函数只负责基类部分
```

### 5.2 C++98 的做法

只能手写一堆转发构造函数：

```cpp
// C++98
class Derived : public Base
{
public:
    explicit Derived(int a) : Base(a) {}
    Derived(int a, const std::string& s) : Base(a, s) {}
    Derived(int a, const std::string& s, double d) : Base(a, s, d) {}
    // 基类每加一个构造函数，这里都要同步一次；漏了不报错，只是「用不了」
};
```

如果基类构造函数很多，或参数需要保持值类别（避免多一次拷贝），就得写变参模板 + 完美转发——而这两个特性本身就是 C++11 的：

```cpp
// C++11 的「万能转发构造函数」：能用，但有副作用
class Derived : public Base
{
public:
    template <typename... Args>
    explicit Derived(Args&&... args) : Base(std::forward<Args>(args)...) {}
};
```

这个写法的问题是它是个**贪婪的模板**：它会抢走拷贝构造（`Derived d2(d1)` 里 `Args` 推成 `Derived&`，比拷贝构造函数更精确），需要一堆 `enable_if` 才能驯服。`using Base::Base` 没有这些副作用，因为它生成的是普通构造函数而不是模板。

### 5.3 限制与陷阱

| 项目 | 行为 |
|------|------|
| **默认构造函数** | **不继承**。基类无默认构造函数时，派生类也没有 |
| **拷贝/移动构造函数** | **不继承**，按各自的隐式生成规则处理 |
| **派生类新成员** | 继承来的构造函数**完全不管**，必须靠 NSDMI，否则是未初始化值 |
| **同签名冲突** | 派生类自己声明的构造函数**胜出**，不算歧义、不报错 |
| **访问权限** | 保留**基类的**访问权限，`using` 写在哪个区段**不影响** |
| **`explicit`** | 保留基类构造函数的 `explicit` 属性 |
| **`noexcept`** | 保留 |
| **多个基类有同签名构造函数** | 二义性，只能自己写构造函数消歧 |
| **虚基类** | C++11 不能继承虚基类的构造函数 |

**「派生类新成员不被初始化」这条是最危险的：**

```cpp
class Derived : public Base
{
public:
    using Base::Base;
private:
    int extra_;      // 没有 NSDMI！Derived d(5) 之后 extra_ 是垃圾值
};
```

继承来的构造函数的函数体是空的，也没有任何成员初始化列表，所以 `extra_` 走的是「默认初始化」——内置类型就是垃圾值，编译器通常一声不响。**用 `using Base::Base` 时，派生类的每个新成员都必须有 NSDMI**，这是一条应该写进 code review checklist 的规则。

**默认构造函数不继承**可以用类型特征证明：

```cpp
static_assert(!std::is_default_constructible<Derived>::value, "默认构造函数不会被继承");
static_assert(std::is_constructible<Derived, int>::value, "Base(int) 被继承过来了");
static_assert(std::is_copy_constructible<Derived>::value, "拷贝构造是隐式生成的，不是继承来的");
```

**访问权限的细节**：把 `using Base::Base;` 放进 `private:` 区段**不会**把继承来的构造函数变成私有——它们的可访问性取决于基类里对应构造函数的可访问性。想要「基类公开、派生类不公开」，只能自己写构造函数。

**同签名覆盖**：

```cpp
class Override : public Base
{
public:
    using Base::Base;
    explicit Override(int a) : Base(a * 10) {}   // Override(int) 用这个，不用继承的
};
```

```
Override o(5)              -> Base(int), value=50  (派生类自己的 Override(int) 优先，5*10=50)
```

这是「派生类声明的构造函数隐藏同签名的继承版本」，不是重载歧义。可以拿它来给个别构造函数加自定义逻辑，其余仍走继承。

---

## 6. = default 与 = delete

### 6.1 `= default`：不只是省几行字

`= default` 请求编译器生成**它本来会生成的那个版本**。和手写一个空实现的区别在于：**编译器生成的版本可能是 trivial 的，手写的一定不是**。

```cpp
struct Defaulted
{
    int x;
    Defaulted() = default;   // 仍然是 trivial
};

struct HandWritten
{
    int x;
    HandWritten() {}         // 不再 trivial
};

static_assert(std::is_trivially_default_constructible<Defaulted>::value,   "= default 保留 trivial");
static_assert(!std::is_trivially_default_constructible<HandWritten>::value, "手写 {} 不是 trivial");
static_assert(std::is_trivial<Defaulted>::value,   "Defaulted 是 trivial 类型");
static_assert(!std::is_trivial<HandWritten>::value, "HandWritten 不是 trivial 类型");
```

```
is_trivially_default_constructible<Defaulted>   = 1  (= default 保留 trivial)
is_trivially_default_constructible<HandWritten> = 0  (手写 A(){} 不是 trivial)
```

trivial 与否会影响到实际行为：

| 受影响的地方 | 差别 |
|-------------|------|
| `std::is_trivial` / `is_pod` / `is_trivially_copyable` | 结论相反，模板分派会走到不同分支 |
| 标准库优化 | `std::vector<T>` 扩容对 trivially-copyable 的 `T` 走 `memmove`，否则逐个移动构造 |
| 静态存储期对象 | trivial 默认构造可以省掉动态初始化，直接进 `.bss` |
| `union` 成员（C++11） | trivial 默认构造的类型作为 union 成员限制更少 |
| 局部变量 | trivial 默认构造的局部变量真的什么都不做（零开销），手写空函数体则要靠内联才能消除 |

另一个价值是 `= default` **保留隐式生成的属性推导**：编译器生成的版本会自动带上正确的 `noexcept`、`constexpr`（C++11 只对某些情况）；手写的版本需要你自己写对。

`= default` 还能写在**类外**：头文件里只声明 `~Widget();`，源文件里写 `Widget::~Widget() = default;`。这是 Pimpl 惯用法的标准写法——`unique_ptr<Impl>` 的析构需要 `Impl` 是完整类型，而头文件里它只是前向声明，所以析构函数的定义必须挪到源文件。

### 6.2 特殊成员函数的隐式生成规则

六个特殊成员函数（special member functions）：默认构造、析构、拷贝构造、拷贝赋值、移动构造、移动赋值。

| 特殊成员函数 | 何时被隐式生成 |
|-------------|--------------|
| **默认构造** | 没有任何**用户声明的构造函数**时 |
| **析构** | 总是（除非无法生成） |
| **拷贝构造** | 没有用户声明的**移动构造 / 移动赋值**时 |
| **拷贝赋值** | 没有用户声明的**移动构造 / 移动赋值**时 |
| **移动构造** | 没有用户声明的**拷贝构造 / 拷贝赋值 / 移动赋值 / 析构**时 |
| **移动赋值** | 没有用户声明的**拷贝构造 / 拷贝赋值 / 移动构造 / 析构**时 |

**「用户声明」包括 `= default` 和 `= delete`。** 只写一个 `~T() = default;` 就足以抑制移动操作。

「声明了什么会抑制什么」的矩阵：

| 你声明了 | 默认构造 | 拷贝构造 | 拷贝赋值 | 移动构造 | 移动赋值 |
|---------|---------|---------|---------|---------|---------|
| 任意构造函数 | **消失** | 生成 | 生成 | 生成 | 生成 |
| 析构函数 | 生成 | 生成（**弃用**） | 生成（**弃用**） | **不生成** | **不生成** |
| 拷贝构造 | **消失** | — | 生成（弃用） | **不生成** | **不生成** |
| 拷贝赋值 | 生成 | 生成（弃用） | — | **不生成** | **不生成** |
| 移动构造 | **消失** | **deleted** | **deleted** | — | **不生成** |
| 移动赋值 | 生成 | **deleted** | **deleted** | **不生成** | — |

「弃用」指的是标准把这种情况标记为 deprecated（声明了析构或一个拷贝操作时，另外那些拷贝操作仍会生成，但已不推荐依赖）。

**「不生成移动」和「移动被 deleted」的区别非常重要：**

- **不生成**：`std::move(x)` 会去匹配拷贝构造函数（右值能绑到 `const T&`）→ **能编译，但静默变成了拷贝**，性能问题不报错；
- **deleted**：拷贝构造被显式定义为 deleted → 任何拷贝尝试都是**编译错误**。

demo 用一个会打印自己身份的 `Probe` 成员把前一种情况抓了个现行：

```cpp
struct Probe
{
    Probe() {}
    Probe(const Probe&) { std::cout << "拷贝构造"; }
    Probe(Probe&&)      { std::cout << "移动构造"; }
};

struct NoDtor        { Probe p; };
struct UserDtor      { Probe p; ~UserDtor() {} };
struct DefaultedDtor { Probe p; ~DefaultedDtor() = default; };
```

```
NoDtor b = std::move(a)         -> 移动构造  (无用户析构函数，移动构造被隐式生成)
UserDtor d = std::move(c)       -> 拷贝构造  (声明了析构函数，移动被抑制，退化成拷贝)
DefaultedDtor f = std::move(e)  -> 拷贝构造  (~T() = default 也算用户声明，同样抑制移动)
```

**加一个空析构函数就能让整个类的移动语义静默失效**，这是真实项目里最常见的性能退化来源之一。反方向的规则也一样出人意料：

```cpp
struct MoveOnly
{
    MoveOnly() = default;
    MoveOnly(MoveOnly&&) = default;
    MoveOnly& operator=(MoveOnly&&) = default;
};
static_assert(!std::is_copy_constructible<MoveOnly>::value,
              "声明移动构造函数会把拷贝构造函数定义为 deleted");
```

**三/五/零法则**（Rule of Three / Five / Zero）：

| 法则 | 内容 |
|------|------|
| **零法则** | 优先让类不声明任何特殊成员函数——把资源交给 `unique_ptr`/`vector`/`string` 这些已经做对了的类型 |
| **三法则（C++98）** | 一旦需要自定义**析构、拷贝构造、拷贝赋值**中的任意一个，通常三个都要写 |
| **五法则（C++11）** | 加上**移动构造、移动赋值**：写了任何一个，就应该把五个都显式写出来（`= default` / `= delete` 也算） |

五法则的深层原因就是上面那张抑制矩阵：只写其中一个，其余的会以你没预料的方式被抑制或删除。移动语义本身的细节见 [`cpp11_move_semantics_tutorial.md`](./cpp11_move_semantics_tutorial.md)。

### 6.3 `= delete`

**用法一：禁止拷贝**

```cpp
// C++11
class NonCopyable
{
public:
    NonCopyable() = default;
    NonCopyable(const NonCopyable&) = delete;
    NonCopyable& operator=(const NonCopyable&) = delete;
};

// C++98：声明为私有且不定义
class NonCopyable98
{
private:
    NonCopyable98(const NonCopyable98&);              // 只声明，不实现
    NonCopyable98& operator=(const NonCopyable98&);
};
```

| 维度 | C++98 私有未定义 | C++11 `= delete` |
|------|----------------|-----------------|
| 类外误用 | 编译期报「访问权限」错误 | 编译期报「use of deleted function」 |
| **类内部 / 友元误用** | **拖到链接期**：`undefined reference to ...` | **仍是编译错误**，指到具体那一行 |
| 报错可读性 | 「private member」，看不出是有意禁止还是忘了开放 | 「deleted function」，意图明确 |
| 能否用于非成员函数 | 不能 | 能 |
| 需要辅助基类 | 常配 `boost::noncopyable` | 不需要 |

`= delete` 的诊断**总是在编译期、总是指到调用点**，这是它取代旧写法的核心理由。

**用法二：禁止特定重载，阻断隐式转换**

```cpp
int bits(int n);
int bits(char)   = delete;   // 不许把 char 悄悄转成 int
int bits(bool)   = delete;   // 不许把 bool 悄悄转成 int
int bits(double) = delete;   // 不许把浮点悄悄截断

bits(65);      // OK
bits('A');     // 错误：use of deleted function 'int bits(char)'
bits(3.14);    // 错误
```

原理：deleted 函数**照常参与重载决议**，只是一旦被选中就是错误。所以它拦的正是「重载决议会选它」的那些调用，比「只提供 `int` 版本」严格得多——后者会让 `bits('A')` 静默走隐式转换。

这个技巧的典型用途是给 API 加类型闸门：

```cpp
class Duration
{
public:
    explicit Duration(int milliseconds);
    explicit Duration(double) = delete;   // 防止 Duration(1.5) 静默截断成 1
};
```

对模板还可以禁掉特定实例化：

```cpp
template <typename T> void process(T*);
template <> void process<void>(void*) = delete;   // 不接受 void*
```

**用法三：禁止堆分配**

```cpp
class StackOnly
{
public:
    StackOnly() {}
    static void* operator new(std::size_t)   = delete;
    static void* operator new[](std::size_t) = delete;
};

StackOnly s;              // OK
auto* p = new StackOnly;  // 错误：use of deleted function 'operator new'
```

反过来也可以只禁栈分配（把析构函数设为 `private` + 提供 `destroy()`），常见于引用计数对象。同一思路还能用来禁止取地址（`T* operator&() = delete;`）和禁止 `nullptr` 实参（`void bind(std::nullptr_t) = delete;`）。

---

## 7. enum class：强类型枚举

### 7.1 C++98 unscoped enum 的三个问题

```cpp
// 问题一：枚举值泄漏到外层作用域
enum Color  { Red, Green, Blue };
enum Fruit  { Apple, Red };      // 错误：Red 重定义

// 问题二：隐式转换为 int，什么类型检查都没有
enum Color { Red, Green, Blue };
enum State { Idle, Busy };
void render(int level);

Color c = Red;
int n = c;                       // 静默转换
if (c == Idle) { }               // 编译通过！两个不相关的枚举被当整数比
render(c);                       // 编译通过，语义完全错了
c = static_cast<Color>(999);     // 也没人管

// 问题三：底层类型由实现决定，不能前向声明
enum Color;                      // 错误：编译器不知道 sizeof(Color)
```

第二个问题的危害最大：枚举本该是「一组互斥的具名取值」，隐式转 `int` 让它退化成了一个带名字的整数常量组，类型系统提供不了任何保护。

### 7.2 `enum class` 的原理

```cpp
enum class Fruit { Red, Green, Blue };            // 底层类型默认 int
enum class Small : std::uint8_t { A = 1, B = 2 }; // 显式指定底层类型
enum class Forward : int;                          // 可以前向声明
```

三件事同时发生：

1. **作用域限定**：枚举值只在 `Fruit::` 里可见，`Red` 不再泄漏 → 可以和别的枚举重名；
2. **无隐式转换**：`Fruit` 不能隐式转成任何整数类型，也不能和别的枚举比较，必须 `static_cast`；
3. **底层类型确定**：不指定时**固定是 `int`**（而不是「由实现挑一个」），指定时就是你写的那个 → 因为 `sizeof` 在声明处就已知，**所以可以前向声明**。

前向声明的价值在编译依赖上：头文件里只需要 `enum class ErrorCode : int;`，实现文件里再给出完整定义。这样往枚举里加一个值不会引起全项目重编译。

`sizeof` 与底层类型严格对应，demo 实测：

```cpp
static_assert(std::is_same<std::underlying_type<Small>::type, std::uint8_t>::value, "");
static_assert(std::is_same<std::underlying_type<Fruit>::type, int>::value, "");
static_assert(sizeof(Small) == 1, "");
static_assert(sizeof(Fruit) == 4, "");
```

```
sizeof(Fruit)              = 4  (底层类型 int)
sizeof(Small)              = 1  (底层类型 uint8_t)
sizeof(LegacyColor)        = 4  (由实现决定，标准只要求能装下所有枚举值)
```

对 unscoped enum 而言，标准只要求底层类型「能表示所有枚举值」，GCC 在 x86-64 上选了 4 字节，但这**不可移植**——需要固定布局（协议头、共享内存、文件格式）时必须显式指定底层类型。

### 7.3 完整对比表

| 维度 | `enum E { A }`（unscoped） | `enum class E { A }`（scoped） |
|------|--------------------------|------------------------------|
| 枚举值可见性 | 泄漏到外层：`A` 直接可用 | 只能 `E::A` |
| 是否也支持 `E::A` 写法 | **C++11 起可以** | 只有这一种 |
| 隐式转为整数 | **会** | **不会** |
| 显式转为整数 | 不需要 | `static_cast<int>(E::A)` |
| 整数转为枚举 | 需要 `static_cast` | 需要 `static_cast` |
| 与另一个枚举比较 | 编译通过（都退化成 int） | 编译错误 |
| 底层类型（未指定时） | 由实现选择 | **固定 `int`** |
| 可指定底层类型 | **C++11 起可以**：`enum E : uint8_t {}` | 可以 |
| 前向声明 | 仅当指定了底层类型 | 总是可以 |
| 参与 `int` 参数的重载决议 | 会（bug 温床） | 不会 |
| 直接做位运算 | 可以（因为转 int） | 需要重载运算符 |
| 作为 `switch` 条件 | 可以 | 可以 |
| 作为模板非类型参数 | 可以 | 可以 |
| 作为位域类型 | 可以 | 可以 |

**C++11 给 unscoped enum 打的两个补丁**（迁移期很有用）：

```cpp
enum LegacySized : std::uint16_t { LegacyA = 1 };   // ① 也能指定底层类型了
LegacyColor c = LegacyColor::Red;                    // ② 也能用限定名访问了
```

补丁 ② 让你可以先把所有 `Red` 改成 `LegacyColor::Red`（老编译器也接受），再把 `enum` 改成 `enum class`，从而把一次大改拆成两步。

### 7.4 场景一：位标志

`enum class` 没有隐式转换，位运算需要自己重载运算符。好消息是这几行代码写一次就一劳永逸，而且换来了**编译期防止不同标志集混用**：

```cpp
enum class Perm : std::uint8_t
{
    None  = 0,
    Read  = 1 << 0,
    Write = 1 << 1,
    Exec  = 1 << 2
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
```

```
Read | Write               = rw-  (重载 operator| 之后)
|= Exec                    = rwx
& ~Write                   = r-x
has(p, Perm::Read)         = true
底层值                     = 5  (Read|Exec = 1|4 = 5)
```

注意 `has()` 写成 `(set & flag) == flag` 而不是 `(set & flag) != Perm::None`，这样传入多个标志的组合时语义是「全部具备」。要「任一具备」就用后者。

`static_cast` 的中间类型要用**底层类型**而不是 `int`：`~static_cast<int>(a)` 会得到一个 32 位全 1 的负数，再转回 `uint8_t` 底层的枚举虽然结果正确但意图混乱；直接用 `std::uint8_t` 语义清晰。更通用的写法是 `typename std::underlying_type<Perm>::type`。

### 7.5 场景二：状态机与取代 `#define` 常量组

```cpp
// 以前
#define STATE_IDLE 0
#define STATE_BUSY 1
// 或者
static const int kStateIdle = 0;

// 现在
enum class State : std::uint8_t { Idle, Busy, Draining, Closed };

void on_event(State s, Event e)
{
    switch (s)
    {
    case State::Idle:     /* ... */ break;
    case State::Busy:     /* ... */ break;
    case State::Draining: /* ... */ break;
    case State::Closed:   /* ... */ break;
    }
    // 漏掉一个分支时，-Wswitch（-Wall 默认开）会警告
}
```

相比宏和整型常量，`enum class` 的收益是：有作用域、有类型、能被调试器显示成名字、`switch` 漏分支有警告、不会和别处的同名常量冲突。

### 7.6 陷阱

| 陷阱 | 说明 |
|------|------|
| 没有「自动转整数」，`std::cout << e` 不能编译 | 需要 `static_cast` 或自己重载 `operator<<` |
| 没有边界检查 | `static_cast<Perm>(255)` 合法但值不在枚举里；C++17 起对固定底层类型的枚举，超出底层类型范围才是 UB |
| 不能用作数组下标 | `arr[State::Idle]` 要写 `arr[static_cast<int>(State::Idle)]` |
| 作 `unordered_map` 键的可移植性 | 标准要求 `std::hash` 支持枚举是 C++14（LWG 2148）才补的；libstdc++ / libc++ 早已提供，严格按 C++11 写的可移植代码不该依赖它 |
| 遍历枚举值需要自己维护 | 语言层面没有反射，常见做法是加一个 `Count` 哨兵值 |

---

## 8. override 与 final

### 8.1 `override` 解决的是什么问题

C++98 里「以为覆盖了虚函数，其实定义了一个新函数」是最难查的一类 bug：编译器完全不知道你的意图，签名差一点就是两个无关的函数，代码能编译、能跑、行为错。

```cpp
class Shape
{
public:
    virtual ~Shape() {}
    virtual double area() const;
    virtual void scale(double factor);
};

// C++98：以下每一个都能编译，但没有一个覆盖了基类函数
class Circle : public Shape
{
public:
    double area();                  // 少了 const     -> 新函数
    double area(int) const;         // 多了参数       -> 新函数
    double area(float) const;       // 参数类型不同   -> 新函数
    int    area() const;            // 返回类型不兼容 -> 编译错误（这个反倒会报）
    double aera() const;            // 拼写错误       -> 新函数
    void   scale(int factor);       // 参数类型不同   -> 新函数
};
```

加上 `override` 后，编译器会检查「确实覆盖了某个基类虚函数」，上面每一行都变成编译错误：

```cpp
class Circle : public Shape
{
public:
    double area() const override { /* ... */ }        // OK
    void scale(double factor) override { /* ... */ }  // OK

    // double area() override;            // error: marked 'override', but does not override
    // double area(int) const override;   // error: 同上
    // double aera() const override;      // error: 同上
};
```

`override` 检查的完整条件：基类里存在一个**同名、同参数列表、同 cv 限定、同引用限定**的虚函数，且返回类型相同或是协变的。任何一项不符就报错。

**这是一个纯粹的「零成本」检查**：不影响生成的代码，只影响编译期的诊断。所以工程上没有理由不用。

### 8.2 `final`

**用在虚函数上**：禁止派生类再覆盖它。

```cpp
class Circle : public Shape
{
public:
    std::string name() const final { return "Circle"; }
};

class SmallCircle : public Circle
{
public:
    std::string name() const override;   // error: overriding final function
};
```

**用在类上**：禁止继承。

```cpp
class Square final : public Shape { /* ... */ };
class Foo : public Square { };   // error: cannot derive from 'final' base 'Square'
```

**`final` 能让编译器做去虚拟化（devirtualization）**：

虚调用的成本是「读 vptr → 查 vtable → 间接跳转」，而且间接调用**无法内联**。有了 `final`，编译器在某些位置能证明动态类型，就可以把虚调用改写成直接调用甚至内联：

```cpp
Square q(3.0);
double a = q.area();      // 静态类型就是 Square，本来就能去虚拟化

void f(Square& s)
{
    double a = s.area();  // Square 是 final -> 不可能有派生类 -> 一定是 Square::area
}                         // 编译器可直接调用甚至内联
```

没有 `final` 时，编译器面对 `Square&` 不能假设动态类型就是 `Square`（可能是某个派生类），只能保留虚调用。`final` 把这个可能性从语言层面排除掉了。

同理，`final` 虚函数在派生类引用上也能去虚拟化：`Circle& c; c.name();` 因为 `Circle::name()` 是 `final`，一定就是它。

需要注意 `final` 是一个**接口承诺**：一旦声明，任何想扩展的人都被挡住了。用它的判断标准是「这个类/函数在设计上就不该被扩展」，而不是「现在还没人扩展」。

### 8.3 为什么它们是上下文关键字

`override` 和 `final` 都**不是保留字**，只在特定语法位置（成员函数声明的尾部、类头的尾部）才有特殊含义。所以这些代码依然合法：

```cpp
int override = 1;
int final = 2;
std::cout << override + final;   // 3

class final { };                 // 甚至可以拿来当类名（虽然不该这么干）
void f(int final);
```

```
int override = 1, final = 2 = 3  (它们是上下文关键字，老代码里的同名变量不受影响)
```

设计原因是**向后兼容**：C++98 代码里 `override` 和 `final` 是完全普通的标识符（MFC、Qt 以及微软的编译器扩展里都用过），把它们变成保留字会让大量既有代码一夜之间编译失败。委员会选择「只在特定语法位置赋予含义」，使这两个特性的引入成本为零。

对比一下，C++11 新增的**真保留字**是 `constexpr`、`decltype`、`nullptr`、`static_assert`、`noexcept`、`alignas`、`alignof`、`thread_local`、`char16_t`、`char32_t`——这些词在实践中很少被当标识符用，所以敢直接保留。

### 8.4 工程建议

| 建议 | 理由 |
|------|------|
| **所有覆盖函数都写 `override`** | 零成本，抓住整整一类 bug；GCC 的 `-Wsuggest-override` 可以强制这条规则 |
| **覆盖函数不再写 `virtual`** | 冗余：`override` 已经蕴含它是虚函数。同时写两个是噪音 |
| **基类的虚函数写 `virtual`，不写 `override`** | 它没有覆盖任何东西 |
| **析构函数：基类写 `virtual ~T()`，派生类什么都不写** | 派生类析构自动是虚的；写 `override` 合法但没必要，且会抑制移动操作（见 [6.2](#62-特殊成员函数的隐式生成规则)） |
| **叶子类加 `final`** | 表达设计意图 + 给编译器去虚拟化的机会 |
| **不要在同一个函数上写 `override final`** | `final` 已隐含覆盖检查，写 `final` 就够了 |

---

## 9. static_assert

### 9.1 原理与对 C++98 技巧的替代

`static_assert(常量表达式, "消息串")` 是**编译期断言**：条件必须是可编译期求值、可转换成 `bool` 的常量表达式；为真时什么都不发生、**不产生任何运行期代码**；为假时编译失败，并把消息串**原文**打印出来。它可以出现在**命名空间作用域、类作用域、块作用域**三种位置。

C++98 没有这个设施，只能靠「让某个非法构造在条件为假时出现」：

```cpp
// 技巧一：负数组维度
typedef char assert_int_is_4[(sizeof(int) == 4) ? 1 : -1];
// GCC 报错：size of array 'assert_int_is_4' is negative   <- 完全看不出想断言什么

// 技巧二：不完整类型（Boost.StaticAssert 就是这个思路的封装）
template <bool> struct CompileAssert;
template <>     struct CompileAssert<true> {};
CompileAssert<sizeof(int) == 4> check;
// 报错：aggregate 'CompileAssert<false> check' has incomplete type   <- 仍无法自定义描述

// C++11
static_assert(sizeof(int) == 4, "本模块假设 int 是 4 字节（网络协议布局依赖它）");
// 报错：static assertion failed: 本模块假设 int 是 4 字节（网络协议布局依赖它）
```

差别不只是「好看」：模板出错时编译器会打印上百行实例化栈，一句人写的说明能把定位时间从十分钟压到十秒。

**C++11 里消息串是必需的**，`static_assert(cond)` 要到 C++17 才合法。所以 C++11 项目里实在没什么好写时也得给个空串 `""`，很多代码库为此约定「消息串就写断言条件本身」。

### 9.2 常见用途

| 用途 | 例子 |
|------|------|
| **约束模板参数** | `static_assert(std::is_integral<T>::value, "只支持整数类型");` |
| **约束模板非类型参数** | `static_assert(N > 0 && (N & (N - 1)) == 0, "容量必须是 2 的幂");` |
| **平台假设** | `static_assert(sizeof(void*) == 8, "本模块只支持 64 位");` |
| **布局假设** | `static_assert(sizeof(Header) == 16, "协议头不能有填充");` |
| **对齐假设** | `static_assert(alignof(Buf) >= 64, "需要缓存行对齐");` |
| **枚举与数组同步** | `static_assert(sizeof(kNames)/sizeof(kNames[0]) == static_cast<int>(E::Count), "名字表和枚举不同步");` |
| **验证类型特征结论** | 本文各节大量使用，把「原理」变成机器可验证的断言 |

demo 里的模板约束例子：

```cpp
template <typename T>
T byte_swap16(T v)
{
    static_assert(std::is_integral<T>::value, "byte_swap16 只支持整数类型");
    static_assert(sizeof(T) == 2, "byte_swap16 只支持 2 字节整数");
    return static_cast<T>(((static_cast<unsigned>(v) & 0x00FFu) << 8) |
                          ((static_cast<unsigned>(v) & 0xFF00u) >> 8));
}
```

传 `double` 或 `std::int32_t` 时，用户看到的是这两句人话，而不是位运算内部的一堆类型错误。

**局限**：`static_assert` 在**模板被实例化时**才检查，没有实例化的模板里的断言不会触发（除非条件不依赖模板参数——那种情况 GCC 会立刻报错）。想在「无实例化」的前提下拒绝某些类型，需要 SFINAE / `enable_if`。

更进一步的编译期编程（`constexpr` 函数、类型特征、变参模板、SFINAE）见 [`cpp11_constexpr_template_tutorial.md`](./cpp11_constexpr_template_tutorial.md)。

---

## 10. 代码示例

配套文件 [`cpp11_init_and_class_demo.cpp`](./cpp11_init_and_class_demo.cpp.html) 有 10 组可运行示例：

```bash
g++ -std=c++11 -Wall -Wextra cpp11_init_and_class_demo.cpp -o /tmp/cpp11_init_and_class_demo
/tmp/cpp11_init_and_class_demo
```

| 命名空间 | 演示内容 |
|----------|---------|
| `util` | SFINAE 探测器 `is_brace_init` / `is_paren_init`；打印构造/析构的 `Tracer` |
| `demo1_uniform_init` | `{}` 覆盖各类场景、`new T[n]{...}`、值初始化、最令人烦恼的解析、窄化转换 |
| `demo2_overload` | `initializer_list` 强优先、`vector(3,0)` vs `vector{3,0}`、`T{}` vs `T{{}}` |
| `demo3_init_list` | `sizeof` 与内部结构、底层数组连续性、元素 `const`、生命周期追踪、自定义类型支持 `{}` |
| `demo4_nsdmi` | NSDMI 被构造函数取代、声明顺序依赖、C++11 里 NSDMI 破坏聚合类型 |
| `demo5_delegating` | 委托调用链顺序、初始化 `const`/引用成员、委托后抛异常会调析构 |
| `demo6_inheriting` | `using Base::Base` 继承三个构造函数、NSDMI 兜底新成员、派生类同签名覆盖 |
| `demo7_default_delete` | `= default` 保留 trivial、析构函数抑制移动（打印证明）、`= delete` 三种用法 |
| `demo8_enum_class` | 作用域隔离、底层类型与 `sizeof`、位标志运算符重载、unscoped enum 的 C++11 补丁 |
| `demo9_override_final` | `override` 抓住的 5 种错误、`final` 类与 `final` 虚函数、上下文关键字 |
| `demo10_static_assert` | 三种作用域下的断言、模板参数约束、平台假设 |

各组的实测输出已经分别引用在前面对应的章节里。demo 的输出格式统一是「表达式 = 结果  (原因)」，其中「非法」表示那行代码在 C++11 下编译不通过，结论由 `util::is_brace_init` 探测器在编译期给出，而不是靠注释断言。

---

## 11. 速查表

**初始化语法选择**

| 目标 | 写法 |
|------|------|
| 任何类型、要求初始化 | `T x{...};` |
| 内置类型归零 / 类默认构造 | `T x{};` |
| 容器「n 个 value」 | `std::vector<T> v(n, value);` — **必须用 `()`** |
| 容器「这些元素」 | `std::vector<T> v{a, b, c};` |
| 堆上数组带初值 | `new T[n]{a, b, c}` |
| 成员默认值 | `T m_ = expr;` 或 `T m_{expr};`（**不能** `T m_(expr);`） |
| 避免 most vexing parse | `T x{};` 而不是 `T x();` |
| 允许有意的窄化转换 | `T x(v);` |

**`{}` 的决议顺序**

```
空列表 -> 默认构造 / 值初始化
聚合类型 -> 逐成员聚合初始化
有 initializer_list 构造函数 -> 只考虑它们（强优先）
否则 -> 全部构造函数参与重载决议
任何窄化转换 -> 编译错误
```

**核心规则**

| 规则 | 说明 |
|------|------|
| `initializer_list` 构造函数**强优先** | 即使需要转换也压过精确匹配的其他构造函数 |
| `{}` 禁止窄化转换 | 常量表达式且值可精确表示时例外；GCC 对非常量源只给警告，需 `-Werror=narrowing` |
| `initializer_list` **不拥有数据** | 指针 + 长度；存成员或返回它一定悬垂 |
| `initializer_list` 元素是 `const` | 所以无法容纳只能移动的类型 |
| NSDMI 被成员初始化列表**取代** | 不是「先赋默认再赋新值」 |
| C++11 里 NSDMI 破坏聚合类型 | C++14 起放宽 |
| 委托调用必须是初始化列表的**唯一项** | 不能和成员初始化共存 |
| 委托完成后抛异常**会调析构** | 无委托时构造函数体抛异常不调析构 |
| `using Base::Base` 不继承默认/拷贝/移动构造 | 派生类新成员必须有 NSDMI |
| `= default` 保留 trivial 属性 | 手写 `A(){}` 不是 trivial |
| 声明析构函数会**抑制移动操作** | `= default` 也算声明，移动静默退化为拷贝 |
| 声明移动操作会**删除拷贝操作** | 类变成 move-only |
| `enum class` 无隐式转换、底层类型固定 `int` | 因此可前向声明 |
| `override` / `final` 是**上下文关键字** | 同名变量仍然合法 |
| C++11 的 `static_assert` **必须带消息串** | C++17 起可省略 |

**特殊成员函数抑制矩阵（速记）**

```
声明任意构造函数     -> 默认构造消失
声明析构函数         -> 移动操作不生成（退化为拷贝，静默！）
声明拷贝操作         -> 移动操作不生成
声明移动操作         -> 拷贝操作被 deleted、默认构造消失（若声明的是移动构造）
什么都不声明（零法则） -> 六个全都有，且都是正确的
```

**编译诊断**

```bash
g++ -std=c++11 -Wall -Wextra ...           # 基础；-Wall 含 -Wswitch（enum 漏分支）
g++ -Werror=narrowing ...                  # 让非常量源的窄化转换也变成硬错误
g++ -Wsuggest-override ...                 # 提示应该加 override 的函数
g++ -Wnon-virtual-dtor ...                 # 有虚函数但析构非虚
g++ -Wuninitialized -Wmaybe-uninitialized  # 配合 -O2 才有效，抓漏初始化
g++ -Weffc++ ...                           # 提示成员未在初始化列表出现（噪音较大）
g++ -Wdeprecated-copy ...                  # GCC 9+，抓「声明了析构还依赖隐式拷贝」
```

---

## 参考

- 本仓库示例：[`cpp11_init_and_class_demo.cpp`](./cpp11_init_and_class_demo.cpp.html)
- 系列总览：[`cpp11_overview.md`](./cpp11_overview.md)
- 相关教程：[类型推导 auto / decltype](./cpp11_type_deduction_tutorial.md) · [移动语义与五法则](./cpp11_move_semantics_tutorial.md) · [constexpr 与模板元编程](./cpp11_constexpr_template_tutorial.md) · [并发](./cpp11_concurrency_tutorial.md) · [标准库增强](./cpp11_stdlib_tutorial.md)
- 其他专题：[Lambda 表达式](../misc/lambda_tutorial.md) · [用户自定义字面量](../misc/user_defined_literals_tutorial.md) · [内存对齐 alignof / alignas](../misc/alignof_alignas_tutorial.md)
- cppreference：[List initialization](https://en.cppreference.com/w/cpp/language/list_initialization) · [std::initializer_list](https://en.cppreference.com/w/cpp/utility/initializer_list) · [Constructors](https://en.cppreference.com/w/cpp/language/constructor) · [enum](https://en.cppreference.com/w/cpp/language/enum) · [override](https://en.cppreference.com/w/cpp/language/override) · [static_assert](https://en.cppreference.com/w/cpp/language/static_assert)
