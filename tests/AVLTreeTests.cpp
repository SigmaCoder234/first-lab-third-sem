#include "TestSupport.hpp"
#include "tree/AVLTree.hpp"

#include <random>

using lab::AVLTree;
using lab::Traversal;
using lab::test::check_avl;

namespace {

// Проверяет два одиночных и два двойных поворота при вставке.
void check_rotations() {
    const int orders[][3] = {{30, 20, 10}, {10, 20, 30}, {30, 10, 20}, {10, 30, 20}};
    for (const auto& order : orders) {
        AVLTree<int> tree;
        for (int key : order) CHECK(tree.insert(key));
        CHECK(tree.root()->value() == 20);
        CHECK(tree.root()->left()->value() == 10);
        CHECK(tree.root()->right()->value() == 30);
        CHECK(check_avl(tree.root()) == 2);
    }
}

// Проверяет все четыре поворота при удалении и случай нулевого баланса ребёнка.
void check_deletion_rotations() {
    for (int sign : {-1, 1}) {
        for (int child : {1, 3}) {
            AVLTree<int> tree;
            for (int key : {4, 2, 5, child}) tree.insert(sign * key);
            CHECK(tree.erase(sign * 5));
            const int expected = child == 1 ? 2 : 3;
            CHECK(tree.root()->value() == sign * expected);
            CHECK(check_avl(tree.root()) == 2);
        }
        AVLTree<int> tree;
        for (int key : {4, 2, 5, 1, 3}) tree.insert(sign * key);
        CHECK(tree.erase(sign * 5));
        CHECK(tree.root()->value() == sign * 2);
        CHECK(check_avl(tree.root()) == 3);
    }
}

} // namespace

// Проверяет вставку, поиск и удаление.
int main() {
    return lab::test::run([] {
        check_rotations();
        check_deletion_rotations();
        AVLTree<int> tree;
        CHECK(tree.empty());
        CHECK(tree.height() == 0);
        CHECK(tree.root() == nullptr);
        CHECK(tree.find(8) == nullptr);
        CHECK(!tree.erase(8));

        for (const int value : {8, 3, 13, 1, 6, 10, 14, 15}) {
            CHECK(tree.insert(value));
        }
        CHECK(!tree.insert(8));
        CHECK(tree.size() == 8);
        CHECK(*tree.find(6) == 6);

        CHECK(tree.erase(1));  // Лист.
        CHECK(tree.erase(14)); // Один потомок.
        CHECK(tree.root()->right()->right()->value() == 15);
        CHECK(tree.erase(8));  // Корень с двумя потомками.
        CHECK(tree.root()->value() == 10);
        CHECK(tree.size() == 5);
        check_avl(tree.root());

        tree.clear();
        for (const int value : {10, 5, 20, 3, 8, 15, 30, 17}) {
            tree.insert(value);
        }
        CHECK(tree.erase(10));
        CHECK(tree.root()->value() == 15);
        CHECK(tree.root()->right()->left()->value() == 17);
        check_avl(tree.root());
        tree.clear();
        tree.insert(2);
        tree.insert(1);
        CHECK(tree.erase(2));
        CHECK(tree.root()->value() == 1);
        CHECK(tree.erase(1));
        CHECK(tree.empty());

        // Независимый эталон для всех ключей от -100 до 100.
        bool present[201]{};
        std::size_t count = 0;
        std::mt19937 generator(3107);
        std::uniform_int_distribution<int> keys(-100, 100);
        for (int step = 0; step < 3000; ++step) {
            const int key = keys(generator);
            bool& exists = present[key + 100];
            if (step % 3 == 0) {
                CHECK(tree.erase(key) == exists);
                if (exists) --count;
                exists = false;
            } else {
                CHECK(tree.insert(key) == !exists);
                if (!exists) ++count;
                exists = true;
            }
            CHECK(tree.size() == count);
            CHECK(check_avl(tree.root()) == tree.height());
            CHECK((tree.find(key) != nullptr) == exists);
            if (step % 29 == 0) {
                int next = 0;
                tree.for_each(Traversal::lkp, [&](int value) {
                    while (next < 201 && !present[next]) ++next;
                    CHECK(next < 201 && value == next - 100);
                    ++next;
                });
                while (next < 201) CHECK(!present[next++]);
            }
        }
    });
}
