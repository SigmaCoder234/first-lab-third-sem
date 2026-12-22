#include "tree/TreeAlgorithms.hpp"
#include "tree/TreeSerialization.hpp"

#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <type_traits>

namespace {

using Integer = std::int64_t;
using Complex = std::complex<double>;

template<class T>
using Tree = lab::AVLTree<T, lab::ValueComparator<T>>;

template<class T>
constexpr bool is_person = std::is_same_v<T, lab::Student> || std::is_same_v<T, lab::Teacher>;

struct EndOfInput {};

// Читает одну строку вместе с пробелами.
std::string read_line(const char* prompt) {
    std::cout << prompt << '\n';
    std::string line;
    if (!std::getline(std::cin, line)) throw EndOfInput{};
    if (!line.empty() && line.back() == '\r') line.pop_back();
    return line;
}

// Возвращает часть строки без крайних пробелов и табуляций.
lab::TextView trim(const std::string& line) {
    const auto first = line.find_first_not_of(" \t");
    if (first == std::string::npos) return {};
    const auto last = line.find_last_not_of(" \t");
    return lab::TextView(line).substr(first, last - first + 1);
}

// Читает одно число. У комплексного числа запрашивает обе части.
template<class T>
T read_number(const char* prompt) {
    if constexpr (std::is_same_v<T, Complex>) {
        std::cout << prompt << '\n';
        return {read_number<double>("Вещественная часть"), read_number<double>("Мнимая часть")};
    } else {
        const auto line = read_line(prompt);
        if constexpr (std::is_same_v<T, std::uint64_t>) {
            return lab::detail::parse_number<T>(trim(line), "Введите целое число от 0 до 18446744073709551615.");
        } else {
            return lab::ValueCodec<T>::decode(trim(line));
        }
    }
}

// Для поиска достаточно ключа. При вставке запрашиваем всю запись.
template<class T>
T read_value(const char* prompt, bool full_record = false) {
    if constexpr (is_person<T>) {
        std::cout << prompt << '\n';
        T person{};
        person.id = read_number<Integer>(std::is_same_v<T, lab::Student>
            ? "Номер зачётной книжки" : "Табельный номер");
        lab::validate_person_id(person.id);
        if (full_record) {
            person.full_name = read_line("ФИО");
            person.birth_date = read_line("Дата рождения (ГГГГ-ММ-ДД)");
            if (trim(person.full_name).empty()) throw std::invalid_argument("Введите ФИО.");
            lab::detail::validate_person(person.id, person.full_name, person.birth_date);
        }
        return person;
    } else {
        return read_number<T>(prompt);
    }
}

// Превращает значение в текст для консоли.
template<class T>
std::string display(const T& value) {
    if constexpr (is_person<T>) {
        std::string name = value.full_name;
        for (char ch : value.full_name) {
            if (lab::detail::is_ascii_control(ch)) {
                name.clear();
                lab::detail::write_quoted_tree_value(name, value.full_name);
                break;
            }
        }
        return std::to_string(value.id) + " | " + name + " | " + value.birth_date;
    } else if constexpr (std::is_same_v<T, Complex>) {
        return "(" + display(value.real()) + ", " + display(value.imag()) + ")";
    } else {
        return lab::ValueCodec<T>::encode(value);
    }
}

// Печатает значения через запятую в выбранном порядке.
template<class T>
void print_traversal(const Tree<T>& tree, const char* label,
                     lab::Traversal order = lab::Traversal::lkp, bool threaded = false) {
    std::cout << label << " = ";
    const char* separator = "";
    auto print = [&](const T& value) {
        std::cout << separator << display(value);
        separator = ", ";
    };
    if (tree.empty()) std::cout << "(пусто)";
    else if (threaded) tree.for_each_threaded(print);
    else tree.for_each(order, print);
    std::cout << '\n';
}

// Рисует ветвь с отступом в два пробела на уровень.
template<class Node>
void print_branch(const Node* node, const char* label, int depth) {
    if (!node) return;
    std::cout << std::string(depth * 2, ' ') << label << ": " << display(node->value()) << '\n';
    print_branch(node->left(), "Л", depth + 1);
    print_branch(node->right(), "П", depth + 1);
}

// Выводит форму небольшого дерева.
template<class T>
void print_shape(const Tree<T>& tree) {
    if (tree.empty()) std::cout << "Дерево пусто.\n";
    else if (tree.size() <= 50) print_branch(tree.root(), "Корень", 0);
    else std::cout << "Форма выводится для деревьев до 50 узлов. Размер = " << tree.size() << '\n';
}

// Связывает номер пункта с порядком обхода.
template<class T>
void choose_traversal(const Tree<T>& tree) {
    using lab::Traversal;
    const auto choice = read_number<Integer>(R"(Порядок обхода
 1  КЛП
 2  КПЛ
 3  ЛКП
 4  ЛПК
 5  ПЛК
 6  ПКЛ
Выберите обход)");
    switch (choice) {
        case 1: return print_traversal(tree, "КЛП", Traversal::klp);
        case 2: return print_traversal(tree, "КПЛ", Traversal::kpl);
        case 3: return print_traversal(tree, "ЛКП", Traversal::lkp);
        case 4: return print_traversal(tree, "ЛПК", Traversal::lpk);
        case 5: return print_traversal(tree, "ПЛК", Traversal::plk);
        case 6: return print_traversal(tree, "ПКЛ", Traversal::pkl);
        default: throw std::invalid_argument("Номер обхода должен быть от 1 до 6.");
    }
}

// Выбирает точку на числовом отрезке.
double random_real(std::mt19937_64& random, double low, double high) {
    const double part = std::generate_canonical<double, std::numeric_limits<double>::digits>(random);
    return std::lerp(low, high, part);
}

// Создаёт случайное значение выбранного типа.
template<class T>
T random_value(std::mt19937_64& random, const T& low, const T& high) {
    if constexpr (is_person<T>) {
        const auto id = std::uniform_int_distribution<Integer>(1, high.id)(random);
        if constexpr (std::is_same_v<T, lab::Student>) {
            return T{{id, "Учебный студент " + std::to_string(id), "2005-01-01"}};
        } else {
            return T{{id, "Учебный преподаватель " + std::to_string(id), "1980-01-01"}};
        }
    } else if constexpr (std::is_same_v<T, Integer>) {
        return std::uniform_int_distribution<Integer>(low, high)(random);
    } else if constexpr (std::is_same_v<T, Complex>) {
        return {random_real(random, low.real(), high.real()), random_real(random, low.imag(), high.imag())};
    } else {
        return random_real(random, low, high);
    }
}

// Заполняет дерево и считает повторы.
template<class T>
void generate(Tree<T>& tree) {
    const auto count = read_number<std::uint64_t>("Число попыток вставки");
    const auto seed = read_number<std::uint64_t>("Начальное состояние генератора (seed)");
    T low{}, high{};
    if constexpr (is_person<T>) {
        if (count > std::numeric_limits<Integer>::max()) throw std::invalid_argument("Слишком много записей.");
        high.id = count == 0 ? 1 : static_cast<Integer>(count);
        std::cout << "Попыток = " << count << ", seed = " << seed
                  << ", диапазон идентификаторов [1; " << high.id << "]\n";
    } else {
        low = read_number<T>("Нижняя граница");
        high = read_number<T>("Верхняя граница");
        if constexpr (std::is_same_v<T, Complex>) {
            if (high.real() < low.real() || high.imag() < low.imag())
                throw std::invalid_argument("Проверьте границы каждой компоненты.");
        } else if (high < low) {
            throw std::invalid_argument("Верхняя граница меньше нижней.");
        }
        std::cout << "Попыток = " << count << ", seed = " << seed
                  << ", диапазон [" << display(low) << "; " << display(high) << "]\n";
    }

    std::mt19937_64 random(seed);
    std::uint64_t added = 0;
    for (std::uint64_t i = 0; i < count; ++i) {
        if (tree.insert(random_value(random, low, high))) ++added;
    }
    std::cout << "Добавлено = " << added << ", дубликатов = " << count - added
              << ". Размер = " << tree.size() << '\n';
}

// Проверяет конечность результата вещественной или комплексной операции.
template<class T>
T checked_finite(T value) {
    const Complex parts = value;
    if (!std::isfinite(parts.real()) || !std::isfinite(parts.imag())) {
        throw std::overflow_error("Результат арифметики должен быть конечным.");
    }
    return value;
}

// Складывает числа с проверкой переполнения.
template<class T>
T sum(T left, T right) {
    if constexpr (std::is_same_v<T, Integer>) {
        constexpr auto min = std::numeric_limits<Integer>::min();
        constexpr auto max = std::numeric_limits<Integer>::max();
        if ((right > 0 && left > max - right) || (right < 0 && left < min - right)) {
            throw std::overflow_error("Сумма выходит за диапазон целого типа.");
        }
        return left + right;
    } else {
        return checked_finite(left + right);
    }
}

// Умножает числа с проверкой переполнения.
template<class T>
T product(T left, T right) {
    if constexpr (std::is_same_v<T, Integer>) {
        constexpr auto min = std::numeric_limits<Integer>::min();
        constexpr auto max = std::numeric_limits<Integer>::max();
        if ((right > 0 && (left < min / right || left > max / right)) ||
            (right < 0 && ((left > 0 && right < min / left) || (left < 0 && left < max / right)))) {
            throw std::overflow_error("Произведение выходит за диапазон целого типа.");
        }
        return left * right;
    } else {
        return checked_finite(left * right);
    }
}

// Сдвигает номера людей или вычисляет a * x + b для чисел.
template<class T>
void demonstrate_map(const Tree<T>& tree) {
    if constexpr (is_person<T>) {
        const auto offset = read_number<Integer>("Сдвиг идентификатора");
        auto mapped = lab::map(tree, [offset](T person) {
            person.id = sum(person.id, offset);
            return person;
        });
        print_traversal(mapped, "map");
    } else {
        const T a = read_number<T>("Множитель a для преобразования a * x + b");
        const T b = read_number<T>("Слагаемое b");
        auto mapped = lab::map(tree, [a, b](T x) { return sum(product(a, x), b); });
        print_traversal(mapped, "map");
    }
}

// Отбирает ключи в заданном интервале вместе с границами.
template<class T>
void demonstrate_where(const Tree<T>& tree) {
    const auto low = read_value<T>("Нижняя граница ключа");
    const auto high = read_value<T>("Верхняя граница ключа");
    const auto& less = tree.comparator();
    if (less(high, low)) throw std::invalid_argument("Верхняя граница меньше нижней.");
    auto filtered = lab::where(tree, [&](const T& x) { return !less(x, low) && !less(high, x); });
    print_traversal(filtered, "where");
}

// Считает записи или суммирует числа.
template<class T>
void demonstrate_reduce(const Tree<T>& tree) {
    if constexpr (is_person<T>) {
        auto count = lab::reduce(tree, std::size_t{0}, [](const T&, std::size_t n) { return n + 1; });
        std::cout << "reduce (число записей) = " << count << '\n';
    } else {
        const T total = lab::reduce(tree, T{}, sum<T>);
        std::cout << "reduce = " << display(total) << '\n';
    }
}

// Печатает меню операций дерева.
void print_menu() {
    std::cout << R"(
Команды дерева
 1  Добавить узел
 2  Найти узел
 3  Удалить узел
 4  Очистить дерево
 5  Сгенерировать значения
 6  Показать высоту и баланс корня
 7  Выполнить обход
 8  Выполнить прошитый ЛКП
 9  Показать форму
10  Преобразовать (map)
11  Отобрать по интервалу (where)
12  Свернуть (reduce)
13  Извлечь поддерево
14  Проверить вхождение поддерева
15  Сохранить дерево в строку
16  Загрузить дерево из строки
17  Показать меню
 0  Выйти
)";
}

constexpr auto format_prompt = "Формат обхода, например {К}(Л)[П]";

// Читает дерево в выбранном формате.
template<class T>
Tree<T> read_tree(const char* prompt) {
    const auto format = read_line(format_prompt);
    return lab::deserialize<T, lab::ValueComparator<T>>(read_line(prompt), format);
}

// Хранит одно дерево до выхода из меню.
template<class T>
void run_tree() {
    Tree<T> tree;
    print_menu();
    while (true) {
        try {
            const auto command = read_number<Integer>("Команда (17 — меню)");
            const char* result = nullptr;
            switch (command) {
                case 0: return;
                case 1: {
                    const T value = read_value<T>(is_person<T> ? "Новая запись" : "Значение", true);
                    result = tree.insert(value) ? "Узел добавлен." : "Ключ уже существует.";
                    break;
                }
                case 2: {
                    const auto* found = tree.find(read_value<T>("Ключ для поиска"));
                    if (found) std::cout << "Найдено = " << display(*found) << '\n';
                    else std::cout << "Ключ не найден.\n";
                    break;
                }
                case 3: {
                    const bool erased = tree.erase(read_value<T>("Ключ для удаления"));
                    result = erased ? "Узел удалён." : "Ключ не найден.";
                    break;
                }
                case 4: tree.clear(); result = "Дерево очищено."; break;
                case 5: generate(tree); break;
                case 6:
                    std::cout << "Высота = " << tree.height() << '\n';
                    if (tree.root()) std::cout << "Баланс корня = " << tree.root()->balance_factor() << '\n';
                    break;
                case 7: choose_traversal(tree); break;
                case 8: print_traversal(tree, "Прошитый ЛКП", lab::Traversal::lkp, true); break;
                case 9: print_shape(tree); break;
                case 10: demonstrate_map(tree); break;
                case 11: demonstrate_where(tree); break;
                case 12: demonstrate_reduce(tree); break;
                case 13: {
                    auto branch = tree.extract_subtree(read_value<T>("Ключ корня поддерева"));
                    print_traversal(branch, "Поддерево");
                    print_shape(branch);
                    break;
                }
                case 14: {
                    const auto sample = read_tree<T>("Строка поддерева");
                    std::cout << (tree.contains_subtree(sample)
                        ? "Образец входит в дерево.\n" : "Образец не входит в дерево.\n");
                    break;
                }
                case 15: std::cout << lab::serialize(tree, read_line(format_prompt)) << '\n'; break;
                case 16: tree = read_tree<T>("Строка дерева"); result = "Дерево загружено."; break;
                case 17: print_menu(); break;
                default: throw std::invalid_argument("Команда должна быть от 0 до 17.");
            }
            if (result) std::cout << result << " Размер = " << tree.size() << '\n';
        } catch (const std::exception& error) {
            std::cout << "Ошибка ввода: " << error.what() << '\n';
        }
    }
}

} // namespace

// Выбирает тип данных и запускает меню. Конец ввода завершает программу.
int main() {
#ifdef _WIN32
    std::system("chcp 65001 < nul > nul 2>&1");
#endif
    std::cout << "AVL-дерево поиска\n";
    while (true) {
        try {
            const auto type = read_number<Integer>(R"(Тип значений
 1  Целые
 2  Вещественные
 3  Комплексные
 4  Студенты
 5  Преподаватели
 0  Выход
Выберите тип)");
            switch (type) {
                case 0: return 0;
                case 1: run_tree<Integer>(); break;
                case 2: run_tree<double>(); break;
                case 3: run_tree<Complex>(); break;
                case 4: run_tree<lab::Student>(); break;
                case 5: run_tree<lab::Teacher>(); break;
                default: throw std::invalid_argument("Выберите номер типа от 1 до 5.");
            }
            return 0;
        } catch (const EndOfInput&) {
            return 0;
        } catch (const std::exception& error) {
            std::cout << "Ошибка ввода: " << error.what() << '\n';
        }
    }
}
