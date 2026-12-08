#pragma once

#include "models/Person.hpp"

namespace lab {

struct Student : Person {
    // Сравнивает записи о студентах.
    friend bool operator==(const Student&, const Student&) = default;
};

} // namespace lab
