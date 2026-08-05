# C++20 范围库（Ranges）：视图、管道与惰性求值

> 范围库做了两件事：一是让算法**直接吃容器**而不是迭代器对，二是引入**视图**这种"惰性、不拥有数据、O(1) 拷贝"的适配器，用 `|` 串成数据处理管道。第一件事是便利，第二件事是范式转变。
> 配套代码：[`cpp20_ranges_demo.cpp`](./cpp20_ranges_demo.cpp.html)（已用 `g++ 13.3 -std=c++20 -Wall -Wextra` 验证通过，零警告）

## 目录

- [1. 概述：迭代器对的三宗罪](#1-概述迭代器对的三宗罪)
- [2. 范围算法与投影](#2-范围算法与投影)
- [3. 视图与管道](#3-视图与管道)
- [4. 惰性求值：省下了多少计算](#4-惰性求值省下了多少计算)
- [5. 视图的成本模型与所有权](#5-视图的成本模型与所有权)
- [6. 悬垂保护](#6-悬垂保护)
- [7. 常用视图速览](#7-常用视图速览)
- [8. 五个必须知道的陷阱](#8-五个必须知道的陷阱)
- [9. 使用场景](#9-使用场景)
- [10. 代码示例](#10-代码示例)
- [11. 速查表](#11-速查表)

---

## 1. 概述：迭代器对的三宗罪

STL 用了二十多年的 `(begin, end)` 接口有三个长期问题：

**一是啰嗦且能写错。** `std::sort(v.begin(), w.end())` 编译通过，运行时未定义行为——两个迭代器来自不同容器，编译器不管。

**二是无法组合。** 想"筛选出偶数、平方、取前三个"，C++17 只能这样：

```cpp
std::vector<int> tmp1;
std::copy_if(v.begin(), v.end(), std::back_inserter(tmp1), is_even);
std::vector<int> tmp2;
std::transform(tmp1.begin(), tmp1.end(), std::back_inserter(tmp2), square);
tmp2.resize(3);
```

三个步骤、两个中间容器、两次堆分配，而且**每一步都对全部数据做完**——哪怕最后只要 3 个。

**三是没有投影。** "按 age 排序"要写 `[](auto& a, auto& b){ return a.age < b.age; }`，一个只为取字段而存在的 lambda。

C++20 的答案：

```cpp
auto result = v | std::views::filter(is_even)
                | std::views::transform(square)
                | std::views::take(3);
```

一行、零中间容器、零堆分配，而且**只计算真正需要的那部分**。

| | C++17 | C++20 |
|---|---|---|
| 算法调用 | `sort(v.begin(), v.end())` | `ranges::sort(v)` |
| 迭代器配错 | 编译通过，运行时 UB | 编译期就拦住 |
| 按字段排序 | 手写比较 lambda | `ranges::sort(v, {}, &T::field)` |
| 多步处理 | 中间容器 + 全量计算 | 管道 + 惰性求值 |
| 对临时容器求迭代器 | 悬垂，运行时 UB | 返回 `dangling`，编译期拦住 |

---

## 2. 范围算法与投影

### 2.1 `std::ranges::` 下的算法

`<algorithm>` 里几乎每个算法在 `std::ranges` 命名空间下都有对应版本，接受一整个范围：

```cpp
namespace rng = std::ranges;
rng::sort(v);
rng::find(v, 42);
rng::count_if(v, pred);
rng::copy(v, std::back_inserter(out));
```

它们不只是包装，还有实质改进：用概念约束了参数（报错友好）、返回值信息更丰富（比如 `rng::copy` 返回 `{in, out}` 两个迭代器）、支持投影。

### 2.2 投影：第三个参数

范围算法的通用签名是 `algo(range, comparator/predicate, projection)`。**投影**是一个在比较/判断之前施加到每个元素上的变换：

```cpp
struct Person { std::string name; int age; };
std::vector<Person> ps = ...;

rng::sort(ps, {}, &Person::age);                  // 按 age 升序，{} 表示用默认的 less
rng::sort(ps, std::greater{}, &Person::name);     // 按 name 降序
auto it = rng::find(ps, 30, &Person::age);        // 找 age == 30 的人
rng::max_element(ps, {}, &Person::salary);        // 薪资最高的
rng::count(ps, std::string("Eng"), &Person::dept);
```

投影可以是成员指针、成员函数指针、或任何可调用对象。实测（示例第 1 节）：

```text
  按 age 排序（投影 &Person::age）: Bob(25) Alice(30) Carol(35)
  按 name 降序（投影 + 比较器）  : Carol Bob Alice
  find(ps, 30, &Person::age)     : Alice
```

投影这个设计的妙处在于它**正交于比较器**：以前要"按 age 降序"得写 `[](auto&a, auto&b){return a.age > b.age;}`，把"取字段"和"怎么比"揉在一个 lambda 里；现在两者分开，各自都能复用。

---

## 3. 视图与管道

### 3.1 什么是视图

**视图（view）是一个满足 `std::ranges::view` 概念的轻量范围对象**，三个特征：

1. **惰性**：构造视图不做任何计算，只在遍历时按需求值
2. **不拥有数据**（通常）：只保存指向源的迭代器和必要的谓词
3. **O(1) 的拷贝/移动/析构**：所以按值传递毫无负担

`std::views::` 下的每个东西（`filter`、`transform`、`take`…）都是**范围适配器**：给它一个范围，它返回一个视图。

### 3.2 管道运算符

`r | adaptor` 等价于 `adaptor(r)`，多个适配器可以串联：

```cpp
v | views::filter(f) | views::transform(g) | views::take(3)
// 等价于
views::take(views::transform(views::filter(v, f), g), 3)
```

管道写法的价值是**阅读顺序和数据流动顺序一致**。函数嵌套写法要从最里层往外读，管道从左往右读。

实测各视图效果（示例第 2 节，源数据 `1..10`）：

```text
  source                         [1, 2, 3, 4, 5, 6, 7, 8, 9, 10]
  filter (even)                  [2, 4, 6, 8, 10]
  transform (square)             [1, 4, 9, 16, 25, 36, 49, 64, 81, 100]
  take(3)                        [1, 2, 3]
  drop(7)                        [8, 9, 10]
  take_while(<5)                 [1, 2, 3, 4]
  drop_while(<5)                 [5, 6, 7, 8, 9, 10]
  reverse                        [10, 9, 8, 7, 6, 5, 4, 3, 2, 1]
  filter|transform|take(3)       [4, 16, 36]
  iota(1) | take(8)              [1, 2, 3, 4, 5, 6, 7, 8]
```

注意 `views::iota(1)` 是一个**无穷序列**。惰性求值让无穷序列成为可用的东西——`iota(1) | take(8)` 只会真的产出 8 个数。

---

## 4. 惰性求值：省下了多少计算

这是范围库最实在的收益。示例第 3 节做了个对照实验：在 1000 个数里找出前 3 个能被 7 整除的数的平方，统计谓词实际被调用的次数。

```text
  构建管道后（还没遍历）: filter 调用 0 次, transform 调用 0 次
  遍历完成后            : filter 调用 28 次, transform 调用 3 次
  result                         [49, 196, 441]

  C++17 急切写法        : filter 调用 1000 次, transform 调用 142 次
```

三点值得注意：

**构建管道时一次都没调用。** `v | filter(...) | transform(...) | take(3)` 这条语句只是把 lambda 存进了几个嵌套的视图对象，一个元素都没碰。

**filter 只扫了 28 个而不是 1000 个。** 因为 `take(3)` 凑够 3 个就停了，反向抑制了上游的计算。这在急切算法里做不到——`copy_if` 不知道下游只要 3 个。

**为什么是 28 而不是 21？** 前三个 7 的倍数是 7、14、21，扫到 21 时结果已经凑齐。但 range-for 取到第 3 个元素后还会再执行一次 `++it`，`filter_view` 的 `operator++` 会往前找"下一个匹配的元素"，于是又扫了 22..28，直到 28 命中才返回，这时 `take_view` 的计数器才判定遍历结束。**这是 `filter | take` 组合的固有开销**：总会多扫一段到下一个匹配点。数据稀疏时这段可能很长，值得知道。

**transform 只算了 3 次。** 急切写法算了 142 次（所有 7 的倍数），其中 139 次的结果被 `resize(3)` 直接扔掉。

除了计算次数，急切写法还额外分配了两个中间 `vector`。管道版本堆分配为零。

---

## 5. 视图的成本模型与所有权

### 5.1 视图有多小

实测（示例第 4 节）：

```text
  vector<int>(10000)     sizeof = 24 字节, 堆上 40000 字节
  上面那条视图管道       sizeof = 16 字节, 堆上 0 字节
```

`v | filter(lambda) | transform(lambda)` 整条管道只有 16 字节——两个无捕获 lambda 是空类，实际存的就是指向源 vector 的指针加上迭代器状态。所以视图**按值传参、按值返回、放进容器都不心疼**。

### 5.2 引用语义：源变了视图跟着变

```text
  src | transform                [10, 20, 30]
  after src[0]=99                [990, 20, 30]
```

视图不拷贝数据。这是它便宜的原因，也是要小心的地方：视图的结果**取决于遍历那一刻源数据的状态**，而不是构造视图那一刻。

### 5.3 `views::all`：ref_view 还是 owning_view

范围进入管道时会先经过 `views::all`，它根据传入的是左值还是右值产出不同的包装（示例第 7 节实测）：

```text
  views::all(左值 vector) -> ref_view    ? true  sizeof=8（只存一个指针）
  views::all(右值 vector) -> owning_view ? true  sizeof=24（把容器移动进来了）
```

这个区别很重要：

```cpp
std::vector<int> v = ...;
auto a = v | views::filter(f);                    // ref_view：不拥有，v 必须活得比 a 久
auto b = make_vector() | views::filter(f);        // owning_view：容器被移动进来，安全
```

**右值容器进管道是安全的**——`owning_view` 把整个容器移动了进去，视图自己持有数据。很多资料（包括 C++20 刚发布时的）说"不能对临时容器建视图"，那是 `owning_view` 通过缺陷报告 P2415 补进 C++20 之前的说法，GCC 13 已经实现了修正后的行为。

---

## 6. 悬垂保护

范围算法对**右值范围**返回的不是迭代器，而是一个特殊类型 `std::ranges::dangling`：

```cpp
auto result = rng::find(make_vector(), 3);   // 返回 std::ranges::dangling
*result;                                      // 编译错误，而不是运行时 UB
```

实测：

```text
  ranges::find(make_vector(), 3) 的返回类型是 dangling? true
```

这把 C++17 里一个经典的运行时 UB **提前到了编译期**。C++17 写 `std::find(make_vector().begin(), make_vector().end(), 3)` 不但迭代器悬垂，还来自两个不同的临时对象，编译器一声不吭。

### `borrowed_range`：例外情况

有些范围的迭代器有效性**不依赖范围对象本身**——比如 `string_view` 和 `span`，它们本来就只是"指向别处数据的把手"，把手销毁了数据还在。这类范围叫 `borrowed_range`，对它们取迭代器不会退化成 `dangling`：

```text
    string_view : true
    span        : true
    vector&     : true
    vector（右值）: false
```

注意 `vector&`（左值引用）是 borrowed 的，`vector`（右值）不是。所以：

```cpp
auto it = rng::find(std::string_view{"hello"}, 'l');   // 合法，*it == 'l'
auto it2 = rng::find(make_vector(), 3);                 // dangling
```

自定义类型想成为 `borrowed_range`，特化 `std::ranges::enable_borrowed_range<T> = true`。

---

## 7. 常用视图速览

| 视图 | 作用 | 示例结果 |
|------|------|---------|
| `filter(pred)` | 保留满足谓词的元素 | `[2, 4, 6, 8, 10]` |
| `transform(f)` | 对每个元素施加变换 | `[1, 4, 9, 16, ...]` |
| `take(n)` | 前 n 个 | `[1, 2, 3]` |
| `take_while(pred)` | 从头取到第一个不满足为止 | `[1, 2, 3, 4]` |
| `drop(n)` | 跳过前 n 个 | `[8, 9, 10]` |
| `drop_while(pred)` | 跳过开头满足谓词的一段 | `[5, 6, ..., 10]` |
| `reverse` | 反向 | `[10, 9, ..., 1]` |
| `keys` / `values` | 取 pair/tuple 的第 0 / 第 1 个元素 | `[alice, bob, carol]` / `[90, 85, 78]` |
| `elements<N>` | 取 tuple 的第 N 个元素 | `[90, 85, 78]` |
| `join` | 把"范围的范围"摊平一层 | `{{1,2},{3,4},{5}}` → `[1,2,3,4,5]` |
| `split(delim)` | 按分隔符切分 | `"red,green,blue"` → `[red, green, blue]` |
| `iota(a)` / `iota(a,b)` | 递增序列（前者无穷） | `[1,2,3,...]` / `[1,2,3,4,5]` |
| `counted(it, n)` | 从迭代器起取 n 个 | `[2, 3, 4]` |
| `single(x)` / `empty<T>` | 单元素 / 空范围 | `[42]` / `[]` |
| `common` | 转成 begin/end 同类型 | 供老算法使用 |
| `all` | 把容器包装成视图 | `ref_view` 或 `owning_view` |

### `split` 的用法要点

`views::split` 产出的是**子范围**而不是字符串，要用得先转换：

```cpp
for (auto part : csv | views::split(',')) {
    std::string_view sv{part.begin(), part.end()};   // C++20 需要这一步
    use(sv);
}
```

### `common` 的用途

`std::accumulate` 这类老算法要求 `begin()` 和 `end()` 类型相同，而很多视图的哨位（sentinel）和迭代器不同类型。`| views::common` 就是为此存在的：

```cpp
auto tw = v | views::take_while(pred);
auto cm = tw | views::common;
int sum = std::accumulate(cm.begin(), cm.end(), 0);   // 现在能用了
```

---

## 8. 五个必须知道的陷阱

### 8.1 `filter_view::begin()` 有缓存

`filter_view` 的 `begin()` 要找到"第一个满足谓词的元素"，这是 O(n) 的。为了保证 `begin()` 的**摊还 O(1) 复杂度要求**，它会把结果缓存起来。后果是：

```text
      first pass                 [3, 6]
      after v[2]=1               [1, 6]
```

把源数据里的 `3` 改成 `1` 之后再遍历，第一个元素还是缓存的那个位置（下标 2），于是输出了不满足谓词的 `1`。

**规则：视图存活期间不要修改源数据。** 要改就先物化，或者改完重建视图。

这个缓存还有个连带后果：`filter_view::begin()` 是**非 const 成员函数**（它要写缓存），所以 `filter` 之后的视图不能在 const 上下文中遍历，也不能作为 `const&` 参数传给需要遍历的函数。

### 8.2 视图不缓存结果，遍历两次算两次

```text
    两轮遍历后 transform 被调用 10 次（元素只有 5 个）
```

视图是惰性的，也意味着它**不记忆**。如果变换代价高、又要多次遍历，应该物化成容器：

```cpp
std::vector<int> materialized(view.begin(), view.end());
```

### 8.3 C++20 没有 `ranges::to`

`std::ranges::to` 是 **C++23** 的东西。C++20 里物化要手写：

```cpp
// 方法一：迭代器对构造（要求视图是 common_range）
std::vector<int> a(view.begin(), view.end());

// 方法二：ranges::copy（对任何视图都行）
std::vector<int> b;
rng::copy(view, std::back_inserter(b));
```

方法一对 `take_while`、`filter` 这类非 common 的视图会编译失败，得先加 `| views::common`。方法二没这个限制，更通用。

### 8.4 视图不能排序

`ranges::sort` 要求 `random_access_range` 且要能写回元素。`filter_view`、`transform_view` 都不满足（`transform_view` 产出的是右值，根本没法写回）。**要排序就先物化**：

```cpp
auto eng = staff | views::filter(is_engineer);
std::vector<Employee> list(eng.begin(), eng.end());
rng::sort(list, std::greater{}, &Employee::salary);
```

### 8.5 悬垂：先绑引用再建视图

右值容器直接进管道是安全的（`owning_view`），但下面这种不是：

```cpp
const auto& r = make_vector();          // r 是左值引用
auto view = r | views::filter(f);       // ref_view，指向的临时量……
```

虽然 `const&` 延长了临时量的生命期到 `r` 的作用域结束，但如果把 `view` 返回出去或存到更长命的地方，就悬垂了。

---

## 9. 使用场景

### 9.1 替代"中间容器"式的多步数据处理

任何"过滤一下、变换一下、取一部分"的代码，都是管道的目标场景。收益是零中间分配 + 按需计算。

### 9.2 无穷序列与生成式数据

`views::iota` 配合 `take`/`take_while` 能表达以前必须写循环的东西：

```cpp
auto first_10_squares = views::iota(1) | views::transform([](int n){ return n*n; })
                                       | views::take(10);
```

### 9.3 遍历 map 的键或值

```cpp
for (const auto& name : scores | views::keys) { ... }
for (int score : scores | views::values) { ... }
```

比 `for (const auto& [k, v] : scores)` 然后只用其中一个更直白。

### 9.4 用投影简化算法调用

```cpp
rng::sort(employees, {}, &Employee::salary);
rng::max_element(employees, {}, &Employee::salary);
rng::count(employees, "Eng"s, &Employee::dept);
rng::all_of(employees, [](int s){ return s > 50; }, &Employee::salary);
```

实测（示例第 8 节）：

```text
  在职工程师按薪资降序取前 2: Dave(150) Alice(120)
  在职员工薪资总额      : 545
  最高薪                : Dave 150
  在职人数按部门        : Eng=3 HR=1 Sales=1
```

### 9.5 `transform` 直接吃成员指针

```cpp
auto salaries = staff | views::transform(&Employee::salary);
```

成员指针是可调用对象，`transform` 直接接受，省掉 `[](const auto& e){ return e.salary; }`。

### 9.6 什么时候**不**该用

- 只遍历一次、只有一步操作 → 普通 range-for 更清楚
- 需要多次遍历同一结果 → 物化成容器
- 需要排序或随机访问 → 物化
- 团队还在 C++17 → 范围库没有好用的向后移植（range-v3 可用但是第三方依赖）

---

## 10. 代码示例

完整可运行代码见 [`cpp20_ranges_demo.cpp`](./cpp20_ranges_demo.cpp.html)：

```bash
g++ -std=c++20 -Wall -Wextra cpp20_ranges_demo.cpp -o demo && ./demo
```

示例包含 8 个小节：范围算法与投影、视图与管道、惰性求值的调用次数实测、视图成本模型、悬垂保护与 `borrowed_range`、常用视图速览、五个陷阱的实测复现、员工数据处理实战。

---

## 11. 速查表

**范围算法**

```cpp
namespace rng = std::ranges;
rng::sort(v);                                  // 直接吃容器
rng::sort(v, std::greater{});                  // 自定义比较
rng::sort(v, {}, &T::field);                   // 投影，{} 表示默认比较
rng::find(v, value);
rng::find(v, value, &T::field);
rng::copy(v, std::back_inserter(out));
auto [mn, mx] = rng::minmax(v);
```

**常用管道**

```cpp
namespace vw = std::views;
v | vw::filter(pred)
  | vw::transform(f)
  | vw::take(n) / vw::drop(n)
  | vw::take_while(pred) / vw::drop_while(pred)
  | vw::reverse
  | vw::keys / vw::values / vw::elements<N>
  | vw::join / vw::split(delim)
  | vw::common
vw::iota(1) | vw::take(n)                      // 无穷序列
```

**物化（C++20 无 ranges::to）**

```cpp
std::vector<T> a(view.begin(), view.end());    // 需要 common_range
std::vector<T> b; rng::copy(view, std::back_inserter(b));   // 通用
```

**陷阱对照**

| 症状 | 原因 | 对策 |
|------|------|------|
| 改了源数据后视图结果不对 | `filter_view::begin()` 有缓存 | 视图存活期间别改源 |
| 视图不能传 `const&` | `filter_view::begin()` 非 const | 传值（反正 O(1)）或物化 |
| 变换函数被调用次数远超预期 | 视图不缓存，每次遍历重算 | 物化 |
| `vector<T> v(view.begin(), view.end())` 编译失败 | 视图非 common_range | 接一段 \| `views::common` 或用 `ranges::copy` |
| `ranges::sort(view)` 编译失败 | 视图不满足随机访问 / 不可写 | 先物化再排 |
| `*result` 编译失败，类型是 `dangling` | 对右值范围调用了算法 | 先把范围存进具名变量 |

**与其他 C++20 特性的关系**

- 范围库完全建立在[概念](./cpp20_concepts_tutorial.md)之上：`range`、`view`、`input_iterator` 都是概念
- `views::transform` 的结果常配合 [`std::format`](./cpp20_format_chrono_tutorial.md) 输出
- [`std::span`](./cpp20_stdlib_tutorial.md#1-stdspan连续内存的非拥有视图) 是 `borrowed_range`，能安全地进管道
