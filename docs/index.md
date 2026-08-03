---
hide:
  - navigation
  - toc
---

<div class="bp-hero" markdown>

<p class="bp-hero__kicker">C++11 → C++20 · 实测驱动的特性笔记</p>

# C++ 学习笔记

<p class="bp-hero__lede">
每篇教程都配一个<strong>可独立编译运行</strong>的示例文件：文档讲原理，示例验证行为。
遇到「这个语义到底怎么回事」的时候，改一行代码跑一遍最快。
</p>

<ul class="bp-hero__meta">
  <li><strong>30</strong> 篇教程</li>
  <li><strong>26</strong> 个单文件示例</li>
  <li><strong>4</strong> 个标准版本</li>
  <li><strong>g++ 13.3</strong> 实测零警告</li>
</ul>

</div>

<div class="bp-cards grid cards" markdown>

-   **现代 C++ 的起点**

    ---

    `auto`、右值引用、智能指针、内存模型——C++98 到 C++11 是一次语言层面的换代，
    后面三个版本都在这套基础上叠加。

    [7 篇 · 进入总览 →](cpp11/cpp11_overview.md)

-   **给 C++11 打补丁**

    ---

    16 条特性，主要补齐「明明能做到却漏了」的地方：泛型 lambda、放松的
    `constexpr`、`make_unique`。

    [5 篇 · 进入总览 →](cpp14/cpp14_overview.md)

-   **重塑函数签名**

    ---

    `if constexpr` 干掉大半模板元编程样板，`optional` / `variant` / `string_view`
    改变了参数和返回值的写法。

    [7 篇 · 进入总览 →](cpp17/cpp17_overview.md)

-   **The Big Four 落地**

    ---

    模块、概念、协程、范围一次到齐，分别改变了编译模型、模板写法、异步写法和
    算法写法。

    [8 篇 · 进入总览 →](cpp20/cpp20_overview.md)

</div>

## C++11 系列

从 [总览](cpp11/cpp11_overview.md) 开始，它是整个系列的地图：按特性逐条索引，
每条给一句话原理和深入阅读入口。之后按下面的顺序读，前后有依赖关系。

| 文档 | 覆盖内容 |
|------|---------|
| [总览](cpp11/cpp11_overview.md) | 全特性索引、C++98 迁移替换清单、学习路径 |
| [类型推导与语法简化](cpp11/cpp11_type_deduction_tutorial.md) | `auto`、`decltype`、范围 for、`nullptr`、别名模板、原始字符串字面量 |
| [统一初始化与类特性](cpp11/cpp11_init_and_class_tutorial.md) | `{}` 初始化、`initializer_list`、委托/继承构造、`= default`/`= delete`、`enum class` |
| [移动语义与右值引用](cpp11/cpp11_move_semantics_tutorial.md) | 值类别、`std::move`/`std::forward`、完美转发、RVO、五法则 |
| [编译期计算与变参模板](cpp11/cpp11_constexpr_template_tutorial.md) | `constexpr`、`noexcept`、参数包、类型特征、SFINAE |
| [内存模型与并发](cpp11/cpp11_concurrency_tutorial.md) | 内存模型、`atomic`、`memory_order`、`thread`、`future`/`promise` |
| [标准库新设施](cpp11/cpp11_stdlib_tutorial.md) | 智能指针、新容器、`emplace`、`tuple`、`chrono`、`random`、`regex` |

## C++14 系列

C++14 是个 minor 版本，主要在给 C++11 打补丁——把「明明能做到却漏了」的地方补齐。
特性只有 16 条，从 [总览](cpp14/cpp14_overview.md) 进入，四篇专题没有先后依赖，可以按需跳读。

| 文档 | 覆盖内容 |
|------|---------|
| [总览](cpp14/cpp14_overview.md) | 全特性索引、C++11 迁移替换清单、学习路径 |
| [泛型 lambda 与类型推导](cpp14/cpp14_lambda_and_deduction_tutorial.md) | 泛型 lambda、初始化捕获（移动捕获）、函数返回类型推导、`decltype(auto)` |
| [放松的 constexpr 与变量模板](cpp14/cpp14_constexpr_and_variable_template_tutorial.md) | `constexpr` 里的循环与分支、编译期查找表、变量模板与自制 `_v` |
| [字面量与聚合初始化](cpp14/cpp14_literals_and_init_tutorial.md) | `0b` 字面量、数字分位符 `'`、聚合类 NSDMI、`"x"s` / `250ms`、`[[deprecated]]` |
| [标准库新特性](cpp14/cpp14_stdlib_tutorial.md) | `make_unique`、`_t` 别名、异构查找、`get<T>`、`shared_timed_mutex`、`integer_sequence` |

## C++17 系列

C++17 本来该是个 major 版本，但概念、模块、协程、范围库四大特性全被推迟到了 C++20。
即便如此，剩下的东西依然显著改变了日常写法：`if constexpr` 干掉了大半模板元编程样板，
`optional` / `variant` / `string_view` 重塑了函数签名的写法。从 [总览](cpp17/cpp17_overview.md) 进入。

| 文档 | 覆盖内容 |
|------|---------|
| [总览](cpp17/cpp17_overview.md) | 全特性索引、破坏性改动、C++14 迁移清单、学习路径 |
| [语法简化](cpp17/cpp17_syntax_tutorial.md) | 结构化绑定、带初始值的 `if`/`switch`、`inline` 变量、`[[nodiscard]]` 等三个属性、嵌套命名空间 |
| [模板与编译期编程](cpp17/cpp17_template_tutorial.md) | 折叠表达式、`template <auto>`、CTAD 与推导指引、`if constexpr`、`constexpr` lambda、`[*this]` 捕获 |
| [核心语义变化](cpp17/cpp17_core_semantics_tutorial.md) | 保证拷贝省略、严格求值顺序、超对齐 `new`、`std::byte`、enum 底层类型初始化、十六进制浮点字面量 |
| [词汇类型](cpp17/cpp17_vocabulary_types_tutorial.md) | `string_view`、`optional`、`variant` + `visit`、`any`，含堆分配实测对比 |
| [文件系统](cpp17/cpp17_filesystem_tutorial.md) | `path` 解析、状态查询、目录遍历、增删改、两套错误处理、三个实战场景 |
| [标准库其他新特性](cpp17/cpp17_stdlib_tutorial.md) | 并行算法、`to_chars`/`from_chars`、`invoke`/`apply`、`pmr` 内存池、`scoped_lock`、数学特殊函数 |

## C++20 系列

C++20 是继 C++11 之后最大的一次改动。C++17 被砍掉的四大特性——**模块、概念、协程、范围**——
在这一版全部落地。它们不是语法糖，而是分别改变了 C++ 的编译模型、模板写法、异步写法和算法写法。
从 [总览](cpp20/cpp20_overview.md) 进入，里面有 Big Four 的定位说明和按投入产出比排序的学习路径。

| 文档 | 覆盖内容 |
|------|---------|
| [总览](cpp20/cpp20_overview.md) | Big Four 定位、全特性索引、编译器支持表、破坏性改动、C++17 迁移清单、学习路径 |
| [概念 Concepts](cpp20/cpp20_concepts_tutorial.md) | `requires` 表达式与子句、施加约束的四种写法、约束偏序、标准概念库、报错信息实测对比 |
| [范围 Ranges](cpp20/cpp20_ranges_tutorial.md) | 范围算法与投影、视图与管道、惰性求值实测、`ref_view`/`owning_view`、悬垂保护、五个陷阱 |
| [协程 Coroutines](cpp20/cpp20_coroutines_tutorial.md) | `promise_type` 回调时序、生命周期全程追踪、Generator、awaiter 协议、Task 与对称转移 |
| [模块 Modules](cpp20/cpp20_modules_tutorial.md) | 四种翻译单元、`export` 与模块链接、全局模块片段、分区、头文件单元、GCC 13 实现成熟度实测 |
| [核心语言特性](cpp20/cpp20_core_language_tutorial.md) | 指定初始化器、`<=>`、`constexpr` 扩展、`consteval`/`constinit`、三个新属性、`using enum`、lambda 变化 |
| [format 与日历时区](cpp20/cpp20_format_chrono_tutorial.md) | 格式说明符、编译期格式串检查、自定义 `formatter`、日历类型与日期运算、时区换算 |
| [标准库其他新特性](cpp20/cpp20_stdlib_tutorial.md) | `span`、`source_location`、`<bit>`、`<numbers>`、`jthread`/`stop_token`、`latch`/`barrier`/`semaphore`、`atomic_ref` |

!!! warning "模块是 Big Four 里唯一还不能放心用的"
    GCC 13.3 上实测踩到五个坑，其中三个会触发**编译器内部错误**。模块篇如实记录了这些问题
    和绕行办法，但现阶段的建议是：了解原理、小范围试验，主力代码继续用 `#include`。

## 专题

不局限于某个标准版本、值得单独展开的话题。

| 文档 | 覆盖内容 |
|------|---------|
| [Lambda 表达式](misc/lambda_tutorial.md) | 闭包类原理、捕获语义、泛型 lambda、工程套路 |
| [用户自定义字面量](misc/user_defined_literals_tutorial.md) | UDL 的两种形式、`chrono` 字面量、编译期字符串处理 |
| [内存对齐 alignof / alignas](misc/alignof_alignas_tutorial.md) | 对齐要求、结构体填充、缓存行伪共享 |

## 运行配套示例

每篇教程开头都链接了对应的 `*_demo.cpp`。这些文件不依赖任何构建系统，
文件头注释里写了编译命令，直接单文件编译即可：

```bash
# 以并发示例为例，注意 -pthread
g++ -std=c++11 -Wall -Wextra -pthread \
    docs/cpp11/cpp11_concurrency_demo.cpp -o /tmp/demo && /tmp/demo

# C++14 示例改用 -std=c++14
g++ -std=c++14 -Wall -Wextra -pthread \
    docs/cpp14/cpp14_stdlib_demo.cpp -o /tmp/demo && /tmp/demo

# C++17 示例改用 -std=c++17
g++ -std=c++17 -Wall -Wextra -pthread \
    docs/cpp17/cpp17_stdlib_demo.cpp -o /tmp/demo && /tmp/demo

# C++20 示例改用 -std=c++20（需要 g++ 13+，否则 <format> 不可用）
g++ -std=c++20 -Wall -Wextra -pthread \
    docs/cpp20/cpp20_stdlib_demo.cpp -o /tmp/demo && /tmp/demo

# 模块示例是多文件的，用配套脚本编译
bash docs/cpp20/modules_demo/build.sh
```

!!! note "C++17 并行算法需要 TBB"
    libstdc++ 的并行算法后端是 Intel TBB。没装 TBB 时 `std::execution::par`
    会**静默退化为串行**——代码照常编译运行、结果正确，但不会加速。
    要真正并行：`sudo apt install libtbb-dev`，编译时加 `-ltbb`。

!!! tip "关于标准版本"
    每个系列的示例都严格只用该版本的设施，所以用对应的 `-std=` 编译能验证
    「这个特性确实是那个版本就有的」。专题文档里若用到更新的标准，文中会标注。

## 本地预览这个站点

```bash
pip install -r requirements-docs.txt
mkdocs serve
```

然后打开 <http://127.0.0.1:8000>。改动 Markdown 后浏览器会自动刷新。
