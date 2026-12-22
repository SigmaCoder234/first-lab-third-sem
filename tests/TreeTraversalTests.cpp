#include "TestSupport.hpp"
#include "tree/AVLTree.hpp"

#include "tree/Buffer.hpp"

using Tree = lab::AVLTree<int>;
using lab::Traversal;

namespace {

using Values = lab::Buffer<int>;

// Сравнивает результаты обходов по порядку и длине.
bool operator==(const Values& a, const Values& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i] != b[i]) return false;
    }
    return true;
}

// Собирает значения обычного обхода.
Values visit(const Tree& tree, Traversal order) {
    Values values;
    tree.for_each(order, [&](int value) { values.push(value); });
    return values;
}

// Собирает значения прошитого обхода.
Values threaded(const Tree& tree) {
    Values values;
    tree.for_each_threaded([&](int value) { values.push(value); });
    return values;
}

}  // namespace

// Проверяет обходы, прошивку и балансировку.
int main() {
    return lab::test::run([] {
        Tree tree;
        CHECK(visit(tree, Traversal::lkp).empty());
        CHECK(threaded(tree).empty());
        CHECK(tree.empty());
        CHECK_THROWS_AS(visit(tree, static_cast<Traversal>(-1)), std::invalid_argument);
        for (const int value : {8, 3, 10, 1, 6, 14, 4, 7, 13}) {
            tree.insert(value);
        }

        CHECK(visit(tree, Traversal::klp) == Values{8, 3, 1, 6, 4, 7, 13, 10, 14});
        CHECK(visit(tree, Traversal::kpl) == Values{8, 13, 14, 10, 3, 6, 7, 4, 1});
        CHECK(visit(tree, Traversal::lkp) == Values{1, 3, 4, 6, 7, 8, 10, 13, 14});
        CHECK(visit(tree, Traversal::lpk) == Values{1, 4, 7, 6, 3, 10, 14, 13, 8});
        CHECK(visit(tree, Traversal::plk) == Values{14, 10, 13, 7, 4, 6, 1, 3, 8});
        CHECK(visit(tree, Traversal::pkl) == Values{14, 13, 10, 8, 7, 6, 4, 3, 1});
        CHECK(threaded(tree) == visit(tree, Traversal::lkp));
        tree.erase(8);
        tree.insert(9);
        CHECK(threaded(tree) == visit(tree, Traversal::lkp));
        CHECK(lab::test::check_avl(tree.root()) == 4);

        for (const int direction : {-1, 1}) {
            Tree sorted;
            for (int value = 0; value < 100; ++value) {
                CHECK(sorted.insert(direction * value));
                lab::test::check_avl(sorted.root());
                CHECK(threaded(sorted) == visit(sorted, Traversal::lkp));
            }
            CHECK(sorted.height() <= 9);
            for (int value = 0; value < 100; ++value) {
                CHECK(sorted.erase(direction * value));
                lab::test::check_avl(sorted.root());
                CHECK(threaded(sorted) == visit(sorted, Traversal::lkp));
            }
            CHECK(sorted.empty());
        }
    });
}
