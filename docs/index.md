# C++ 学习笔记

这里是 `learn_cpp` 仓库的文档站点。每篇教程都配一个**可独立编译运行**的示例文件，
文档讲原理，示例验证行为——遇到「这个语义到底怎么回事」的时候，改一行代码跑一遍最快。

---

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

## 专题

不局限于某个标准版本、值得单独展开的话题。

| 文档 | 覆盖内容 |
|------|---------|
| [Lambda 表达式](misc/lambda_tutorial.md) | 闭包类原理、捕获语义、泛型 lambda、工程套路 |
| [用户自定义字面量](misc/user_defined_literals_tutorial.md) | UDL 的两种形式、`chrono` 字面量、编译期字符串处理 |
| [内存对齐 alignof / alignas](misc/alignof_alignas_tutorial.md) | 对齐要求、结构体填充、缓存行伪共享 |

---

## 运行配套示例

每篇教程开头都链接了对应的 `*_demo.cpp`。这些文件不依赖任何构建系统，
文件头注释里写了编译命令，直接单文件编译即可：

```bash
# 以并发示例为例，注意 -pthread
g++ -std=c++11 -Wall -Wextra -pthread \
    docs/cpp11/cpp11_concurrency_demo.cpp -o /tmp/demo && /tmp/demo
```

!!! tip "关于标准版本"
    C++11 系列的示例严格只用 C++11 设施，所以用 `-std=c++11` 编译能验证
    「这个特性确实是 C++11 就有的」。专题文档里若用到更新的标准，文中会标注。

## 本地预览这个站点

```bash
pip install -r requirements-docs.txt
mkdocs serve
```

然后打开 <http://127.0.0.1:8000>。改动 Markdown 后浏览器会自动刷新。
