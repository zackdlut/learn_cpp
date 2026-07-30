#include <iostream>
#include <thread>
#include <mutex>
#include <format>

void critical_section(int id_count) {
    static std::mutex mtx;
    std::unique_lock<std::mutex> lock(mtx, std::defer_lock);
    static int id = 0;
    if (id_count == 1) 
    {
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
    
    id = id_count;
    std::cout << std::format("Hello, World ({})!", id) << std::endl;
}

int main() {
    std::thread t1(critical_section, 1);
    std::thread t2(critical_section, 2);
    t1.join();
    t2.join();
    return 0;
}