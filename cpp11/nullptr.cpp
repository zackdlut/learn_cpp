#include <iostream>
#include <type_traits>

int main() {
    int* p = nullptr;
    if (p) {
        std::cout << "p is not nullptr" << std::endl;
    } else {
        std::cout << "p is nullptr" << std::endl;
    }

    if(std::is_same<decltype(NULL), decltype(0)>::value)
    {
        std::cout << "NULL is the same as 0" << std::endl;
    } else {
        std::cout << "NULL is not the same as 0" << std::endl;
    }

    if(std::is_same<decltype(nullptr), decltype(0)>::value)
    {
        std::cout << "nullptr is the same as 0" << std::endl;
    } else {
        std::cout << "nullptr is not the same as 0" << std::endl;
    }
    if(std::is_same<decltype(NULL), decltype((void*)0)>::value)
    {
        std::cout << "NULL is the same as (void*)0" << std::endl;
    } else {
        std::cout << "NULL is not the same as (void*)0" << std::endl;
    }
    return 0;
}