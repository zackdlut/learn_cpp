// 模块使用方
//
// 一行 `import geometry;` 就拿到了整个模块的接口，
// 包括它用 `export import` 转发出来的两个分区。
//
// 注意顺序：#include 必须写在 import 之前。
// GCC 13.3 下如果先 import geometry 再 #include <iostream>，会报一片
// "redefinition of default argument" / "redeclaration of typedef"——
// 模块 BMI 里已带有「模块化的」标准库声明，之后再文本包含同一批头就冲突了。

#include <iomanip>
#include <iostream>
#include <vector>

import geometry;

int main() {
    std::cout << "C++20 模块（Modules）示例\n";
    std::cout << "构建方式见同目录 build.sh，配套文档 cpp20_modules_tutorial.md\n";

    std::cout << "\n========== 1. 使用主接口单元导出的内容 ==========\n";
    geo::Point a{0, 0};
    geo::Point b{3, 4};
    std::cout << "  kPi                   = " << std::setprecision(10) << geo::kPi << "\n";
    std::cout << "  distance({0,0},{3,4}) = " << geo::distance(a, b) << "\n";

    std::cout << "\n========== 2. 使用 :shapes 分区导出的类型 ==========\n";
    geo::Circle c{2.0};
    geo::Rectangle r{3.0, 4.0};
    char buf[64];
    geo::describe(c, buf, sizeof(buf));
    std::cout << "  " << buf << "\n";
    geo::describe(r, buf, sizeof(buf));
    std::cout << "  " << buf << "\n";
    std::cout << "  （Circle / Rectangle 定义在 geometry:shapes 分区里，\n";
    std::cout << "    主接口单元用 `export import :shapes;` 把它们转发了出来）\n";

    std::cout << "\n========== 3. 使用 :stats 分区导出的模板与函数 ==========\n";
    geo::Circle c1{1.0};
    geo::Circle c2{2.0};
    geo::Rectangle r2{2.0, 5.0};
    std::vector<const geo::Shape*> shapes{&c1, &c2, &r2};

    std::cout << "  三个图形的面积        : ";
    for (const auto* s : shapes) std::cout << std::setprecision(6) << s->area() << "  ";
    std::cout << "\n";
    std::cout << "  total_area(shapes)    = " << geo::total_area(shapes) << "\n";
    std::cout << "  count_larger_than(5)  = " << geo::count_larger_than(shapes, 5.0) << "\n";

    std::vector<int> nums{1, 2, 3, 4, 5};
    std::cout << "  sum(vector<int>)      = " << geo::sum(nums) << "  (导出的函数模板)\n";
    std::vector<double> ds{1.5, 2.5};
    std::cout << "  sum(vector<double>)   = " << geo::sum(ds) << "\n";

    std::cout << "\n========== 4. 未导出的实体确实不可见 ==========\n";
    std::cout << "  geometry.cppm 里定义了 geo::square_internal，但没有 export。\n";
    std::cout << "  在这里调用它会编译失败（实测报错）：\n";
    std::cout << "    error: 'square_internal' is not a member of 'geo'\n";
    std::cout << "  而它在模块内部（geometry_impl.cpp）可以正常使用——\n";
    std::cout << "  Circle::area() 和 distance() 都调用了它。\n";
    std::cout << "  封装第一次由编译器强制，而不是靠 detail:: 命名空间的君子协定。\n";

    std::cout << "\n========== 5. 宏不会跨 import 泄漏 ==========\n";
#ifdef M_PI
    std::cout << "  M_PI 在这里可见 —— 但这不是 geometry 泄漏来的，\n";
    std::cout << "  而是本文件自己 #include 的标准头带进来的。\n";
#else
    std::cout << "  M_PI 在这里不可见。geometry.cppm 的全局模块片段里 #include <cmath>，\n";
    std::cout << "  但宏不会随 import 传播到使用方。这是模块相对头文件的关键改进：\n";
    std::cout << "  头文件的宏会无限制地污染所有包含者，模块的宏止步于模块边界。\n";
#endif

    std::cout << "\n";
    return 0;
}
