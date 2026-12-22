#pragma once

#include "models/ValueComparators.hpp"
#include "tree/AVLTree.hpp"
#include "tree/Buffer.hpp"
#include "tree/TextView.hpp"

#include <charconv>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

namespace lab {

template<class T> struct ValueCodec;

namespace detail {

// Читает число целиком и проверяет формат.
template<class T>
T parse_number(TextView text, const char* error) {
    if (text.empty()) {
        throw std::invalid_argument(error);
    }
    if (text.front() == '+' && text.size() > 1 && text[1] != '-') {
        text.remove_prefix(1);
    }
    T value{};
    const auto* end = text.data() + text.size();
    const auto [last, status] = std::from_chars(text.data(), end, value);
    if (status != decltype(status){} || last != end) {
        throw std::invalid_argument(error);
    }
    return value;
}

// Проверяет дату рождения по календарю.
inline bool valid_birth_date(TextView text) {
    if (text.size() != 10 || text[4] != '-' || text[7] != '-') {
        return false;
    }
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (i != 4 && i != 7 && (text[i] < '0' || text[i] > '9')) {
            return false;
        }
    }
    constexpr auto error = "Invalid birth date";
    const auto year = parse_number<int>(text.substr(0, 4), error);
    const auto month = parse_number<unsigned>(text.substr(5, 2), error);
    const auto day = parse_number<unsigned>(text.substr(8, 2), error);
    return year > 0 && std::chrono::year_month_day{
        std::chrono::year(year), std::chrono::month(month), std::chrono::day(day)}.ok();
}

// Проверяет поля записи о человеке.
inline void validate_person(std::int64_t id, TextView name, TextView birth_date) {
    validate_person_id(id);
    if (!valid_birth_date(birth_date)) {
        throw std::invalid_argument("Birth date must be a valid YYYY-MM-DD date");
    }
    if (name.empty()) {
        throw std::invalid_argument("Full name must be nonempty");
    }
}

template<class T>
struct PersonCodec {
    // Записывает поля человека в строку.
    static std::string encode(const T& value) {
        validate_person(value.id, value.full_name, value.birth_date);
        return std::to_string(value.id) + '|' + value.birth_date + '|' + value.full_name;
    }

    // Читает поля человека из строки.
    static T decode(TextView text) {
        const auto first = text.find('|');
        if (first == TextView::npos) {
            throw std::invalid_argument("Expected person as ID|YYYY-MM-DD|Full name");
        }
        const auto second = text.find('|', first + 1);
        if (second == TextView::npos) {
            throw std::invalid_argument("Expected person as ID|YYYY-MM-DD|Full name");
        }
        const auto id = parse_number<std::int64_t>(text.substr(0, first), "Invalid person ID");
        const auto birth_date = text.substr(first + 1, second - first - 1);
        const auto name = text.substr(second + 1);
        validate_person(id, name, birth_date);
        return T{{id, name.str(), birth_date.str()}};
    }
};

} // namespace detail

template<>
struct ValueCodec<std::int64_t> {
    // Записывает целое число.
    static std::string encode(const std::int64_t& value) { return std::to_string(value); }

    // Читает целое число.
    static std::int64_t decode(TextView text) {
        return detail::parse_number<std::int64_t>(text, "Invalid 64-bit integer");
    }
};

template<>
struct ValueCodec<double> {
    // Записывает вещественное число с полной точностью.
    static std::string encode(const double& value) {
        if (!std::isfinite(value)) {
            throw std::invalid_argument("Real value must be finite");
        }
        char buffer[64]{};
        const auto [end, status] = std::to_chars(buffer, buffer + sizeof(buffer), value,
                                                 std::chars_format::general,
                                                 std::numeric_limits<double>::max_digits10);
        if (status != decltype(status){}) {
            throw std::runtime_error("Unable to format real value");
        }
        return std::string(buffer, end);
    }

    // Читает конечное вещественное число.
    static double decode(TextView text) {
        const auto value = detail::parse_number<double>(text, "Invalid real value");
        if (!std::isfinite(value)) {
            throw std::invalid_argument("Real value must be finite");
        }
        return value;
    }
};

template<>
struct ValueCodec<std::complex<double>> {
    // Записывает обе компоненты комплексного числа.
    static std::string encode(const std::complex<double>& value) {
        return ValueCodec<double>::encode(value.real()) + ',' + ValueCodec<double>::encode(value.imag());
    }

    // Читает обе компоненты комплексного числа.
    static std::complex<double> decode(TextView text) {
        const auto comma = text.find(',');
        if (comma == TextView::npos) {
            throw std::invalid_argument("Expected complex value as real,imaginary");
        }
        return {ValueCodec<double>::decode(text.substr(0, comma)),
                ValueCodec<double>::decode(text.substr(comma + 1))};
    }
};

template<>
struct ValueCodec<Student> : detail::PersonCodec<Student> {};

template<>
struct ValueCodec<Teacher> : detail::PersonCodec<Teacher> {};

namespace detail {

template<class T>
concept TreeTextValue = requires(const T& value, TextView text) {
    requires std::is_same_v<decltype(ValueCodec<T>::encode(value)), std::string>;
    requires std::is_same_v<decltype(ValueCodec<T>::decode(text)), T>;
};

// Каждая группа задаёт одну часть узла и свою пару скобок.
struct Group {
    char open;
    char part;
    char close;
};

// Принимает кириллические и латинские буквы.
inline char read_part(TextView& text) {
    struct Tag { TextView spelling; char part; };
    constexpr Tag tags[]{{"К", 'K'}, {"Л", 'L'}, {"П", 'P'}, {"K", 'K'}, {"L", 'L'}, {"P", 'P'}};
    for (const auto& tag : tags) {
        if (text.starts_with(tag.spelling)) {
            text.remove_prefix(tag.spelling.size());
            return tag.part;
        }
    }
    throw std::invalid_argument("Expected K, L or P");
}

// Разбирает три группы, например {К}(Л)[П].
inline Buffer<Group> read_format(TextView text) {
    Buffer<Group> groups;
    TextView openings = "([{";
    TextView closings = ")]}";
    for (int i = 0; i < 3; ++i) {
        const auto index = text.empty() ? TextView::npos : openings.find(text.front());
        if (index == TextView::npos) {
            throw std::invalid_argument("Expected an opening bracket");
        }
        text.remove_prefix(1);
        const char part = read_part(text);
        if (text.empty() || text.front() != closings[index]) {
            throw std::invalid_argument("Mismatched brackets");
        }
        text.remove_prefix(1);
        for (const auto& group : groups) {
            if (group.open == openings[index] || group.part == part) {
                throw std::invalid_argument("Repeated bracket or part");
            }
        }
        groups.push({openings[index], part, closings[index]});
    }
    if (!text.empty()) throw std::invalid_argument("Unexpected data after format");
    return groups;
}

// Распознаёт управляющий символ ASCII.
inline bool is_ascii_control(char character) noexcept {
    const auto byte = static_cast<unsigned char>(character);
    return byte < 32 || byte == 127;
}

// Для записи и чтения используем одну таблицу замен.
inline constexpr TextView special = "\"\\\n\r\t\b\f";
inline constexpr TextView escapes = "\"\\nrtbf";

// Берёт строку в кавычки и заменяет специальные символы.
inline void write_quoted_tree_value(std::string& output, TextView value) {
    constexpr auto hex = "0123456789ABCDEF";
    output += '"';
    for (char ch : value) {
        const auto index = special.find(ch);
        if (index != TextView::npos) {
            output += '\\';
            output += escapes[index];
        } else if (is_ascii_control(ch)) {
            const auto byte = static_cast<unsigned char>(ch);
            output += "\\x";
            output += hex[byte / 16];
            output += hex[byte % 16];
        } else {
            output += ch;
        }
    }
    output += '"';
}

// Читает строку слева направо. В rest_ остаётся непрочитанная часть.
class TreeTextReader {
    TextView rest_;

    // Снимает очередной байт со входа.
    char take() {
        if (rest_.empty()) throw std::invalid_argument("Unexpected end of tree text");
        const char ch = rest_.front();
        rest_.remove_prefix(1);
        return ch;
    }

    // Переводит одну шестнадцатеричную цифру в число.
    int hex_digit() {
        const char ch = take();
        if (ch >= '0' && ch <= '9') return ch - '0';
        if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
        if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
        throw std::invalid_argument("Invalid hexadecimal digit");
    }

    // Восстанавливает символ после обратной косой черты.
    char read_escape() {
        const char ch = take();
        if (ch == 'x') {
            const int high = hex_digit();
            return static_cast<char>(high * 16 + hex_digit());
        }
        const auto index = escapes.find(ch);
        if (index == TextView::npos) throw std::invalid_argument("Unknown escape");
        return special[index];
    }

public:
    // Запоминает входную строку.
    explicit TreeTextReader(TextView text) : rest_(text) {}

    // Пропускает символ только при совпадении.
    bool consume(char ch) {
        if (rest_.empty() || rest_.front() != ch) return false;
        rest_.remove_prefix(1);
        return true;
    }

    // Проверяет обязательную скобку или кавычку.
    void expect(char ch) {
        if (!consume(ch)) throw std::invalid_argument(std::string("Expected '") + ch + "'");
    }

    // Читает одно значение между кавычками.
    std::string read_value() {
        expect('"');
        std::string value;
        while (!consume('"')) {
            const char ch = take();
            if (is_ascii_control(ch)) throw std::invalid_argument("Unescaped control character");
            value += ch == '\\' ? read_escape() : ch;
        }
        return value;
    }

    // Отклоняет лишний текст после дерева.
    void check_end() const {
        if (!rest_.empty()) throw std::invalid_argument("Unexpected data after tree");
    }
};

// Строка таблицы описывает узел, его родителя и сторону прикрепления.
struct Row {
    std::size_t parent;
    char side;
    std::string value;
    std::size_t next = 0;
};

// Разбирает форму. Даже если значение родителя записано последним, его строка уже есть.
inline Buffer<Row> read_rows(TextView text, const Buffer<Group>& format) {
    TreeTextReader reader(text);
    if (reader.consume('#')) {
        reader.check_end();
        return {};
    }

    Buffer<Row> rows{{0, 'K', {}}};
    std::size_t current = 0;
    while (true) {
        auto& row = rows[current];
        // Закрываем предыдущую группу после значения или возврата из ветви.
        if (row.next > 0) reader.expect(format[row.next - 1].close);
        if (row.next == format.size()) {
            if (current == 0) break;
            current = row.parent;
            continue;
        }

        const Group group = format[row.next++];
        reader.expect(group.open);
        if (group.part == 'K') {
            row.value = reader.read_value();
        } else if (!reader.consume('#')) {
            rows.push({current, group.part, {}});
            current = rows.size() - 1;
        }
    }
    reader.check_end();
    return rows;
}

// Строго возрастающий ЛКП проверяет порядок относительно всех предков.
template<class T, class Compare>
void check_order(const AVLTree<T, Compare>& tree) {
    const T* previous = nullptr;
    tree.for_each(Traversal::lkp, [&](const T& value) {
        if (previous && !std::invoke(tree.comparator(), *previous, value)) {
            throw std::invalid_argument("Duplicate key or invalid tree order");
        }
        previous = &value;
    });
}

} // namespace detail

// Записывает дерево в строку. Стек хранит узлы, к которым нужно вернуться.
template<detail::TreeTextValue T, class Compare>
std::string serialize(const AVLTree<T, Compare>& tree, TextView format) {
    const auto groups = detail::read_format(format);
    if (tree.empty()) return "#";

    struct Frame {
        const typename AVLTree<T, Compare>::Node* node;
        std::size_t next = 0;
    };
    Buffer<Frame> stack{{tree.root()}};
    std::string output;
    while (!stack.empty()) {
        auto& frame = stack.back();
        if (frame.next > 0) output += groups[frame.next - 1].close;
        if (frame.next == groups.size()) {
            stack.pop();
            continue;
        }

        const auto group = groups[frame.next++];
        output += group.open;
        if (group.part == 'K') {
            detail::write_quoted_tree_value(output, ValueCodec<T>::encode(frame.node->value()));
        } else {
            const auto* child = group.part == 'L' ? frame.node->left() : frame.node->right();
            if (child) stack.push({child});
            else output += '#';
        }
    }
    return output;
}

// Строит дерево по таблице родителей и проверяет порядок перед возвратом.
template<detail::TreeTextValue T, class Compare = std::less<T>>
AVLTree<T, Compare> deserialize(TextView data, TextView format, Compare compare = {}) {
    using Access = detail::TreeSerializationAccess<T, Compare>;
    const auto rows = detail::read_rows(data, detail::read_format(format));
    AVLTree<T, Compare> tree(std::move(compare));
    Buffer<ShrdPtr<typename Access::Node>> nodes;
    nodes.reserve(rows.size());
    for (const auto& row : rows) {
        nodes.push(Access::make_node(ValueCodec<T>::decode(row.value)));
    }

    // Родитель в таблице всегда раньше детей. Собираем ветви снизу вверх,
    // чтобы проверить каждую высоту до присоединения ветви к родителю.
    for (std::size_t i = rows.size(); i > 0; --i) {
        const auto& row = rows[i - 1];
        auto& node = nodes[i - 1];
        Access::check_balance(*node);
        if (row.side == 'K') {
            Access::root(tree) = std::move(node);
        } else {
            auto& parent = *nodes[row.parent];
            if (row.side == 'L') Access::left(parent) = std::move(node);
            else Access::right(parent) = std::move(node);
        }
        Access::note_insertion(tree);
    }
    detail::check_order(tree);
    return tree;
}

} // namespace lab
