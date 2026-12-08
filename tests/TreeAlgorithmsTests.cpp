#include "TestSupport.hpp"
#include "tree/TreeAlgorithms.hpp"

#include <functional>

// Проверяет преобразование, отбор и свёртку.
int main() {
    return lab::test::run([] {
        lab::BinarySearchTree<int, std::greater<int>> tree;
        CHECK(lab::reduce(tree, 9, std::minus<int>{}) == 9);
        for (const int value : {2, 1, 3}) {
            tree.insert(value);
        }

        const auto mapped = lab::map(tree, [](int value) { return value % 2; });
        CHECK(mapped.size() == 2);
        CHECK(mapped.root()->value() == 0);
        CHECK(mapped.root()->left()->value() == 1);
        CHECK(tree.size() == 3);

        const auto evens = lab::where(tree, [](int value) { return value % 2 == 0; });
        CHECK(evens.size() == 1);
        CHECK(evens.find(2) != nullptr);
        CHECK(lab::where(tree, [](int) { return false; }).empty());
        CHECK(lab::where(tree, [](int) { return true; }).contains_subtree(tree));

        struct Increase {
            // Увеличивает значение на единицу.
            int operator()(int value) & { return value + 1; }
        };
        struct AboveOne {
            // Проверяет, больше ли значение единицы.
            bool operator()(int value) & { return value > 1; }
        };
        CHECK(lab::map(tree, Increase{}).find(4) != nullptr);
        CHECK(lab::where(tree, AboveOne{}).size() == 2);

        const int folded = lab::reduce(tree, 9, [](int value, int acc) {
            return value - 2 * acc;
        });
        CHECK(folded == -63);
    });
}
