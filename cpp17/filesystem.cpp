#include <filesystem>
#include <iostream>
namespace fs = std::filesystem;

int main() {
    fs::path p = "/home/zackzh/workspace/learn_cpp/cpp17/filesystem.cpp";

    std::cout << "完整路径:   " << p << "\n";
    std::cout << "根名称:     " << p.root_name() << "\n";      // Windows 下如 "C:"
    std::cout << "根目录:     " << p.root_directory() << "\n"; // "/"
    std::cout << "父目录:     " << p.parent_path() << "\n";    // /home/user/docs
    std::cout << "文件名:     " << p.filename() << "\n";       // report.tar.gz
    std::cout << "主干:       " << p.stem() << "\n";           // report.tar
    std::cout << "扩展名:     " << p.extension() << "\n";      // .gz
    std::cout << "是否绝对:   " << p.is_absolute() << "\n";    // 1

    // 拼接路径：用 / 运算符（自动处理分隔符）
    fs::path dir = "/var/log";
    fs::path full = dir / "app" / "error.log";
    std::cout << "拼接结果:   " << full << "\n";  // /var/log/app/error.log

    // 修改扩展名 / 文件名
    fs::path cfg = "settings.json";
    cfg.replace_extension(".bak");
    std::cout << "换扩展名:   " << cfg << "\n";   // settings.bak

    // 遍历路径的每一段
    fs::path route = "/usr/local/bin";
    for (const auto& part : route)
        std::cout << "  段: " << part << "\n";    // "/", "usr", "local", "bin"

    return 0;
}