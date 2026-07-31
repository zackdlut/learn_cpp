// 第二个接口分区：演示分区之间可以互相 import
//
// 注意 `import :shapes;` —— 分区内部引用同模块的另一个分区时，
// 只写冒号加分区名，不重复主模块名。
//
// 这里的接口刻意用 `const Shape*` 而不是 `unique_ptr<Shape>`：
// GCC 13.3 在「分区的全局模块片段里 #include <memory>」时会 ICE
// （<memory> 会拖进 <ostream>，编译器实例化被模块化的 locale 模板时崩溃）。
// 同样的 #include 放在主接口单元里则没问题。详见配套文档「实现成熟度」一节。

module;

#include <vector>

export module geometry:stats;

import :shapes;

export namespace geo {

// 模板可以正常导出。头文件时代模板定义必须暴露在头里；
// 模块时代它被编译进 BMI（.gcm）——依然属于「接口」，
// 但使用方不再需要重新解析这段源码。
template <typename T>
T sum(const std::vector<T>& xs) {
    T total{};
    for (const auto& x : xs) total += x;
    return total;
}

double total_area(const std::vector<const Shape*>& shapes);

std::size_t count_larger_than(const std::vector<const Shape*>& shapes, double threshold);

}  // namespace geo
