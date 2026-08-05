# C++20 std::format 与日历时区

> 这两个特性都在填 C++ 的老坑。`std::format` 终于给了一个"既像 printf 那样简洁、又像 iostream 那样类型安全"的格式化方案，还带编译期格式串检查。chrono 的日历与时区扩展则让 C++ 第一次能在标准之内处理"2026 年 7 月最后一个星期五是几号"和"北京时间 15:00 是纽约几点"。
> 配套代码：[`cpp20_format_chrono_demo.cpp`](./cpp20_format_chrono_demo.cpp.html)（已用 `g++ 13.3 -std=c++20 -Wall -Wextra` 验证通过，零警告）

## 目录

- [1. std::format：为什么需要第三种格式化方式](#1-stdformat为什么需要第三种格式化方式)
- [2. 格式说明符](#2-格式说明符)
- [3. 编译期检查与 vformat](#3-编译期检查与-vformat)
- [4. format_to / formatted_size](#4-format_to--formatted_size)
- [5. 自定义类型的 formatter](#5-自定义类型的-formatter)
- [6. 日历类型](#6-日历类型)
- [7. 时间点与时长的格式化](#7-时间点与时长的格式化)
- [8. 时区](#8-时区)
- [9. 使用场景](#9-使用场景)
- [10. 代码示例](#10-代码示例)
- [11. 速查表](#11-速查表)

---

## 1. std::format：为什么需要第三种格式化方式

C++ 在此之前有两套格式化方案，各有硬伤。

**`printf` 快且简洁，但类型不安全。** 格式串和实参的对应关系完全靠程序员保证，错了就是未定义行为：

```cpp
printf("%d", 3.14);      // UB
printf("%s", 42);        // UB，通常直接崩溃
printf("%d %d", 1);      // UB，读了不存在的参数
```

GCC 的 `-Wformat` 能查一部分，但**只对字面量格式串有效**——格式串来自变量就完全查不了。而且 `printf` 无法扩展到自定义类型。

**`iostream` 类型安全，但啰嗦、慢，而且状态是粘滞的。** 想输出一个带格式的数字：

```cpp
std::cout << std::setw(10) << std::setfill('0') << std::hex << value;
```

四个操纵符，而且 `std::hex` 会**一直生效**到你改回来。实测这个陷阱：

```text
    os << hex << 255 << " " << 16  得到 "ff 10"（16 也被按十六进制输出了）
    std::format 每个替换域独立，不存在这个问题: ff 16
```

**`std::format` 同时拿到了两边的优点：**

```cpp
std::format("{:>10}", value);          // 简洁
std::format("{:d}", "abc");            // 编译期就报错
std::format("{}", my_custom_type);     // 可扩展
```

| | printf | iostream | std::format |
|---|---|---|---|
| 类型安全 | 否 | 是 | 是 |
| 格式串编译期检查 | 部分（仅字面量） | 不适用 | **是** |
| 简洁度 | 好 | 差 | 好 |
| 状态粘滞 | 无 | **有** | 无 |
| 自定义类型 | 不支持 | 支持（`operator<<`） | 支持（`formatter`） |
| 位置参数 | 不支持 | 不支持 | 支持 |
| 性能 | 快 | 慢 | 快 |

!!! note "`std::print` 是 C++23"
    C++20 只有 `std::format`（返回 `std::string`），要输出还得 `std::cout << std::format(...)`。直接打印的 `std::print` 是 C++23，需要 GCC 14+。

---

## 2. 格式说明符

语法是 `{索引:格式说明}`，两部分都可省略。

### 2.1 对齐与填充

```cpp
std::format("[{:<10}]", "abc");    // [abc       ]  左对齐
std::format("[{:>10}]", "abc");    // [       abc]  右对齐
std::format("[{:^10}]", "abc");    // [   abc    ]  居中
std::format("[{:*^10}]", "abc");   // [***abc****]  居中，* 填充
std::format("[{:0>6}]", 42);       // [000042]      0 左填充
```

填充字符写在对齐符**之前**。

### 2.2 数字格式

实测输出：

```text
    十进制 255   十六进制 ff   带前缀 0xff   大写 0XFF
    八进制 0377   二进制 0b11111111
    补零   0003.142   科学计数 3.141590e+04   通用 31415.9
    正号   +42 -42
```

| 说明符 | 含义 |
|--------|------|
| `d` / `x` / `X` / `o` / `b` | 十进制 / 十六进制 / 大写十六 / 八进制 / 二进制 |
| `#` | 加前缀（`0x` / `0` / `0b`） |
| `f` / `e` / `g` | 定点 / 科学计数 / 通用 |
| `.N` | 精度 |
| `+` | 总是显示符号 |
| `0` | 零填充 |

### 2.3 宽度和精度可以动态指定

```cpp
int w = 12, p = 4;
std::format("[{:{}.{}f}]", 3.14159265, w, p);   // [      3.1416]
```

嵌套的 `{}` 会消耗后续的参数。这是 `printf` 的 `%*.*f` 的类型安全版本。

### 2.4 其他

```cpp
std::format("{0} {1} {0}", "重复", "一次");    // 位置参数：重复 一次 重复
std::format("{{}}");                            // 转义花括号：输出 {}
std::format("{} {:d}", true, true);             // bool: true / 1
std::format("{} {:d}", 'A', 'A');               // char: A / 65
```

!!! warning "标准没有千分位分隔符"
    `std::format` 不提供 `1,234,567` 这样的分组输出（`{:L}` 依赖 locale 且行为不一致）。需要自己实现。

!!! warning "宽度按字符数算，不是显示宽度"
    这是中文场景的实际问题。实测：

    ```text
        [商品  ] <- "商品" 占 2 个字符，但终端上显示 4 列宽
        [Item    ] <- "Item" 占 4 个字符，显示也是 4 列宽
    ```

    两行的右括号对不齐。标准没有提供按显示宽度对齐的手段，做中文表格得自己算宽度（东亚全角字符按 2 计）再补空格。

---

## 3. 编译期检查与 vformat

### 3.1 格式串是 consteval 的

`std::format` 的第一个参数类型是 `std::format_string<Args...>`，它的构造函数是 `consteval` 的——**格式串必须在编译期就能解析，并且和实参类型对得上**。

```cpp
std::format("{:d}", "abc");    // 编译错误
std::format("{} {}", 1);       // 编译错误：参数不够
```

实测报错（g++ 13.3 逐字）：

```text
error: call to non-'constexpr' function 'void std::__format::__failed_to_parse_format_spec()'
error: call to non-'constexpr' function 'void std::__format::__invalid_arg_id_in_format_string()'
```

报错文本谈不上友好（libstdc++ 用"调用一个非 constexpr 函数"来制造编译错误），但**关键是编译期就拦住了**，而不是运行期 UB。

### 3.2 运行期格式串用 vformat

格式串来自配置文件、国际化资源之类的运行期来源时，`consteval` 检查就没法做了。这时用 `std::vformat`：

```cpp
std::string fmt = load_from_config();
std::cout << std::vformat(fmt, std::make_format_args(a, b));
```

代价是失去编译期检查，但**错误会抛 `std::format_error` 异常**，而不是未定义行为：

```text
    捕获 format_error: format error: failed to parse format-spec
```

比 `printf` 的"直接崩溃或输出垃圾"好得多。

---

## 4. format_to / formatted_size

`std::format` 返回 `std::string`，意味着一次堆分配。想避免可以用：

**`format_to`**：写进任意输出迭代器

```cpp
std::string buf;
std::format_to(std::back_inserter(buf), "写入 {} 和 {}", "A", 42);
```

**`format_to_n`**：限制写入长度，适合定长缓冲区

```cpp
char raw[16]{};
auto res = std::format_to_n(raw, sizeof(raw) - 1, "{}-{}-{}", "abcdef", "ghijkl", "mnopqr");
```

实测：

```text
  format_to_n(缓冲区 15 字节) -> "abcdef-ghijkl-m"
    实际写入 15 字节，完整输出需要 20 字节
```

返回的 `res.size` 是**完整输出所需的长度**（而不是实际写入的），可以据此判断是否被截断——这个设计和 `snprintf` 一致。

**`formatted_size`**：先算长度再一次性分配

```cpp
auto n = std::formatted_size("{}-{}", "hello", 12345);   // 11
```

---

## 5. 自定义类型的 formatter

特化 `std::formatter<T>`，实现两个函数：

```cpp
template <>
struct std::formatter<Point> {
    bool polar = false;

    // 解析 {:...} 里冒号后面那段，返回停止位置的迭代器
    constexpr auto parse(std::format_parse_context& ctx) {
        auto it = ctx.begin();
        if (it != ctx.end() && *it == 'p') { polar = true; ++it; }
        if (it != ctx.end() && *it != '}')
            throw std::format_error("Point 只支持空格式或 'p'");
        return it;
    }

    // 把结果写到 ctx.out()
    auto format(const Point& p, std::format_context& ctx) const {
        if (polar) {
            double r = std::sqrt(p.x * p.x + p.y * p.y);
            double a = std::atan2(p.y, p.x);
            return std::format_to(ctx.out(), "(r={:.3f}, θ={:.3f})", r, a);
        }
        return std::format_to(ctx.out(), "({:.2f}, {:.2f})", p.x, p.y);
    }
};
```

实测：

```text
    默认格式 (3.00, 4.00)
    极坐标   (r=5.000, θ=0.927)
```

要点：

- `parse` 必须是 `constexpr`（编译期检查要用它），并且**必须返回指向 `}` 的迭代器**，否则报"格式串解析失败"
- `format` 应该是 `const` 的
- 不需要自定义格式说明时，**最省事的做法是继承 `std::formatter<std::string>`**，复用它的 `parse`：

```cpp
template <>
struct std::formatter<Point> : std::formatter<std::string> {
    auto format(const Point& p, std::format_context& ctx) const {
        return std::formatter<std::string>::format(
            std::format("({}, {})", p.x, p.y), ctx);
    }
};
```

这样连 `{:>20}` 这种对齐说明符都自动支持了。

---

## 6. 日历类型

C++20 给 `<chrono>` 加了一整套日历类型。核心是 `year`、`month`、`day` 三个强类型，用 `/` 运算符组合成 `year_month_day`。

### 6.1 三种等价写法

```cpp
year_month_day d1{2026y, July, 31d};
year_month_day d2 = 2026y / July / 31;      // 最常用
year_month_day d3 = July / 31 / 2026;       // 美式顺序也支持
```

`/` 在这里被重载成"日期组合"，看起来奇怪但读起来很自然。`2026y`、`31d` 是字面量后缀，`July` 是预定义常量。

### 6.2 有效性检查

日历类型**允许表示无效日期**，用 `.ok()` 检查：

```text
  2026-02-30 有效吗? false
  2024-02-29 有效吗? true（2024 是闰年）
```

这是刻意的设计：先构造再检查，比构造时抛异常更灵活（比如日期运算的中间结果可以暂时无效）。

### 6.3 星期与"第 n 个星期几"

星期要通过 `sys_days` 转换：

```cpp
weekday wd{sys_days{2026y / July / 31}};    // Fri
```

"第 n 个星期几"和"最后一个星期几"有专门语法：

```text
  2026 年 2 月最后一天: 2026-02-28          // 2026y/February/last
  2026 年 7 月第 2 个星期二: 2026-07-14      // 2026y/July/Tuesday[2]
  2026 年 7 月最后一个星期五: 2026-07-31     // 2026y/July/Friday[last]
```

"每月第三个星期四"这种排期需求，以前得手写一堆取模运算。

### 6.4 日期运算

```text
    基准日        2026-07-31
    + 100 天      2026-11-08
    + 3 个月      2026-10-31
    + 1 年        2027-07-31
    2026-01-01 到 2026-07-31 相差 211 天
```

**天数运算在 `sys_days` 上做**（它本质是个 `time_point`，加减是纯算术）；**月份和年份运算在 `year_month_day` 上做**（它们是日历概念，长度不固定）。

!!! warning "加月份可能得到无效日期"
    ```text
        2026-01-31 + 1 个月 = 2026-02-31 is not a valid date，ok()=false
    ```
    标准**不替你决定**该退到 2 月 28 日还是进到 3 月 3 日——不同业务的答案不一样。常见做法是取月末：
    ```cpp
    auto d = ymd + months{1};
    if (!d.ok()) d = d.year() / d.month() / last;
    ```

---

## 7. 时间点与时长的格式化

`<chrono>` 的类型现在都能直接进 `std::format`：

```text
  默认输出        : 2026-07-31 07:05:42
  {:%F %T}        : 2026-07-31 07:05:42
  {:%Y-%m-%d}     : 2026-07-31
  {:%H:%M:%S}     : 07:05:42
  {:%j} 年内第几天 : 212
  {:%A %B}        : Friday July
```

常用转换说明符：`%F`（`%Y-%m-%d`）、`%T`（`%H:%M:%S`）、`%Y %m %d %H %M %S`、`%j` 年内天数、`%A` 星期全名、`%B` 月份全名、`%Z` 时区缩写、`%z` UTC 偏移。

### 精度陷阱

libstdc++ 的 `system_clock` 是**纳秒精度**，直接格式化会带一长串小数：

```text
    不做 floor 直接格式化 %T 会带小数: 07:05:42.794279520
    floor<seconds> 之后          : 07:05:42
    floor<milliseconds> 之后     : 07:05:42.794
```

**输出前先 `floor` 到需要的精度**，这几乎总是你想要的。

### 时长也能格式化

```text
    42s / 3min / 7h / 250ms
    duration_cast<hours>(90min) = 1h（整数除法，截断）
    转成 double 小时            = 1.5h（不丢精度）
```

`duration` 格式化时会自动带单位后缀。注意 `duration_cast` 到更粗的单位是**截断**的，要保留小数得转成浮点表示的 duration。

计时的标准写法：

```cpp
auto t0 = std::chrono::steady_clock::now();
// ... 被测代码 ...
auto t1 = std::chrono::steady_clock::now();
std::format("{}", duration_cast<microseconds>(t1 - t0));   // 3608us
```

计时一定用 `steady_clock`，它保证单调递增；`system_clock` 会被 NTP 校时和用户改系统时间影响。

---

## 8. 时区

C++20 引入了 IANA 时区数据库的标准接口。这是 chrono 扩展里最实用的部分。

### 8.1 基本用法

```cpp
const time_zone* here = current_zone();
zoned_time local{here, system_clock::now()};
zoned_time tokyo{"Asia/Tokyo", system_clock::now()};
```

实测：

```text
  当前时区        : Asia/Shanghai
  UTC 时间        : 2026-07-31 07:05:42
  本地时间        : 2026-07-31 15:05:42 CST

  同一时刻在不同时区:
    Asia/Shanghai          2026-07-31 15:05 CST（UTC+0800）
    Asia/Tokyo             2026-07-31 16:05 JST（UTC+0900）
    Europe/London          2026-07-31 08:05 BST（UTC+0100）
    America/New_York       2026-07-31 03:05 EDT（UTC-0400）
    America/Los_Angeles    2026-07-31 00:05 PDT（UTC-0700）
```

### 8.2 三种时间的区别

理解这三个类型是用好时区的关键：

| 类型 | 含义 | 是否有歧义 |
|------|------|-----------|
| `sys_time` | UTC 时间点，全球唯一 | 无歧义 |
| `local_time` | "墙上时钟"读数，不带时区 | **有歧义**（不知道哪个时区） |
| `zoned_time` | `local_time` + `time_zone` | 无歧义 |

从本地时间反推 UTC：

```cpp
local_time<seconds> lt = local_days{2026y / August / 1} + 9h + 30min;
zoned_time sh{"Asia/Shanghai", lt};
sh.get_sys_time();     // 对应的 UTC
```

实测：

```text
  「上海时间 2026-08-01 09:30」对应的 UTC 与纽约时间:
    上海   2026-08-01 09:30 CST
    UTC    2026-08-01 01:30
    纽约   2026-07-31 21:30 EDT
```

注意纽约那天还是**前一天**——跨时区排期最容易出错的地方，标准库替你算对了。

### 8.3 夏令时自动处理

```text
    UTC 2026-01-15 12:00 -> 纽约 07:00 EST（UTC-0500）
    UTC 2026-07-15 12:00 -> 纽约 08:00 EDT（UTC-0400）
```

同一个时区，冬季是 EST（UTC-5），夏季是 EDT（UTC-4）。这套规则每年都在变（各国政策调整），所以时区数据库需要跟随系统更新。

!!! danger "夏令时切换时刻的歧义"
    夏令时"回拨"那一小时，本地时间会出现**两次**；"前拨"时有一小时**不存在**。用 `local_time` 构造 `zoned_time` 时，这两种情况会抛 `ambiguous_local_time` 或 `nonexistent_local_time` 异常。做排期系统必须处理，或者用 `choose::earliest` / `choose::latest` 指定策略：
    ```cpp
    zoned_time zt{"America/New_York", lt, choose::earliest};
    ```

### 8.4 依赖系统 tzdata

libstdc++ 的实现读取系统的 `/usr/share/zoneinfo`。容器镜像里常常没装 `tzdata`，这时 `current_zone()` 会抛异常。示例代码把时区部分包在 `try/catch` 里就是为此：

```bash
apt install tzdata        # Debian/Ubuntu
```

---

## 9. 使用场景

### 9.1 日志

`std::format` 最直接的用武之地——类型安全、简洁、性能好：

```cpp
std::cout << std::format("[{:%F %T}] {:<5} {}\n", timestamp, level, message);
```

实测输出：

```text
    [2026-07-31 14:03:27] INFO  服务启动
    [2026-07-31 14:03:29] WARN  连接池接近上限
    [2026-07-31 14:03:32] ERROR 上游超时
```

### 9.2 对齐的表格输出

```cpp
std::format("{:<12}{:>6}{:>12.2f}{:>12.2f}\n", name, qty, price, subtotal);
```

```text
    Item           Qty       Price    Subtotal
    ------------------------------------------
    Widget          12        9.99      119.88
    Gadget           3      129.50      388.50
    Doohickey      250        0.75      187.50
```

### 9.3 日期计算

年龄、账期、到期日、"每月最后一个工作日"这类计算，以前要么手写要么引入 Boost.DateTime / Howard Hinnant 的 date 库，现在标准里就有。

### 9.4 跨时区排期

```text
  跨时区会议（北京时间 2026-08-05 15:00）:
    Asia/Shanghai        08-05 15:00 CST
    Europe/Berlin        08-05 09:00 CEST
    America/New_York     08-05 03:00 EDT
```

### 9.5 什么时候还得用别的

- **需要 `std::print`**（直接输出、不构造 string）→ C++23
- **需要 locale 敏感的数字分组**（`1,234,567`）→ 自己实现或用 `iostream` 的 locale
- **需要按终端显示宽度对齐中文**→ 自己算宽度
- **极致性能的日志**→ 专用库（spdlog、fmtlib 的编译期格式化）仍有优势

---

## 10. 代码示例

完整可运行代码见 [`cpp20_format_chrono_demo.cpp`](./cpp20_format_chrono_demo.cpp.html)：

```bash
g++ -std=c++20 -Wall -Wextra cpp20_format_chrono_demo.cpp -o demo && ./demo
```

示例包含 7 个小节：格式说明符全览、与 printf/iostream 的对比（含粘滞状态实测）、`format_to`/`formatted_size`/自定义 formatter、日历类型与日期运算、时间点与时长格式化（含精度陷阱）、时区与夏令时、四个实战场景。

---

## 11. 速查表

**format 基本**

```cpp
std::format("{} {}", a, b);              // 顺序
std::format("{0} {1} {0}", a, b);        // 位置
std::format("{{}}");                     // 转义花括号
std::vformat(runtime_fmt, std::make_format_args(a, b));   // 运行期格式串
```

**格式说明符 `{:[[fill]align][sign][#][0][width][.prec][type]}`**

| 位置 | 可选值 | 说明 |
|------|--------|------|
| align | `<` `>` `^` | 左/右/居中，前面可加填充字符 |
| sign | `+` `-` ` ` | 符号显示方式 |
| `#` | — | 加进制前缀 |
| width | 数字 或 `{}` | 最小宽度 |
| .prec | `.数字` 或 `.{}` | 精度 |
| type | `d x X o b f e g s c` | 类型 |

**输出目标**

```cpp
std::format(...)                                    // -> std::string
std::format_to(std::back_inserter(s), ...)          // -> 迭代器
std::format_to_n(buf, n, ...)                       // -> {out, size}
std::formatted_size(...)                            // -> 所需长度
```

**日历**

```cpp
2026y / July / 31                    // year_month_day
2026y / February / last              // 当月最后一天
2026y / July / Tuesday[2]            // 第 2 个星期二
2026y / July / Friday[last]          // 最后一个星期五
ymd.ok()                             // 有效性检查
weekday{sys_days{ymd}}               // 星期
sys_days{ymd} + days{100}            // 天数运算
ymd + months{3} / years{1}           // 月/年运算（可能无效）
(sys_days{b} - sys_days{a}).count()  // 相差天数
```

**时间格式化**

```cpp
std::format("{:%F %T}", floor<seconds>(tp));   // 记得先 floor
%F=%Y-%m-%d   %T=%H:%M:%S   %j=年内天数
%A=星期全名   %B=月份全名   %Z=时区缩写   %z=UTC 偏移
```

**时区**

```cpp
current_zone()                                   // 本地时区
zoned_time{"Asia/Tokyo", sys_tp}                 // UTC -> 时区
zoned_time{"Asia/Shanghai", local_tp}            // 本地读数 -> 带时区
zt.get_sys_time()                                // 取回 UTC
zoned_time{zone, lt, choose::earliest}           // 处理夏令时歧义
```

**常见坑**

| 坑 | 后果 | 对策 |
|----|------|------|
| 直接格式化 `system_clock::now()` | 输出带 9 位小数 | 先 `floor<seconds>` |
| 中文列头用 `{:<8}` 对齐 | 对不齐 | 自己按显示宽度补空格 |
| `duration_cast` 到粗单位 | 截断丢精度 | 转成浮点 duration |
| 用 `system_clock` 计时 | 可能倒流 | 用 `steady_clock` |
| 容器里没装 tzdata | `current_zone()` 抛异常 | 安装 tzdata 或捕获异常 |
| 自定义 `formatter::parse` 没返回 `}` 位置 | 解析失败 | 返回指向 `}` 的迭代器 |
| 加月份后不检查 `ok()` | 得到 2 月 31 日 | 检查并按业务规则修正 |

**与其他 C++20 特性的关系**

- `std::format` 的编译期检查依赖 [`consteval`](./cpp20_core_language_tutorial.md#4-consteval-与-constinit)
- chrono 的日历类型大量使用 [`<=>`](./cpp20_core_language_tutorial.md#2-三路比较运算符) 生成比较
- `std::print`（C++23）和 `std::format` 的关系，类似 `std::println` 之于 `format`
