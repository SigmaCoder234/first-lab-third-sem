#pragma once

#include "models/Person.hpp"

namespace lab {

struct Teacher : Person {
    // Сравнивает записи о преподавателях.
    friend bool operator==(const Teacher&, const Teacher&) = default;
};

} // namespace lab
