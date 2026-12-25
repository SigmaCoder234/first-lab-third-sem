#include "TestSupport.hpp"
#include "tree/AVLTree.hpp"

#include <memory>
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
    using Owner = std::shared_ptr<Tree::Node>;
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
    CHECK(root.use_count() == 1);
    CHECK(Access::left(*root).use_count() == 1);
    CHECK(Access::right(*root).use_count() == 1);

    std::shared_ptr<const Tree::Node> saved = root;
    std::weak_ptr<const Tree::Node> observer = saved;
    CHECK(saved.use_count() == 2);
    CHECK(tree.erase(Tracked{8}));
    CHECK(tree.root()->value().key == 9);
    CHECK(saved->value().key == 8);
    CHECK(saved.use_count() == 1);
    CHECK(Tracked::alive == 4);
    CHECK(!observer.expired());
    saved.reset();
    CHECK(observer.expired());
    CHECK(Tracked::alive == 3);

    lab::test::check_avl(tree.root());
    tree.for_each_threaded([](const Tracked&) {});
    tree.clear();
    CHECK(Tracked::alive == 0);
}

// Проверяет, что поворот меняет связь у родителя и сохраняет сами узлы.
void check_branch_rotation() {
    lab::AVLTree<int> tree;
    for (int key : {8, 4, 12, 3}) tree.insert(key);
    const auto* root = tree.root();
    const auto* old_left = root->left();
    const auto* pivot = old_left->left();
    CHECK(tree.insert(2));
    CHECK(tree.root() == root);
    CHECK(root->left() == pivot);
    CHECK(pivot->right() == old_left);
    CHECK(pivot->left()->value() == 2);
    lab::test::check_avl(root);
}

}  // namespace

// Проверяет владение узлами, копирование и перемещение.
int main() {
    return lab::test::run([] {
        check_shared_nodes();
        check_branch_rotation();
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
