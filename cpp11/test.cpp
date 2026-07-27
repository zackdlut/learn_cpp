#include <iostream>
#include <stdexcept>
#include <memory>
// void foo() throw(int, std::runtime_error)
// {
//     throw std::runtime_error("error");
// }


class Buffer
{
public:

    ~Buffer()
    {
        delete[] data;
    }

private:
    int* data = new int[10];
    int size;
};

void my_handler()
{
    std::cout << "unexpected exception\n";
}

int main() {

    //std::unexpected();
    //std::set_unexpected(my_handler);
    //foo();

    std::auto_ptr<int> p(new int(100));
    std::cout << *p << std::endl;
    std::auto_ptr<int> p2 = std::move(p);
    std::cout << *p << std::endl;
    std::cout << *p2 << std::endl;
    
    
    // bool flag = false;

    // ++flag;
    // flag++;
    Buffer buffer;
    Buffer buffer2;
    buffer = buffer2;

    const char* str = "Hello, World!";
    std::cout << "Hello, World!" << std::endl;
    return 0;
}
