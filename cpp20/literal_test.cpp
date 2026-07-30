#include <iostream>
#include <string>
#include <format>

std::string operator"" zack01(const char *wow1, size_t len) {
    return std::string(wow1)+"woooooooooow, amazing";
    }
    std::string operator"" zack02 (unsigned long long i) {
    return std::to_string(i)+"woooooooooow, amazing";
    }


int main() {
    std::string s = R"(Hello, World!)";
    std::cout << std::format("{}", s) << std::endl;

    std::string s2 = "output:"zack01;
    std::cout << std::format("{}", s2) << std::endl;
    std::string s3 = 1234567890zack02;
    std::cout << std::format("{}", s3) << std::endl;
    
    return 0;
}