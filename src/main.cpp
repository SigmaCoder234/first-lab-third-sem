#include "models/Student.hpp"
#include "models/Teacher.hpp"
#include "models/ValueComparators.hpp"
#include "tree/BinarySearchTree.hpp"
#include "tree/TextView.hpp"
#include "tree/TreeAlgorithms.hpp"
#include "tree/TreeSerialization.hpp"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <iterator>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <type_traits>

namespace {

template <typename T>
using Tree = lab::BinarySearchTree<T, lab::ValueComparator<T>>;

using Integer = std::int64_t;
using Complex = std::complex<double>;

template <typename T>
constexpr bool is_person = std::is_same_v<T, lab::Student> || std::is_same_v<T, lab::Teacher>;

struct EndOfInput {};

// Показывает приглашение и читает строку.
std::string read_line(const char* prompt) {
    std::cout << prompt << '\n';
    std::string line;
    if (!std::getline(std::cin, line)) {
        throw EndOfInput{};
    }
    // Учитываем файлы с окончаниями строк CRLF и при запуске вне Windows.
    if (!line.empty() && line.back() == '\r') {
        line.pop_back();
    }
    return line;
}

// Убирает пробелы по краям строки.
lab::TextView trim(const std::string& text) {
    constexpr auto whitespace = " \t";
    const auto first = text.find_first_not_of(whitespace);
    if (first == std::string::npos) {
        return {text.data(), 0};
    }
    const auto last = text.find_last_not_of(whitespace);
    return {text.data() + first, last - first + 1};
}

// Читает число выбранного типа.
template <typename T>
T read_number(const char* prompt) {
    if constexpr (std::is_same_v<T, Complex>) {
        std::cout << prompt << '\n';
        const auto real = read_number<double>("Вещественная часть");
        const auto imaginary = read_number<double>("Мнимая часть");
        return {real, imaginary};
    } else {
        const auto line = read_line(prompt);
        if constexpr (std::is_same_v<T, std::uint64_t>) {
            return lab::detail::parse_number<T>(
                trim(line), "Введите целое число от 0 до 18446744073709551615.");
        } else {
            return lab::ValueCodec<T>::decode(trim(line));
        }
    }
}

enum class Input { key, value };

// Читает число, идентификатор или полную запись о человеке.
template <typename T>
T read_value(const char* prompt, Input input = Input::key) {
    if constexpr (is_person<T>) {
        std::cout << prompt << '\n';
        const auto id = read_number<Integer>(std::is_same_v<T, lab::Student>
            ? "Номер зачётной книжки" : "Табельный номер");
        if (id <= 0) {
            throw std::invalid_argument("Идентификатор должен быть положительным.");
        }
        if (input == Input::key) {
            return T{{id, {}, {}}};
        }
        const auto name = read_line("ФИО");
        const auto date = read_line("Дата рождения (ГГГГ-ММ-ДД)");
        if (trim(name).empty()) {
            throw std::invalid_argument("Введите ФИО.");
        }
        if (date.find('|') != std::string::npos) {
            throw std::invalid_argument("Введите дату рождения в формате ГГГГ-ММ-ДД.");
        }
        lab::detail::validate_person(id, name, date);
        return T{{id, name, date}};
    } else {
        return read_number<T>(prompt);
    }
}

// Экранирует управляющие символы в ФИО.
std::string display_name(const std::string& name) {
    if (!std::any_of(name.begin(), name.end(), lab::detail::is_ascii_control)) {
        return name;
    }
    std::string quoted;
    lab::detail::write_quoted_tree_value(quoted, name);
    return quoted;
}

// Готовит значение для вывода в консоль.
template <typename T>
std::string display(const T& value) {
    if constexpr (is_person<T>) {
        return std::to_string(value.id) + " | " + display_name(value.full_name) + " | " + value.birth_date;
    } else if constexpr (std::is_same_v<T, Complex>) {
        return '(' + display(value.real()) + ", " + display(value.imag()) + ')';
    } else {
        return lab::ValueCodec<T>::encode(value);
    }
}

// Печатает значения обычного или прошитого обхода.
template <typename T>
void print_traversal(const Tree<T>& tree, const char* label,
                     lab::Traversal order = lab::Traversal::lkp, bool threaded = false) {
    std::cout << label << " = ";
    bool first = true;
    const auto print = [&first](const T& value) {
        if (!first) {
            std::cout << ", ";
        }
        std::cout << display(value);
        first = false;
    };
    if (threaded) {
        tree.for_each_threaded(print);
    } else {
        tree.for_each(order, print);
    }
    if (first) {
        std::cout << "(пусто)";
    }
    std::cout << '\n';
}

// Печатает ветвь дерева с отступами.
template <typename Node>
void print_branch(const Node* node, const char* label, std::size_t depth) {
    if (node == nullptr) {
        return;
    }
    std::cout << std::string(depth * 2, ' ') << label << ": " << display(node->value()) << '\n';
    print_branch(node->left(), "Л", depth + 1);
    print_branch(node->right(), "П", depth + 1);
}

// Показывает форму небольшого дерева.
template <typename T>
void print_shape(const Tree<T>& tree) {
    constexpr std::size_t max_shape_nodes = 50;
    if (tree.empty()) {
        std::cout << "Дерево пусто.\n";
    } else if (tree.size() > max_shape_nodes) {
        std::cout << "Форма выводится для деревьев до " << max_shape_nodes
                  << " узлов. Размер = " << tree.size() << '\n';
    } else {
        print_branch(tree.root(), "Корень", 0);
    }
}

// Печатает результат операции и размер дерева.
template <typename T>
void report_size(const Tree<T>& tree, const char* message) {
    std::cout << message << " Размер = " << tree.size() << '\n';
}

// Читает порядок обхода и выводит его результат.
template <typename T>
void print_selected_traversal(const Tree<T>& tree) {
    struct Choice {
        lab::Traversal order;
        const char* label;
    };
    constexpr Choice choices[]{
        {lab::Traversal::klp, "КЛП"}, {lab::Traversal::kpl, "КПЛ"}, {lab::Traversal::lkp, "ЛКП"},
        {lab::Traversal::lpk, "ЛПК"}, {lab::Traversal::plk, "ПЛК"}, {lab::Traversal::pkl, "ПКЛ"},
    };
    const auto order = read_number<Integer>("1 КЛП, 2 КПЛ, 3 ЛКП, 4 ЛПК, 5 ПЛК, 6 ПКЛ");
    if (order < 1 || order > static_cast<Integer>(std::size(choices))) {
        throw std::invalid_argument("Номер обхода должен быть от 1 до 6.");
    }
    const auto& choice = choices[static_cast<std::size_t>(order - 1)];
    print_traversal(tree, choice.label, choice.order);
}

// Генерирует вещественное число в диапазоне.
double random_real(std::mt19937_64& random, double lower, double upper) {
    const double fraction = std::generate_canonical<double, std::numeric_limits<double>::digits>(random);
    return std::lerp(lower, upper, fraction);
}

// Генерирует значение выбранного типа в заданных границах.
template <typename T>
T random_value(std::mt19937_64& random, const T& lower, const T& upper) {
    if constexpr (is_person<T>) {
        const auto id = std::uniform_int_distribution<Integer>(lower.id, upper.id)(random);
        constexpr auto title = std::is_same_v<T, lab::Student>
            ? "Учебный студент " : "Учебный преподаватель ";
        constexpr auto date = std::is_same_v<T, lab::Student> ? "2005-01-01" : "1980-01-01";
        return T{{id, title + std::to_string(id), date}};
    } else if constexpr (std::is_same_v<T, Integer>) {
        return std::uniform_int_distribution<Integer>(lower, upper)(random);
    } else if constexpr (std::is_same_v<T, Complex>) {
        return {random_real(random, lower.real(), upper.real()),
                random_real(random, lower.imag(), upper.imag())};
    } else {
        return random_real(random, lower, upper);
    }
}

// Читает настройки и добавляет случайные значения.
template <typename T>
void generate(Tree<T>& tree) {
    const auto attempts = read_number<std::uint64_t>("Число попыток вставки");
    const auto seed = read_number<std::uint64_t>("Начальное состояние генератора (seed)");
    T lower{};
    T upper{};

    if constexpr (is_person<T>) {
        if (attempts > static_cast<std::uint64_t>(std::numeric_limits<Integer>::max())) {
            throw std::invalid_argument("Число попыток превышает диапазон идентификаторов.");
        }
        lower.id = 1;
        upper.id = attempts == 0 ? 1 : static_cast<Integer>(attempts);
        std::cout << "Попыток = " << attempts << ", seed = " << seed
                  << ", диапазон идентификаторов [1; " << upper.id << "]\n";
    } else {
        lower = read_number<T>("Нижняя граница");
        upper = read_number<T>("Верхняя граница");
        if constexpr (std::is_same_v<T, Complex>) {
            if (upper.real() < lower.real() || upper.imag() < lower.imag()) {
                throw std::invalid_argument("Проверьте границы каждой компоненты.");
            }
        } else if (upper < lower) {
            throw std::invalid_argument("Верхняя граница меньше нижней.");
        }
        std::cout << "Попыток = " << attempts << ", seed = " << seed << ", диапазон ["
                  << display(lower) << "; " << display(upper) << "]\n";
    }

    std::mt19937_64 random(seed);
    std::uint64_t added = 0;
    for (std::uint64_t attempt = 0; attempt < attempts; ++attempt) {
        added += tree.insert(random_value(random, lower, upper));
    }
    std::cout << "Добавлено = " << added << ", дубликатов = " << attempts - added
              << ". Размер = " << tree.size() << '\n';
}

// Проверяет конечность результата вещественной или комплексной операции.
template <typename T>
T checked_finite(T value) {
    const Complex parts = value;
    if (!std::isfinite(parts.real()) || !std::isfinite(parts.imag())) {
        throw std::overflow_error("Результат арифметики должен быть конечным.");
    }
    return value;
}

// Складывает числа с проверкой переполнения.
template <typename T>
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
template <typename T>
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

// Показывает результат преобразования значений.
template <typename T>
void demonstrate_map(const Tree<T>& tree) {
    if constexpr (is_person<T>) {
        const auto offset = read_number<Integer>("Сдвиг идентификатора");
        const auto mapped = lab::map(tree, [offset](const T& source) {
            auto value = source;
            value.id = sum(value.id, offset);
            if (value.id <= 0) {
                throw std::invalid_argument("Новый идентификатор должен быть положительным.");
            }
            return value;
        });
        print_traversal(mapped, "map");
    } else {
        const auto factor = read_number<T>("Множитель a для преобразования a * x + b");
        const auto offset = read_number<T>("Слагаемое b");
        const auto mapped = lab::map(tree, [&](const T& value) {
            return sum(product(factor, value), offset);
        });
        print_traversal(mapped, "map");
    }
}

// Показывает значения, попавшие в интервал.
template <typename T>
void demonstrate_where(const Tree<T>& tree) {
    const auto lower = read_value<T>("Нижняя граница ключа");
    const auto upper = read_value<T>("Верхняя граница ключа");
    const auto& compare = tree.comparator();
    if (compare(upper, lower)) {
        throw std::invalid_argument("Верхняя граница ключа меньше нижней.");
    }
    const auto filtered = lab::where(tree, [&](const T& value) {
        return !compare(value, lower) && !compare(upper, value);
    });
    print_traversal(filtered, "where");
}

// Суммирует числа или считает записи.
template <typename T>
void demonstrate_reduce(const Tree<T>& tree) {
    if constexpr (is_person<T>) {
        const auto count = lab::reduce(tree, std::size_t{0}, [](const T&, std::size_t acc) {
            return acc + 1;
        });
        std::cout << "reduce (число записей) = " << count << '\n';
    } else {
        const auto total = lab::reduce(tree, T{}, sum<T>);
        std::cout << "reduce = " << display(total) << '\n';
    }
}

// Печатает меню операций дерева.
void print_menu() {
    std::cout << R"(
 1  Добавить узел                 9  Показать форму
 2  Найти узел                   10  Преобразовать (map)
 3  Удалить узел                 11  Отобрать по интервалу (where)
 4  Очистить дерево              12  Свернуть (reduce)
 5  Сгенерировать значения       13  Извлечь поддерево
 6  Сбалансировать               14  Проверить вхождение поддерева
 7  Выполнить обход              15  Сохранить дерево в строку
 8  Выполнить прошитый ЛКП        16  Загрузить дерево из строки
 0  Выйти                        17  Показать меню
)";
}

constexpr auto format_prompt = "Формат обхода, например {К}(Л)[П]";

// Читает дерево в выбранном формате.
template <typename T>
Tree<T> read_tree(const char* prompt) {
    const auto format = read_line(format_prompt);
    return lab::deserialize<T, lab::ValueComparator<T>>(read_line(prompt), format);
}

// Хранит текущее дерево и выполняет команды меню.
template <typename T>
void run_tree() {
    Tree<T> tree;
    print_menu();
    for (;;) {
        try {
            switch (read_number<Integer>("Команда (17 — меню)")) {
            case 0: return;
            case 1: {
                const bool added = tree.insert(read_value<T>(
                    is_person<T> ? "Новая запись" : "Значение", Input::value));
                report_size(tree, added ? "Узел добавлен." : "Ключ уже существует.");
                break;
            }
            case 2: {
                const auto* value = tree.find(read_value<T>("Ключ для поиска"));
                if (value) {
                    std::cout << "Найдено = " << display(*value) << '\n';
                } else {
                    std::cout << "Ключ не найден.\n";
                }
                break;
            }
            case 3: {
                const bool erased = tree.erase(read_value<T>("Ключ для удаления"));
                report_size(tree, erased ? "Узел удалён." : "Ключ не найден.");
                break;
            }
            case 4:
                tree.clear();
                report_size(tree, "Дерево очищено.");
                break;
            case 5: generate(tree); break;
            case 6:
                tree.rebalance();
                report_size(tree, "Дерево сбалансировано.");
                break;
            case 7: print_selected_traversal(tree); break;
            case 8: print_traversal(tree, "Прошитый ЛКП", lab::Traversal::lkp, /*прошивка=*/true); break;
            case 9: print_shape(tree); break;
            case 10: demonstrate_map(tree); break;
            case 11: demonstrate_where(tree); break;
            case 12: demonstrate_reduce(tree); break;
            case 13: {
                const auto branch = tree.extract_subtree(read_value<T>("Ключ корня поддерева"));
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
            case 16:
                tree = read_tree<T>("Строка дерева");
                report_size(tree, "Дерево загружено.");
                break;
            case 17: print_menu(); break;
            default: throw std::invalid_argument("Команда должна быть от 0 до 17.");
            }
        } catch (const std::exception& error) {
            std::cout << "Ошибка ввода: " << error.what() << '\n';
        }
    }
}

// Предлагает выбрать тип значений.
void select_type() {
    for (;;) {
        try {
            switch (read_number<Integer>(
                "Тип значений: 1 целые, 2 вещественные, 3 комплексные, "
                "4 студенты, 5 преподаватели. 0 — выход.")) {
            case 0: return;
            case 1: return run_tree<Integer>();
            case 2: return run_tree<double>();
            case 3: return run_tree<Complex>();
            case 4: return run_tree<lab::Student>();
            case 5: return run_tree<lab::Teacher>();
            default:
                throw std::invalid_argument("Выберите номер типа от 1 до 5.");
            }
        } catch (const std::exception& error) {
            std::cout << "Ошибка ввода: " << error.what() << '\n';
        }
    }
}

} // namespace

// Запускает консольное приложение.
int main() {
#ifdef _WIN32
    // Включает UTF-8 для кириллицы в консоли Windows.
    std::system("chcp 65001 < nul > nul 2>&1");
#endif
    std::cout << "Бинарное дерево поиска\n";
    try {
        select_type();
    } catch (const EndOfInput&) {
        // Поток может закончиться в любом поле текущей команды.
    }
}
