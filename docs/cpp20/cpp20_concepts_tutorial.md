# C++20 概念（Concepts）：给模板参数写上类型契约

> 概念是 "The Big Four" 里**最容易上手、收益最快**的一个。它不改变程序的运行行为，改变的是两件事：模板的**报错信息**从几百行的模板展开变成一句"不满足哪个约束"，以及模板的**重载决议**第一次有了"谁更特化"的正式规则。
> 配套代码：[`cpp20_concepts_demo.cpp`](./cpp20_concepts_demo.cpp.html)（已用 `g++ 13.3 -std=c++20 -Wall -Wextra` 验证通过，零警告）

## 目录

- [1. 概述：模板一直缺的那样东西](#1-概述模板一直缺的那样东西)
- [2. 定义概念：requires 表达式的四类要求](#2-定义概念requires-表达式的四类要求)
- [3. 施加约束的四种写法](#3-施加约束的四种写法)
- [4. 约束偏序：编译器凭什么挑重载](#4-约束偏序编译器凭什么挑重载)
- [5. requires requires 与成员探测](#5-requires-requires-与成员探测)
- [6. 报错信息实测对比](#6-报错信息实测对比)
- [7. 标准概念库](#7-标准概念库)
- [8. 使用场景](#8-使用场景)
- [9. 代码示例](#9-代码示例)
- [10. 速查表](#10-速查表)

---

## 1. 概述：模板一直缺的那样东西

C++ 模板从诞生起就是**鸭子类型**的：`template <typename T>` 对 `T` 不作任何声明，能编过就算数。这带来两个长期的痛：

**痛点一：错误发现得太晚，报错太远。** 模板的类型检查发生在**实例化**的时候，而且是在模板体内部最深处那一行。传错一个类型，报错点在标准库头文件里，栈深十几层：

```cpp
std::vector<std::mutex> v;
std::sort(v.begin(), v.end());   // C++17：报错在 <bits/stl_algo.h> 里，几百行
```

真正的问题是"`std::mutex` 不可移动，不满足排序的要求"，但编译器说的是"`std::mutex` 没有 `operator=`"，而且是在你从没打开过的文件里说的。

**痛点二：约束只能靠 SFINAE 手写，写法丑且不参与偏序。** C++17 想表达"这个模板只接受整型"，得这样：

```cpp
template <typename T, typename = std::enable_if_t<std::is_integral_v<T>>>
T f(T x);
```

约束藏在一个没人会看的默认模板参数里；更麻烦的是，想按"整型 / 有符号整型"分层写多个重载，`enable_if` 只能靠手工把条件写成互斥的（`is_integral && is_signed` 与 `is_integral && !is_signed`），否则就是歧义。

C++20 的概念一次解决两个问题：

```cpp
template <std::integral T>
T f(T x);
```

约束写在签名最显眼的位置，检查发生在**调用点**而不是实例化最深处，并且 `std::signed_integral` 能被编译器识别为比 `std::integral` "更严格"，重载决议自动挑更特化的那个。

| | C++17 SFINAE | C++20 概念 |
|---|---|---|
| 写法 | `enable_if_t` 塞进默认模板参数 | 约束直接写在签名上 |
| 报错位置 | 模板实例化最深处 | 调用点 |
| 报错内容 | "没有 `operator=`" | "不满足 `std::integral`" |
| 分层重载 | 手工构造互斥条件 | 蕴含关系自动建立偏序 |
| 约束成员函数 | 需要给每个成员套 `enable_if` 模板 | 成员上直接写 `requires` |
| 复用 | 靠 `_v` 变量模板拼装 | 概念可具名、可组合、可嵌套 |

---

## 2. 定义概念：requires 表达式的四类要求

### 2.1 概念就是一个 constexpr bool

这是理解概念最重要的一句话。`concept` 定义出来的东西，本质上是**一个求值为 `bool` 的编译期常量**，只不过它额外获得了"能参与约束偏序"的能力：

```cpp
template <typename T>
concept Small = sizeof(T) <= 4;

static_assert(Small<char>);        // 可以当 bool 用
static_assert(!Small<double>);
if constexpr (Small<int>) { ... }  // 可以放进 if constexpr
```

所以概念不需要什么神秘的语法，任何编译期 `bool` 表达式都能直接当概念的定义体。真正的新语法是 `requires` 表达式——它让你**用"这段代码编不编得过"来表达要求**。

### 2.2 requires 表达式内可以写四类要求

`requires (形参列表) { 要求... }` 里的形参是**虚构的**，只用来给要求提供操作对象，不会真的构造出来。里面可以写四类要求：

```cpp
template <typename T>
concept Container = requires(T c, const T cc) {
    // (a) 简单要求：这个表达式必须能通过编译，不关心结果是什么
    c.begin();
    c.clear();

    // (b) 类型要求：这个类型必须存在
    typename T::value_type;
    typename T::iterator;

    // (c) 复合要求：约束表达式的返回类型，还可以要求 noexcept
    { c.size() } -> std::convertible_to<std::size_t>;
    { cc.empty() } noexcept -> std::same_as<bool>;

    // (d) 嵌套要求：在 requires 表达式内部再加一个布尔条件
    requires !std::is_void_v<typename T::value_type>;
};
```

| 类别 | 语法 | 含义 |
|------|------|------|
| 简单要求 | `expr;` | `expr` 必须合法（不求值，只做类型检查） |
| 类型要求 | `typename T::X;` | 嵌套类型 `T::X` 必须存在 |
| 复合要求 | `{ expr } noexcept -> Concept;` | `expr` 合法、（可选）不抛异常、结果类型满足 `Concept` |
| 嵌套要求 | `requires bool-expr;` | 额外的编译期布尔条件 |

实测这个 `Container` 概念的判定结果（来自示例第 1 节）：

```text
  int            Small=true   Container=false
  vector<int>    Small=false  Container=true
  list<double>   Small=false  Container=true
  string         Small=false  Container=true
```

### 2.3 复合要求里的箭头不是"返回类型必须等于"

`{ c.size() } -> std::convertible_to<std::size_t>` 读作："`c.size()` 的类型要满足 `std::convertible_to<决定的类型, std::size_t>`"。注意箭头右边必须是**概念**，不能是类型：

```cpp
{ c.size() } -> std::size_t;                          // 错误：右边不是概念
{ c.size() } -> std::same_as<std::size_t>;            // 对：要求类型严格相等
{ c.size() } -> std::convertible_to<std::size_t>;     // 对：允许隐式转换
```

表达式的类型会被**当作第一个实参**填进右边的概念。这是个容易踩的坑：想要"精确等于"用 `same_as`，想要"能转过去"用 `convertible_to`，两者宽严差别很大。

!!! warning "requires 表达式永远不求值"
    `requires(T c) { c.clear(); }` 不会真的调用 `clear()`，也不会真的构造出 `T c`。它只做**类型检查**。所以哪怕 `T` 是不可默认构造的类型，写 `requires(T c)` 也完全合法。

---

## 3. 施加约束的四种写法

同一个约束有四种等价写法，选哪种纯粹看可读性：

```cpp
// 写法一：requires 子句放在模板参数列表之后
template <typename T>
    requires Integral<T>
T f1(T x);

// 写法二：尾置 requires 子句（放在函数签名之后）
template <typename T>
T f2(T x) requires Integral<T>;

// 写法三：约束的模板参数（把 typename 换成概念名）
template <Integral T>
T f3(T x);

// 写法四：简写函数模板（约束的 auto 参数）
Integral auto f4(Integral auto x);
```

四种写法**语义完全等价**，都参与约束偏序。选择建议：

| 场景 | 推荐写法 | 理由 |
|------|---------|------|
| 单个参数、单个概念 | 写法三 `template <Integral T>` | 最短，读起来像类型声明 |
| 约束涉及多个参数的关系 | 写法一 `requires ...` | 能写 `requires Addable<T, U>` 这类跨参数条件 |
| 约束只针对某个成员函数 | 写法二（尾置） | 类模板里只有部分成员需要约束时 |
| 简单的一次性函数 | 写法四 `auto` | 不用写 `template<>`，最像普通函数 |

写法三里 `template <Integral T>` 展开后等价于 `template <typename T> requires Integral<T>`。如果概念有多个参数，`template <ConvertibleTo<int> T>` 等价于 `requires ConvertibleTo<T, int>`——**被约束的类型总是补在第一个位置**。

写法四值得单独说一句：`Integral auto f4(Integral auto x)` 里有**两个**约束，参数上一个、返回值上一个。返回类型写 `Integral auto` 意味着编译器推导出返回类型后还会校验它满足 `Integral`，这是个很轻量的自检手段。

!!! note "简写函数模板仍然是模板"
    `void g(Integral auto x)` 看着像普通函数，实际是 `template <Integral T> void g(T x)` 的语法糖。所以它不能放进 .cpp 单独编译再链接，也不能取函数指针而不指定类型——它有模板的一切特征。

---

## 4. 约束偏序：编译器凭什么挑重载

这是概念里**最容易误用**的部分，也是它相比 `enable_if` 最本质的进步。

### 4.1 现象：更特化的重载胜出

```cpp
template <typename T>       void call(T);   // (1) 无约束
template <Integral T>       void call(T);   // (2)
template <SignedIntegral T> void call(T);   // (3)
```

实测调用结果（示例第 3 节）：

```text
call(3.14)  ->  [无约束模板] double 只满足无约束版本
call(42u)   ->  [Integral]    unsigned 满足 Integral，比无约束版本更特化
call(42)    ->  [SignedIntegral] int 三个都满足，SignedIntegral 最特化
```

`int` 同时满足三个候选，但编译器没有报歧义——它判定 (3) 比 (2) 更特化、(2) 比 (1) 更特化，选了最特化的 (3)。

### 4.2 原理：约束规范化与蕴含

编译器做这个判断的过程叫**约束规范化（normalization）**：把约束表达式一路展开，直到只剩下由 `&&`、`||` 连接的**原子约束（atomic constraint）**。然后判断 A 是否蕴含（subsume）B：把两边都拆成合取范式，看 A 的原子约束集合是否是 B 的超集。

关键在于**两个原子约束什么时候算"同一个"**。标准的规则是：**必须来自源代码中同一处表达式**。类型相同、写法相同都不够——必须是同一个词法位置。

### 4.3 陷阱：复制粘贴条件会破坏偏序

```cpp
template <typename T>
concept AtomA = std::is_integral_v<T>;

template <typename T>
concept AtomB = std::is_integral_v<T> && std::is_signed_v<T>;   // 注意：重新写了一遍

template <AtomA T> void g(T);
template <AtomB T> void g(T);

g(42);   // 歧义！
```

实测报错：

```text
error: call of overloaded 'g(int)' is ambiguous
note: candidate: 'void g(T) [with T = int]'
note: candidate: 'void g(T) [with T = int]'
```

`AtomB` 里的 `std::is_integral_v<T>` 和 `AtomA` 里的那个虽然长得一模一样，但**是源码里两处不同的表达式**，所以是两个不同的原子约束。编译器无法证明 `AtomB` 蕴含 `AtomA`，两个候选谁也不比谁特化，于是歧义。

正确做法是**用概念名去组合概念**，让原子约束物理上共用同一处：

```cpp
template <typename T>
concept SignedIntegral = Integral<T> && std::is_signed_v<T>;
//                       ^^^^^^^^^^ 引用概念名，而不是复制它的定义
```

这样 `SignedIntegral` 规范化后是 `{is_integral_v<T>（来自 Integral 那一处）, is_signed_v<T>}`，`Integral` 是 `{is_integral_v<T>（同一处）}`，超集关系成立，偏序建立。

!!! danger "一句话记住"
    **概念要用概念来搭，不要用 type_traits 复制粘贴来搭。** 一旦你在两个概念里各写了一遍相同的 `is_xxx_v<T>`，偏序就断了，症状是莫名其妙的"调用有歧义"。

### 4.4 否定式约束同样不参与蕴含

`!Integral<T>` 是一个整体的原子约束，它和 `Integral<T>` 在编译器眼里**没有互补关系**。所以下面这种"手工二分"不会建立偏序，只是碰巧因为两个约束互斥、任何类型只能满足一个，所以不报歧义：

```cpp
template <typename T> requires Integral<T>  void h(T);
template <typename T> requires (!Integral<T>) void h(T);   // 能用，但靠的是互斥而非偏序
```

能工作，但这是退回了 `enable_if` 的思路。有偏序可用时优先用偏序。

---

## 5. requires requires 与成员探测

### 5.1 两个 requires 是两样东西

初见 `requires requires` 会觉得是笔误，其实是两个不同的语法拼在一起：

```cpp
template <typename T>
    requires requires(T a, T b) { a + b; }
//  ^^^^^^^^ requires 子句（引入约束）
//           ^^^^^^^^^^^^^^^^^^^^^^^^^^^ requires 表达式（约束的内容）
auto sum(T a, T b) { return a + b; }
```

第一个 `requires` 是"我要加约束"，第二个是"约束的具体内容是这段代码得编得过"。适合**一次性的、不值得单独起名字**的约束。如果这个约束会用第二次，就该提取成具名概念。

### 5.2 替代 C++17 的 void_t 探测

C++17 检测"类型有没有某个成员"要写 `void_t` 那一套：

```cpp
// C++17
template <typename T, typename = void>
struct has_serialize : std::false_type {};
template <typename T>
struct has_serialize<T, std::void_t<decltype(std::declval<const T&>().serialize())>>
    : std::true_type {};
```

C++20 一行：

```cpp
template <typename T>
concept HasSerialize = requires(const T& t) {
    { t.serialize() } -> std::convertible_to<std::string>;
};
```

而且顺手就能约束返回类型——`void_t` 版本要做到这点还得再套一层。

配合 `if constexpr` 就是完整的能力派发（示例第 4 节实测）：

```text
  HasSerialize<Json> = true
  HasSerialize<Plain>= false
  dump(Json{})  : serialize() -> {"k":1}
  dump(Plain{}) : 无 serialize()，回退到默认表示
```

---

## 6. 报错信息实测对比

概念最大的日常收益在这里。下面全部是 `g++ 13.3` 的真实输出。

**违反约束的函数调用：**

```text
error: no matching function for call to 'new_style(double)'
note: candidate: 'template<class T>  requires  integral<T> T new_style(T)'
note:   template argument deduction/substitution failed:
note: constraints not satisfied
note:   required for the satisfaction of 'integral<T>' [with T = double]
note: the expression 'is_integral_v<_Tp> [with _Tp = double]' evaluated to 'false'
```

七行说清了：调用哪个函数失败了、候选是谁、为什么不匹配、不满足哪个概念、最终归结到哪个布尔表达式为 false。对比 C++17 的 `enable_if` 版本只会说"no matching function"然后列出候选，不解释原因。

**违反约束的成员函数：**

```text
error: no matching function for call to 'SortedBox<Opaque>::print()'
note: candidate: 'void SortedBox<T>::print() const requires requires(...) {os << t;} [with T = Opaque]'
note: constraints not satisfied
note: in requirements with 'std::ostream& os', 'const T& t' [with T = Opaque]
note: the required expression '(os << t)' is invalid
```

最后一行直接指出是 `os << t` 这个表达式不合法。这在 C++17 里通常表现为 `<ostream>` 内部一长串"没有匹配的 operator<<"候选列表。

---

## 7. 标准概念库

`<concepts>` 提供了一批基础概念，`<iterator>` 和 `<ranges>` 各自提供了迭代器和范围的概念。日常最常用的：

| 分组 | 概念 | 含义 |
|------|------|------|
| 核心 | `same_as<T, U>` | 类型严格相同 |
| | `derived_from<D, B>` | `D` 公有派生自 `B` |
| | `convertible_to<F, T>` | 可隐式转换 |
| | `common_with<T, U>` | 存在公共类型 |
| 算术 | `integral` / `signed_integral` / `unsigned_integral` | 整型分类 |
| | `floating_point` | 浮点型 |
| 生命期 | `destructible` | 可析构且不抛异常 |
| | `constructible_from<T, Args...>` | 可用给定实参构造 |
| | `default_initializable` | 可默认构造 |
| | `movable` / `copyable` | 可移动 / 可拷贝（含赋值与 swap） |
| | `semiregular` | `copyable` + `default_initializable` |
| | `regular` | `semiregular` + `equality_comparable` |
| 比较 | `equality_comparable` | 支持 `==` `!=` |
| | `totally_ordered` | 支持全部六个比较运算符 |
| | `three_way_comparable` | 支持 `<=>` |
| 可调用 | `invocable<F, Args...>` | 可用给定实参调用 |
| | `predicate<F, Args...>` | 可调用且返回可转 `bool` |
| | `relation<F, T, U>` | 二元关系 |
| 迭代器 | `input_iterator` / `forward_iterator` / `bidirectional_iterator` / `random_access_iterator` / `contiguous_iterator` | 迭代器能力分层 |
| 范围 | `range` / `view` / `sized_range` / `borrowed_range` | 范围分类 |

实测几个类型的判定（示例第 6 节）：

```text
  int              default_initializable=true  copyable=true  movable=true  equality_comparable=true
  string           default_initializable=true  copyable=true  movable=true  equality_comparable=true
  NoCopy           default_initializable=true  copyable=false movable=true  equality_comparable=false
  NoDefault        default_initializable=false copyable=true  movable=true  equality_comparable=false
```

`regular` 是个值得记住的概念——它刻画的是"行为像 `int` 一样的值类型"：能默认构造、能拷贝、能比较相等。标准容器的元素类型基本都该满足 `semiregular` 起步。

---

## 8. 使用场景

### 8.1 给公共 API 的模板参数加护栏

任何暴露给别人用的模板函数，加上约束的成本极低、收益极高。用户传错类型时得到的是一句人话，而不是一屏幕模板展开：

```cpp
template <std::ranges::input_range R, typename T>
    requires std::equality_comparable_with<std::ranges::range_value_t<R>, T>
bool contains(const R& r, const T& value);
```

### 8.2 按能力分层派发算法

这是概念替代 tag dispatch 的经典场景。C++17 要定义 `random_access_iterator_tag` 一族标签结构再重载；C++20 直接按概念重载，偏序自动挑最强的（示例第 7 节）：

```text
  vector<int>::iterator -> random_access_iterator: 直接 it += n，distance 是 O(1)
  list<int>::iterator   -> forward_iterator    : 可多趟遍历，仍需逐个 ++
```

### 8.3 让成员函数"按需存在"

类模板里某个成员只在特定条件下才有意义，C++17 得给这个成员单独套一层模板加 `enable_if`（还容易写错，因为 `enable_if` 必须依赖成员自己的模板参数）。C++20 直接在成员上写 `requires`：

```cpp
template <std::totally_ordered T>
class SortedBox {
    void print() const
        requires requires(std::ostream& os, const T& t) { os << t; };
};
```

`T` 不支持流输出时，`print()` 就当作不存在——不是编译报错，而是**重载决议里不参与**。这对写库很关键：`std::optional`、`std::variant` 内部大量使用这个技巧来做"条件性的拷贝构造"。

### 8.4 替换所有 enable_if / void_t

一条实用的迁移规则：

| C++17 | C++20 |
|-------|-------|
| `enable_if_t<cond, T>` 做返回类型 | `requires cond` |
| `enable_if_t<cond>` 做默认模板参数 | `template <Concept T>` |
| `void_t` 探测成员 | `requires { t.member(); }` |
| `is_detected` 系列 | 具名概念 |
| tag dispatch 分层 | 概念重载 + 偏序 |

### 8.5 与 `static_assert` 配合做早期检查

概念可以直接当 `bool` 用，所以在模板体内部加一道断言几乎零成本，报错信息也友好：

```cpp
template <typename Alloc>
class Pool {
    static_assert(std::default_initializable<Alloc>,
                  "Pool 要求分配器可默认构造");
};
```

---

## 9. 代码示例

完整可运行代码见 [`cpp20_concepts_demo.cpp`](./cpp20_concepts_demo.cpp.html)：

```bash
g++ -std=c++20 -Wall -Wextra cpp20_concepts_demo.cpp -o demo && ./demo
```

示例包含 8 个小节：概念定义的四类要求、四种约束写法、约束偏序与蕴含陷阱、`requires requires` 与成员探测、与 SFINAE 的对比、标准概念库判定表、概念驱动的算法分层派发、约束类模板与成员函数。

---

## 10. 速查表

**定义概念**

```cpp
template <typename T> concept C1 = 布尔表达式;
template <typename T> concept C2 = requires(T a) { a.f(); };
template <typename T> concept C3 = C1<T> && C2<T>;      // 用概念组合概念
```

**requires 表达式的四类要求**

```cpp
requires(T a, const T ca) {
    a.foo();                                  // 简单要求
    typename T::value_type;                   // 类型要求
    { a.size() } -> std::same_as<size_t>;     // 复合要求
    { ca.f() } noexcept;                      // 复合要求 + noexcept
    requires sizeof(T) > 4;                   // 嵌套要求
};
```

**施加约束**

```cpp
template <typename T> requires C<T> void f(T);   // requires 子句
template <typename T> void f(T) requires C<T>;   // 尾置
template <C T>        void f(T);                 // 约束模板参数
void f(C auto x);                                // 简写函数模板
C auto g();                                      // 约束返回类型
```

**常见坑**

| 坑 | 后果 | 正确做法 |
|----|------|---------|
| 两个概念里各写一遍 `is_xxx_v<T>` | 偏序失效，"调用有歧义" | 用概念名组合概念 |
| `{ e } -> T` 右边写类型 | 编译错误 | 写 `std::same_as<T>` 或 `convertible_to<T>` |
| 以为 `requires(T a)` 会构造 `a` | 无（其实不会构造） | 放心用于不可构造的类型 |
| 用 `!C<T>` 做二分派发 | 能用但无偏序 | 优先设计成蕴含关系 |
| 概念名当类型用 `C x = ...;` | 编译错误 | 写 `C auto x = ...;` |

**与其他 C++20 特性的关系**

- [范围库](./cpp20_ranges_tutorial.md) 完全建立在概念之上（`std::ranges::range`、`view`、`input_iterator` 等）
- [三路比较 `<=>`](./cpp20_core_language_tutorial.md#2-三路比较运算符) 对应概念 `std::three_way_comparable`
- 概念可以约束 [协程](./cpp20_coroutines_tutorial.md) 的 `promise_type`，也可以约束 [模块](./cpp20_modules_tutorial.md) 导出的模板
