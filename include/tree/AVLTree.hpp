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
// Даёт доступ к узлам при восстановлении дерева из строки.
template<class T, class Compare>
struct TreeSerializationAccess;
}  // namespace detail

// Хранит уникальные ключи и поддерживает баланс после вставки и удаления.
template<class T, class Compare = std::less<T>>
class AVLTree {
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
        // Возвращает высоту поддерева в уровнях.
        int height() const noexcept { return height_; }
        // Вычисляет разность высот левой и правой ветвей.
        int balance_factor() const noexcept { return height_of(left_) - height_of(right_); }

    private:
        friend class AVLTree;
        friend struct detail::TreeSerializationAccess<T, Compare>;

        T value_;
        ShrdPtr<Node> left_;
        ShrdPtr<Node> right_;
        int height_ = 1;
        // Прошивка не владеет узлом, иначе возникнет цикл с дочерней связью.
        mutable const Node* successor_ = nullptr;
    };

    // Создаёт пустое дерево с компаратором.
    explicit AVLTree(Compare compare = {}) : compare_(std::move(compare)) {}

    // Копирует дерево вместе с его формой.
    AVLTree(const AVLTree& other) requires std::is_copy_constructible_v<T>
        : AVLTree(other.compare_) {
        clone_from(other.root());
    }

    // Забирает узлы и опустошает исходное дерево.
    AVLTree(AVLTree&& other) noexcept(std::is_nothrow_copy_constructible_v<Compare>)
        : compare_(other.compare_), root_(std::move(other.root_)), size_(std::exchange(other.size_, 0)) {
        other.invalidate_threads();
    }

    // Заменяет дерево независимой копией.
    AVLTree& operator=(const AVLTree& other)
        requires (std::is_copy_constructible_v<T> && std::is_nothrow_swappable_v<Compare>) {
        if (this != &other) {
            AVLTree copy(other);
            swap_contents(copy);
        }
        return *this;
    }

    // Заменяет дерево узлами другого дерева.
    AVLTree& operator=(AVLTree&& other)
        noexcept(std::is_nothrow_copy_constructible_v<Compare>)
        requires std::is_nothrow_swappable_v<Compare> {
        if (this != &other) {
            AVLTree moved(std::move(other));
            swap_contents(moved);
        }
        return *this;
    }

    // Освобождает все узлы дерева.
    ~AVLTree() = default;

    // Возвращает корень дерева.
    const Node* root() const noexcept { return root_.Get(); }
    // Возвращает компаратор ключей.
    const Compare& comparator() const noexcept { return compare_; }
    // Возвращает число узлов.
    std::size_t size() const noexcept { return size_; }
    // Проверяет, пусто ли дерево.
    bool empty() const noexcept { return size_ == 0; }

    // Возвращает число уровней, у пустого дерева их нет.
    int height() const noexcept { return height_of(root_); }

    // Вставляет новый ключ и восстанавливает баланс на пути к корню.
    bool insert(T value) {
        validate_key(value);
        if (!insert_into(root_, value)) return false;
        ++size_;
        invalidate_threads();
        return true;
    }

    // Ищет значение по ключу.
    const T* find(const T& key) const {
        const Node* node = find_node(key);
        return node ? &node->value_ : nullptr;
    }

    // Удаляет узел и восстанавливает баланс на пути к корню.
    bool erase(const T& key) {
        validate_key(key);
        if (!erase_from(root_, key)) return false;
        --size_;
        invalidate_threads();
        return true;
    }

    // Освобождает корень и все принадлежащие дереву ветви.
    void clear() noexcept {
        invalidate_threads();
        root_.Reset();
        size_ = 0;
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
    AVLTree extract_subtree(const T& key) const requires std::is_copy_constructible_v<T> {
        const Node* node = find_node(key);
        if (!node) {
            throw std::out_of_range("Subtree root was not found");
        }
        AVLTree result(compare_);
        result.clone_from(node);
        return result;
    }

    // Проверяет совпадение формы и значений поддерева.
    bool contains_subtree(const AVLTree& pattern) const {
        if (pattern.empty()) {
            return true;
        }

        const Node* candidate = find_node(pattern.root()->value());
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

    // Ищет узел по двум сравнениям ключей.
    const Node* find_node(const T& key) const {
        validate_key(key);
        const Node* node = root();
        while (node) {
            if (std::invoke(compare_, key, node->value_)) {
                node = node->left();
            } else if (std::invoke(compare_, node->value_, key)) {
                node = node->right();
            } else {
                return node;
            }
        }
        return nullptr;
    }

    // Спускается до пустой ветви и перемещает значение только при вставке.
    bool insert_into(ShrdPtr<Node>& node, T& value) {
        if (!node) {
            node = MakeShrd<Node>(std::move(value));
            return true;
        }
        if (std::invoke(compare_, value, node->value_)) {
            if (!insert_into(node->left_, value)) return false;
        } else if (std::invoke(compare_, node->value_, value)) {
            if (!insert_into(node->right_, value)) return false;
        } else {
            return false;
        }
        balance(node);
        return true;
    }

    // Отделяет минимальный узел и балансирует оставшуюся ветвь.
    static ShrdPtr<Node> detach_min(ShrdPtr<Node>& node) noexcept {
        if (!node->left_) {
            auto minimum = std::move(node);
            node = std::move(minimum->right_);
            return minimum;
        }
        auto minimum = detach_min(node->left_);
        balance(node);
        return minimum;
    }

    // Заменяет удаляемый узел ребёнком или минимумом правого поддерева.
    bool erase_from(ShrdPtr<Node>& node, const T& key) {
        if (!node) return false;
        if (std::invoke(compare_, key, node->value_)) {
            if (!erase_from(node->left_, key)) return false;
        } else if (std::invoke(compare_, node->value_, key)) {
            if (!erase_from(node->right_, key)) return false;
        } else {
            auto removed = std::move(node);
            if (!removed->left_) {
                node = std::move(removed->right_);
                return true;
            }
            if (!removed->right_) {
                node = std::move(removed->left_);
                return true;
            }
            node = detach_min(removed->right_);
            node->left_ = std::move(removed->left_);
            node->right_ = std::move(removed->right_);
        }
        balance(node);
        return true;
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
            (*position)->height_ = original->height_;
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
    void swap_contents(AVLTree& other) noexcept {
        using std::swap;
        swap(compare_, other.compare_);
        root_.Swap(other.root_);
        swap(size_, other.size_);
        invalidate_threads();
        other.invalidate_threads();
    }

    // Считает высоту пустой ветви равной нулю.
    static int height_of(const ShrdPtr<Node>& node) noexcept {
        return node ? node->height_ : 0;
    }

    // Пересчитывает высоту по двум детям.
    static void update_height(Node& node) noexcept {
        const int left = height_of(node.left_);
        const int right = height_of(node.right_);
        node.height_ = 1 + (left > right ? left : right);
    }

    // Поднимает левого ребёнка, затем обновляет высоты снизу вверх.
    static void rotate_right(ShrdPtr<Node>& node) noexcept {
        auto pivot = std::move(node->left_);
        node->left_ = std::move(pivot->right_);
        update_height(*node);
        pivot->right_ = std::move(node);
        update_height(*pivot);
        node = std::move(pivot);
    }

    // Поднимает правого ребёнка, затем обновляет высоты снизу вверх.
    static void rotate_left(ShrdPtr<Node>& node) noexcept {
        auto pivot = std::move(node->right_);
        node->right_ = std::move(pivot->left_);
        update_height(*node);
        pivot->left_ = std::move(node);
        update_height(*pivot);
        node = std::move(pivot);
    }

    // Выбирает одиночный или двойной поворот по наклону высокой ветви.
    static void balance(ShrdPtr<Node>& node) noexcept {
        update_height(*node);
        const int factor = node->balance_factor();
        if (factor > 1) {
            if (node->left_->balance_factor() < 0) rotate_left(node->left_);
            rotate_right(node);
        } else if (factor < -1) {
            if (node->right_->balance_factor() > 0) rotate_right(node->right_);
            rotate_left(node);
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

    Compare compare_;
    ShrdPtr<Node> root_;
    std::size_t size_ = 0;
    mutable const Node* first_threaded_ = nullptr;
    mutable bool threads_valid_ = false;
};

namespace detail {

template<class T, class Compare>
struct TreeSerializationAccess {
    using Tree = AVLTree<T, Compare>;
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
    // Проверяет готовую ветвь до её присоединения к родителю.
    static void check_balance(Node& node) {
        Tree::update_height(node);
        const int factor = node.balance_factor();
        if (factor < -1 || factor > 1) {
            throw std::invalid_argument("Нарушен баланс AVL-дерева.");
        }
    }

    // Учитывает узел, созданный при чтении.
    static void note_insertion(Tree& tree) { ++tree.size_; }
};

}  // namespace detail
}  // namespace lab