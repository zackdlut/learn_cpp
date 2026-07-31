// 接口分区（interface partition）：export module 主模块名:分区名
//
// 分区是「模块内部的拆分手段」。对模块外部来说分区是不可见的——
// 使用者只能 import geometry，不能 import geometry:shapes。
//
// ！！关于这里为什么用 const char* 而不是 std::string ！！
// GCC 13.3 无法在模块接口中使用 std::string：作为参数会触发编译器内部错误，
// 作为返回值能编过但运行时在析构处段错误。本示例因此把接口限制在
// 「内置类型 + const char* + std::vector」这些实测可用的范围内。
// 完整的能力测试结果见配套文档 cpp20_modules_tutorial.md「实现成熟度」一节。

export module geometry:shapes;

export namespace geo {

struct Point {
    double x = 0;
    double y = 0;
};

class Shape {
public:
    // 注意这里写的是 `{}` 而不是 `= default`。
    // GCC 13.3 的另一个缺陷：跨分区使用「带 = default 虚析构函数」的类
    // 会触发编译器内部错误（段错误）。用户提供空实现即可绕开。
    virtual ~Shape() {}
    virtual double area() const = 0;
    virtual const char* name() const = 0;
};

class Circle : public Shape {
public:
    explicit Circle(double r) : radius_(r) {}
    double area() const override;   // 定义在实现单元里
    const char* name() const override { return "Circle"; }
    double radius() const { return radius_; }

private:
    double radius_;
};

class Rectangle : public Shape {
public:
    Rectangle(double w, double h) : w_(w), h_(h) {}
    double area() const override { return w_ * h_; }
    const char* name() const override { return "Rectangle"; }

private:
    double w_;
    double h_;
};

}  // namespace geo
