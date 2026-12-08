#include "TestSupport.hpp"
#include "tree/BinarySearchTree.hpp"

#include <random>
#include <set>
#include <vector>

using lab::BinarySearchTree;
using lab::Traversal;

// Проверяет вставку, поиск и удаление.
int main() {
    return lab::test::run([] {
        BinarySearchTree<int> tree;
        CHECK(tree.empty());
        CHECK(tree.root() == nullptr);
        CHECK(tree.find(8) == nullptr);
        CHECK(!tree.erase(8));

        for (const int value : {8, 3, 10, 1, 6, 14, 13}) {
            CHECK(tree.insert(value));
        }
        CHECK(!tree.insert(8));
        CHECK(tree.size() == 7);
        CHECK(*tree.find(6) == 6);

        CHECK(tree.erase(1));  // Лист.
        CHECK(tree.erase(14)); // Один потомок.
        CHECK(tree.root()->right()->right()->value() == 13);
        CHECK(tree.erase(8));  // Корень с двумя потомками.
        CHECK(tree.root()->value() == 10);
        CHECK(tree.size() == 4);

        tree.clear();
        for (const int value : {10, 5, 20, 15, 17, 30}) {
            tree.insert(value);
        }
        CHECK(tree.erase(10));
        CHECK(tree.root()->value() == 15);
        CHECK(tree.root()->right()->left()->value() == 17);
        tree.clear();
        tree.insert(2);
        tree.insert(1);
        CHECK(tree.erase(2));
        CHECK(tree.root()->value() == 1);
        CHECK(tree.erase(1));
        CHECK(tree.empty());

        std::set<int> expected;
        std::mt19937 generator(3107);
        std::uniform_int_distribution<int> keys(-100, 100);
        for (int step = 0; step < 3000; ++step) {
            const int key = keys(generator);
            if (step % 3 == 0) {
                CHECK(tree.erase(key) == (expected.erase(key) == 1));
            } else {
                CHECK(tree.insert(key) == expected.insert(key).second);
            }
            CHECK(tree.size() == expected.size());
            CHECK((tree.find(key) != nullptr) == expected.contains(key));
            if (step % 29 == 0) {
                std::vector<int> actual;
                tree.for_each(Traversal::lkp, [&](int value) { actual.push_back(value); });
                CHECK(actual == std::vector<int>(expected.begin(), expected.end()));
            }
        }
    });
}
