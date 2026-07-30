#include <algorithm>
#include <iostream>
#include <vector>

int main() {
  auto add = [](int a, int b) -> int { return a + b; };

  std::cout << add(3, 4) << std::endl; // 输出 7
  return 0;
}