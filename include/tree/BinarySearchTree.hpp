#pragma once

#include "smart_ptr/ShrdPtr.hpp"
#include "tree/Buffer.hpp"

#include <cmath>
#include <complex>
#include <cstddef>
#include <functional>
#include <iterator>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace lab {

enum class Traversal { klp, kpl, lkp, lpk, plk, pkl };

namespace detail {
template<class T, class Compare>
struct TreeSerializationAccess;

template<class T>
constexpr bool can_move = std::is_nothrow_destructible_v<T> && std::is_convertible_v<T, T>;

template<class T>
constexpr bool can_copy = can_move<T> && std::is_convertible_v<T&, T>
    && std::is_convertible_v<const T&, T> && std::is_convertible_v<const T, T>;

template<class T>
concept BooleanResult = std::is_convertible_v<T, bool> && requires(T&& value) {
    requires std::is_convertible_v<decltype(!std::forward<T>(value)), bool>;
};

template<class Function, class... Args>
concept BooleanFunction = std::is_invocable_v<Function, Args...>
    && BooleanResult<std::invoke_result_t<Function, Args...>>;
}  // namespace detail

template<class T, class Compare = std::less<T>>
    requires (detail::can_move<T> && detail::can_copy<Compare>
              && detail::BooleanFunction<const Compare&, const T&, const T&>)
class BinarySearchTree {
public:
    class Node {
    public:
        // Создаёт узел с заданным значением.
        explicit Node(T value) : value_(std::move(value)) {}

        // Запрещает поверхностное копирование дочерних связей.
        Node(const Node&) = delete;
        // Запрещает подмену ветвей присваиванием узла.
        Node& operator=(const Node&) = delete;

        // Возвращает значение узла.
        const T& value() const noexcept { return value_; }
        // Возвращает левого потомка.
        const Node* left() const noexcept { return left_.Get(); }
        // Возвращает правого потомка.
        const Node* right() const noexcept { return right_.Get(); }

    private:
        friend class BinarySearchTree;
        friend struct detail::TreeSerializationAccess<T, Compare>;

        T value_;
        ShrdPtr<Node> left_;
        ShrdPtr<Node> right_;
        // Прошивка не владеет узлом, иначе возникнет цикл с дочерней связью.
        mutable const Node* successor_ = nullptr;
    };

    // Создаёт пустое дерево с компаратором.
    explicit BinarySearchTree(Compare compare = {}) : compare_(std::move(compare)) {}

    // Копирует дерево вместе с его формой.
    BinarySearchTree(const BinarySearchTree& other) requires detail::can_copy<T>
        : BinarySearchTree(other.compare_) {
        clone_from(other.root());
    }

    // Забирает узлы и опустошает исходное дерево.
    BinarySearchTree(BinarySearchTree&& other) noexcept(std::is_nothrow_copy_constructible_v<Compare>)
        : compare_(other.compare_), root_(std::move(other.root_)), size_(std::exchange(other.size_, 0)) {
        other.invalidate_threads();
    }

    // Заменяет дерево независимой копией.
    BinarySearchTree& operator=(const BinarySearchTree& other)
        requires (detail::can_copy<T> && std::is_nothrow_swappable_v<Compare>) {
        if (this != &other) {
            BinarySearchTree copy(other);
            swap_contents(copy);
        }
        return *this;
    }

    // Заменяет дерево узлами другого дерева.
    BinarySearchTree& operator=(BinarySearchTree&& other)
        noexcept(std::is_nothrow_copy_constructible_v<Compare>)
        requires std::is_nothrow_swappable_v<Compare> {
        if (this != &other) {
            BinarySearchTree moved(std::move(other));
            swap_contents(moved);
        }
        return *this;
    }

    // Освобождает все узлы дерева.
    ~BinarySearchTree() { clear(); }

    // Возвращает корень дерева.
    const Node* root() const noexcept { return root_.Get(); }
    // Возвращает компаратор ключей.
    const Compare& comparator() const noexcept { return compare_; }
    // Возвращает число узлов.
    std::size_t size() const noexcept { return size_; }
    // Проверяет, пусто ли дерево.
    bool empty() const noexcept { return size_ == 0; }

    // Вставляет значение с новым ключом.
    bool insert(T value) {
        auto* position = find_position(root_, value);
        if (*position) {
            return false;
        }
        *position = MakeShrd<Node>(std::move(value));
        ++size_;
        invalidate_threads();
        return true;
    }

    // Ищет значение по ключу.
    const T* find(const T& key) const {
        const Node* node = find_position(root_, key)->Get();
        return node ? &node->value_ : nullptr;
    }

    // Удаляет узел с заданным ключом.
    bool erase(const T& key) {
        auto& position = *find_position(root_, key);
        if (!position) {
            return false;
        }

        auto removed = std::move(position);
        if (!removed->left_) {
            position = std::move(removed->right_);
        } else if (!removed->right_) {
            position = std::move(removed->left_);
        } else {
            auto* successor_position = &removed->right_;
            while ((*successor_position)->left_) {
                successor_position = &(*successor_position)->left_;
            }
            auto successor = std::move(*successor_position);
            *successor_position = std::move(successor->right_);
            successor->left_ = std::move(removed->left_);
            successor->right_ = std::move(removed->right_);
            position = std::move(successor);
        }
        --size_;
        invalidate_threads();
        return true;
    }

    // Освобождает узлы по одному, без рекурсии.
    void clear() noexcept {
        invalidate_threads();
        // Перед удалением отсоединяем потомков узла.
        while (root_) {
            if (root_->left_) {
                rotate_right(root_);
            } else {
                auto removed = std::move(root_);
                root_ = std::move(removed->right_);
            }
        }
        size_ = 0;
    }

    // Балансирует дерево поворотами.
    void rebalance() noexcept {
        if (size_ < 2) {
            return;
        }
        invalidate_threads();

        // Алгоритм Дея — Стаута — Уоррена превращает дерево в упорядоченную цепочку.
        for (auto* position = &root_; *position;) {
            if ((*position)->left_) {
                rotate_right(*position);
            } else {
                position = &(*position)->right_;
            }
        }

        // Заполняем нижний уровень и собираем остальную часть дерева.
        std::size_t perfect_size = 1;
        while (perfect_size <= (size_ - 1) / 2) {
            perfect_size = 2 * perfect_size + 1;
        }
        compress(size_ - perfect_size);
        for (std::size_t count = perfect_size / 2; count > 0; count /= 2) {
            compress(count);
        }
    }

    // Обходит узлы в заданном порядке. Менять дерево во время обхода нельзя.
    template<class Visitor>
        requires std::is_invocable_v<Visitor&, const T&>
    void for_each(Traversal order, Visitor&& visitor) const {
        for_each_node(order, [&](const Node& node) { std::invoke(visitor, node.value_); });
    }

    // Обходит узлы по связям прошивки ЛКП.
    template<class Visitor>
        requires std::is_invocable_v<Visitor&, const T&>
    void for_each_threaded(Visitor&& visitor) const {
        if (!threads_valid_) {
            build_threads();
        }
        for (const Node* node = first_threaded_; node; node = node->successor_) {
            std::invoke(visitor, node->value_);
        }
    }

    // Копирует ветвь с заданным корнем.
    BinarySearchTree extract_subtree(const T& key) const requires detail::can_copy<T> {
        const Node* node = find_position(root_, key)->Get();
        if (!node) {
            throw std::out_of_range("Subtree root was not found");
        }
        BinarySearchTree result(compare_);
        result.clone_from(node);
        return result;
    }

    // Проверяет совпадение формы и значений поддерева.
    bool contains_subtree(const BinarySearchTree& pattern) const
        requires requires(const T& left, const T& right) {
            requires detail::BooleanResult<decltype(left == right)>;
            requires detail::BooleanResult<decltype(left != right)>;
        }
    {
        if (pattern.empty()) {
            return true;
        }

        const Node* candidate = find_position(root_, pattern.root()->value())->Get();
        struct Match {
            const Node* left;
            const Node* right;
        };
        Buffer<Match> pending{{candidate, pattern.root()}};
        while (!pending.empty()) {
            const auto [left, right] = pending.back();
            pending.pop();
            if (!left || !right) {
                if (left != right) {
                    return false;
                }
                continue;
            }
            if (left->value() != right->value()) {
                return false;
            }
            pending.push({left->left(), right->left()});
            pending.push({left->right(), right->right()});
        }
        return true;
    }

private:
    friend struct detail::TreeSerializationAccess<T, Compare>;

    enum class Step { display, left, right };
    struct Steps {
        Step order[3];
    };

    // Выбирает порядок действий для обхода.
    static Steps traversal_steps(Traversal order) {
        switch (order) {
            case Traversal::klp: return {{Step::display, Step::left, Step::right}};
            case Traversal::kpl: return {{Step::display, Step::right, Step::left}};
            case Traversal::lkp: return {{Step::left, Step::display, Step::right}};
            case Traversal::lpk: return {{Step::left, Step::right, Step::display}};
            case Traversal::plk: return {{Step::right, Step::left, Step::display}};
            case Traversal::pkl: return {{Step::right, Step::display, Step::left}};
        }
        throw std::invalid_argument("Unknown traversal order");
    }

    // Проверяет допустимость ключа.
    static void validate_key(const T& value) {
        if constexpr (std::is_floating_point_v<T>) {
            if (!std::isfinite(value)) {
                throw std::invalid_argument("Numeric key must be finite");
            }
        } else if constexpr (std::is_same_v<T, std::complex<double>>) {
            if (!std::isfinite(value.real()) || !std::isfinite(value.imag())) {
                throw std::invalid_argument("Both components of a complex key must be finite");
            }
        } else if constexpr (requires { validate_tree_key(value); }) {
            validate_tree_key(value);
        }
    }

    // Ищет связь с узлом или позицию для вставки.
    template<class Owner>
    Owner* find_position(Owner& root, const T& key) const {
        validate_key(key);
        auto* position = &root;
        while (*position) {
            const T& stored = (*position)->value_;
            if (std::invoke(compare_, key, stored)) {
                position = &(*position)->left_;
            } else if (std::invoke(compare_, stored, key)) {
                position = &(*position)->right_;
            } else {
                break;
            }
        }
        return position;
    }

    // Обходит узлы с помощью стека.
    template<class Visitor>
    void for_each_node(Traversal order, Visitor visitor) const {
        const Steps steps = traversal_steps(order);
        if (!root_) {
            return;
        }
        struct Frame {
            const Node* node;
            std::size_t next = 0;
        };
        Buffer<Frame> stack{{root()}};
        while (!stack.empty()) {
            auto& frame = stack.back();
            if (frame.next == std::size(steps.order)) {
                stack.pop();
                continue;
            }
            const Step step = steps.order[frame.next++];
            if (step == Step::display) {
                visitor(*frame.node);
            } else {
                const Node* child = step == Step::left ? frame.node->left() : frame.node->right();
                if (child) {
                    stack.push({child});
                }
            }
        }
    }

    // Копирует ветвь с сохранением её формы.
    void clone_from(const Node* source) {
        if (!source) {
            return;
        }
        struct CopyTask {
            const Node* original;
            ShrdPtr<Node>* position;
        };
        Buffer<CopyTask> pending{{source, &root_}};
        while (!pending.empty()) {
            const auto [original, position] = pending.back();
            pending.pop();
            *position = MakeShrd<Node>(original->value());
            ++size_;
            auto& copy = **position;
            if (original->right()) {
                pending.push({original->right(), &copy.right_});
            }
            if (original->left()) {
                pending.push({original->left(), &copy.left_});
            }
        }
    }

    // Обменивает узлы, размеры и компараторы.
    void swap_contents(BinarySearchTree& other) noexcept {
        using std::swap;
        swap(compare_, other.compare_);
        root_.Swap(other.root_);
        swap(size_, other.size_);
        invalidate_threads();
        other.invalidate_threads();
    }

    // Поднимает левого потомка правым поворотом.
    static void rotate_right(ShrdPtr<Node>& position) noexcept {
        auto parent = std::move(position);
        auto pivot = std::move(parent->left_);
        parent->left_ = std::move(pivot->right_);
        pivot->right_ = std::move(parent);
        position = std::move(pivot);
    }

    // Поднимает правого потомка левым поворотом.
    static void rotate_left(ShrdPtr<Node>& position) noexcept {
        auto parent = std::move(position);
        auto pivot = std::move(parent->right_);
        parent->right_ = std::move(pivot->left_);
        pivot->left_ = std::move(parent);
        position = std::move(pivot);
    }

    // Выполняет серию левых поворотов вдоль цепочки.
    void compress(std::size_t count) noexcept {
        auto* position = &root_;
        for (std::size_t step = 0; step < count; ++step) {
            rotate_left(*position);
            position = &(*position)->right_;
        }
    }

    // Помечает прошивку устаревшей.
    void invalidate_threads() noexcept {
        first_threaded_ = nullptr;
        threads_valid_ = false;
    }

    // Связывает соседние узлы в порядке ЛКП.
    void build_threads() const {
        const Node* previous = nullptr;
        for_each_node(Traversal::lkp, [&](const Node& node) {
            if (previous) {
                previous->successor_ = &node;
            } else {
                first_threaded_ = &node;
            }
            previous = &node;
        });
        if (previous) {
            previous->successor_ = nullptr;
        }
        threads_valid_ = true;
    }

    [[no_unique_address]] Compare compare_;
    ShrdPtr<Node> root_;
    std::size_t size_ = 0;
    mutable const Node* first_threaded_ = nullptr;
    mutable bool threads_valid_ = false;
};

namespace detail {

template<class T, class Compare>
struct TreeSerializationAccess {
    using Tree = BinarySearchTree<T, Compare>;
    using Node = typename Tree::Node;

    // Проверяет значение и создаёт узел.
    static ShrdPtr<Node> make_node(T value) {
        Tree::validate_key(value);
        return MakeShrd<Node>(std::move(value));
    }

    // Даёт доступ к связи с корнем при чтении.
    static ShrdPtr<Node>& root(Tree& tree) { return tree.root_; }
    // Даёт доступ к связи с левым потомком.
    static ShrdPtr<Node>& left(Node& node) { return node.left_; }
    // Даёт доступ к связи с правым потомком.
    static ShrdPtr<Node>& right(Node& node) { return node.right_; }
    // Учитывает узел, созданный при чтении.
    static void note_insertion(Tree& tree) { ++tree.size_; }
};

}  // namespace detail
}  // namespace lab