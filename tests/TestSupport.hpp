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
