#include <cstddef>
#include <iostream>
#include <type_traits>


void handle(int i)
{
    std::cout << "handle(int i)" << std::endl;
}
void handle(long i)
{
    std::cout << "handle(long i)" << std::endl;
}
void handle(int* p)
{
    std::cout << "handle(int* p)" << std::endl;
}

void handle(void* p)
{
    std::cout << "handle(void* p)" << std::endl;
}

int main()
{
    // int* p = nullptr;
    // if (p)
    // {
    //     std::cout << "p is not nullptr" << std::endl;
    // }
    // else
    // {
    //     std::cout << "p is nullptr" << std::endl;
    // }

    if (std::is_same<decltype(NULL), decltype(0)>::value)
    {
        std::cout << "NULL is the same as 0" << std::endl;
    }
    else
    {
        std::cout << "NULL is not the same as 0" << std::endl;
    }

    if (std::is_same<decltype(nullptr), decltype(0)>::value)
    {
        std::cout << "nullptr is the same as 0" << std::endl;
    }
    else
    {
        std::cout << "nullptr is not the same as 0" << std::endl;
    }
    if (std::is_same<decltype(NULL), decltype((void*)0)>::value)
    {
        std::cout << "NULL is the same as (void*)0" << std::endl;
    }
    else
    {
        std::cout << "NULL is not the same as (void*)0" << std::endl;
    }

    if (std::is_convertible<decltype(nullptr), int*>::value)
    {
        std::cout << "nullptr is convertible to int*" << std::endl;
    }
    else
    {
        std::cout << "nullptr is not convertible to int*" << std::endl;
    }

    if (std::is_convertible<decltype(NULL), int*>::value)
    {
        std::cout << "NULL is convertible to int*" << std::endl;
    }

    if (std::is_convertible<decltype(nullptr), int>::value)
    {
        std::cout << "nullptr is convertible to int" << std::endl;
    }
    else
    {
        std::cout << "nullptr is not convertible to int" << std::endl;
    }

    if (std::is_convertible<decltype(nullptr), int&>::value)
    {
        std::cout << "nullptr is convertible to int&" << std::endl;
    }
    else
    {
        std::cout << "nullptr is not convertible to int&" << std::endl;
    }

    if (sizeof(nullptr) == sizeof(void*))
    {
        std::cout << "sizeof(nullptr) == sizeof(void*)" << std::endl;
    }
    else
    {
        std::cout << "sizeof(nullptr) != sizeof(void*)" << std::endl;
    }

    int* p = nullptr;
    int* q = NULL;
    int* r = 0;
    int* s = new int(10);
    void* t = s;
    //handle(nullptr);
    handle(NULL);
    handle(0);
    handle(p);
    handle(q);
    handle(r);
    handle(s);
    handle(t);

    return 0;
}