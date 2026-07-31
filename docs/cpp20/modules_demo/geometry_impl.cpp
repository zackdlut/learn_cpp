// 模块实现单元（module implementation unit）
//
// 注意 `module geometry;` 前面没有 export。
// 实现单元隐式 import 了它所属模块的主接口单元，所以能直接用 geo::Point 等；
// 但它里面的任何东西都不会被导出（在实现单元里写 export 是语法错误）。
//
// 这就是模块版的 .cpp：改动这里只需重新编译这一个文件，
// 依赖 geometry 的其他翻译单元不受影响，因为接口（BMI）没变。

module;

#include <cmath>
#include <cstdio>
#include <vector>

module geometry;

namespace geo {

double Circle::area() const {
    return kPi * square_internal(radius_);  // 可以用未导出的 square_internal
}

double distance(const Point& a, const Point& b) {
    return std::sqrt(square_internal(a.x - b.x) + square_internal(a.y - b.y));
}

void describe(const Shape& s, char* buf, unsigned long buf_size) {
    std::snprintf(buf, buf_size, "%s(area=%.4f)", s.name(), s.area());
}

double total_area(const std::vector<const Shape*>& shapes) {
    double t = 0;
    for (const auto* s : shapes) t += s->area();
    return t;
}

std::size_t count_larger_than(const std::vector<const Shape*>& shapes, double threshold) {
    std::size_t n = 0;
    for (const auto* s : shapes) {
        if (s->area() > threshold) ++n;
    }
    return n;
}

}  // namespace geo
