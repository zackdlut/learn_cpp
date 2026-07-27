#include <iostream>

int main() {
    constexpr int a = 10;
    std::cout << "a: " << a << std::endl;
 
    if(int i = 10; i > 0) {
        std::cout << "i is greater than 0" << std::endl;
    } else {
        std::cout << "i is not greater than 0" << std::endl;
    }

    switch(auto i = 10; ) {

    return 0;
}
constexpr int fibonacci2(const int n) {
    if(n == 1) return 1;
    if(n == 2) return 1;
    return fibonacci2(n-1) + fibonacci2(n-2);
    }

constexpr int fibonacci(int n)
{
    return n <= 1 ? n : fibonacci(n-1) + fibonacci(n-2);
}

struct Config {
    constexpr Config(int a, int b) : a(a), b(b) {}
    constexpr int getA() const { return a; }
    constexpr int getB() const { return b; }
    int a;
    int b;
};

constexpr Config config(1, 2);
std::cout << "config.getA(): " << config.getA() << std::endl;
std::cout << "config.getB(): " << config.getB() << std::endl;
return 0;