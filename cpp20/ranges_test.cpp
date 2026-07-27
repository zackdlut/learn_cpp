#include<ranges>
#include<iostream>
#include<vector>

int main() {
    std::vector<int> v = {1, 2, 3, 4, 5};
    auto result = v | std::views::filter([](int i) { return i % 2 == 0; }) | std::views::transform([](int i) { return i * 2; });
    for (auto i : result) {
        std::cout << i << std::endl;
    }
    return 0;
}