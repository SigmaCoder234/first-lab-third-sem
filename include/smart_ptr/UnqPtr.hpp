#pragma once

#include <cstddef>
#include <type_traits>
#include <utility>

// Единоличное владение объектом или массивом.
template<class T>
class UnqPtr {
    using Element = std::remove_extent_t<T>;

private:
    Element* ptr_ = nullptr; // сохранять инфу о количестве элементов

    // Удаляет объект или массив.
    static void Destroy(Element* ptr) {
        if constexpr (std::is_array_v<T>) {
            delete[] ptr;
        } else {
            delete ptr;
        }
    }

    // Удаляет старое значение и сохраняет новый адрес.
    void ResetAddress(Element* newPtr) {
        if (ptr_ == newPtr) return; // Защита от p.Reset(p.Get()).
        Destroy(ptr_);
        ptr_ = newPtr;
    }

public:
    // Создаёт пустой указатель.
    UnqPtr() = default;
    // Принимает владение объектом.
    explicit UnqPtr(Element* ptr) noexcept requires (!std::is_array_v<T>) : ptr_(ptr) {}
    // Создаёт пустой указатель на массив.
    explicit UnqPtr(std::nullptr_t) noexcept requires std::is_array_v<T> {}

    // Для массива можно добавить const, но нельзя заменить тип элемента на его базовый класс.
    template<class U>
        requires (std::is_array_v<T> && std::is_convertible_v<U (*)[], Element (*)[]>)
    explicit UnqPtr(U* ptr) noexcept : ptr_(ptr) {}

    // Освобождает принадлежащую память.
    ~UnqPtr() { Destroy(ptr_); }

    // Копирование запрещено: у объекта должен быть один владелец.
    UnqPtr(const UnqPtr&) = delete;
    // Запрещает копирующее присваивание.
    UnqPtr& operator=(const UnqPtr&) = delete;

    // Перемещение: other отдаёт адрес и становится пустым.
    UnqPtr(UnqPtr&& other) noexcept : ptr_(other.Release()) {}

    // Сначала забираем адрес у other, потом удаляем свой объект:
    // other может находиться внутри этого объекта (head = std::move(head->next)).
    UnqPtr& operator=(UnqPtr&& other) {
        ResetAddress(other.Release());
        return *this;
    }

    // U* -> T* разрешает подтипизацию объектов и проверяет совместимость типов массивов.
    template<class U>
        requires std::is_convertible_v<U*, T*>
    UnqPtr(UnqPtr<U>&& other) noexcept : ptr_(other.Release()) {}

    // Принимает владение объектом совместимого типа.
    template<class U>
        requires std::is_convertible_v<U*, T*>
    UnqPtr& operator=(UnqPtr<U>&& other) {
        ResetAddress(other.Release());
        return *this;
    }

    // Возвращает адрес объекта или массива.
    Element* Get() const { return ptr_; }

    // Отдаёт адрес без удаления.
    Element* Release() {
        Element* released = ptr_;
        ptr_ = nullptr;
        return released;
    }

    // Заменяет или освобождает объект.
    void Reset(Element* newPtr = nullptr) requires (!std::is_array_v<T>) { ResetAddress(newPtr); }
    // Освобождает массив.
    void Reset(std::nullptr_t = nullptr) requires std::is_array_v<T> { ResetAddress(nullptr); }

    // Принимает владение новым массивом.
    template<class U>
        requires (std::is_array_v<T> && std::is_convertible_v<U (*)[], Element (*)[]>)
    void Reset(U* newPtr) { ResetAddress(newPtr); }

    // Обменивает адреса двух указателей.
    void Swap(UnqPtr& other) { std::swap(ptr_, other.ptr_); }

    // Проверяет наличие адреса.
    explicit operator bool() const { return ptr_ != nullptr; }
    // Возвращает ссылку на объект.
    T& operator*() const requires (!std::is_array_v<T>) { return *ptr_; }
    // Даёт доступ к членам объекта.
    Element* operator->() const requires (!std::is_array_v<T>) { return ptr_; }
    // Возвращает элемент массива по индексу.
    Element& operator[](std::size_t index) const requires std::is_array_v<T> { return ptr_[index]; }
};

// Создаёт объект под управлением указателя.
template<class T, class... Args>
    requires (!std::is_array_v<T>)
UnqPtr<T> MakeUnq(Args&&... args) {
    return UnqPtr<T>(new T(std::forward<Args>(args)...));
}

// Создаёт массив заданного размера.
template<class T>
    requires std::is_unbounded_array_v<T>
UnqPtr<T> MakeUnq(std::size_t count) {
    using Element = std::remove_extent_t<T>;
    return UnqPtr<T>(new Element[count]{});
}

// Создаёт массив с размером из типа.
template<class T>
    requires std::is_bounded_array_v<T>
UnqPtr<T> MakeUnq() {
    using Element = std::remove_extent_t<T>;
    return UnqPtr<T>(new Element[std::extent_v<T>]{});
}
