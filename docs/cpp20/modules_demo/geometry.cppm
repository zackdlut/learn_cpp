// 主模块接口单元（primary module interface unit）
//
// 一个模块有且只有一个主接口单元。它必须把每个接口分区都用
// `export import :分区名` 再导出一次——这是标准强制的：
// 漏掉会得到 "interface partition is not exported" 错误。

// ---- 全局模块片段（global module fragment）----
// 只能放预处理指令，用来 #include 还没模块化的老头文件（包括标准库）。
module;

#include <cmath>

export module geometry;

// 把两个分区的接口转发出去
export import :shapes;
export import :stats;

export namespace geo {

// 导出的常量
inline constexpr double kPi = 3.14159265358979323846;

// 导出的自由函数（定义在实现单元里）
double distance(const Point& a, const Point& b);

// 把图形描述写进调用方提供的缓冲区。
// 这里不返回 std::string，原因见 geometry-shapes.cppm 顶部说明。
void describe(const Shape& s, char* buf, unsigned long buf_size);

}  // namespace geo

// ---- 未导出的实体 ----
// 没有 export 的声明具有「模块链接（module linkage）」：
// 整个模块内部（含各分区与实现单元）可见，模块外部完全不可见。
//
// 这取代了头文件时代的 detail:: 命名空间和 static 函数约定——
// 现在是编译器强制的封装，不再是君子协定。
namespace geo {
double square_internal(double v) { return v * v; }
}  // namespace geo
