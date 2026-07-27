#include <filesystem>
#include <iostream>
namespace fs = std::filesystem;

int main() {
    fs::path p = "./filesystem.cpp";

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