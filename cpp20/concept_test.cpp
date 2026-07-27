#include<concepts>
#include<iostream>

template<typename T>
concept Addable = requires(T a, T b) {
	{ a + b } -> std::convertible_to<T>;
};

template<typename T>
requires Addable<T>
T add(T a, T b) {
	return a + b;
}

int main() {
	int a = 1, b = 2;
	std::cout << add(a, b) << std::endl;
	return 0;
}
