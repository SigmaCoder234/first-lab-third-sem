#pragma once

#include "models/Student.hpp"
#include "models/Teacher.hpp"

#include <complex>
#include <functional>

namespace lab {

template<class T>
struct ValueComparator : std::less<T> {};

template<>
struct ValueComparator<std::complex<double>> {
    // Сравнивает сначала вещественную, затем мнимую часть.
    constexpr bool operator()(const std::complex<double>& left,
                              const std::complex<double>& right) const noexcept {
        if (left.real() == right.real()) {
            return left.imag() < right.imag();
        }
        return left.real() < right.real();
    }
};

template<>
struct ValueComparator<Person> {
    // Сравнивает записи по идентификатору.
    constexpr bool operator()(const Person& left, const Person& right) const noexcept {
        return left.id < right.id;
    }
};

template<>
struct ValueComparator<Student> : ValueComparator<Person> {};

template<>
struct ValueComparator<Teacher> : ValueComparator<Person> {};

} // namespace lab