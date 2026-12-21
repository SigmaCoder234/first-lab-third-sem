#pragma once

#include "tree/BinarySearchTree.hpp"

#include <functional>
#include <type_traits>
#include <utility>

namespace lab {

// Преобразует значения и собирает новое дерево.
template<class T, class Compare, class Transform>
    requires std::is_invocable_r_v<T, Transform&, const T&>
BinarySearchTree<T, Compare> map(const BinarySearchTree<T, Compare>& tree, Transform&& transform) {
    BinarySearchTree<T, Compare> result(tree.comparator());
    tree.for_each(Traversal::klp, [&](const T& value) {
        result.insert(std::invoke(transform, value));
    });
    return result;
}

// Отбирает значения по условию.
template<class T, class Compare, class Predicate>
    requires (std::is_copy_constructible_v<T> && std::is_invocable_r_v<bool, Predicate&, const T&>)
BinarySearchTree<T, Compare> where(const BinarySearchTree<T, Compare>& tree, Predicate&& predicate) {
    BinarySearchTree<T, Compare> result(tree.comparator());
    tree.for_each(Traversal::klp, [&](const T& value) {
        if (std::invoke(predicate, value)) {
            result.insert(value);
        }
    });
    return result;
}

// Сворачивает значения в порядке ЛКП.
template<class T, class Compare, class Accumulator, class Fold>
    requires requires(Fold& fold, const T& value, Accumulator& accumulator) {
        accumulator = std::invoke(fold, value, std::move(accumulator));
    }
Accumulator reduce(const BinarySearchTree<T, Compare>& tree, Accumulator initial, Fold&& fold) {
    tree.for_each(Traversal::lkp, [&](const T& value) {
        initial = std::invoke(fold, value, std::move(initial));
    });
    return initial;
}

}  // namespace lab
