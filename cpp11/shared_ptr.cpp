#include <iostream>
#include <memory>

int main() {
    std::shared_ptr<int> p1 = std::make_shared<int>(10);
    auto p2 = p1;
    std::cout << *p1 << std::endl;
    std::cout << *p2 << std::endl;
    p2.reset();
    p1.reset();
    std::cout << p1.use_count() <<" "<< p1.get() << std::endl;
    std::cout << p2.use_count() <<" "<< p2.get() << std::endl;
    return 0;
}