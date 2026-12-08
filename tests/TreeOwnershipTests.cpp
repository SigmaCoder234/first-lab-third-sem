#include "TestSupport.hpp"
#include "tree/BinarySearchTree.hpp"

#include <utility>
#include <vector>

namespace {

struct Tracked {
    static inline int alive = 0;
    int key;

    // Создаёт объект и увеличивает счётчик живых экземпляров.
    explicit Tracked(int value) : key(value) { ++alive; }
    // Создаёт копию с тем же ключом.
    Tracked(const Tracked& other) : Tracked(other.key) {}
    // Переносит ключ в новый экземпляр.
    Tracked(Tracked&& other) noexcept : Tracked(other.key) {}
    // Уменьшает счётчик живых объектов.
    ~Tracked() { --alive; }

    // Сравнивает объекты по ключу.
    bool operator<(const Tracked& other) const { return key < other.key; }
};

}  // namespace

// Проверяет владение узлами, копирование и перемещение.
int main() {
    return lab::test::run([] {
        {
            lab::BinarySearchTree<Tracked> tree;
            for (int value = 0; value < 6000; ++value) {
                tree.insert(Tracked{value});
            }
            CHECK(Tracked::alive == 6000);
            auto copy = tree;
            CHECK(Tracked::alive == 12000);
            auto moved = std::move(copy);
            CHECK(copy.empty());
            CHECK(moved.size() == tree.size());
            CHECK(moved.root() != tree.root());
            CHECK(moved.erase(Tracked{0}));
            CHECK(tree.find(Tracked{0}) != nullptr);
            CHECK(Tracked::alive == 11999);
            tree.clear();
            CHECK(Tracked::alive == 5999);
            tree.insert(Tracked{1});
            tree = moved;
            CHECK(tree.size() == moved.size());
            moved = std::move(tree);
            CHECK(tree.empty());
            CHECK(Tracked::alive == 5999);
        }
        CHECK(Tracked::alive == 0);

        struct Order {
            bool descending;
            // Сравнивает ключи в выбранном направлении.
            bool operator()(int a, int b) const { return descending ? a > b : a < b; }
        };
        lab::BinarySearchTree<int, Order> original(Order{true});
        original.insert(2);
        original.insert(3);
        original.for_each_threaded([](int) {});
        auto moved = std::move(original);
        CHECK(original.empty());
        original.insert(2);
        original.insert(3);
        CHECK(original.root()->left()->value() == 3);
        lab::BinarySearchTree<int, Order> copy(Order{false});
        copy = moved;
        copy.insert(4);
        std::vector<int> values;
        copy.for_each_threaded([&](int value) { values.push_back(value); });
        CHECK(values == std::vector<int>{4, 3, 2});
    });
}
