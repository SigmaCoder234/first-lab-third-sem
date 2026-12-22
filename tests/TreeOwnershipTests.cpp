#include "TestSupport.hpp"
#include "smart_ptr/ShrdPtr.hpp"
#include "tree/AVLTree.hpp"

#include <type_traits>
#include <utility>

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

// Проверяет общих владельцев и отсутствие циклов после прошивки.
void check_shared_nodes() {
    using Tree = lab::AVLTree<Tracked>;
    using Access = lab::detail::TreeSerializationAccess<Tracked, std::less<Tracked>>;
    using Owner = ShrdPtr<Tree::Node>;
    Tree tree;
    for (int key : {8, 3, 10, 9}) {
        tree.insert(Tracked{key});
    }

    auto& root = Access::root(tree);
    static_assert(std::is_same_v<decltype(root), Owner&>);
    static_assert(std::is_same_v<decltype(Access::left(*root)), Owner&>);
    static_assert(std::is_same_v<decltype(Access::right(*root)), Owner&>);
    static_assert(!std::is_copy_constructible_v<Tree::Node>);
    tree.for_each_threaded([](const Tracked&) {});
    CHECK(root.GetReferenceCount() == 1);
    CHECK(Access::left(*root).GetReferenceCount() == 1);
    CHECK(Access::right(*root).GetReferenceCount() == 1);

    ShrdPtr<const Tree::Node> saved = root;
    CHECK(saved.GetReferenceCount() == 2);
    CHECK(tree.erase(Tracked{8}));
    CHECK(tree.root()->value().key == 9);
    CHECK(saved->value().key == 8);
    CHECK(saved.GetReferenceCount() == 1);
    CHECK(Tracked::alive == 4);
    saved.Reset();
    CHECK(Tracked::alive == 3);

    lab::test::check_avl(tree.root());
    tree.for_each_threaded([](const Tracked&) {});
    tree.clear();
    CHECK(Tracked::alive == 0);
}

// Проверяет рост, перенос и освобождение элементов временного массива.
void check_buffer() {
    lab::Buffer<ShrdPtr<Tracked>> items;
    CHECK_THROWS_AS(items.back(), std::out_of_range);
    CHECK_THROWS_AS(items.pop(), std::out_of_range);
    for (int i = 0; i < 17; ++i) items.push(MakeShrd<Tracked>(i));
    items.push(items[0]);
    CHECK(items.back().GetReferenceCount() == 2);
    items.pop();
    CHECK(items[0].GetReferenceCount() == 1);
    auto moved = std::move(items);
    CHECK(items.empty());
    items = std::move(moved);
    CHECK(moved.empty());
    CHECK(items.size() == 17);
    CHECK_THROWS_AS(items[17], std::out_of_range);
    while (!items.empty()) {
        CHECK(items.back()->key == static_cast<int>(items.size()) - 1);
        items.pop();
    }
    CHECK(Tracked::alive == 0);
}

}  // namespace

// Проверяет владение узлами, копирование и перемещение.
int main() {
    return lab::test::run([] {
        check_shared_nodes();
        check_buffer();
        {
            lab::AVLTree<Tracked> tree;
            for (int value = 0; value < 6000; ++value) {
                tree.insert(Tracked{value});
            }
            CHECK(Tracked::alive == 6000);
            auto copy = tree;
            CHECK(lab::test::check_avl(copy.root()) == tree.height());
            CHECK(Tracked::alive == 12000);
            auto moved = std::move(copy);
            CHECK(copy.empty());
            CHECK(moved.size() == tree.size());
            CHECK(moved.root() != tree.root());
            CHECK(moved.erase(Tracked{0}));
            lab::test::check_avl(moved.root());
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
        lab::AVLTree<int, Order> original(Order{true});
        original.insert(2);
        original.insert(3);
        original.for_each_threaded([](int) {});
        auto moved = std::move(original);
        CHECK(original.empty());
        original.insert(2);
        original.insert(3);
        CHECK(original.root()->left()->value() == 3);
        lab::AVLTree<int, Order> copy(Order{false});
        copy = moved;
        copy.insert(4);
        const int expected[]{4, 3, 2};
        int index = 0;
        copy.for_each_threaded([&](int value) {
            CHECK(index < 3 && value == expected[index]);
            ++index;
        });
        CHECK(index == 3);
    });
}
