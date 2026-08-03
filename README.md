# C++ 学习笔记

> C++11 → C++20 特性教程与可运行示例，每篇文档都配一个能单文件编译的 demo。

[![Deploy docs](https://github.com/zackdlut/learn_cpp/actions/workflows/deploy-docs.yml/badge.svg)](https://github.com/zackdlut/learn_cpp/actions/workflows/deploy-docs.yml)
[![Docs](https://img.shields.io/badge/docs-MkDocs%20Material-2094f3)](https://zackdlut.github.io/learn_cpp/)
[![Standard](https://img.shields.io/badge/C%2B%2B-11%20%7C%2014%20%7C%2017%20%7C%2020-00599C)](https://zackdlut.github.io/learn_cpp/)
[![License](https://img.shields.io/badge/license-CC%20BY%204.0-lightgrey)](https://creativecommons.org/licenses/by/4.0/)

**在线阅读：<https://zackdlut.github.io/learn_cpp/>**

---

## 这是什么

一套按标准版本组织的现代 C++ 笔记。文档讲原理，示例验证行为——遇到「这个语义到底怎么回事」的时候，
改一行代码跑一遍最快，所以每篇教程开头都链接了对应的 `*_demo.cpp`。

- **26 篇专题教程 + 4 篇版本总览**，覆盖 C++11 / 14 / 17 / 20
- **25 个单文件示例**，外加一组多文件的 C++20 模块示例
- 所有代码在 **g++ 13.3 / Linux** 上实测通过，`-Wall -Wextra` 零警告
- 文中的性能对比、编译器行为差异都是实际跑出来的，不是照抄标准条文

## 内容索引

| 系列 | 主题 |
|------|------|
| [C++11](https://zackdlut.github.io/learn_cpp/cpp11/cpp11_overview/) | 类型推导与语法简化 · 统一初始化与类特性 · 移动语义与右值引用 · 编译期计算与变参模板 · 内存模型与并发 · 标准库新设施 |
| [C++14](https://zackdlut.github.io/learn_cpp/cpp14/cpp14_overview/) | 泛型 lambda 与类型推导 · 放松的 constexpr 与变量模板 · 字面量与聚合初始化 · 标准库新特性 |
| [C++17](https://zackdlut.github.io/learn_cpp/cpp17/cpp17_overview/) | 语法简化 · 模板与编译期编程 · 核心语义变化 · 词汇类型 · 文件系统 · 标准库其他新特性 |
| [C++20](https://zackdlut.github.io/learn_cpp/cpp20/cpp20_overview/) | Concepts · Ranges · Coroutines · Modules · 核心语言特性 · format 与日历时区 · 标准库其他新特性 |
| 专题 | [Lambda 表达式](https://zackdlut.github.io/learn_cpp/misc/lambda_tutorial/) · [用户自定义字面量](https://zackdlut.github.io/learn_cpp/misc/user_defined_literals_tutorial/) · [内存对齐 alignof/alignas](https://zackdlut.github.io/learn_cpp/misc/alignof_alignas_tutorial/) |

每个系列的总览页里有全特性索引、上一版本的迁移替换清单和推荐阅读顺序，建议从总览进入。

## 运行示例

示例不依赖任何构建系统，文件头注释里写了编译命令，直接单文件编译即可：

```bash
# C++11，并发相关的示例注意加 -pthread
g++ -std=c++11 -Wall -Wextra -pthread \
    docs/cpp11/cpp11_concurrency_demo.cpp -o /tmp/demo && /tmp/demo

# C++20 需要 g++ 13+，否则 <format> 不可用
g++ -std=c++20 -Wall -Wextra -pthread \
    docs/cpp20/cpp20_stdlib_demo.cpp -o /tmp/demo && /tmp/demo

# 模块示例是多文件的，用配套脚本编译
bash docs/cpp20/modules_demo/build.sh
```

每个系列的示例都严格只用该版本的设施，所以用对应的 `-std=` 编译能验证「这个特性确实是那个版本就有的」。

两个环境相关的坑：

- **C++17 并行算法需要 TBB。** libstdc++ 的并行后端是 Intel TBB，没装时 `std::execution::par`
  会静默退化为串行——编译运行都正常、结果也对，但不会加速。要真正并行：`sudo apt install libtbb-dev`，编译加 `-ltbb`。
- **C++20 模块在 GCC 13.3 上还不成熟。** 实测踩到五个坑，其中三个会触发编译器内部错误。
  模块篇如实记录了问题和绕行办法，但现阶段建议主力代码继续用 `#include`。

## 本地预览文档站

```bash
pip install -r requirements-docs.txt
mkdocs serve
```

打开 <http://127.0.0.1:8000>，改动 Markdown 后浏览器会自动刷新。

国内网络从官方源拉 `jieba`（19MB）容易超时，可以加镜像：

```bash
pip install -i https://pypi.tuna.tsinghua.edu.cn/simple -r requirements-docs.txt
```

## 目录结构

```
.
├── docs/                     # MkDocs 文档源，教程与配套 demo 放在一起
│   ├── index.md
│   ├── cpp11/                # *_overview.md、*_tutorial.md、*_demo.cpp
│   ├── cpp14/
│   ├── cpp17/
│   ├── cpp20/
│   │   └── modules_demo/     # 多文件模块示例（.cppm + build.sh）
│   ├── misc/                 # 跨版本专题
│   ├── stylesheets/extra.css # 站点配色与排版（四套主题）
│   └── javascripts/extra.js
├── cpp11/ cpp14/ cpp17/ cpp20/   # 早期零散练习代码，不在文档导航里
├── mkdocs.yml
├── requirements-docs.txt
└── .github/workflows/deploy-docs.yml
```

## 部署

推送到 `main` 且改动了 `docs/**`、`mkdocs.yml` 或 `requirements-docs.txt` 时，
GitHub Actions 会自动 `mkdocs build` 并发布到 GitHub Pages，也可以在 Actions 页面手动触发。
本地构建产物 `site/` 已被忽略，不需要提交。

## 许可

文档内容采用 [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) 许可，示例代码可自由使用。
