#include "TestSupport.hpp"
#include "models/ValueComparators.hpp"
#include "tree/BinarySearchTree.hpp"

#include <complex>
#include <cstdint>
#include <type_traits>

namespace {

// Проверяет сравнение записей и поиск по идентификатору.
template<class T>
void verify_people() {
    static_assert(std::is_aggregate_v<T>);
    lab::BinarySearchTree<T, lab::ValueComparator<T>> tree;
    const T original{{10, "Original name", "2001-02-03"}};
    const T edited{{10, "Other name", "2000-02-03"}};
    const T earlier_id{{3, "Later name", "2001-02-03"}};
    CHECK_THROWS_AS(tree.insert(T{{0, "Invalid ID", "2001-02-03"}}), std::invalid_argument);
    CHECK(tree.empty());
    CHECK(original == T{{10, "Original name", "2001-02-03"}});
    CHECK(original != edited);
    CHECK(tree.insert(original));
    CHECK(!tree.insert(edited));
    CHECK(tree.insert(earlier_id));
    CHECK(tree.root()->value() == original);
    CHECK(tree.root()->left()->value() == earlier_id);
    CHECK(tree.find(T{{10, "", ""}}) != nullptr);
}

// Проверяет порядок комплексных ключей.
void verify_complex() {
    using Complex = std::complex<double>;
    lab::BinarySearchTree<Complex, lab::ValueComparator<Complex>> tree;
    CHECK(tree.insert({1.0, 2.0}));
    CHECK(tree.insert({1.0, -2.0}));
    CHECK(tree.insert({2.0, -100.0}));
    CHECK(!tree.insert({1.0, 2.0}));
    CHECK(tree.root()->left()->value() == Complex(1.0, -2.0));
    CHECK(tree.root()->right()->value() == Complex(2.0, -100.0));
}

// Проверяет сравнение целых и вещественных чисел.
void verify_numbers() {
    CHECK(lab::ValueComparator<std::int64_t>{}(-4, 3));
    CHECK(!lab::ValueComparator<std::int64_t>{}(3, 3));
    CHECK(lab::ValueComparator<double>{}(0.25, 0.5));
    CHECK(!lab::ValueComparator<double>{}(0.5, 0.25));
}

} // namespace

// Запускает проверки всех пяти типов.
int main() {
    return lab::test::run([] {
        verify_numbers();
        verify_complex();
        verify_people<lab::Student>();
        verify_people<lab::Teacher>();
    });
}
