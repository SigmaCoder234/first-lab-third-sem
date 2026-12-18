#pragma once

#include "smart_ptr/UnqPtr.hpp"

#include <cstddef>
#include <initializer_list>
#include <limits>
#include <stdexcept>
#include <utility>

namespace lab {

// Временный массив для стека обхода, таблицы узлов и замеров.
template<class T>
class Buffer {
    UnqPtr<T[]> data_;
    std::size_t size_ = 0;
    std::size_t capacity_ = 0;

public:
    // Создаёт пустой буфер.
    Buffer() = default;

    // Заполняет буфер начальными элементами.
    Buffer(std::initializer_list<T> values) {
        reserve(values.size());
        for (const auto& value : values) push(value);
    }

    // Забирает массив и обнуляет размеры у источника.
    Buffer(Buffer&& other) noexcept
        : data_(std::move(other.data_)), size_(std::exchange(other.size_, 0)),
          capacity_(std::exchange(other.capacity_, 0)) {}

    // Передаёт массив вместе с его размерами.
    Buffer& operator=(Buffer&& other) noexcept {
        if (this != &other) {
            data_ = std::move(other.data_);
            size_ = std::exchange(other.size_, 0);
            capacity_ = std::exchange(other.capacity_, 0);
        }
        return *this;
    }

    // Возвращает число занятых ячеек.
    std::size_t size() const noexcept { return size_; }
    // Проверяет, остались ли элементы.
    bool empty() const noexcept { return size_ == 0; }
    // Возвращает начало диапазона для чтения.
    const T* begin() const noexcept { return data_.Get(); }
    // Возвращает адрес за последним элементом.
    const T* end() const noexcept { return empty() ? begin() : begin() + size_; }

    // Возвращает ячейку с проверкой границ.
    T& operator[](std::size_t index) {
        if (index >= size_) throw std::out_of_range("Buffer index out of range");
        return data_[index];
    }

    // Читает ячейку неизменяемого буфера.
    const T& operator[](std::size_t index) const {
        if (index >= size_) throw std::out_of_range("Buffer index out of range");
        return data_[index];
    }

    // Увеличивает вместимость без изменения числа элементов.
    void reserve(std::size_t capacity) {
        if (capacity <= capacity_) return;
        auto larger = MakeUnq<T[]>(capacity);
        for (std::size_t i = 0; i < size_; ++i) larger[i] = std::move(data_[i]);
        data_ = std::move(larger);
        capacity_ = capacity;
    }

    // Добавляет элемент, удваивая заполненный массив.
    void push(T value) {
        if (size_ == capacity_) {
            if (capacity_ > std::numeric_limits<std::size_t>::max() / 2) {
                throw std::length_error("Buffer is too large");
            }
            reserve(capacity_ == 0 ? 1 : 2 * capacity_);
        }
        data_[size_] = std::move(value);
        ++size_;
    }

    // Возвращает вершину стека.
    T& back() {
        if (empty()) throw std::out_of_range("Empty buffer");
        return data_[size_ - 1];
    }

    // Убирает верхний элемент и освобождает его ресурсы.
    void pop() {
        back() = T{};
        --size_;
    }
};

} // namespace lab