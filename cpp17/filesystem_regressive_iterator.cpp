#include <filesystem>
#include <iostream>
namespace fs = std::filesystem;

int main() {
    fs::path root = ".";
    // depth() 是迭代器本身的成员，不是 directory_entry 的成员，
    // 所以这里用显式迭代器写法而非 range-based for。
    for (auto it = fs::recursive_directory_iterator(root);
         it != fs::recursive_directory_iterator(); ++it) {
        std::string indent(it.depth() * 2, ' ');
        std::cout << indent << it->path().filename() << "\n";
    }
    return 0;
}