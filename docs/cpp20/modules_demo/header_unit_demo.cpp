// C++20 头文件单元（header unit）示例
//
// 头文件单元是模块化的「过渡方案」：不改动头文件本身，
// 把 #include <vector> 换成 import <vector>;，就能享受
// 「预编译一次、多处复用、宏不泄漏」的好处。
//
// ---- 构建（必须在独立目录里，不要和 modules_demo 主项目共用 gcm.cache）----
//
//   mkdir -p /tmp/hu && cp header_unit_demo.cpp /tmp/hu && cd /tmp/hu
//   g++ -std=c++20 -fmodules-ts -x c++-system-header vector
//   g++ -std=c++20 -fmodules-ts -x c++-system-header iostream
//   g++ -std=c++20 -fmodules-ts -x c++-system-header numeric
//   g++ -std=c++20 -fmodules-ts -Wall -Wextra header_unit_demo.cpp -o hu && ./hu
//
// 前三条命令把标准头预编译成 BMI（放进 ./gcm.cache/），第四条才编译本文件。
// 注意 `-x c++-system-header` 不能和 `-fmodule-header` 同时给，否则 GCC 会
// 报 "vector: No such file or directory"。

import <vector>;
import <iostream>;
import <numeric>;

int main() {
    std::cout << "C++20 头文件单元（header unit）示例\n\n";

    std::vector<int> v{1, 2, 3, 4, 5};
    std::cout << "  import <vector>; 之后 std::vector 正常可用，size = " << v.size() << "\n";
    std::cout << "  accumulate = " << std::accumulate(v.begin(), v.end(), 0) << "\n";

    std::cout << "\n  头文件单元与 #include 的区别：\n";
    std::cout << "    - 只解析一次，编译成 BMI 后各翻译单元复用（快）\n";
    std::cout << "    - 头文件里的宏「可以」透出来（这点和命名模块不同）\n";
    std::cout << "    - 但使用方定义的宏不会影响头文件单元的编译结果\n";
    std::cout << "    - 不需要改动头文件本身，是存量代码的渐进迁移路径\n";

    std::cout << "\n  与命名模块的关键差别：\n";
    std::cout << "    命名模块 import geometry;   宏完全不传播\n";
    std::cout << "    头文件单元 import <vector>; 宏仍然传播（它本质还是那个头）\n";

    std::cout << "\n";
    return 0;
}
