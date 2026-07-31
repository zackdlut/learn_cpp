// C++20 std::format 与日历/时区示例
//
// 编译：g++ -std=c++20 -Wall -Wextra cpp20_format_chrono_demo.cpp -o demo && ./demo
// 环境：g++ 13.3 / Ubuntu 24.04，零警告
//
// 配套文档：cpp20_format_chrono_tutorial.md
//
// 注意：本文件用到的 <format> 需要 GCC 13+ / Clang 17+ / MSVC 19.29+。
//      std::print（C++23）在 GCC 13 上不可用，所以统一用 std::cout << std::format(...)。

#include <chrono>
#include <cmath>
#include <cstdio>
#include <format>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

static void title(const char* s) {
    std::cout << "\n========== " << s << " ==========\n";
}

// ============================================================
// 1. 基本用法与格式说明符
// ============================================================
namespace part1 {

void run() {
    title("1. std::format 基本用法");

    std::cout << std::format("  简单替换      : {} + {} = {}\n", 2, 3, 2 + 3);
    std::cout << std::format("  位置参数      : {0} {1} {0}\n", "重复", "一次");

    std::cout << "\n  对齐与填充（^ 居中，< 左对齐，> 右对齐）:\n";
    std::cout << std::format("    [{:<10}] 左对齐\n", "abc");
    std::cout << std::format("    [{:>10}] 右对齐\n", "abc");
    std::cout << std::format("    [{:^10}] 居中\n", "abc");
    std::cout << std::format("    [{:*^10}] 居中，用 * 填充\n", "abc");
    std::cout << std::format("    [{:0>6}] 用 0 左填充\n", 42);

    std::cout << "\n  数字格式:\n";
    std::cout << std::format("    十进制 {:d}   十六进制 {:x}   带前缀 {:#x}   大写 {:#X}\n",
                             255, 255, 255, 255);
    std::cout << std::format("    八进制 {:#o}   二进制 {:#b}\n", 255, 255);
    std::cout << std::format("    补零   {:08.3f}   科学计数 {:e}   通用 {:g}\n",
                             3.14159, 31415.9, 31415.9);
    std::cout << std::format("    正号   {:+d} {:+d}   千分位需自己实现（标准未提供）\n", 42, -42);

    std::cout << "\n  精度与宽度可以用参数动态指定:\n";
    int w = 12, p = 4;
    std::cout << std::format("    [{:{}.{}f}]  (宽度={}, 精度={})\n", 3.14159265, w, p, w, p);

    std::cout << "\n  其他类型:\n";
    std::cout << std::format("    bool  默认 {} / 数字 {:d}\n", true, true);
    std::cout << std::format("    char  默认 {} / 数字 {:d}\n", 'A', 'A');
    std::cout << std::format("    指针  {}\n", static_cast<void*>(nullptr));
    std::cout << std::format("    转义花括号 {{}} 用双写\n");
}

}  // namespace part1

// ============================================================
// 2. 类型安全：与 printf 的对比
// ============================================================
namespace part2 {

void run() {
    title("2. 类型安全与编译期检查");

    std::cout << "  printf 的问题：格式串与实参类型不匹配是未定义行为。\n";
    std::cout << "    printf(\"%d\", 3.14);        // UB，GCC 靠 -Wformat 才能警告\n";
    std::cout << "    printf(\"%s\", 42);          // UB，通常直接崩溃\n";
    std::cout << "    printf(\"%d %d\", 1);        // UB，读了不存在的参数\n";
    std::cout << "  而且 -Wformat 只对「字面量格式串」有效，格式串来自变量就查不了。\n";

    std::cout << "\n  std::format 的格式串在编译期检查（它是 consteval 的 format_string）：\n";
    std::cout << "    std::format(\"{:d}\", \"abc\");   // 编译错误，不是运行期崩溃\n";
    std::cout << "    实测报错（g++ 13.3 逐字）：\n";
    std::cout << "      error: call to non-'constexpr' function\n";
    std::cout << "             'void std::__format::__failed_to_parse_format_spec()'\n";

    std::cout << "\n  格式串正确但参数不够也是编译期错误：\n";
    std::cout << "    std::format(\"{} {}\", 1);      // 编译错误\n";
    std::cout << "      error: call to non-'constexpr' function\n";
    std::cout << "             'void std::__format::__invalid_arg_id_in_format_string()'\n";
    std::cout << "    报错文本不算友好，但关键是「编译期就拦住了」。\n";

    std::cout << "\n  运行期才能确定的格式串用 std::vformat（放弃编译期检查）：\n";
    std::string runtime_fmt = "  {} 和 {}\n";
    std::cout << std::vformat(runtime_fmt, std::make_format_args("甲", "乙"));
    std::cout << "    格式串错误时 vformat 抛 std::format_error，而不是 UB。\n";

    try {
        std::string bad = "{:d}";
        std::cout << std::vformat(bad, std::make_format_args("不是数字"));
    } catch (const std::format_error& e) {
        std::cout << "    捕获 format_error: " << e.what() << "\n";
    }

    std::cout << "\n  三者对比：\n";
    std::cout << "    printf      : 快，但类型不安全、不可扩展、不支持位置参数\n";
    std::cout << "    iostream    : 类型安全，但啰嗦、状态是粘滞的、慢\n";
    std::cout << "    std::format : 类型安全 + 编译期检查 + 简洁 + 可扩展\n";

    std::cout << "\n  iostream 的「粘滞状态」问题：\n";
    std::ostringstream os;
    os << std::hex << 255 << " " << 16;
    std::cout << "    os << hex << 255 << \" \" << 16  得到 \"" << os.str()
              << "\"（16 也被按十六进制输出了）\n";
    std::cout << "    std::format 每个替换域独立，不存在这个问题: "
              << std::format("{:x} {}", 255, 16) << "\n";
}

}  // namespace part2

// ============================================================
// 3. format_to / formatted_size / 自定义 formatter
// ============================================================
namespace part3 {

struct Point {
    double x, y;
};

}  // namespace part3

// 自定义类型的格式化：特化 std::formatter
template <>
struct std::formatter<part3::Point> {
    // 支持 {:p} 极坐标 / 默认笛卡尔
    bool polar = false;

    constexpr auto parse(std::format_parse_context& ctx) {
        auto it = ctx.begin();
        if (it != ctx.end() && *it == 'p') {
            polar = true;
            ++it;
        }
        if (it != ctx.end() && *it != '}') {
            throw std::format_error("Point 只支持空格式或 'p'");
        }
        return it;
    }

    auto format(const part3::Point& p, std::format_context& ctx) const {
        if (polar) {
            double r = std::sqrt(p.x * p.x + p.y * p.y);
            double a = std::atan2(p.y, p.x);
            return std::format_to(ctx.out(), "(r={:.3f}, θ={:.3f})", r, a);
        }
        return std::format_to(ctx.out(), "({:.2f}, {:.2f})", p.x, p.y);
    }
};

namespace part3 {

void run() {
    title("3. format_to / formatted_size / 自定义 formatter");

    // format_to：写进任意输出迭代器，避免构造临时 string
    std::string buf;
    std::format_to(std::back_inserter(buf), "写入 {} 和 {}", "A", 42);
    std::cout << "  format_to(back_inserter(str), ...) -> \"" << buf << "\"\n";

    // format_to_n：限制写入长度
    char raw[16]{};
    auto res = std::format_to_n(raw, sizeof(raw) - 1, "{}-{}-{}", "abcdef", "ghijkl", "mnopqr");
    std::cout << "  format_to_n(缓冲区 15 字节) -> \"" << raw << "\"\n";
    std::cout << "    实际写入 " << (res.out - raw) << " 字节，完整输出需要 "
              << res.size << " 字节\n";

    // formatted_size：先算长度再分配
    auto n = std::formatted_size("{}-{}", "hello", 12345);
    std::cout << "  formatted_size(\"{}-{}\", ...) = " << n << " 字节\n";

    // 自定义 formatter
    Point p{3.0, 4.0};
    std::cout << "\n  自定义 formatter:\n";
    std::cout << std::format("    默认格式 {}\n", p);
    std::cout << std::format("    极坐标   {:p}\n", p);

    std::vector<Point> pts{{1, 1}, {0, 2}, {-3, 4}};
    std::cout << "    容器里的自定义类型: ";
    for (const auto& q : pts) std::cout << std::format("{} ", q);
    std::cout << "\n";

    std::cout << "\n  写 formatter 只需两个函数：\n";
    std::cout << "    parse(ctx)  解析 {:...} 里冒号后面那段，返回停止位置的迭代器\n";
    std::cout << "    format(v, ctx) 把结果写到 ctx.out()\n";
    std::cout << "  最省事的做法是继承 std::formatter<std::string> 复用它的 parse。\n";
}

}  // namespace part3

// ============================================================
// 4. 日历类型
// ============================================================
namespace part4 {

using namespace std::chrono;

void run() {
    title("4. 日历类型");

    // 三种等价写法
    year_month_day d1{2026y, July, 31d};
    year_month_day d2 = 2026y / July / 31;
    year_month_day d3 = July / 31 / 2026;

    std::cout << std::format("  三种构造写法等价: {} / {} / {}\n", d1, d2, d3);
    std::cout << std::format("  年={} 月={} 日={}\n", d1.year(), d1.month(), d1.day());

    // 星期：要先转成 sys_days
    weekday wd{sys_days{d1}};
    std::cout << std::format("  2026-07-31 是星期 {}（weekday 编号 {}）\n",
                             wd, wd.c_encoding());

    // 有效性检查
    year_month_day bad = 2026y / February / 30;
    std::cout << std::format("  2026-02-30 有效吗? {}\n", bad.ok());
    std::cout << std::format("  2024-02-29 有效吗? {}（2024 是闰年）\n",
                             (2024y / February / 29d).ok());

    // last / 第 n 个星期几
    auto last_day = 2026y / February / last;
    std::cout << std::format("\n  2026 年 2 月最后一天: {}\n", year_month_day{last_day});
    auto second_tuesday = 2026y / July / Tuesday[2];
    std::cout << std::format("  2026 年 7 月第 2 个星期二: {}\n",
                             year_month_day{sys_days{second_tuesday}});
    auto last_friday = 2026y / July / Friday[last];
    std::cout << std::format("  2026 年 7 月最后一个星期五: {}\n",
                             year_month_day{sys_days{last_friday}});

    // 日期运算
    std::cout << "\n  日期运算:\n";
    sys_days base = sys_days{2026y / July / 31};
    std::cout << std::format("    基准日        {}\n", year_month_day{base});
    std::cout << std::format("    + 100 天      {}\n", year_month_day{base + days{100}});
    std::cout << std::format("    + 3 个月      {}\n", year_month_day{2026y / July / 31 + months{3}});
    std::cout << std::format("    + 1 年        {}\n", year_month_day{2026y / July / 31 + years{1}});

    // 两个日期相差多少天
    sys_days a = sys_days{2026y / January / 1};
    sys_days b = sys_days{2026y / July / 31};
    std::cout << std::format("    2026-01-01 到 2026-07-31 相差 {} 天\n", (b - a).count());

    std::cout << "\n  注意 months/years 是「平均长度」的时长单位，加月份可能得到无效日期：\n";
    auto tricky = 2026y / January / 31 + months{1};
    std::cout << std::format("    2026-01-31 + 1 个月 = {}，ok()={}\n",
                             year_month_day{tricky}, year_month_day{tricky}.ok());
    std::cout << "    需要自己决定策略，常用 sys_days{ymd.year()/ymd.month()/last} 取月末。\n";
}

}  // namespace part4

// ============================================================
// 5. 时间点、时长与格式化
// ============================================================
namespace part5 {

using namespace std::chrono;

void run() {
    title("5. 时间点与时长的格式化");

    auto now = system_clock::now();
    auto now_s = floor<seconds>(now);

    std::cout << std::format("  默认输出        : {}\n", now_s);
    std::cout << std::format("  {{:%F %T}}        : {:%F %T}\n", now_s);
    std::cout << std::format("  {{:%Y-%m-%d}}     : {:%Y-%m-%d}\n", now_s);
    std::cout << std::format("  {{:%H:%M:%S}}     : {:%H:%M:%S}\n", now_s);
    std::cout << std::format("  {{:%j}} 年内第几天 : {:%j}\n", now_s);
    std::cout << std::format("  {{:%A %B}}        : {:%A %B}\n", now_s);

    std::cout << "\n  注意精度：system_clock 在 libstdc++ 上是纳秒精度，\n";
    std::cout << std::format("    不做 floor 直接格式化 %T 会带小数: {:%T}\n", now);
    std::cout << std::format("    floor<seconds> 之后          : {:%T}\n", now_s);
    std::cout << std::format("    floor<milliseconds> 之后     : {:%T}\n", floor<milliseconds>(now));

    std::cout << "\n  时长（duration）也能直接格式化，带单位后缀:\n";
    std::cout << std::format("    {} / {} / {} / {}\n",
                             42s, 3min, 7h, 250ms);
    std::cout << std::format("    duration_cast<hours>(90min) = {}（整数除法，截断）\n",
                             duration_cast<hours>(90min));
    std::cout << std::format("    转成 double 小时            = {}（不丢精度）\n",
                             duration_cast<duration<double, std::ratio<3600>>>(90min));

    std::cout << "\n  计时:\n";
    auto t0 = steady_clock::now();
    volatile long long acc = 0;
    for (int i = 0; i < 3'000'000; ++i) acc += i;
    auto t1 = steady_clock::now();
    std::cout << std::format("    3e6 次累加耗时 {}\n", duration_cast<microseconds>(t1 - t0));
    std::cout << std::format("    换算成毫秒     {:.3f}\n",
                             duration<double, std::milli>(t1 - t0).count());
}

}  // namespace part5

// ============================================================
// 6. 时区
// ============================================================
namespace part6 {

using namespace std::chrono;

void run() {
    title("6. 时区");

    auto now = floor<seconds>(system_clock::now());

    try {
        const time_zone* here = current_zone();
        std::cout << std::format("  当前时区        : {}\n", here->name());
        std::cout << std::format("  UTC 时间        : {:%F %T}\n", now);

        zoned_time local{here, now};
        std::cout << std::format("  本地时间        : {:%F %T %Z}\n", local);

        std::cout << "\n  同一时刻在不同时区:\n";
        for (const char* zone : {"Asia/Shanghai", "Asia/Tokyo", "Europe/London",
                                 "America/New_York", "America/Los_Angeles"}) {
            zoned_time zt{zone, now};
            std::cout << std::format("    {:<22} {:%F %H:%M} {:%Z}（UTC{:%z}）\n",
                                     zone, zt, zt, zt);
        }

        // 反过来：本地时间 -> UTC
        std::cout << "\n  「上海时间 2026-08-01 09:30」对应的 UTC 与纽约时间:\n";
        local_time<seconds> lt = local_days{2026y / August / 1} + 9h + 30min;
        zoned_time sh{"Asia/Shanghai", lt};
        std::cout << std::format("    上海   {:%F %H:%M %Z}\n", sh);
        std::cout << std::format("    UTC    {:%F %H:%M}\n", sh.get_sys_time());
        zoned_time ny{"America/New_York", sh.get_sys_time()};
        std::cout << std::format("    纽约   {:%F %H:%M %Z}\n", ny);

        std::cout << "\n  夏令时会被自动处理。纽约在 3 月和 11 月切换 EST/EDT:\n";
        for (auto d : {2026y / January / 15, 2026y / July / 15}) {
            zoned_time z{"America/New_York", sys_days{d} + 12h};
            std::cout << std::format("    UTC {:%F} 12:00 -> 纽约 {:%H:%M %Z}（UTC{:%z}）\n",
                                     d, z, z, z);
        }

    } catch (const std::exception& e) {
        std::cout << "  时区数据库不可用: " << e.what() << "\n";
        std::cout << "  libstdc++ 需要系统安装 tzdata（Ubuntu: apt install tzdata）。\n";
    }
}

}  // namespace part6

// ============================================================
// 7. 实战
// ============================================================
namespace part7 {

using namespace std::chrono;

// 计算周岁
static int age_of(year_month_day birth, year_month_day today) {
    int a = int(today.year()) - int(birth.year());
    if (today.month() < birth.month() ||
        (today.month() == birth.month() && today.day() < birth.day())) {
        --a;
    }
    return a;
}

struct LogEntry {
    sys_seconds ts;
    std::string level;
    std::string msg;
};

void run() {
    title("7. 实战");

    // --- 年龄计算 ---
    year_month_day birth = 1995y / March / 20;
    year_month_day today = 2026y / July / 31;
    std::cout << std::format("  生于 {}，到 {} 时 {} 周岁\n", birth, today,
                             age_of(birth, today));

    // --- 格式化对齐的表格 ---
    std::cout << "\n  对齐的表格输出:\n";
    struct Row { const char* name; int qty; double price; };
    std::vector<Row> rows{{"Widget", 12, 9.99}, {"Gadget", 3, 129.5}, {"Doohickey", 250, 0.75}};

    std::cout << std::format("    {:<12}{:>6}{:>12}{:>12}\n", "Item", "Qty", "Price", "Subtotal");
    std::cout << "    " << std::string(42, '-') << "\n";
    double total = 0;
    for (const auto& r : rows) {
        double sub = r.qty * r.price;
        total += sub;
        std::cout << std::format("    {:<12}{:>6}{:>12.2f}{:>12.2f}\n",
                                 r.name, r.qty, r.price, sub);
    }
    std::cout << "    " << std::string(42, '-') << "\n";
    std::cout << std::format("    {:<12}{:>6}{:>12}{:>12.2f}\n", "Total", "", "", total);

    // 中文宽度问题：format 按「字符数」而非「终端显示宽度」计算
    std::cout << "\n  中文对齐的坑（format 数的是字符数，不是显示宽度）:\n";
    std::cout << std::format("    [{:<8}] <- \"商品\" 占 2 个字符，但终端上显示 4 列宽\n", "商品");
    std::cout << std::format("    [{:<8}] <- \"Item\" 占 4 个字符，显示也是 4 列宽\n", "Item");
    std::cout << "    两行的右括号对不齐。标准没有提供按显示宽度对齐的手段，\n";
    std::cout << "    需要自己算宽度（东亚全角字符按 2 计）再补空格。\n";

    // --- 日志时间戳 ---
    std::cout << "\n  日志格式化:\n";
    auto base = sys_days{2026y / July / 31} + 14h + 3min + 27s;
    std::vector<LogEntry> logs{
        {base, "INFO", "服务启动"},
        {base + 2s, "WARN", "连接池接近上限"},
        {base + 5s, "ERROR", "上游超时"},
    };
    for (const auto& e : logs) {
        std::cout << std::format("    [{:%F %T}] {:<5} {}\n", e.ts, e.level, e.msg);
    }

    // --- 跨时区会议时间 ---
    std::cout << "\n  跨时区会议（北京时间 2026-08-05 15:00）:\n";
    try {
        local_time<seconds> meet = local_days{2026y / August / 5} + 15h;
        zoned_time bj{"Asia/Shanghai", meet};
        for (const char* z : {"Asia/Shanghai", "Europe/Berlin", "America/New_York"}) {
            zoned_time zt{z, bj.get_sys_time()};
            std::cout << std::format("    {:<20} {:%m-%d %H:%M %Z}\n", z, zt);
        }
    } catch (const std::exception& e) {
        std::cout << "    时区不可用: " << e.what() << "\n";
    }

    // --- 剩余天数 ---
    auto deadline = sys_days{2026y / December / 31};
    auto today_sd = sys_days{today};
    std::cout << std::format("\n  距 {} 还有 {} 天\n",
                             year_month_day{deadline}, (deadline - today_sd).count());
}

}  // namespace part7

int main() {
    std::cout << "C++20 std::format 与日历/时区示例\n";
    std::cout << std::format("__cpp_lib_format = {}\n", __cpp_lib_format);
    std::cout << std::format("__cpp_lib_chrono = {}\n", __cpp_lib_chrono);

    part1::run();
    part2::run();
    part3::run();
    part4::run();
    part5::run();
    part6::run();
    part7::run();

    std::cout << "\n";
    return 0;
}
