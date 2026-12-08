#pragma once

#include <cstdint>
#include <stdexcept>
#include <string>

namespace lab {

struct Person {
    std::int64_t id{};
    std::string full_name;
    std::string birth_date;

    // Сравнивает все поля записи.
    friend bool operator==(const Person&, const Person&) = default;
};

// Требует положительный идентификатор.
inline void validate_person_id(std::int64_t id) {
    if (id <= 0) {
        throw std::invalid_argument("Person ID must be positive");
    }
}

// Проверяет идентификатор ключа дерева.
inline void validate_tree_key(const Person& person) {
    validate_person_id(person.id);
}

} // namespace lab
