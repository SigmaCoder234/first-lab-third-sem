#pragma once

#include <cstddef>
#include <stdexcept>
#include <string>

namespace lab {

// Хранит адрес и длину участка строки. Строка должна жить дольше представления.
class TextView {
public:
    static constexpr std::size_t npos = static_cast<std::size_t>(-1);

    // Создаёт пустое представление.
    constexpr TextView() noexcept = default;

    // Определяет длину строки по конечному нулю. Указатель должен быть действительным.
    constexpr TextView(const char* text) noexcept : data_(text) {
        while (text[size_] != '\0') {
            ++size_;
        }
    }

    // Запоминает адрес и готовую длину строки.
    constexpr TextView(const std::string& text) noexcept : TextView(text.data(), text.size()) {}

    // Представляет действительный участок заданной длины.
    constexpr TextView(const char* text, std::size_t length) noexcept : data_(text), size_(length) {}

    // Возвращает число символов.
    constexpr std::size_t size() const noexcept { return size_; }
    // Проверяет, остались ли символы.
    constexpr bool empty() const noexcept { return size_ == 0; }
    // Возвращает начало участка.
    constexpr const char* data() const noexcept { return data_; }
    // Возвращает указатель для начала обхода.
    constexpr const char* begin() const noexcept { return data_; }
    // Возвращает указатель за концом участка.
    constexpr const char* end() const noexcept { return data_ + size_; }

    // Возвращает первый символ непустого участка.
    constexpr char front() const noexcept { return data_[0]; }
    // Читает символ по допустимому индексу.
    constexpr char operator[](std::size_t index) const noexcept { return data_[index]; }

    // Ищет символ начиная с указанной позиции.
    constexpr std::size_t find(char character, std::size_t start = 0) const noexcept {
        for (auto index = start; index < size_; ++index) {
            if (data_[index] == character) {
                return index;
            }
        }
        return npos;
    }

    // Проверяет начальные символы участка.
    constexpr bool starts_with(TextView prefix) const noexcept {
        if (prefix.size() > size_) {
            return false;
        }
        for (std::size_t index = 0; index < prefix.size(); ++index) {
            if (data_[index] != prefix[index]) {
                return false;
            }
        }
        return true;
    }

    // Выделяет часть участка без копирования символов.
    constexpr TextView substr(std::size_t start, std::size_t count = npos) const {
        if (start > size_) {
            throw std::out_of_range("Text position out of range");
        }
        const auto available = size_ - start;
        return {data_ + start, count < available ? count : available};
    }

    // Пропускает уже прочитанные символы.
    constexpr void remove_prefix(std::size_t count) {
        *this = substr(count);
    }

    // Копирует участок в самостоятельную строку.
    std::string str() const { return std::string(data_, size_); }

private:
    const char* data_ = "";
    std::size_t size_ = 0;
};

} // namespace lab