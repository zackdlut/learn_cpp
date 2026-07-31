// C++20 范围库（Ranges / Views / 管道）示例
//
// 编译：g++ -std=c++20 -Wall -Wextra cpp20_ranges_demo.cpp -o demo && ./demo
// 环境：g++ 13.3 / Ubuntu 24.04，零警告
//
// 配套文档：cpp20_ranges_tutorial.md

#include <algorithm>
#include <iostream>
#include <iomanip>
#include <list>
#include <map>
#include <numeric>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace rng = std::ranges;
namespace vw = std::views;

static void title(const char* s) {
    std::cout << "\n========== " << s << " ==========\n";
}

template <typename R>
static void print(const char* label, R&& r) {
    std::cout << "  " << std::left << std::setw(30) << label << " [";
    bool first = true;
    for (auto&& x : r) {
        std::cout << (first ? "" : ", ") << x;
        first = false;
    }
    std::cout << "]\n";
}

// ============================================================
// 1. 从迭代器对到范围
// ============================================================
namespace part1 {

void run() {
    title("1. 从迭代器对到范围");

    std::vector<int> v{5, 3, 9, 1, 7};

    // C++17：处处都要 begin/end 成对出现
    std::vector<int> a = v;
    std::sort(a.begin(), a.end());
    print("C++17  sort(b, e)", a);

    // C++20：算法直接吃一个范围
    std::vector<int> b = v;
    rng::sort(b);
    print("C++20  ranges::sort(v)", b);

    // 范围算法还支持「投影」：先把元素映射一下再比较
    struct Person {
        std::string name;
        int age;
    };
    std::vector<Person> ps{{"Carol", 35}, {"Alice", 30}, {"Bob", 25}};

    rng::sort(ps, {}, &Person::age);  // 第二个参数是比较器，第三个是投影
    std::cout << "  按 age 排序（投影 &Person::age）: ";
    for (auto& p : ps) std::cout << p.name << "(" << p.age << ") ";
    std::cout << "\n";

    rng::sort(ps, std::greater{}, &Person::name);
    std::cout << "  按 name 降序（投影 + 比较器）  : ";
    for (auto& p : ps) std::cout << p.name << " ";
    std::cout << "\n";

    // 投影同样适用于查找类算法
    auto it = rng::find(ps, 30, &Person::age);
    std::cout << "  find(ps, 30, &Person::age)     : "
              << (it != ps.end() ? it->name : "未找到") << "\n";

    std::cout << "\n  投影省掉了大量「只为取一个字段而写的 lambda」。\n";
}

}  // namespace part1

// ============================================================
// 2. 视图与管道
// ============================================================
namespace part2 {

void run() {
    title("2. 视图与管道");

    std::vector<int> v{1, 2, 3, 4, 5, 6, 7, 8, 9, 10};

    print("source", v);
    print("filter (even)", v | vw::filter([](int x) { return x % 2 == 0; }));
    print("transform (square)", v | vw::transform([](int x) { return x * x; }));
    print("take(3)", v | vw::take(3));
    print("drop(7)", v | vw::drop(7));
    print("take_while(<5)", v | vw::take_while([](int x) { return x < 5; }));
    print("drop_while(<5)", v | vw::drop_while([](int x) { return x < 5; }));
    print("reverse", v | vw::reverse);

    // 管道组合：偶数 -> 平方 -> 取前 3 个
    auto pipeline = v | vw::filter([](int x) { return x % 2 == 0; })
                      | vw::transform([](int x) { return x * x; })
                      | vw::take(3);
    print("filter|transform|take(3)", pipeline);

    // vw::iota 无穷序列 + take：C++17 做不到的写法
    print("iota(1) | take(8)", vw::iota(1) | vw::take(8));
    print("iota(1,6)", vw::iota(1, 6));

    std::cout << "\n  管道从左往右读，和数据流动方向一致。\n";
    std::cout << "  v | filter | transform 等价于 transform(filter(v))，但不用反着读。\n";
}

}  // namespace part2

// ============================================================
// 3. 惰性求值：实测谓词被调用了几次
// ============================================================
namespace part3 {

int filter_calls = 0;
int transform_calls = 0;

void run() {
    title("3. 惰性求值实测");

    std::vector<int> v(1000);
    std::iota(v.begin(), v.end(), 1);  // 1..1000

    // 需求：找出前 3 个「能被 7 整除」的数的平方
    filter_calls = transform_calls = 0;

    auto lazy = v | vw::filter([](int x) { ++filter_calls; return x % 7 == 0; })
                  | vw::transform([](int x) { ++transform_calls; return x * x; })
                  | vw::take(3);

    std::cout << "  构建管道后（还没遍历）: filter 调用 " << filter_calls
              << " 次, transform 调用 " << transform_calls << " 次\n";

    std::vector<int> result;
    for (int x : lazy) result.push_back(x);

    std::cout << "  遍历完成后            : filter 调用 " << filter_calls
              << " 次, transform 调用 " << transform_calls << " 次\n";
    print("result", result);

    std::cout << "\n  数据有 1000 个，filter 只检查了前 28 个，transform 只算了 3 次。\n";
    std::cout << "  为什么是 28 而不是 21？前 3 个 7 的倍数是 7/14/21，扫到 21 时结果已凑齐；\n";
    std::cout << "  但 range-for 取到第 3 个元素后还会再 ++ 一次，filter 为了找「下一个匹配」\n";
    std::cout << "  又往前扫了 22..28，直到 28 命中才停下，此时 take 的计数器才判定结束。\n";
    std::cout << "  这是 filter|take 组合的固有开销：多扫一段到下一个匹配点。\n";

    // 对比：C++17 的急切写法
    filter_calls = transform_calls = 0;
    std::vector<int> tmp1;
    std::copy_if(v.begin(), v.end(), std::back_inserter(tmp1),
                 [](int x) { ++filter_calls; return x % 7 == 0; });
    std::vector<int> tmp2;
    std::transform(tmp1.begin(), tmp1.end(), std::back_inserter(tmp2),
                   [](int x) { ++transform_calls; return x * x; });
    tmp2.resize(3);

    std::cout << "\n  C++17 急切写法        : filter 调用 " << filter_calls
              << " 次, transform 调用 " << transform_calls << " 次\n";
    std::cout << "  而且额外分配了 2 个中间 vector（tmp1 有 142 个元素）。\n";
}

}  // namespace part3

// ============================================================
// 4. 视图是「非拥有 + O(1) 拷贝」的
// ============================================================
namespace part4 {

void run() {
    title("4. 视图的成本模型");

    std::vector<int> v(10000, 1);

    auto view = v | vw::filter([](int x) { return x > 0; })
                  | vw::transform([](int x) { return x * 2; });

    std::cout << "  vector<int>(10000)     sizeof = " << sizeof(v) << " 字节, 堆上 "
              << v.size() * sizeof(int) << " 字节\n";
    std::cout << "  上面那条视图管道       sizeof = " << sizeof(view) << " 字节, 堆上 0 字节\n";
    std::cout << "\n  视图只存「指向源的迭代器 + 那几个 lambda」，拷贝是 O(1)。\n";
    std::cout << "  所以视图按值传参、按值返回都不心疼。\n";

    // 视图是引用语义：改源数据，视图看到的立刻变
    std::vector<int> src{1, 2, 3};
    auto doubled = src | vw::transform([](int x) { return x * 10; });
    print("src | transform", doubled);
    src[0] = 99;
    print("after src[0]=99", doubled);
    std::cout << "\n  视图不拷贝数据，所以源变了视图跟着变——这是特性也是陷阱。\n";
}

}  // namespace part4

// ============================================================
// 5. 悬垂保护：borrowed_range 与 dangling
// ============================================================
namespace part5 {

std::vector<int> make_vector() { return {1, 2, 3, 4, 5}; }

void run() {
    title("5. 悬垂保护");

    // 对临时对象调用范围算法，返回的不是迭代器而是 std::ranges::dangling
    auto result = rng::find(make_vector(), 3);
    constexpr bool is_dangling = std::same_as<decltype(result), rng::dangling>;
    std::cout << "  ranges::find(make_vector(), 3) 的返回类型是 dangling? "
              << std::boolalpha << is_dangling << "\n";
    std::cout << "  ——临时 vector 调用结束就没了，编译器不让你拿到指向它的迭代器。\n";
    std::cout << "  想用 *result 会直接编译失败，而不是运行时未定义行为。\n";

    // 正确做法：先把结果存下来
    auto v = make_vector();
    auto it = rng::find(v, 3);
    std::cout << "\n  先存进具名变量再 find: *it = " << *it << "\n";

    // borrowed_range：即使按右值传入，迭代器依然有效的范围
    std::cout << "\n  borrowed_range（生命期不依赖范围对象本身）:\n";
    std::cout << "    string_view : " << rng::borrowed_range<std::string_view> << "\n";
    std::cout << "    span        : " << rng::borrowed_range<std::span<int>> << "\n";
    std::cout << "    vector&     : " << rng::borrowed_range<std::vector<int>&> << "\n";
    std::cout << "    vector（右值）: " << rng::borrowed_range<std::vector<int>> << "\n";

    // string_view 是 borrowed_range，所以下面这行合法
    auto sv_it = rng::find(std::string_view{"hello"}, 'l');
    std::cout << "\n  find(string_view{\"hello\"}, 'l') 合法，找到: " << *sv_it << "\n";
}

}  // namespace part5

// ============================================================
// 6. 常用视图速览
// ============================================================
namespace part6 {

void run() {
    title("6. 常用视图速览");

    std::map<std::string, int> scores{{"alice", 90}, {"bob", 85}, {"carol", 78}};

    print("keys", scores | vw::keys);
    print("values", scores | vw::values);
    print("elements<1>", scores | vw::elements<1>);

    // join：把「范围的范围」摊平
    std::vector<std::vector<int>> nested{{1, 2}, {3, 4}, {5}};
    print("join (nested vector)", nested | vw::join);

    std::vector<std::string> words{"abc", "de", "f"};
    print("join (strings)", words | vw::join);

    // split：按分隔符切分
    std::string csv = "red,green,blue";
    std::cout << "  " << std::left << std::setw(30) << "split \",\"" << " [";
    bool first = true;
    for (auto part : csv | vw::split(',')) {
        std::string_view sv{part.begin(), part.end()};
        std::cout << (first ? "" : ", ") << sv;
        first = false;
    }
    std::cout << "]\n";

    // counted / single / empty
    std::vector<int> v{1, 2, 3, 4, 5};
    print("counted(v.begin()+1, 3)", vw::counted(v.begin() + 1, 3));
    print("single(42)", vw::single(42));
    print("empty<int>", vw::empty<int>);

    // common：把「begin/end 类型不同」的范围转成传统迭代器对
    auto tw = v | vw::take_while([](int x) { return x < 4; });
    auto cm = tw | vw::common;
    int sum = std::accumulate(cm.begin(), cm.end(), 0);
    std::cout << "  " << std::left << std::setw(30) << "common + std::accumulate"
              << " 和 = " << sum << "（老算法需要同类型迭代器）\n";
}

}  // namespace part6

// ============================================================
// 7. 陷阱
// ============================================================
namespace part7 {

int pred_calls = 0;

void run() {
    title("7. 陷阱");

    // --- 陷阱 1：filter_view 的 begin() 有缓存，且不是 const ---
    std::cout << "  [陷阱 1] filter_view::begin() 会缓存首元素位置\n";
    std::vector<int> v{1, 2, 3, 4, 5, 6};
    auto f = v | vw::filter([](int x) { return x % 3 == 0; });
    print("    first pass", f);
    v[2] = 1;  // 把原本满足条件的 3 改成 1
    print("    after v[2]=1", f);
    std::cout << "    首元素位置被缓存了，改动源数据后结果可能不符合直觉。\n";
    std::cout << "    这也是 filter_view 的 begin() 非 const 的原因——它要写缓存，\n";
    std::cout << "    所以 filter 之后的视图不满足 const-iterable。\n";

    // --- 陷阱 2：视图重复求值 ---
    pred_calls = 0;
    std::vector<int> u{1, 2, 3, 4, 5};
    auto t = u | vw::transform([](int x) { ++pred_calls; return x * x; });
    int s1 = 0, s2 = 0;
    for (int x : t) s1 += x;
    for (int x : t) s2 += x;
    std::cout << "\n  [陷阱 2] 视图不缓存结果，遍历两次就算两次\n";
    std::cout << "    两轮遍历后 transform 被调用 " << pred_calls
              << " 次（元素只有 " << u.size() << " 个）\n";
    std::cout << "    如果变换很贵、又要多次遍历，就该物化成容器。\n";

    // --- 陷阱 3：视图对源的所有权（实测） ---
    std::cout << "\n  [陷阱 3] 视图对源是「引用」还是「拥有」，取决于传的是左值还是右值\n";

    std::vector<int> lv{1, 2, 3};
    using RefT = decltype(vw::all(lv));
    using OwnT = decltype(vw::all(std::vector<int>{1, 2, 3}));
    std::cout << "    views::all(左值 vector) -> ref_view    ? " << std::boolalpha
              << std::same_as<RefT, rng::ref_view<std::vector<int>>>
              << "  sizeof=" << sizeof(RefT) << "（只存一个指针）\n";
    std::cout << "    views::all(右值 vector) -> owning_view ? "
              << std::same_as<OwnT, rng::owning_view<std::vector<int>>>
              << "  sizeof=" << sizeof(OwnT) << "（把容器移动进来了）\n";

    // 所以下面这行其实是安全的：临时 vector 被移动进 owning_view
    auto safe = std::vector<int>{1, 2, 3, 4, 5, 6}
                | vw::filter([](int x) { return x % 2 == 0; });
    print("    右值容器建视图(安全)", safe);

    std::cout << "    真正危险的是先把临时量绑到引用，再拿引用建视图——\n";
    std::cout << "    这时视图存的是 ref_view，而被引用的对象已经没了。\n";

    // --- 物化：C++20 没有 ranges::to，需要手写 ---
    std::cout << "\n  [物化] C++20 没有 std::ranges::to（那是 C++23），手动物化：\n";
    auto view = u | vw::transform([](int x) { return x * 2; });
    std::vector<int> materialized(view.begin(), view.end());
    print("    vector(begin,end)", materialized);
    std::cout << "    注意：这招只对 common_range 有效。非 common 的视图要先 | views::common，\n";
    std::cout << "    或者用 ranges::copy + back_inserter。\n";
    std::vector<int> via_copy;
    rng::copy(u | vw::take_while([](int x) { return x < 4; }),
              std::back_inserter(via_copy));
    print("    copy+back_inserter", via_copy);
}

}  // namespace part7

// ============================================================
// 8. 实战
// ============================================================
namespace part8 {

struct Employee {
    std::string name;
    std::string dept;
    int salary;
    bool active;
};

void run() {
    title("8. 实战：数据处理管道");

    std::vector<Employee> staff{
        {"Alice", "Eng", 120, true},   {"Bob", "Eng", 95, true},
        {"Carol", "Sales", 80, false}, {"Dave", "Eng", 150, true},
        {"Eve", "Sales", 110, true},   {"Frank", "HR", 70, true},
    };

    // 场景 1：在职工程师，按薪资降序取前 2
    // 注意：视图不能排序（排序要随机访问且要写回），所以先物化再排。
    auto eng = staff
        | vw::filter([](const Employee& e) { return e.active && e.dept == "Eng"; });

    std::vector<Employee> eng_list(eng.begin(), eng.end());
    rng::sort(eng_list, std::greater{}, &Employee::salary);  // 投影到 salary 降序

    std::cout << "  在职工程师按薪资降序取前 2: ";
    for (const auto& e : eng_list | vw::take(2)) {
        std::cout << e.name << "(" << e.salary << ") ";
    }
    std::cout << "\n";

    // 场景 2：统计在职员工薪资总额
    auto active_salaries = staff
        | vw::filter([](const Employee& e) { return e.active; })
        | vw::transform(&Employee::salary);
    int total = std::accumulate(active_salaries.begin(), active_salaries.end(), 0);
    std::cout << "  在职员工薪资总额      : " << total << "\n";
    std::cout << "  （transform 直接吃成员指针 &Employee::salary，不用写 lambda）\n";

    // 场景 3：ranges 算法 + 投影，一行搞定「最高薪」
    auto top = rng::max_element(staff, {}, &Employee::salary);
    std::cout << "  最高薪                : " << top->name << " " << top->salary << "\n";

    // 场景 4：分组计数
    std::map<std::string, int> by_dept;
    for (const auto& e : staff | vw::filter(&Employee::active)) {
        ++by_dept[e.dept];
    }
    std::cout << "  在职人数按部门        : ";
    for (auto [d, c] : by_dept) std::cout << d << "=" << c << " ";
    std::cout << "\n";

    // 场景 5：ranges 版本的常用算法
    std::cout << "\n  ranges 算法都支持投影：\n";
    std::cout << "    all_of(salary > 50)  : " << std::boolalpha
              << rng::all_of(staff, [](int s) { return s > 50; }, &Employee::salary) << "\n";
    std::cout << "    count(dept == \"Eng\") : "
              << rng::count(staff, std::string("Eng"), &Employee::dept) << "\n";
    auto [mn, mx] = rng::minmax(staff | vw::transform(&Employee::salary));
    std::cout << "    minmax(salary)       : " << mn << " ~ " << mx << "\n";
}

}  // namespace part8

int main() {
    std::cout << "C++20 范围库（Ranges）示例\n";
    std::cout << "__cpp_lib_ranges = " << __cpp_lib_ranges << "\n";

    part1::run();
    part2::run();
    part3::run();
    part4::run();
    part5::run();
    part6::run();
    part7::run();
    part8::run();

    std::cout << "\n";
    return 0;
}
