#include "TestSupport.hpp"
#include "tree/AVLTree.hpp"

// Проверяет извлечение и вхождение поддеревьев.
int main() {
    return lab::test::run([] {
        lab::AVLTree<int> tree;
        lab::AVLTree<int> empty;
        CHECK(tree.contains_subtree(empty));
        CHECK_THROWS_AS(tree.extract_subtree(3), std::out_of_range);
        for (const int value : {8, 6, 10, 4, 7}) {
            tree.insert(value);
        }

        auto subtree = tree.extract_subtree(6);
        CHECK(subtree.size() == 3);
        CHECK(lab::test::check_avl(subtree.root()) == 2);
        CHECK(subtree.root()->left()->value() == 4);
        CHECK(subtree.root()->right()->value() == 7);
        CHECK(tree.contains_subtree(subtree));
        CHECK(!empty.contains_subtree(subtree));

        lab::AVLTree<int> different_shape;
        for (const int value : {6, 7, 4}) {
            different_shape.insert(value);
        }
        CHECK(tree.contains_subtree(different_shape));
        lab::AVLTree<int> original;
        lab::AVLTree<int> different;
        for (const int value : {5, 3, 8, 4}) {
            original.insert(value);
        }
        for (const int value : {4, 3, 8, 5}) {
            different.insert(value);
        }
        CHECK(!original.contains_subtree(different));

        subtree.erase(4);
        CHECK(tree.find(4) != nullptr);
        CHECK(!tree.contains_subtree(subtree));
    });
}
