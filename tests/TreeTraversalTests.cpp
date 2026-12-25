#include "TestSupport.hpp"
#include "tree/AVLTree.hpp"

#include <initializer_list>

using Tree = lab::AVLTree<int>;
using lab::Traversal;

namespace {

// Сверяет каждое значение при посещении, для ЛКП проверяет и прошивку.
template<class Expected>
void check_order(const Tree& tree, Traversal order, Expected expected) {
    std::size_t index = 0;
    auto check_value = [&](int value) {
        CHECK(index < tree.size());
        CHECK(value == expected(index));
        ++index;
    };
    tree.for_each(order, check_value);
    CHECK(index == tree.size());
    if (order == Traversal::lkp) {
        index = 0;
        tree.for_each_threaded(check_value);
        CHECK(index == tree.size());
    }
}

// Проверяет порядок обхода по заданному списку.
void check_visit(const Tree& tree, Traversal order, std::initializer_list<int> values) {
    CHECK(tree.size() == values.size());
    check_order(tree, order, [&](std::size_t i) { return values.begin()[i]; });
}

// Проверяет оба обхода ЛКП на последовательных ключах.
void check_range(const Tree& tree, int first) {
    check_order(tree, Traversal::lkp, [first](std::size_t i) { return first + static_cast<int>(i); });
}

}  // namespace

// Проверяет обходы, прошивку и балансировку.
int main() {
    return lab::test::run([] {
        Tree tree;
        check_visit(tree, Traversal::lkp, {});
        CHECK(tree.empty());
        CHECK_THROWS_AS(check_visit(tree, static_cast<Traversal>(-1), {}), std::invalid_argument);
        for (const int value : {8, 3, 10, 1, 6, 14, 4, 7, 13}) {
            tree.insert(value);
        }

        check_visit(tree, Traversal::klp, {8, 3, 1, 6, 4, 7, 13, 10, 14});
        check_visit(tree, Traversal::kpl, {8, 13, 14, 10, 3, 6, 7, 4, 1});
        check_visit(tree, Traversal::lkp, {1, 3, 4, 6, 7, 8, 10, 13, 14});
        check_visit(tree, Traversal::lpk, {1, 4, 7, 6, 3, 10, 14, 13, 8});
        check_visit(tree, Traversal::plk, {14, 10, 13, 7, 4, 6, 1, 3, 8});
        check_visit(tree, Traversal::pkl, {14, 13, 10, 8, 7, 6, 4, 3, 1});
        tree.erase(8);
        tree.insert(9);
        check_visit(tree, Traversal::lkp, {1, 3, 4, 6, 7, 9, 10, 13, 14});
        CHECK(lab::test::check_avl(tree.root()) == 4);

        for (const int direction : {-1, 1}) {
            Tree sorted;
            for (int value = 0; value < 100; ++value) {
                CHECK(sorted.insert(direction * value));
                lab::test::check_avl(sorted.root());
                check_range(sorted, direction > 0 ? 0 : -value);
            }
            CHECK(sorted.height() <= 9);
            for (int value = 0; value < 100; ++value) {
                CHECK(sorted.erase(direction * value));
                lab::test::check_avl(sorted.root());
                check_range(sorted, direction > 0 ? value + 1 : -99);
            }
            CHECK(sorted.empty());
        }
    });
}
