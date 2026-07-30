#include <iostream>
#include <memory>

int main() {
    std::unique_ptr<int> p1 = std::make_unique<int>(10);
    std::unique_ptr<int> p2 = std::move(p1);
    std::cout << p1.get() << std::endl;
    std::cout << *p2 << std::endl;
    return 0;
}