#include <filesystem>
#include <iostream>
namespace fs = std::filesystem;

int main() {
    fs::path dir = ".";
    for (const auto& entry : fs::directory_iterator(dir)) {
        std::cout << entry.path();
        if (entry.is_directory())      std::cout << "  [目录]";
        else if (entry.is_regular_file()) std::cout << "  [" << entry.file_size() << " 字节]";
        std::cout << "\n";
    }
    return 0;
}