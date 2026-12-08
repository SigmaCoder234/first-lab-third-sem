#pragma once

#include <cstddef>
#include <type_traits>
#include <utility>

// Совместное владение одним объектом. Все копии разделяют один счётчик в куче.
// При преобразовании Derived -> Base деструктор Base должен быть виртуальным.
template<class T>
class ShrdPtr {
    static_assert(!std::is_array_v<T>, "ShrdPtr supports single objects, not arrays");

    // ShrdPtr<Derived> и ShrdPtr<Base> — разные классы,
    // для преобразований им нужен доступ к полям друг друга.
    template<class U>
    friend class ShrdPtr;

private:
    T* ptr_ = nullptr;
    std::size_t* refCount_ = nullptr;

public:
    // Создаёт пустой указатель.
    ShrdPtr() = default;

    // Принимает объект и создаёт счётчик владельцев.
    explicit ShrdPtr(T* ptr) : ptr_(ptr) {
        if (ptr_ == nullptr) return;

        try {
            refCount_ = new std::size_t(1);
        } catch (...) {
            delete ptr_; 
            throw;
        }
    }

    // Последний владелец удаляет и объект, и счётчик.
    ~ShrdPtr() {
        if (refCount_ != nullptr && --(*refCount_) == 0) {
            delete ptr_;
            delete refCount_;
        }
    }

    // Копирование: ещё один владелец того же объекта.
    ShrdPtr(const ShrdPtr& other) : ptr_(other.ptr_), refCount_(other.refCount_) {
        if (refCount_ != nullptr) ++(*refCount_);
    }

    // Перемещение: число владельцев не меняется, other становится пустым.
    ShrdPtr(ShrdPtr&& other) noexcept : ptr_(other.ptr_), refCount_(other.refCount_) {
        other.ptr_ = nullptr;
        other.refCount_ = nullptr;
    }

    // Преобразование U* -> T* сохраняет общий счётчик владельцев.
    template<class U>
        requires std::is_convertible_v<U*, T*>
    ShrdPtr(const ShrdPtr<U>& other) : ptr_(other.ptr_), refCount_(other.refCount_) {
        if (refCount_ != nullptr) ++(*refCount_);
    }

    // Передаёт владение указателю совместимого типа.
    template<class U>
        requires std::is_convertible_v<U*, T*>
    ShrdPtr(ShrdPtr<U>&& other) noexcept : ptr_(other.ptr_), refCount_(other.refCount_) {
        other.ptr_ = nullptr;
        other.refCount_ = nullptr;
    }

    // Принимает указатель по значению и обменивает ресурсы.
    ShrdPtr& operator=(ShrdPtr other) {
        Swap(other);
        return *this;
    }

    // Возвращает адрес объекта.
    T* Get() const { return ptr_; }

    // Возвращает число владельцев.
    std::size_t GetReferenceCount() const {
        return refCount_ == nullptr ? 0 : *refCount_;
    }

    // Заменяет объект и обновляет счётчик.
    void Reset(T* newPtr = nullptr) {
        if (ptr_ == newPtr) return; // Защита от ptr_.Reset(ptr_.Get()).
        *this = ShrdPtr(newPtr);
    }

    // Обменивает адреса и счётчики.
    void Swap(ShrdPtr& other) {
        std::swap(ptr_, other.ptr_);
        std::swap(refCount_, other.refCount_);
    }

    // Проверяет наличие объекта.
    explicit operator bool() const { return ptr_ != nullptr; }
    // Возвращает ссылку на объект.
    T& operator*() const { return *ptr_; }
    // Даёт доступ к членам объекта.
    T* operator->() const { return ptr_; }
};

// Создаёт объект с общим владением.
template<class T, class... Args>
ShrdPtr<T> MakeShrd(Args&&... args) {
    return ShrdPtr<T>(new T(std::forward<Args>(args)...));
}
