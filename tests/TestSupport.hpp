#pragma once

#include <iostream>
#include <stdexcept>
#include <string>

namespace lab::test {

// Сообщает о нарушенном условии и его позиции.
inline void check(bool passed, const char* expression, const char* file, int line) {
    if (!passed) {
        throw std::runtime_error(std::string(file) + ':' + std::to_string(line) + ": " + expression);
    }
}

// Запускает тесты и возвращает код результата.
template<class Tests>
int run(Tests tests) {
    try {
        tests();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

}  // namespace lab::test

#define CHECK(...) ::lab::test::check(static_cast<bool>((__VA_ARGS__)), #__VA_ARGS__, __FILE__, __LINE__)

namespace lab::test {

// Считает высоту по связям и проверяет баланс и сохранённые высоты каждого узла.
template<class Node>
int check_avl(const Node* node) {
    if (!node) return 0;
    const int left = check_avl(node->left());
    const int right = check_avl(node->right());
    const int height = 1 + (left > right ? left : right);
    CHECK(left - right >= -1 && left - right <= 1);
    CHECK(node->height() == height);
    CHECK(node->balance_factor() == left - right);
    return height;
}

}  // namespace lab::test

#define CHECK_THROWS_AS(expression, Exception)             \
    do {                                                  \
        bool caught_expected = false;                      \
        try {                                              \
            static_cast<void>(expression);                 \
        } catch (const Exception&) {                       \
            caught_expected = true;                       \
        }                                                 \
        CHECK(caught_expected);                           \
    } while (false)
