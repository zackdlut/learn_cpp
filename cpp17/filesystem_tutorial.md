# C++17 std::filesystem 模块教程

> 结合使用场景，介绍 C++17 文件系统库的基本原理、核心 API 与实战代码示例。

## 目录

- [1. 概述](#1-概述)
- [2. 基本原理](#2-基本原理)
- [3. 环境与编译](#3-环境与编译)
- [4. 核心类型](#4-核心类型)
- [5. path 路径操作](#5-path-路径操作)
- [6. 文件与目录状态查询](#6-文件与目录状态查询)
- [7. 目录遍历](#7-目录遍历)
- [8. 文件与目录操作](#8-文件与目录操作)
- [9. 错误处理](#9-错误处理)
- [10. 综合实战场景](#10-综合实战场景)
- [11. 常见陷阱与最佳实践](#11-常见陷阱与最佳实践)
- [12. 速查表](#12-速查表)

---

## 1. 概述

C++17 将 `std::filesystem`（源自 Boost.Filesystem）正式纳入标准库，提供了一套**跨平台**的文件系统操作接口。在此之前，操作文件和目录只能依赖：

- POSIX API（`opendir`、`stat`、`unlink`…）—— 平台相关、代码繁琐
- Windows API（`FindFirstFile`、`CreateDirectory`…）—— 仅限 Windows
- 第三方库（Boost.Filesystem）—— 需额外依赖

`std::filesystem` 统一了这些操作，让你用同一套代码在 Linux、Windows、macOS 上运行。

**典型使用场景：**

| 场景 | 相关能力 |
|------|----------|
| 遍历目录下所有文件（如批量处理图片） | `directory_iterator` / `recursive_directory_iterator` |
| 判断文件是否存在、获取文件大小 | `exists`、`file_size` |
| 创建/删除目录、复制/移动文件 | `create_directories`、`copy`、`rename`、`remove` |
| 路径拼接与解析（提取扩展名、文件名） | `path` 的成员函数 |
| 计算磁盘剩余空间 | `space` |
| 处理软链接、权限 | `symlink_status`、`permissions` |

---

## 2. 基本原理

`std::filesystem` 的设计核心是围绕 **`path`（路径）** 这一抽象展开的：

1. **`path` 只是对路径字符串的封装**，它本身不代表磁盘上真实存在的文件。你可以为一个不存在的文件构造 `path`。
2. **查询/操作函数才真正与操作系统交互**，例如 `exists(p)` 会去磁盘上确认。
3. **跨平台差异被内部处理**：例如 Windows 用 `\` 作分隔符、宽字符编码，而库会自动适配；`path::preferred_separator` 表示当前平台的首选分隔符。
4. **错误处理提供两套机制**：抛异常（`filesystem_error`）或通过 `std::error_code` 返回错误码（不抛异常）。

概念模型：

```
path (路径字符串抽象)
  │
  ├── 纯字符串解析：parent_path()、filename()、extension() ... (不访问磁盘)
  │
  └── 与文件系统交互的自由函数：exists()、file_size()、copy() ... (访问磁盘)
        │
        └── 返回 file_status / 抛出 filesystem_error / 填充 error_code
```

---

## 3. 环境与编译

**头文件与命名空间：**

```cpp
#include <filesystem>
namespace fs = std::filesystem;  // 常用别名，避免每次写 std::filesystem
```

**编译要求：**

```bash
# GCC / Clang，必须开启 C++17
g++ -std=c++17 main.cpp -o main

# GCC 8 及更早版本，需要额外链接 stdc++fs
g++ -std=c++17 main.cpp -o main -lstdc++fs

# Clang 早期版本可能需要
clang++ -std=c++17 main.cpp -o main -lc++fs
```

> GCC 9+ / Clang 9+ / MSVC 2019+ 已默认包含 filesystem，无需额外链接选项。

---

## 4. 核心类型

| 类型 | 说明 |
|------|------|
| `fs::path` | 路径对象，最核心的类型 |
| `fs::directory_entry` | 目录项，缓存了路径及其状态信息 |
| `fs::directory_iterator` | 单层目录迭代器 |
| `fs::recursive_directory_iterator` | 递归目录迭代器 |
| `fs::file_status` | 文件类型和权限信息 |
| `fs::file_type` | 枚举：`regular`、`directory`、`symlink`… |
| `fs::perms` | 权限枚举（类似 Unix 的 rwx） |
| `fs::space_info` | 磁盘容量信息（capacity/free/available） |
| `fs::filesystem_error` | 异常类型 |

---

## 5. path 路径操作

`path` 的这些操作**纯粹是字符串解析，不访问磁盘**。

```cpp
#include <filesystem>
#include <iostream>
namespace fs = std::filesystem;

int main() {
    fs::path p = "/home/user/docs/report.tar.gz";

    std::cout << "完整路径:   " << p << "\n";
    std::cout << "根名称:     " << p.root_name() << "\n";      // Windows 下如 "C:"
    std::cout << "根目录:     " << p.root_directory() << "\n"; // "/"
    std::cout << "父目录:     " << p.parent_path() << "\n";    // /home/user/docs
    std::cout << "文件名:     " << p.filename() << "\n";       // report.tar.gz
    std::cout << "主干:       " << p.stem() << "\n";           // report.tar
    std::cout << "扩展名:     " << p.extension() << "\n";      // .gz
    std::cout << "是否绝对:   " << p.is_absolute() << "\n";    // 1

    // 拼接路径：用 / 运算符（自动处理分隔符）
    fs::path dir = "/var/log";
    fs::path full = dir / "app" / "error.log";
    std::cout << "拼接结果:   " << full << "\n";  // /var/log/app/error.log

    // 修改扩展名 / 文件名
    fs::path cfg = "settings.json";
    cfg.replace_extension(".bak");
    std::cout << "换扩展名:   " << cfg << "\n";   // settings.bak

    // 遍历路径的每一段
    fs::path route = "/usr/local/bin";
    for (const auto& part : route)
        std::cout << "  段: " << part << "\n";    // "/", "usr", "local", "bin"

    return 0;
}
```

**常用成员函数速记：**

- `parent_path()` —— 去掉最后一段
- `filename()` —— 最后一段（含扩展名）
- `stem()` —— 文件名去掉扩展名
- `extension()` —— 扩展名（含 `.`）
- `operator/` —— 路径拼接
- `replace_extension()` / `replace_filename()` —— 就地替换
- `lexically_normal()` —— 规范化（消除 `..`、`.`，不访问磁盘）

---

## 6. 文件与目录状态查询

这些函数**会访问磁盘**。

```cpp
#include <filesystem>
#include <iostream>
namespace fs = std::filesystem;

int main() {
    fs::path p = "cpp17/filesystem.cpp";

    if (fs::exists(p)) {
        std::cout << "存在: " << p << "\n";

        if (fs::is_regular_file(p))
            std::cout << "  是普通文件, 大小: " << fs::file_size(p) << " 字节\n";
        if (fs::is_directory(p))
            std::cout << "  是目录\n";
        if (fs::is_symlink(p))
            std::cout << "  是符号链接\n";

        // 最后修改时间
        auto ftime = fs::last_write_time(p);
        // C++20 起可用 clock_cast 转 system_clock 更方便；C++17 常用下面近似方式
        std::cout << "  最后修改时间（file_time_type）已获取\n";
    } else {
        std::cout << "不存在: " << p << "\n";
    }

    return 0;
}
```

**判断函数一览：** `exists`、`is_regular_file`、`is_directory`、`is_symlink`、`is_empty`、`is_fifo`、`is_socket`、`is_block_file`、`is_character_file`。

---

## 7. 目录遍历

### 7.1 单层遍历

```cpp
#include <filesystem>
#include <iostream>
namespace fs = std::filesystem;

int main() {
    fs::path dir = ".";
    for (const auto& entry : fs::directory_iterator(dir)) {
        std::cout << entry.path();
        if (entry.is_directory())      std::cout << "  [目录]";
        else if (entry.is_regular_file()) std::cout << "  [" << entry.file_size() << " 字节]";
        std::cout << "\n";
    }
    return 0;
}
```

> `directory_entry` 缓存了状态，`entry.is_directory()`、`entry.file_size()` 比对 `path` 再次调用自由函数更高效。

### 7.2 递归遍历

```cpp
#include <filesystem>
#include <iostream>
namespace fs = std::filesystem;

int main() {
    fs::path root = ".";
    // 注意：depth() 是迭代器本身的成员，不是 directory_entry 的成员。
    // 若要用 depth()，需用显式迭代器写法（而非 range-based for）。
    for (auto it = fs::recursive_directory_iterator(root);
         it != fs::recursive_directory_iterator(); ++it) {
        std::string indent(it.depth() * 2, ' ');  // depth() 表示当前递归深度
        std::cout << indent << it->path().filename() << "\n";
    }
    return 0;
}
```

**控制递归：** `recursive_directory_iterator` 支持 `disable_recursion_pending()`（跳过进入当前目录）和 `pop()`（回退上一层），可用于跳过特定目录（如 `.git`、`node_modules`）。

---

## 8. 文件与目录操作

```cpp
#include <filesystem>
#include <iostream>
namespace fs = std::filesystem;

int main() {
    // 创建多级目录（类似 mkdir -p）
    fs::create_directories("build/output/logs");

    // 复制文件
    fs::copy_file("cpp17/filesystem.cpp", "build/output/backup.cpp",
                  fs::copy_options::overwrite_existing);

    // 递归复制整个目录
    fs::copy("cpp17", "build/cpp17_copy",
             fs::copy_options::recursive | fs::copy_options::overwrite_existing);

    // 重命名 / 移动
    fs::rename("build/output/backup.cpp", "build/output/renamed.cpp");

    // 删除单个文件/空目录，返回是否删除了东西
    bool removed = fs::remove("build/output/renamed.cpp");
    std::cout << "删除结果: " << removed << "\n";

    // 递归删除目录及其内容，返回删除的条目数
    std::uintmax_t n = fs::remove_all("build");
    std::cout << "递归删除了 " << n << " 个条目\n";

    // 当前工作目录
    std::cout << "当前目录: " << fs::current_path() << "\n";

    // 磁盘空间信息
    fs::space_info si = fs::space(".");
    std::cout << "容量: "   << si.capacity  / (1024*1024) << " MB\n";
    std::cout << "可用: "   << si.available / (1024*1024) << " MB\n";

    return 0;
}
```

**`copy_options` 常用值：** `overwrite_existing`、`skip_existing`、`update_existing`、`recursive`、`copy_symlinks`、`directories_only`。

---

## 9. 错误处理

`std::filesystem` 提供**两套错误处理方式**：

### 9.1 异常方式（默认）

```cpp
#include <filesystem>
#include <iostream>
namespace fs = std::filesystem;

int main() {
    try {
        fs::file_size("不存在的文件.txt");  // 抛出 fs::filesystem_error
    } catch (const fs::filesystem_error& e) {
        std::cerr << "错误: " << e.what() << "\n";
        std::cerr << "路径1: " << e.path1() << "\n";
        std::cerr << "错误码: " << e.code().message() << "\n";
    }
    return 0;
}
```

### 9.2 错误码方式（不抛异常，适合性能敏感或高频调用）

```cpp
#include <filesystem>
#include <iostream>
namespace fs = std::filesystem;

int main() {
    std::error_code ec;
    auto size = fs::file_size("不存在的文件.txt", ec);
    if (ec) {
        std::cerr << "获取大小失败: " << ec.message() << "\n";
    } else {
        std::cout << "大小: " << size << "\n";
    }
    return 0;
}
```

> **建议**：在循环中遍历大量文件、或对可能失败的操作，优先使用 `error_code` 版本，避免异常开销和意外中断。

---

## 10. 综合实战场景

### 场景 A：统计目录下某类文件的总大小

```cpp
#include <filesystem>
#include <iostream>
namespace fs = std::filesystem;

// 统计 dir 下所有指定扩展名文件的总字节数
std::uintmax_t total_size(const fs::path& dir, const std::string& ext) {
    std::uintmax_t total = 0;
    std::error_code ec;
    for (const auto& entry : fs::recursive_directory_iterator(dir, ec)) {
        if (entry.is_regular_file() && entry.path().extension() == ext) {
            total += entry.file_size();
        }
    }
    return total;
}

int main() {
    auto bytes = total_size(".", ".cpp");
    std::cout << "所有 .cpp 文件共 " << bytes << " 字节\n";
    return 0;
}
```

### 场景 B：按扩展名分类整理文件

```cpp
#include <filesystem>
#include <iostream>
namespace fs = std::filesystem;

// 将 src 目录下的文件按扩展名移动到 src/分类子目录
void organize(const fs::path& src) {
    for (const auto& entry : fs::directory_iterator(src)) {
        if (!entry.is_regular_file()) continue;

        std::string ext = entry.path().extension().string();
        if (ext.empty()) ext = "no_ext"; else ext = ext.substr(1); // 去掉点

        fs::path target_dir = src / ext;
        fs::create_directories(target_dir);
        fs::rename(entry.path(), target_dir / entry.path().filename());
    }
}

int main() {
    organize("downloads");
    return 0;
}
```

### 场景 C：查找并清理空目录

```cpp
#include <filesystem>
#include <iostream>
namespace fs = std::filesystem;

int main() {
    fs::path root = "project";
    // 收集后再删除，避免遍历过程中修改目录树
    std::vector<fs::path> empties;
    for (const auto& entry : fs::recursive_directory_iterator(root)) {
        if (entry.is_directory() && fs::is_empty(entry.path()))
            empties.push_back(entry.path());
    }
    for (const auto& dir : empties) {
        fs::remove(dir);
        std::cout << "已删除空目录: " << dir << "\n";
    }
    return 0;
}
```

---

## 11. 常见陷阱与最佳实践

1. **`path` 不等于真实文件**：构造 `path` 成功不代表文件存在，操作前先 `exists()` 检查。
2. **遍历中避免修改目录树**：在 `directory_iterator` 循环里直接删除/新建文件可能导致未定义行为；应先收集路径，循环结束后再操作。
3. **区分 `symlink_status` 与 `status`**：`status` 会跟随符号链接，`symlink_status` 返回链接本身的信息。
4. **优先使用 `error_code` 版本处理高频/可预期失败**，减少异常开销。
5. **路径编码问题**：Windows 下路径为宽字符，直接 `path.string()` 遇到非 ASCII 可能乱码，必要时用 `u8string()` 或 `wstring()`。
6. **用 `fs::path` 而非手动拼接字符串**：`dir / "file"` 会自动处理分隔符，跨平台更安全。
7. **`file_size` 只对普通文件有意义**：对目录调用行为未定义，先判断 `is_regular_file()`。
8. **编译记得加 `-std=c++17`**，老版本 GCC 还需 `-lstdc++fs`。

---

## 12. 速查表

| 需求 | 调用 |
|------|------|
| 拼接路径 | `p1 / p2` |
| 取文件名 / 扩展名 / 主干 | `p.filename()` / `p.extension()` / `p.stem()` |
| 取父目录 | `p.parent_path()` |
| 是否存在 | `fs::exists(p)` |
| 是否为文件/目录 | `fs::is_regular_file(p)` / `fs::is_directory(p)` |
| 文件大小 | `fs::file_size(p)` |
| 创建多级目录 | `fs::create_directories(p)` |
| 复制文件 | `fs::copy_file(a, b, opts)` |
| 递归复制 | `fs::copy(a, b, fs::copy_options::recursive)` |
| 移动/重命名 | `fs::rename(a, b)` |
| 删除文件/空目录 | `fs::remove(p)` |
| 递归删除 | `fs::remove_all(p)` |
| 单层遍历 | `fs::directory_iterator(dir)` |
| 递归遍历 | `fs::recursive_directory_iterator(dir)` |
| 当前工作目录 | `fs::current_path()` |
| 绝对路径 | `fs::absolute(p)` |
| 规范化路径（访问磁盘） | `fs::canonical(p)` |
| 磁盘空间 | `fs::space(p)` |
| 最后修改时间 | `fs::last_write_time(p)` |

---

> 参考：[cppreference - std::filesystem](https://en.cppreference.com/w/cpp/filesystem)
